#include "parsers/traderepublic_parser.hpp"
#include "taxbroker/currency.hpp"
#include "taxbroker/diagnostic_messages.hpp"
#include "taxbroker/exact_arithmetic.hpp"
#include "taxbroker/input_file.hpp"
#include "taxbroker/types.hpp"
#include "utils/date_utils.hpp"
#include "taxbroker/logging.hpp"
#include "utils/numeric_util.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <csv.hpp>
#include <cstdint>
#include <cstdlib>
#include <iterator>
#include <limits>
#include <new>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace {
struct TransactionTypeMapping {
    std::string_view mType;
    std::string_view mExpectedCategory;
    taxbroker::RowType mRowType{};
};

constexpr auto kTransactionTypeMappings = std::array{
    TransactionTypeMapping{"BUY", "TRADING", taxbroker::RowType::Trade},
    TransactionTypeMapping{"SELL", "TRADING", taxbroker::RowType::Trade},
    TransactionTypeMapping{"SAVINGS_PLAN_EXECUTED", "TRADING", taxbroker::RowType::Trade},
    TransactionTypeMapping{"BENEFITS_SPARE_CHANGE_EXECUTION", "TRADING", taxbroker::RowType::Trade},
    TransactionTypeMapping{"BENEFITS_SAVEBACK_EXECUTION", "TRADING", taxbroker::RowType::Trade},
    TransactionTypeMapping{"DIVIDEND", "CASH", taxbroker::RowType::Dividend},
    TransactionTypeMapping{"DISTRIBUTION", "CASH", taxbroker::RowType::Dividend},
    TransactionTypeMapping{"INTEREST_PAYMENT", "CASH", taxbroker::RowType::Interest},
    TransactionTypeMapping{"FIXED_INCOME", "CASH", taxbroker::RowType::Unsupported},
    TransactionTypeMapping{"SPLIT", "CORPORATE_ACTION", taxbroker::RowType::CorporateAction},

    TransactionTypeMapping{"BENEFITS_SAVEBACK", "CASH", taxbroker::RowType::Benefit},
    TransactionTypeMapping{"STOCKPERK", "CASH", taxbroker::RowType::Benefit},
    TransactionTypeMapping{"BONUS", "CASH", taxbroker::RowType::Benefit},
    TransactionTypeMapping{"REFERRAL", "CASH", taxbroker::RowType::Benefit},

    TransactionTypeMapping{"PRIVATE_MARKET_BUY", "CASH", taxbroker::RowType::PrivateMarket},
    TransactionTypeMapping{"PRIVATE_MARKET_SELL", "CASH", taxbroker::RowType::PrivateMarket},

    // A bond maturity is several rows: corporate-action rows take the units out (or back, when
    // the maturity is cancelled) and cash rows pay (or take back) the money. All are events.
    TransactionTypeMapping{"FINAL_MATURITY", "CASH", taxbroker::RowType::BondRedemption},
    TransactionTypeMapping{
        "FINAL_MATURITY", "CORPORATE_ACTION", taxbroker::RowType::BondRedemption},
    TransactionTypeMapping{
        "FINAL_MATURITY_CANCELLED", "CORPORATE_ACTION", taxbroker::RowType::BondRedemption},
    TransactionTypeMapping{"REDEMPTION", "CORPORATE_ACTION", taxbroker::RowType::BondRedemption},

    TransactionTypeMapping{"TAX_OPTIMIZATION", "", taxbroker::RowType::Unsupported},
    TransactionTypeMapping{"TAX_REFUND", "", taxbroker::RowType::Unsupported},
    TransactionTypeMapping{"SSP_TAX_CORRECTION_INVOICE", "", taxbroker::RowType::Unsupported},
    TransactionTypeMapping{
        "SSP_CORPORATE_ACTION_INVOICE_CASH", "", taxbroker::RowType::Unsupported},
    TransactionTypeMapping{"WARRANT_EXERCISE", "", taxbroker::RowType::Unsupported},
    TransactionTypeMapping{"TILG", "", taxbroker::RowType::Unsupported},

    TransactionTypeMapping{"CARD_FAILED_TRANSACTION", "CASH", taxbroker::RowType::Ignored},
    TransactionTypeMapping{"CARD_ORDER_BILLED", "CASH", taxbroker::RowType::Ignored},
    TransactionTypeMapping{"CARD_ORDERING_FEE", "CASH", taxbroker::RowType::Ignored},
    TransactionTypeMapping{"CARD_TRANSACTION", "CASH", taxbroker::RowType::Ignored},
    TransactionTypeMapping{"CARD_TRANSACTION_INTERNATIONAL", "CASH", taxbroker::RowType::Ignored},
    TransactionTypeMapping{"CUSTOMER_INBOUND", "CASH", taxbroker::RowType::Ignored},
    TransactionTypeMapping{"CUSTOMER_INPAYMENT", "CASH", taxbroker::RowType::Ignored},
    TransactionTypeMapping{"CUSTOMER_OUTBOUND_REQUEST", "CASH", taxbroker::RowType::Ignored},
    TransactionTypeMapping{"TRANSFER_INSTANT_INBOUND", "CASH", taxbroker::RowType::Ignored},
    TransactionTypeMapping{"TRANSFER_INSTANT_OUTBOUND", "CASH", taxbroker::RowType::Ignored},
    TransactionTypeMapping{"TRANSFER_OUTBOUND", "CASH", taxbroker::RowType::Ignored},
};

/// Where each ISIN is in the instrument list of one file, so a row finds its instrument without a
/// walk over the list. Only getOrCreateInstrument adds an instrument while a file is read.
using InstrumentPositions = std::unordered_map<std::string, std::size_t>;

/// The instrument with the ISIN, added when the file has none yet; a blank name is filled in.
template <typename InstrumentT>
InstrumentT& getOrCreateInstrument(std::vector<InstrumentT>& aInstruments,
                                   InstrumentPositions& aPositions,
                                   const std::string& aIsin,
                                   const std::string& aName) {
    auto found = aPositions.find(aIsin);

    if (found == aPositions.end())
    {
        aInstruments.emplace_back(InstrumentT{
            .mName = aName,
            .mIsin = aIsin,
        });
        found = aPositions.emplace(aIsin, aInstruments.size() - 1).first;
    }

    InstrumentT& instrument = aInstruments[found->second];

    if (instrument.mName.empty())
    {
        instrument.mName = aName;
    }

    return instrument;
}

std::string getAmountCurrencyValue(const csv::CSVRow& aCsvRow) {
    const auto originalCurrency = aCsvRow["original_currency"].get<std::string>();
    return originalCurrency.empty() ? aCsvRow["currency"].get<std::string>() : originalCurrency;
}

/// Number of rows with a comma or parenthesis number from which the file-level hint is added.
constexpr std::size_t LOCALIZED_NUMBER_HINT_MIN_ROWS = 3;

/// True for the numeric fields that Trade Republic exports as plain dot decimals.
bool isNumericField(std::string_view aField) {
    return aField == "price" || aField == "shares" || aField == "amount" ||
           aField == "original_amount" || aField == "fee" || aField == "tax" || aField == "fx_rate";
}

/// True when a rejected number contains a comma or a parenthesis, as a spreadsheet program writes
/// numbers after saving a file again with local number settings.
bool looksLikeLocalizedNumber(std::string_view aValue) {
    return aValue.find_first_of(",()") != std::string_view::npos;
}

/// Largest difference between |price x units| and |amount| that is still rounding: EUR 0.01.
/// The export rounds the amount to cents; the extra half cent covers a rounded price.
constexpr taxbroker::Money TRADE_AMOUNT_TOLERANCE = 100;

/// True when |amount| differs from |unit price x units| by more than the tolerance. The
/// comparison is exact, at the scale of price times units, with no rounding.
bool exceedsTradeAmountTolerance(taxbroker::UnitPrice aUnitPrice,
                                 taxbroker::Units aUnits,
                                 taxbroker::Money aAmount) {
    constexpr std::int64_t MONEY_TO_PRODUCT_SCALE =
        (taxbroker::UNIT_PRICE_SCALE * taxbroker::UNITS_SCALE) / taxbroker::MONEY_SCALE;

    const taxbroker::WideInteger product = abs(taxbroker::WideInteger{aUnitPrice} * aUnits);
    const taxbroker::WideInteger amount =
        abs(taxbroker::WideInteger{aAmount}) * MONEY_TO_PRODUCT_SCALE;
    const taxbroker::WideInteger tolerance =
        taxbroker::WideInteger{TRADE_AMOUNT_TOLERANCE} * MONEY_TO_PRODUCT_SCALE;

    return abs(product - amount) > tolerance;
}

/// Columns the parser reads by name. The other columns of the export are not used.
constexpr std::array<std::string_view, 18> REQUIRED_COLUMNS{
    "datetime",
    "date",
    "category",
    "type",
    "asset_class",
    "name",
    "symbol",
    "shares",
    "price",
    "amount",
    "fee",
    "tax",
    "currency",
    "original_amount",
    "original_currency",
    "fx_rate",
    "description",
    "transaction_id",
};

/// Where the columns that a trade row reads are in the header of one file. A read by name searches
/// the header, so the trade rows, which are most of a file, read by position instead. Every member
/// is always set by columnPositionsOf.
struct ColumnPositions {
    std::size_t mDate{};
    std::size_t mName{};
    std::size_t mSymbol{};
    std::size_t mShares{};
    std::size_t mPrice{};
    std::size_t mAmount{};
    std::size_t mFee{};
    std::size_t mCurrency{};
    std::size_t mOriginalAmount{};
    std::size_t mOriginalCurrency{};
    std::size_t mFxRate{};
};

/// The positions of the columns in the header. Every one of them is a required column, so the
/// header has it exactly once (a repeated required column is rejected before this is called).
ColumnPositions columnPositionsOf(const std::vector<std::string>& aHeader) {
    const auto positionOf = [&aHeader](std::string_view aColumn) {
        const auto found = std::find(aHeader.begin(), aHeader.end(), aColumn);

        return static_cast<std::size_t>(std::distance(aHeader.begin(), found));
    };

    return ColumnPositions{
        .mDate = positionOf("date"),
        .mName = positionOf("name"),
        .mSymbol = positionOf("symbol"),
        .mShares = positionOf("shares"),
        .mPrice = positionOf("price"),
        .mAmount = positionOf("amount"),
        .mFee = positionOf("fee"),
        .mCurrency = positionOf("currency"),
        .mOriginalAmount = positionOf("original_amount"),
        .mOriginalCurrency = positionOf("original_currency"),
        .mFxRate = positionOf("fx_rate"),
    };
}

/// Required column names that the header does not contain, in REQUIRED_COLUMNS order.
std::vector<std::string_view> missingRequiredColumns(const std::vector<std::string>& aHeader) {
    std::vector<std::string_view> missing;

    std::copy_if(REQUIRED_COLUMNS.begin(),
                 REQUIRED_COLUMNS.end(),
                 std::back_inserter(missing),
                 [&aHeader](std::string_view aColumn) {
                     return std::find(aHeader.begin(), aHeader.end(), aColumn) == aHeader.end();
                 });

    return missing;
}

/// The first required column (in REQUIRED_COLUMNS order) that the header has more than once, so
/// it is not clear which one to read. A repeated column the parser does not read is allowed.
std::optional<std::string_view>
firstRepeatedRequiredColumn(const std::vector<std::string>& aHeader) {
    const auto repeated =
        std::find_if(REQUIRED_COLUMNS.begin(),
                     REQUIRED_COLUMNS.end(),
                     [&aHeader](std::string_view aColumn) {
                         return std::count(aHeader.begin(), aHeader.end(), aColumn) > 1;
                     });

    if (repeated == REQUIRED_COLUMNS.end())
    {
        return std::nullopt;
    }

    return *repeated;
}

/// True when the whole header is one column that contains a semicolon or a tab, as a
/// spreadsheet program writes a file saved with local settings.
bool hasOtherSeparator(const std::vector<std::string>& aHeader) {
    return aHeader.size() == 1 && aHeader.front().find_first_of(";\t") != std::string::npos;
}

/// Message of the file-level `invalid_header` error. It lists only our own column names.
taxbroker::DiagnosticMessage
invalidHeaderMessage(const std::vector<std::string>& aHeader,
                     const std::vector<std::string_view>& aMissingColumns) {
    if (hasOtherSeparator(aHeader))
    {
        return taxbroker::makeDiagnosticMessage(taxbroker::MessageKey::InvalidHeaderOtherSeparator);
    }

    std::string names;

    for (const std::string_view column : aMissingColumns)
    {
        names += names.empty() ? "" : ", ";
        names += column;
    }

    return taxbroker::makeDiagnosticMessage(
        taxbroker::MessageKey::InvalidHeaderMissingColumns,
        {taxbroker::numberParam("count", aMissingColumns.size()),
         taxbroker::textParam("columns", std::move(names))});
}

/// A file-level diagnostic: it has a source file but no row, transaction ID or field.
taxbroker::ParseDiagnostic fileDiagnostic(taxbroker::DiagnosticSeverity aSeverity,
                                          taxbroker::DiagnosticCode aCode,
                                          const taxbroker::SourceFilename& aSourceFile,
                                          taxbroker::DiagnosticMessage aMessage) {
    return taxbroker::ParseDiagnostic{
        .mSeverity = aSeverity,
        .mCode = aCode,
        .mSourceFile = aSourceFile.value(),
        .mMessage = std::move(aMessage.mEnglish),
        .mMessageKey = aMessage.mKey,
        .mMessageParams = std::move(aMessage.mParams),
    };
}

/// An odd number of quote characters means a quoted field never closes. The CSV reader would
/// then merge the following records into that field without any error, so the file is rejected.
bool hasUnclosedQuote(std::string_view aCsvText) {
    return std::count(aCsvText.begin(), aCsvText.end(), '"') % 2 != 0;
}

/// A line break inside a field of a record with the wrong field count means a quote crossed a
/// line end, so the reader merged several rows into this record.
bool hasLineBreakInsideField(const csv::CSVRow& aCsvRow) {
    bool hasLineBreak = false;
    for (const csv::CSVField& field : aCsvRow)
    {
        hasLineBreak =
            hasLineBreak || field.get_sv().find_first_of("\r\n") != std::string_view::npos;
    }

    return hasLineBreak;
}

} // namespace

namespace taxbroker::tr {

namespace {

/// Trade Republic holds the customer cash as a bank from 6 December 2023; the interest it pays
/// from then on is deposit interest, and the interest before it is other interest.
CashHolder tradeRepublicCashHolder(const Date aTaxDate) {
    using namespace std::chrono;

    return aTaxDate >= Date{sys_days{year{2023} / December / 6}} ? CashHolder::Bank
                                                                 : CashHolder::Broker;
}

/// The cash holder a diagnostic of an interest row on cash carries: from the row date, or none
/// when the row is another kind or its date cannot be read.
std::optional<CashHolder> cashHolderOfRow(const csv::CSVRow& aCsvRow,
                                          const std::optional<ParsedRowKind> aRowKind) {
    if (aRowKind != ParsedRowKind::BrokerInterest)
    {
        return std::nullopt;
    }

    const std::optional<Date> date = parseCalendarDate(aCsvRow["date"].get<std::string>());

    return date ? std::optional{tradeRepublicCashHolder(*date)} : std::nullopt;
}

} // namespace

/// The instrument positions of the file being read, one list for each kind of instrument.
struct InstrumentPositionLists {
    InstrumentPositions mTrade;    ///< The trade instruments, also used by corporate actions.
    InstrumentPositions mDividend; ///< The dividend instruments.
};

struct TradeRepublicParser::RowContext {
    ParseResult& mParseResult;
    const SourceFilename& mSourceFile;
    InstrumentPositionLists& mInstrumentPositions;
    const ColumnPositions& mColumns;
    std::size_t mRowIndex{};
    StableInputSequence mInputSequence;
    std::string_view mTransactionId;
    std::optional<SourceTimestamp> mSourceTimestamp;
    std::optional<Date> mSourceCalendarDate;
    bool mSourceTimestampInvalid{};
    mutable bool mRowRejected{};        ///< The row has an error that keeps it from being stored.
    mutable bool mHasLocalizedNumber{}; ///< A rejected numeric field has a comma or parenthesis.
    std::optional<ParsedRowKind> mRowKind; ///< Set once the row type is known.
    /// Who held the cash of an interest row on cash, from its date when it can be read.
    std::optional<CashHolder> mCashHolder;

    [[nodiscard]] EventMetadata metadata(Date aTaxDate) const;
    [[nodiscard]] std::vector<InstrumentSourceEvidence>
    instrumentEvidence(const EventMetadata& aMetadata,
                       std::string aName,
                       AssetClass aAssetClass,
                       std::string aLabel) const;
    void preserveAssetClass(TradeInstrument& aInstrument,
                            AssetClass aAssetClass,
                            std::string_view aLabel) const;

    void addDiagnostic(DiagnosticSeverity aSeverity,
                       DiagnosticCode aCode,
                       DiagnosticMessage aMessage,
                       std::optional<std::string> aField = std::nullopt) const;

    /// Adds an error and marks the row as rejected; the row parser stores nothing for it.
    void rejectRow(DiagnosticCode aCode,
                   DiagnosticMessage aMessage,
                   std::optional<std::string> aField = std::nullopt) const;

    void addInvalidFieldDiagnostic(std::string_view aField,
                                   std::string_view aValue,
                                   std::string_view aRowKind) const;
};

/// Preserves the original name and classification with the event source; warns on a blank name.
std::vector<InstrumentSourceEvidence>
TradeRepublicParser::RowContext::instrumentEvidence(const EventMetadata& aMetadata,
                                                    std::string aName,
                                                    AssetClass aAssetClass,
                                                    std::string aLabel) const {
    if (aName.empty())
    {
        addDiagnostic(DiagnosticSeverity::Warning,
                      DiagnosticCode::MissingField,
                      makeDiagnosticMessage(MessageKey::MissingFieldName),
                      "name");
    }

    std::vector<InstrumentSourceEvidence> evidence;

    evidence.push_back(InstrumentSourceEvidence{
        .mSource = primarySource(aMetadata),
        .mName = std::move(aName),
        .mAssetClass = aAssetClass,
        .mAssetClassLabel = std::move(aLabel),
    });

    return evidence;
}

/// Retains valid events while diagnosing missing or conflicting classification.
/// An unknown summary stays unresolved even when a later row supplies a known class.
void TradeRepublicParser::RowContext::preserveAssetClass(TradeInstrument& aInstrument,
                                                         AssetClass aAssetClass,
                                                         std::string_view aLabel) const {
    if (aAssetClass == AssetClass::Unknown)
    {
        addDiagnostic(
            DiagnosticSeverity::Error,
            aLabel.empty() ? DiagnosticCode::MissingField : DiagnosticCode::UnsupportedAssetClass,
            makeDiagnosticMessage(aLabel.empty() ? MessageKey::MissingFieldAssetClass
                                                 : MessageKey::UnsupportedAssetClassUnrecognized),
            "asset_class");
    }

    if (aInstrument.mTransactions.empty() && aInstrument.mCorporateActions.empty())
    {
        aInstrument.mAssetClass = aAssetClass;
    }
    else if (aInstrument.mAssetClass != aAssetClass)
    {
        if (aInstrument.mAssetClass != AssetClass::Unknown && aAssetClass != AssetClass::Unknown)
        {
            addDiagnostic(DiagnosticSeverity::Error,
                          DiagnosticCode::InconsistentValue,
                          makeDiagnosticMessage(MessageKey::InconsistentValueAssetClass),
                          "asset_class");
        }

        aInstrument.mAssetClass = AssetClass::Unknown;
    }
}

struct TradeRepublicParser::ParsedIncome {
    Date mDate;
    Money mGrossAmount{};
    std::optional<Money> mTaxPaid;
    std::optional<BrokerExchangeRate> mExchangeRate;
    Currency mCurrency{};
    Currency mTaxCurrency{};
};

void TradeRepublicParser::RowContext::addDiagnostic(DiagnosticSeverity aSeverity,
                                                    DiagnosticCode aCode,
                                                    DiagnosticMessage aMessage,
                                                    std::optional<std::string> aField) const {
    // The stable message key, never the English sentence: for an unknown type, category or asset
    // class the sentence holds the raw cell text, which could be a name or a line break. The
    // column name is one of our own fixed names, so it may follow the key.
    std::string messageKey{messageDefinition(aMessage.mKey).mId};

    if (aField.has_value())
    {
        messageKey += " (" + *aField + ")";
    }

    if (aSeverity == DiagnosticSeverity::Warning)
    {
        LOG_WARNING("Trade Republic CSV source {} row {}: {}",
                    mInputSequence.mSourceIndex,
                    mRowIndex,
                    messageKey);
    }
    else
    {
        LOG_ERROR("Trade Republic CSV source {} row {}: {}",
                  mInputSequence.mSourceIndex,
                  mRowIndex,
                  messageKey);
    }

    std::optional<std::string> storedTransactionId;
    if (!mTransactionId.empty())
    {
        storedTransactionId.emplace(mTransactionId);
    }

    mParseResult.mDiagnostics.emplace_back(ParseDiagnostic{
        .mSeverity = aSeverity,
        .mCode = aCode,
        .mSourceFile = mSourceFile.value(),
        .mRowIndex = mRowIndex,
        .mTransactionId = std::move(storedTransactionId),
        .mField = std::move(aField),
        .mMessage = std::move(aMessage.mEnglish),
        .mMessageKey = aMessage.mKey,
        .mMessageParams = std::move(aMessage.mParams),
        .mRowKind = mRowKind,
        .mCashHolder = mCashHolder,
    });
}

void TradeRepublicParser::RowContext::rejectRow(DiagnosticCode aCode,
                                                DiagnosticMessage aMessage,
                                                std::optional<std::string> aField) const {
    mRowRejected = true;
    addDiagnostic(DiagnosticSeverity::Error, aCode, std::move(aMessage), std::move(aField));
}

void TradeRepublicParser::RowContext::addInvalidFieldDiagnostic(std::string_view aField,
                                                                std::string_view aValue,
                                                                std::string_view aRowKind) const {
    const bool isMissing = aValue.empty();

    if (isNumericField(aField) && looksLikeLocalizedNumber(aValue))
    {
        mHasLocalizedNumber = true;
    }

    mRowRejected = true;
    addDiagnostic(
        DiagnosticSeverity::Error,
        isMissing ? DiagnosticCode::MissingField : DiagnosticCode::InvalidValue,
        makeDiagnosticMessage(
            isMissing ? MessageKey::MissingFieldRequiredField : MessageKey::InvalidValueField,
            {textParam("field", std::string{aField}), termParam("rowKind", aRowKind)}),
        std::string{aField});
}

EventMetadata TradeRepublicParser::RowContext::metadata(Date aTaxDate) const {
    std::optional<SourceTimestamp> orderingTimestamp;

    if (mSourceTimestampInvalid)
    {
        addDiagnostic(DiagnosticSeverity::Warning,
                      DiagnosticCode::InvalidValue,
                      makeDiagnosticMessage(MessageKey::InvalidValueDatetime),
                      "datetime");
    }

    if (mSourceCalendarDate && *mSourceCalendarDate != aTaxDate)
    {
        orderingTimestamp = SourceTimestamp{aTaxDate.time_since_epoch() +
                                            std::chrono::hours{kTrDateMismatchDefaultHour}};

        addDiagnostic(DiagnosticSeverity::Warning,
                      DiagnosticCode::InconsistentValue,
                      makeDiagnosticMessage(
                          MessageKey::InconsistentValueDatetimeDate,
                          {numberParam("defaultHour",
                                       static_cast<std::uint64_t>(kTrDateMismatchDefaultHour))}),
                      "datetime");
    }

    return EventMetadata{
        .mTaxDate = aTaxDate,
        .mSourceTimestamp = mSourceTimestamp,
        .mOrderingTimestamp = orderingTimestamp,
        .mSources = {SourceReference{
            .mBroker = Broker::TradeRepublic,
            .mFilename = mSourceFile,
            .mSourceRow = mRowIndex,
            .mTransactionId =
                mTransactionId.empty() ? std::nullopt : std::optional<std::string>{mTransactionId},
            .mInputSequence = mInputSequence,
        }},
    };
}

ParseResult TradeRepublicParser::parse(const std::string_view aCsvText,
                                       const std::string_view aDisplayFilename,
                                       const std::size_t aSourceIndex) {
    ParseResult parsedResult{
        .mBroker = Broker::TradeRepublic,
    };
    const auto validFilename = SourceFilename::tryFromPath(aDisplayFilename);

    if (!validFilename)
    {
        LOG_ERROR("Trade Republic CSV source {} has no valid file name", aSourceIndex);
        parsedResult.mDiagnostics.emplace_back(
            fileDiagnostic(DiagnosticSeverity::Error,
                           DiagnosticCode::ParseError,
                           SourceFilename{},
                           makeDiagnosticMessage(MessageKey::ParseErrorInvalidFilename)));

        return parsedResult;
    }

    const SourceFilename& sourceFile = *validFilename;

    if (aCsvText.size() > maxInputBytes())
    {
        parsedResult.mDiagnostics.emplace_back(
            inputFileFaultDiagnostic(InputFileFault::TooLarge,
                                     sourceFile.value(),
                                     brokerName(Broker::TradeRepublic),
                                     aSourceIndex,
                                     maxInputBytes()));

        return parsedResult;
    }

    try
    {
        // The CSV reader has no header to read in an empty input; it is reported, as it always
        // was, like a file that cannot be read.
        if (aCsvText.empty())
        {
            throw std::runtime_error{"empty CSV input"};
        }

        if (hasUnclosedQuote(aCsvText))
        {
            LOG_ERROR("Trade Republic CSV source {} has an unclosed quote", aSourceIndex);
            parsedResult.mDiagnostics.emplace_back(
                fileDiagnostic(DiagnosticSeverity::Error,
                               DiagnosticCode::ParseError,
                               sourceFile,
                               makeDiagnosticMessage(MessageKey::ParseErrorUnclosedQuote)));

            return parsedResult;
        }

        // KEEP delivers every record. The default silently drops records whose field count
        // differs from the header, which also shifts all later row numbers.
        csv::CSVFormat format;
        format.delimiter(delimiter).variable_columns(csv::VariableColumnPolicy::KEEP);
        // The reader must not outlive the stream it reads, so the stream is declared first.
        std::stringstream stream{std::string{aCsvText}};
        csv::CSVReader reader(stream, format);
        const auto headerNames = reader.get_col_names();
        const std::size_t headerFieldCount = headerNames.size();
        const auto missingColumns = missingRequiredColumns(headerNames);

        if (!missingColumns.empty())
        {
            LOG_ERROR("Trade Republic CSV source {} has an unexpected header", aSourceIndex);
            parsedResult.mDiagnostics.emplace_back(
                fileDiagnostic(DiagnosticSeverity::Error,
                               DiagnosticCode::InvalidHeader,
                               sourceFile,
                               invalidHeaderMessage(headerNames, missingColumns)));

            return parsedResult;
        }

        if (const std::optional<std::string_view> repeatedColumn =
                firstRepeatedRequiredColumn(headerNames))
        {
            LOG_ERROR("Trade Republic CSV source {} has a repeated header column", aSourceIndex);
            parsedResult.mDiagnostics.emplace_back(fileDiagnostic(
                DiagnosticSeverity::Error,
                DiagnosticCode::InvalidHeader,
                sourceFile,
                makeDiagnosticMessage(MessageKey::InvalidHeaderDuplicateColumn,
                                      {textParam("column", std::string{*repeatedColumn})})));

            return parsedResult;
        }

        std::size_t rowIndex = 1;
        std::size_t localizedNumberRows = 0;
        InstrumentPositionLists instrumentPositions;
        const ColumnPositions columns = columnPositionsOf(headerNames);

        for (const csv::CSVRow& row : reader)
        {
            ++rowIndex;

            if (row.size() != headerFieldCount)
            {
                if (hasLineBreakInsideField(row))
                {
                    // Several rows were merged into this record, so later rows and row numbers
                    // cannot be trusted.
                    LOG_ERROR("Trade Republic CSV source {} has merged rows", aSourceIndex);
                    parsedResult.mStatement = {};
                    parsedResult.mDiagnostics.emplace_back(fileDiagnostic(
                        DiagnosticSeverity::Error,
                        DiagnosticCode::ParseError,
                        sourceFile,
                        makeDiagnosticMessage(MessageKey::ParseErrorLineBreakInField)));

                    return parsedResult;
                }

                // Values of a record with the wrong field count may be shifted, so the row is
                // rejected before any named field is read.
                const RowContext mismatchContext{
                    .mParseResult = parsedResult,
                    .mSourceFile = sourceFile,
                    .mInstrumentPositions = instrumentPositions,
                    .mColumns = columns,
                    .mRowIndex = rowIndex,
                    .mInputSequence =
                        StableInputSequence{
                            .mSourceIndex = aSourceIndex,
                            .mEventIndex = rowIndex - 2,
                        },
                    .mTransactionId = {},
                    .mSourceTimestamp = std::nullopt,
                    .mSourceCalendarDate = std::nullopt,
                    .mSourceTimestampInvalid = false,
                };

                mismatchContext.addDiagnostic(
                    DiagnosticSeverity::Error,
                    DiagnosticCode::FieldCountMismatch,
                    makeDiagnosticMessage(MessageKey::FieldCountMismatch,
                                          {numberParam("expected", headerFieldCount),
                                           numberParam("found", row.size())}));
                continue;
            }

            const RowMeta rowMeta = detectRowType(row);
            const std::optional<ParsedRowKind> rowKind = rowKindFor(row, rowMeta.mRowType);
            const auto datetimeValue = row["datetime"].get<std::string>();
            const auto sourceTimestamp = parseSourceTimestamp(datetimeValue);
            const RowContext context{
                .mParseResult = parsedResult,
                .mSourceFile = sourceFile,
                .mInstrumentPositions = instrumentPositions,
                .mColumns = columns,
                .mRowIndex = rowIndex,
                .mInputSequence =
                    StableInputSequence{
                        .mSourceIndex = aSourceIndex,
                        .mEventIndex = rowIndex - 2,
                    },
                .mTransactionId = rowMeta.mParsedValues.mTransactionId,
                .mSourceTimestamp = sourceTimestamp,
                .mSourceCalendarDate =
                    sourceTimestamp
                        ? parseCalendarDate(std::string_view{datetimeValue}.substr(0, 10))
                        : std::nullopt,
                .mSourceTimestampInvalid = !datetimeValue.empty() && !sourceTimestamp,
                .mRowKind = rowKind,
                .mCashHolder = cashHolderOfRow(row, rowKind),
            };

            const bool isImportedEvent = rowMeta.mRowType == RowType::Trade ||
                                         rowMeta.mRowType == RowType::Dividend ||
                                         rowMeta.mRowType == RowType::Interest ||
                                         rowMeta.mRowType == RowType::CorporateAction ||
                                         rowMeta.mRowType == RowType::Benefit ||
                                         rowMeta.mRowType == RowType::PrivateMarket ||
                                         rowMeta.mRowType == RowType::BondRedemption;

            if (isImportedEvent && datetimeValue.empty())
            {
                context.rejectRow(DiagnosticCode::MissingField,
                                  makeDiagnosticMessage(MessageKey::MissingFieldDatetime),
                                  "datetime");
            }

            switch (rowMeta.mRowType)
            {
            case RowType::Trade: {
                const bool wasParsed = parseTradeRow(row,
                                                     parsedResult.mStatement.mTradeInstruments,
                                                     parsedResult.mStatement.mLeftOutRows,
                                                     rowMeta.mParsedValues,
                                                     context);
                const auto assetClass = parseAssetClass(rowMeta.mParsedValues.mAssetClass);
                // Crypto has no warning: a tax rule leaves it out on purpose.
                if (wasParsed && assetClass == AssetClass::PrivateFund)
                {
                    context.addDiagnostic(
                        DiagnosticSeverity::Warning,
                        DiagnosticCode::UnsupportedAssetClass,
                        makeDiagnosticMessage(
                            MessageKey::UnsupportedAssetClassTaxUnsupported,
                            {textParam("assetClass", rowMeta.mParsedValues.mAssetClass)}),
                        "asset_class");
                }

                break;
            }
            case RowType::Dividend:
                parseDividendRow(row, parsedResult.mStatement.mDividendInstruments, context);
                break;
            case RowType::Interest: {
                const auto interestType = detectInterestType(row);
                parseInterestRow(row,
                                 parsedResult.mStatement.mInterestInstruments,
                                 interestType,
                                 context);
                break;
            }
            case RowType::CorporateAction:
                parseCorporateActionRow(row, parsedResult.mStatement.mTradeInstruments, context);
                break;
            case RowType::Benefit:
                parseBenefitRow(row,
                                parsedResult.mStatement.mBenefitEvents,
                                rowMeta.mParsedValues,
                                context);
                break;
            case RowType::PrivateMarket:
                parsePrivateMarketRow(row,
                                      parsedResult.mStatement.mPrivateMarketEvents,
                                      rowMeta.mParsedValues,
                                      context);
                break;
            case RowType::BondRedemption:
                parseBondRedemptionRow(row,
                                       parsedResult.mStatement.mBondRedemptions,
                                       rowMeta.mParsedValues,
                                       context);
                break;
            case RowType::Ignored:
                break;
            case RowType::Unsupported:
                context.addDiagnostic(
                    DiagnosticSeverity::Error,
                    DiagnosticCode::UnsupportedRowType,
                    makeDiagnosticMessage(MessageKey::UnsupportedRowTypeRecognized,
                                          {textParam("type", rowMeta.mParsedValues.mType),
                                           textParam("category", rowMeta.mParsedValues.mCategory)}),
                    "type");
                break;
            case RowType::Unknown:
                context.addDiagnostic(
                    DiagnosticSeverity::Error,
                    DiagnosticCode::UnknownRowType,
                    makeDiagnosticMessage(MessageKey::UnknownRowType,
                                          {textParam("type", rowMeta.mParsedValues.mType),
                                           textParam("category", rowMeta.mParsedValues.mCategory)}),
                    "type");
                break;
            }

            if (context.mHasLocalizedNumber)
            {
                ++localizedNumberRows;
            }
        }

        if (localizedNumberRows >= LOCALIZED_NUMBER_HINT_MIN_ROWS)
        {
            parsedResult.mDiagnostics.emplace_back(fileDiagnostic(
                DiagnosticSeverity::Warning,
                DiagnosticCode::LocalizedNumberFormat,
                sourceFile,
                makeDiagnosticMessage(MessageKey::LocalizedNumberFormat,
                                      {numberParam("rowCount", localizedNumberRows)})));
        }
    } catch (const std::bad_alloc&)
    {
        // Discard partial results after a file-level failure.
        parsedResult.mStatement = {};
        parsedResult.mDiagnostics.emplace_back(
            inputFileFaultDiagnostic(InputFileFault::OutOfMemory,
                                     sourceFile.value(),
                                     brokerName(Broker::TradeRepublic),
                                     aSourceIndex,
                                     maxInputBytes()));
    } catch (const std::runtime_error&)
    {
        LOG_ERROR("Trade Republic CSV source {} could not be parsed", aSourceIndex);
        // Discard partial results after a file-level failure.
        parsedResult.mStatement = {};
        parsedResult.mDiagnostics.emplace_back(
            fileDiagnostic(DiagnosticSeverity::Error,
                           DiagnosticCode::ParseError,
                           sourceFile,
                           makeDiagnosticMessage(MessageKey::ParseErrorUnreadableFile)));
    }

    return parsedResult;
}

RowMeta TradeRepublicParser::detectRowType(const csv::CSVRow& aCsvRow) {
    RowType rowType = RowType::Unknown;

    auto category = aCsvRow["category"].get<std::string>();
    auto type = aCsvRow["type"].get<std::string>();
    auto assetClass = aCsvRow["asset_class"].get<std::string>();
    auto transactionId = aCsvRow["transaction_id"].get<std::string>();

    const auto mapping = std::find_if(kTransactionTypeMappings.begin(),
                                      kTransactionTypeMappings.end(),
                                      [&](const TransactionTypeMapping& aMapping) {
                                          const bool categoryMatches =
                                              aMapping.mExpectedCategory.empty() ||
                                              aMapping.mExpectedCategory == category;
                                          return aMapping.mType == type && categoryMatches;
                                      });
    if (mapping != kTransactionTypeMappings.end())
    {
        rowType = mapping->mRowType;
    }

    return RowMeta{
        .mRowType = rowType,
        .mParsedValues =
            RowParsedValues{
                .mCategory = std::move(category),
                .mType = std::move(type),
                .mAssetClass = std::move(assetClass),
                .mTransactionId = std::move(transactionId),
            },
    };
}

InterestType TradeRepublicParser::detectInterestType(const csv::CSVRow& aCsvRow) {
    const auto assetClass = aCsvRow["asset_class"].get<std::string>();

    if (assetClass == "BOND")
    {
        return InterestType::BondInterest;
    }
    if (assetClass.empty() && aCsvRow["symbol"].get<std::string>().empty() &&
        aCsvRow["name"].get<std::string>().empty())
    {
        return InterestType::BrokerInterest;
    }

    return InterestType::UnknownInterest;
}

/// The kind of a row that has a form of its own; ignored, unsupported and unknown rows have none.
std::optional<ParsedRowKind> TradeRepublicParser::rowKindFor(const csv::CSVRow& aCsvRow,
                                                             RowType aRowType) {
    switch (aRowType)
    {
    case RowType::Trade:
        return ParsedRowKind::Trade;
    case RowType::Dividend:
        return ParsedRowKind::Dividend;
    case RowType::Interest:
        switch (detectInterestType(aCsvRow))
        {
        case InterestType::BondInterest:
            return ParsedRowKind::BondInterest;
        case InterestType::BrokerInterest:
            return ParsedRowKind::BrokerInterest;
        case InterestType::OtherInterest:
        case InterestType::UnknownInterest:
            return ParsedRowKind::UnknownInterest;
        }
        return ParsedRowKind::UnknownInterest;
    case RowType::CorporateAction:
        return ParsedRowKind::CorporateAction;
    case RowType::Benefit:
        return ParsedRowKind::Benefit;
    case RowType::PrivateMarket:
        return ParsedRowKind::PrivateMarket;
    case RowType::BondRedemption:
        // Only a bond maturity is information only. The same row of another class (a
        // certificate or a derivative) may be a taxable sale, so it keeps the capital scope.
        return aCsvRow["asset_class"].get<std::string>() == "BOND" ? ParsedRowKind::BondRedemption
                                                                   : ParsedRowKind::CorporateAction;
    case RowType::Ignored:
    case RowType::Unsupported:
    case RowType::Unknown:
        return std::nullopt;
    }

    return std::nullopt;
}

void TradeRepublicParser::isInstrumentValid(std::string_view aContext,
                                            const std::string& aIsin,
                                            const std::string& aName,
                                            const RowContext& aRowContext) {
    if (aIsin.empty() && aName.empty())
    {
        aRowContext.rejectRow(DiagnosticCode::MissingField,
                              makeDiagnosticMessage(MessageKey::MissingFieldSymbolAndName,
                                                    {termParam("rowKind", aContext)}));
        return;
    }

    if (aIsin.empty())
    {
        aRowContext.addInvalidFieldDiagnostic("symbol", aIsin, aContext);
    }
}

GetAmount TradeRepublicParser::getAmountAndCurrency(const csv::CSVRow& aCsvRow,
                                                    const AmountSign aAmountSign) {
    const auto originalCurrencyValue = aCsvRow["original_currency"].get<std::string>();
    const bool usesOriginalCurrency = !originalCurrencyValue.empty();
    const auto columnCurrency = parseCurrency(aCsvRow["currency"].get<std::string>());
    const auto currency =
        usesOriginalCurrency ? parseCurrency(originalCurrencyValue) : columnCurrency;

    // The amount, the currency and the rate are parsed on their own, so that each invalid
    // field can be reported.
    auto grossAmount =
        parseMoney(usesOriginalCurrency ? aCsvRow["original_amount"].get<std::string>()
                                        : aCsvRow["amount"].get<std::string>());
    const auto exchangeRate = parseBrokerRate(aCsvRow["fx_rate"].get<std::string>(),
                                              usesOriginalCurrency,
                                              currency,
                                              columnCurrency,
                                              RateDirectionVerification::VerifiedBySourceSamples);

    if (aAmountSign == AmountSign::PositiveOnly && grossAmount && *grossAmount < 0)
    {
        grossAmount.reset();
    }

    return GetAmount{
        .mGrossAmount = grossAmount,
        .mExchangeRate = exchangeRate,
        .mCurrency = currency == Currency::Unknown ? std::nullopt : std::optional{currency},
    };
}

std::optional<BrokerExchangeRate>
TradeRepublicParser::parseBrokerRate(std::string_view aRateText,
                                     bool aUsesOriginalCurrency,
                                     Currency aAmountCurrency,
                                     Currency aColumnCurrency,
                                     RateDirectionVerification aVerifiedAs) {
    // Trade Republic rates are EUR per 1 foreign unit.
    const bool isPlainEurRow = !aUsesOriginalCurrency && aColumnCurrency == Currency::EUR;

    if (isPlainEurRow && aRateText.empty())
    {
        return BrokerExchangeRate{
            .mValue = EXCHANGE_RATE_SCALE,
            .mDirection = ExchangeRateDirection::EurPerForeign,
            .mVerification = aVerifiedAs,
        };
    }

    const auto rate = parseExchangeRate(aRateText);

    if (!rate)
    {
        return std::nullopt;
    }

    // Only the shape the direction evidence covers is verified: a foreign (known, not EUR)
    // amount in original_currency, settled in EUR. Any other supplied rate stays unverified.
    const bool isForeignAmount =
        aAmountCurrency != Currency::EUR && aAmountCurrency != Currency::Unknown;
    const bool isVerifiedShape =
        aUsesOriginalCurrency && isForeignAmount && aColumnCurrency == Currency::EUR;

    return BrokerExchangeRate{
        .mValue = *rate,
        .mDirection = ExchangeRateDirection::EurPerForeign,
        .mVerification = isVerifiedShape ? aVerifiedAs : RateDirectionVerification::Unverified,
    };
}

std::pair<std::string_view, std::string>
TradeRepublicParser::pickAmountField(const csv::CSVRow& aRow) {
    const auto originalAmount = aRow["original_amount"].get<std::string>();
    if (!aRow["original_currency"].get<std::string>().empty())
    {
        return {"original_amount", originalAmount};
    }

    return {"amount", aRow["amount"].get<std::string>()};
}

bool TradeRepublicParser::parseTradeRow(const csv::CSVRow& aCsvRow,
                                        std::vector<TradeInstrument>& aInstruments,
                                        std::vector<LeftOutRow>& aLeftOutRows,
                                        const RowParsedValues& aParsedValues,
                                        const RowContext& aContext) {

    const std::string isinValue = aCsvRow[aContext.mColumns.mSymbol].get<std::string>();
    const std::string nameValue = aCsvRow[aContext.mColumns.mName].get<std::string>();
    std::string_view typeValue = aParsedValues.mType;

    // Every column is read once, by its position in the header.
    const std::string dateText = aCsvRow[aContext.mColumns.mDate].get<std::string>();
    const std::string priceText = aCsvRow[aContext.mColumns.mPrice].get<std::string>();
    const std::string feeText = aCsvRow[aContext.mColumns.mFee].get<std::string>();
    const std::string currencyText = aCsvRow[aContext.mColumns.mCurrency].get<std::string>();
    const std::string originalCurrencyText =
        aCsvRow[aContext.mColumns.mOriginalCurrency].get<std::string>();

    auto date = parseCalendarDate(dateText);
    auto tradeSide = parseTradeSide(typeValue);
    auto unitPrice = parseUnitPrice(priceText);
    const std::string sharesText = aCsvRow[aContext.mColumns.mShares].get<std::string>();
    const auto importedUnits = importFixedPoint(sharesText, UNITS_SCALE);
    const auto* units = std::get_if<ParsedFixedPoint>(&importedUnits);
    // Like foreign income, a trade with original_currency has its amount and price in that
    // currency, while the fee stays in currency.
    const bool usesOriginalCurrency = !originalCurrencyText.empty();
    const std::string_view amountField = usesOriginalCurrency ? "original_amount" : "amount";
    // With original_currency the cash amount is not stored, but it must still be a valid number.
    const std::string cashAmountText = aCsvRow[aContext.mColumns.mAmount].get<std::string>();
    const std::string amountValue =
        usesOriginalCurrency ? aCsvRow[aContext.mColumns.mOriginalAmount].get<std::string>()
                             : cashAmountText;
    auto amount = amountValue.empty() ? std::optional<Money>{} : parseMoney(amountValue);
    const bool cashAmountInvalid = !cashAmountText.empty() && !parseMoney(cashAmountText);
    auto feePaid = parseFeePaid(feeText);
    const auto feeCurrency = parseCurrency(currencyText);
    const auto currency = parseCurrency(usesOriginalCurrency ? originalCurrencyText : currencyText);
    const std::string rateText = aCsvRow[aContext.mColumns.mFxRate].get<std::string>();
    const auto exchangeRate =
        parseBrokerRate(rateText,
                        usesOriginalCurrency,
                        currency,
                        feeCurrency,
                        RateDirectionVerification::VerifiedByMaintainerDecision);
    const auto& classLabel = aParsedValues.mAssetClass;
    const auto assetClass = parseAssetClass(classLabel);

    // Every invalid field is reported, in the column order of the export.
    if (!date)
    {
        aContext.addInvalidFieldDiagnostic("date", dateText, term::kRowKindTrade);
    }

    if (!tradeSide)
    {
        aContext.addInvalidFieldDiagnostic("type", typeValue, term::kRowKindTrade);
    }

    isInstrumentValid(term::kRowKindTrade, isinValue, nameValue, aContext);

    if (!units)
    {
        aContext.addInvalidFieldDiagnostic("shares", sharesText, term::kRowKindTrade);
    }

    if (!unitPrice || *unitPrice <= 0)
    {
        aContext.addInvalidFieldDiagnostic("price", priceText, term::kRowKindTrade);
    }

    if (cashAmountInvalid)
    {
        aContext.addInvalidFieldDiagnostic("amount", cashAmountText, term::kRowKindTrade);
    }

    if (!feePaid)
    {
        aContext.addInvalidFieldDiagnostic("fee", feeText, term::kRowKindTrade);
    }

    if (feeCurrency == Currency::Unknown)
    {
        aContext.addInvalidFieldDiagnostic("currency", currencyText, term::kRowKindTrade);
    }

    if (usesOriginalCurrency && !amount)
    {
        aContext.addInvalidFieldDiagnostic("original_amount", amountValue, term::kRowKindTrade);
    }

    if (usesOriginalCurrency && currency == Currency::Unknown)
    {
        aContext.addInvalidFieldDiagnostic("original_currency",
                                           originalCurrencyText,
                                           term::kRowKindTrade);
    }

    if (!exchangeRate && !rateText.empty())
    {
        aContext.addInvalidFieldDiagnostic("fx_rate", rateText, term::kRowKindTrade);
    }

    // The sign checks use only fields that are valid. Normalize stored trade units; evidence
    // retains the original source sign.
    std::optional<Units> normalizedUnits;

    if (tradeSide && units)
    {
        normalizedUnits = normalizeTradeUnits(*tradeSide, units->mValue);
        if (!normalizedUnits)
        {
            aContext.rejectRow(DiagnosticCode::InconsistentValue,
                               makeDiagnosticMessage(MessageKey::InconsistentValueTradeSide,
                                                     {textParam("field", "shares")}),
                               "shares");
        }
    }

    if (tradeSide && amount)
    {
        const auto normalizedAmount = normalizeTradeAmount(*tradeSide, *amount);
        if (!normalizedAmount)
        {
            aContext.rejectRow(
                DiagnosticCode::InconsistentValue,
                makeDiagnosticMessage(MessageKey::InconsistentValueTradeSide,
                                      {textParam("field", std::string{amountField})}),
                std::string{amountField});
        }
        amount = normalizedAmount;
    }

    if (aContext.mRowRejected)
    {
        return false;
    }

    // The amount is informational. A mismatch is reported, never repaired, and the row is kept.
    if (amount && exceedsTradeAmountTolerance(*unitPrice, *normalizedUnits, *amount))
    {
        aContext.addDiagnostic(
            DiagnosticSeverity::Warning,
            DiagnosticCode::TradeAmountMismatch,
            makeDiagnosticMessage(MessageKey::TradeAmountMismatch,
                                  {textParam("field", std::string{amountField})}),
            std::string{amountField});
    }

    // A derivative has no capital treatment here: its row is counted, never read as a trade.
    if (assetClass == AssetClass::Derivative)
    {
        aLeftOutRows.push_back(LeftOutRow{
            .mMetadata = aContext.metadata(*date),
            .mReason = LeftOutReason::MarginOrLeverage,
        });

        return true;
    }

    auto& instrument = getOrCreateInstrument(aInstruments,
                                             aContext.mInstrumentPositions.mTrade,
                                             isinValue,
                                             nameValue);

    aContext.preserveAssetClass(instrument, assetClass, classLabel);

    auto metadata = aContext.metadata(*date);
    auto evidence = unitSourceEvidence(*units, sharesText, primarySource(metadata));
    auto instrumentEvidence =
        aContext.instrumentEvidence(metadata, nameValue, assetClass, classLabel);

    instrument.mTransactions.emplace_back(TradeTransaction{
        .mMetadata = std::move(metadata),
        .mTradeSide = *tradeSide,
        .mUnitPrice = *unitPrice,
        .mUnits = *normalizedUnits,
        .mAmount = amount,
        .mFeePaid = *feePaid,
        .mExchangeRate = exchangeRate,
        .mCurrency = currency,
        .mFeeCurrency = feeCurrency,
        .mTransactionTaxPaid = 0, // Trade Republic books no second fee.
        .mUnitEvidence = {std::move(evidence)},
        .mInstrumentEvidence = std::move(instrumentEvidence),
        .mPurchaseKind =
            *tradeSide == TradeSide::Buy ? PurchaseKind::Bought : PurchaseKind::NotAPurchase,
    });

    return true;
}

std::optional<TradeRepublicParser::ParsedIncome>
TradeRepublicParser::parseIncome(const csv::CSVRow& aCsvRow,
                                 std::string_view aRowKind,
                                 bool aCheckInstrument,
                                 const AmountSign aAmountSign,
                                 const RowContext& aContext) {
    const auto dateText = aCsvRow["date"].get<std::string>();
    const auto taxText = aCsvRow["tax"].get<std::string>();
    const auto currencyText = aCsvRow["currency"].get<std::string>();
    const auto rateText = aCsvRow["fx_rate"].get<std::string>();
    const bool usesOriginalCurrency = !aCsvRow["original_currency"].get<std::string>().empty();
    const auto date = parseCalendarDate(dateText);
    const auto taxPaid = parseTaxPaid(taxText);
    const auto taxCurrency = parseCurrency(currencyText);
    const auto amountAndCurrency = getAmountAndCurrency(aCsvRow, aAmountSign);

    // Every invalid field is reported, in the column order of the export: amount comes before
    // tax, original_amount after currency.
    if (!date)
    {
        aContext.addInvalidFieldDiagnostic("date", dateText, aRowKind);
    }

    if (aCheckInstrument)
    {
        isInstrumentValid(aRowKind,
                          aCsvRow["symbol"].get<std::string>(),
                          aCsvRow["name"].get<std::string>(),
                          aContext);
    }

    if (!usesOriginalCurrency && !amountAndCurrency.mGrossAmount)
    {
        const auto [fieldName, fieldValue] = pickAmountField(aCsvRow);

        aContext.addInvalidFieldDiagnostic(fieldName, fieldValue, aRowKind);
    }

    if (!taxPaid && !taxText.empty())
    {
        aContext.addInvalidFieldDiagnostic("tax", taxText, aRowKind);
    }

    // Without original_currency, this is also the currency of the amount.
    if (taxCurrency == Currency::Unknown)
    {
        aContext.addInvalidFieldDiagnostic("currency", currencyText, aRowKind);
    }

    if (usesOriginalCurrency && !amountAndCurrency.mGrossAmount)
    {
        const auto [fieldName, fieldValue] = pickAmountField(aCsvRow);

        aContext.addInvalidFieldDiagnostic(fieldName, fieldValue, aRowKind);
    }

    if (usesOriginalCurrency && !amountAndCurrency.mCurrency)
    {
        aContext.addInvalidFieldDiagnostic("original_currency",
                                           getAmountCurrencyValue(aCsvRow),
                                           aRowKind);
    }

    if (!amountAndCurrency.mExchangeRate && !rateText.empty())
    {
        aContext.addInvalidFieldDiagnostic("fx_rate", rateText, aRowKind);
    }

    if (aContext.mRowRejected)
    {
        return std::nullopt;
    }

    return ParsedIncome{
        .mDate = *date,
        .mGrossAmount = *amountAndCurrency.mGrossAmount,
        .mTaxPaid = taxPaid,
        .mExchangeRate = amountAndCurrency.mExchangeRate,
        .mCurrency = *amountAndCurrency.mCurrency,
        .mTaxCurrency = taxCurrency,
    };
}

void TradeRepublicParser::parseDividendRow(const csv::CSVRow& aCsvRow,
                                           std::vector<DividendInstrument>& aInstruments,
                                           const RowContext& aContext) {
    const auto isinValue = aCsvRow["symbol"].get<std::string>();
    const auto nameValue = aCsvRow["name"].get<std::string>();

    const auto income =
        parseIncome(aCsvRow, term::kRowKindDividend, true, AmountSign::PositiveOnly, aContext);

    if (!income)
    {
        return;
    }

    auto& instrument = getOrCreateInstrument(aInstruments,
                                             aContext.mInstrumentPositions.mDividend,
                                             isinValue,
                                             nameValue);
    auto metadata = aContext.metadata(income->mDate);
    const auto classLabel = aCsvRow["asset_class"].get<std::string>();
    auto evidence =
        aContext.instrumentEvidence(metadata, nameValue, parseAssetClass(classLabel), classLabel);

    instrument.mTransactions.emplace_back(DividendTransaction{
        .mMetadata = std::move(metadata),
        .mGrossAmount = income->mGrossAmount,
        .mTaxPaid = income->mTaxPaid,
        .mExchangeRate = income->mExchangeRate,
        .mCurrency = income->mCurrency,
        .mTaxCurrency = income->mTaxCurrency,
        .mInstrumentEvidence = std::move(evidence),
        .mPayerList = "TR",
        .mPayerCountry = std::nullopt,
    });
}

void TradeRepublicParser::parseInterestRow(const csv::CSVRow& aCsvRow,
                                           std::vector<InterestInstrument>& aInstruments,
                                           const InterestType aInterestType,
                                           const RowContext& aContext) {
    const bool isUnknown = aInterestType == InterestType::UnknownInterest;

    // The error stays; the classification stage takes it over and asks what the row is.
    if (isUnknown)
    {
        aContext.addDiagnostic(
            DiagnosticSeverity::Error,
            DiagnosticCode::UnsupportedAssetClass,
            makeDiagnosticMessage(MessageKey::UnsupportedAssetClassInterestMapping),
            "asset_class");
    }
    if (aInterestType == InterestType::OtherInterest)
    {
        aContext.addDiagnostic(DiagnosticSeverity::Error,
                               DiagnosticCode::UnsupportedRowType,
                               makeDiagnosticMessage(MessageKey::UnsupportedRowTypeInterestType),
                               "type");
        return;
    }

    const bool isBond = aInterestType == InterestType::BondInterest;
    const bool hasInstrument = isBond || isUnknown;
    const auto classLabel = aCsvRow["asset_class"].get<std::string>();
    // Interest on cash has no instrument and so no name; the merger keeps it apart by broker.
    const auto name = hasInstrument ? aCsvRow["name"].get<std::string>() : std::string{};
    const auto symbol = hasInstrument ? aCsvRow["symbol"].get<std::string>() : std::string{};
    // Cash interest has no instrument; an unknown row may have a name only.
    const std::optional<Isin> isin = symbol.empty() ? std::nullopt : std::optional<Isin>{symbol};
    const auto rowKind = isBond      ? term::kRowKindBondInterest
                         : isUnknown ? term::kRowKindUnknownInterest
                                     : term::kRowKindBrokerInterest;

    // Only cash interest can be negative (debit interest); coupons and unknown rows cannot.
    const auto amountSign = aInterestType == InterestType::BrokerInterest
                                ? AmountSign::AnySign
                                : AmountSign::PositiveOnly;
    const auto income = parseIncome(aCsvRow, rowKind, isBond, amountSign, aContext);

    if (!income)
    {
        return;
    }

    auto instrument = std::find_if(aInstruments.begin(),
                                   aInstruments.end(),
                                   [&](const InterestInstrument& aInstrument) {
                                       return aInstrument.mInterestType == aInterestType &&
                                              aInstrument.mIsin == isin &&
                                              (isin || aInstrument.mName == name);
                                   });

    if (instrument == aInstruments.end())
    {
        aInstruments.emplace_back(
            InterestInstrument{.mName = name, .mIsin = isin, .mInterestType = aInterestType});
        instrument = std::prev(aInstruments.end());
    }

    if (instrument->mName.empty())
    {
        instrument->mName = name;
    }

    auto metadata = aContext.metadata(income->mDate);
    const auto taxDate = metadata.mTaxDate;
    std::vector<InstrumentSourceEvidence> evidence;

    if (isBond)
    {
        evidence = aContext.instrumentEvidence(metadata, name, AssetClass::Bond, "BOND");
    }
    else if (isUnknown)
    {
        evidence =
            aContext.instrumentEvidence(metadata, name, parseAssetClass(classLabel), classLabel);
    }

    instrument->mTransactions.emplace_back(InterestTransaction{
        .mMetadata = std::move(metadata),
        .mGrossAmount = income->mGrossAmount,
        .mTaxPaid = income->mTaxPaid,
        .mExchangeRate = income->mExchangeRate,
        .mCurrency = income->mCurrency,
        .mTaxCurrency = income->mTaxCurrency,
        .mInstrumentEvidence = std::move(evidence),
        .mCashHolder =
            hasInstrument ? std::nullopt : std::optional{tradeRepublicCashHolder(taxDate)},
        .mPayerList = isBond ? std::nullopt : std::optional<std::string>{"TR"},
        .mPayerCode = std::nullopt,
        .mPayerCountry = std::nullopt,
    });
}

void TradeRepublicParser::parseCorporateActionRow(const csv::CSVRow& aCsvRow,
                                                  std::vector<TradeInstrument>& aInstruments,
                                                  const RowContext& aContext) {
    const auto isinValue = aCsvRow["symbol"].get<std::string>();
    const auto nameValue = aCsvRow["name"].get<std::string>();

    const auto date = parseCalendarDate(aCsvRow["date"].get<std::string>());
    const auto sharesText = aCsvRow["shares"].get<std::string>();
    const auto importedUnits = importFixedPoint(sharesText, UNITS_SCALE);
    const auto* unitsDelta = std::get_if<ParsedFixedPoint>(&importedUnits);
    const auto classLabel = aCsvRow["asset_class"].get<std::string>();
    const auto assetClass = parseAssetClass(classLabel);

    // Every invalid field is reported, in the column order of the export.
    if (!date)
    {
        aContext.addInvalidFieldDiagnostic("date",
                                           aCsvRow["date"].get<std::string>(),
                                           term::kRowKindCorporateAction);
    }

    isInstrumentValid(term::kRowKindCorporateAction, isinValue, nameValue, aContext);

    if (!unitsDelta || unitsDelta->mValue == 0)
    {
        aContext.addInvalidFieldDiagnostic("shares",
                                           aCsvRow["shares"].get<std::string>(),
                                           term::kRowKindCorporateAction);
    }

    if (aContext.mRowRejected)
    {
        return;
    }

    auto& instrument = getOrCreateInstrument(aInstruments,
                                             aContext.mInstrumentPositions.mTrade,
                                             isinValue,
                                             nameValue);

    aContext.preserveAssetClass(instrument, assetClass, classLabel);

    // TR shares has no verified economic meaning; only a confirmed ratio establishes direction.
    auto metadata = aContext.metadata(*date);
    auto evidence = unitSourceEvidence(*unitsDelta, sharesText, primarySource(metadata));
    auto instrumentEvidence =
        aContext.instrumentEvidence(metadata, nameValue, assetClass, classLabel);

    instrument.mCorporateActions.emplace_back(CorporateAction{
        .mMetadata = std::move(metadata),
        .mType = CorporateActionType::UnresolvedSplit,
        .mUnitsDelta = unitsDelta->mValue,
        .mRatio = std::nullopt,
        .mBrokerActionId = std::nullopt,
        .mUnitEvidence = {std::move(evidence)},
        .mInstrumentEvidence = std::move(instrumentEvidence),
    });
}

void TradeRepublicParser::parseBenefitRow(const csv::CSVRow& aCsvRow,
                                          std::vector<BenefitEvent>& aBenefitEvents,
                                          const RowParsedValues& aParsedValues,
                                          const RowContext& aContext) {
    const auto date = parseCalendarDate(aCsvRow["date"].get<std::string>());
    const auto benefitType = parseBenefitType(aParsedValues.mType);
    const auto amount = parseMoney(aCsvRow["amount"].get<std::string>());
    const auto currency = parseCurrency(aCsvRow["currency"].get<std::string>());

    // Every invalid field is reported, in the column order of the export.
    if (!date)
    {
        aContext.addInvalidFieldDiagnostic("date",
                                           aCsvRow["date"].get<std::string>(),
                                           term::kRowKindBenefit);
    }

    if (!benefitType)
    {
        aContext.addInvalidFieldDiagnostic("type", aParsedValues.mType, term::kRowKindBenefit);
    }

    if (!amount)
    {
        aContext.addInvalidFieldDiagnostic("amount",
                                           aCsvRow["amount"].get<std::string>(),
                                           term::kRowKindBenefit);
    }

    if (currency == Currency::Unknown)
    {
        aContext.addInvalidFieldDiagnostic("currency",
                                           aCsvRow["currency"].get<std::string>(),
                                           term::kRowKindBenefit);
    }

    if (aContext.mRowRejected)
    {
        return;
    }

    const auto isin = aCsvRow["symbol"].get<std::string>();
    aBenefitEvents.emplace_back(BenefitEvent{
        .mMetadata = aContext.metadata(*date),
        .mType = *benefitType,
        .mName = aCsvRow["name"].get<std::string>(),
        .mIsin = isin.empty() ? std::nullopt : std::optional<Isin>{isin},
        .mAssetClass = parseAssetClass(aParsedValues.mAssetClass),
        .mAmount = *amount,
        .mCurrency = currency,
    });
}

/// Rejects a bond maturity row whose asset class is not `BOND`: a blank class is a missing field.
void TradeRepublicParser::checkRedemptionAssetClass(const csv::CSVRow& aCsvRow,
                                                    const RowContext& aContext) {
    const auto classLabel = aCsvRow["asset_class"].get<std::string>();

    if (classLabel.empty())
    {
        aContext.addInvalidFieldDiagnostic("asset_class", classLabel, term::kRowKindBondRedemption);
    }
    else if (classLabel != "BOND")
    {
        aContext.rejectRow(DiagnosticCode::UnsupportedAssetClass,
                           makeDiagnosticMessage(MessageKey::UnsupportedAssetClassRedemptionNotBond,
                                                 {textParam("assetClass", classLabel)}),
                           "asset_class");
    }
}

/// Reads one maturity row of a bond: a corporate-action row has the units and no amount, a cash
/// row has the amount and no units (negative amount: a payout taken back). Real shapes of
/// `FINAL_MATURITY` and `FINAL_MATURITY_CANCELLED`; GUESS: `REDEMPTION`, and units on a cash row.
/// A filled value the row does not use is kept out of the event and reported as a warning.
void TradeRepublicParser::parseBondRedemptionRow(const csv::CSVRow& aCsvRow,
                                                 std::vector<BondRedemptionEvent>& aEvents,
                                                 const RowParsedValues& aParsedValues,
                                                 const RowContext& aContext) {
    const bool isActionRow = aParsedValues.mCategory == "CORPORATE_ACTION";
    const auto isin = aCsvRow["symbol"].get<std::string>();
    const auto name = aCsvRow["name"].get<std::string>();
    const auto date = parseCalendarDate(aCsvRow["date"].get<std::string>());
    const auto sharesText = aCsvRow["shares"].get<std::string>();
    const auto importedUnits = importFixedPoint(sharesText, UNITS_SCALE);
    const auto* units = std::get_if<ParsedFixedPoint>(&importedUnits);
    const bool hasUnits = !sharesText.empty();
    const auto priceText = aCsvRow["price"].get<std::string>();
    const auto price = priceText.empty() ? std::optional<UnitPrice>{} : parseUnitPrice(priceText);
    const auto isUsable = [](std::int64_t aValue) {
        return aValue != 0 && aValue != std::numeric_limits<std::int64_t>::min();
    };

    // The cash row only: the amount is in original_amount when original_currency is filled.
    const bool usesOriginalCurrency = !aCsvRow["original_currency"].get<std::string>().empty();
    const std::string_view amountField = usesOriginalCurrency ? "original_amount" : "amount";
    const auto amountText = aCsvRow[std::string{amountField}].get<std::string>();
    const auto signedAmount = parseMoney(amountText);
    const auto feePaid = parseFeePaid(aCsvRow["fee"].get<std::string>());
    const auto taxText = aCsvRow["tax"].get<std::string>();
    const auto taxPaid = parseTaxPaid(taxText);
    const auto columnCurrency = parseCurrency(aCsvRow["currency"].get<std::string>());
    const auto rateText = aCsvRow["fx_rate"].get<std::string>();
    const auto amountAndCurrency = getAmountAndCurrency(aCsvRow, AmountSign::PositiveOnly);
    const bool isAmountUsable = signedAmount && isUsable(*signedAmount);

    BondRedemptionKind kind = BondRedemptionKind::Maturity;

    if (isActionRow)
    {
        kind = aParsedValues.mType == "FINAL_MATURITY_CANCELLED"
                   ? BondRedemptionKind::MaturityCancelled
                   : BondRedemptionKind::Maturity;
    }
    else
    {
        kind = isAmountUsable && *signedAmount < 0 ? BondRedemptionKind::PaymentReversal
                                                   : BondRedemptionKind::Payment;
    }

    // Every invalid field is reported, in the column order of the export.
    if (!date)
    {
        aContext.addInvalidFieldDiagnostic("date",
                                           aCsvRow["date"].get<std::string>(),
                                           term::kRowKindBondRedemption);
    }

    checkRedemptionAssetClass(aCsvRow, aContext);
    isInstrumentValid(term::kRowKindBondRedemption, isin, name, aContext);

    // An action row needs its units; a cash row may leave them blank.
    if ((isActionRow || hasUnits) && (!units || !isUsable(units->mValue)))
    {
        aContext.addInvalidFieldDiagnostic("shares", sharesText, term::kRowKindBondRedemption);
    }

    // The price of an action row is the redemption price; a cash row has none.
    if (isActionRow && !priceText.empty() && (!price || *price <= 0))
    {
        aContext.addInvalidFieldDiagnostic("price", priceText, term::kRowKindBondRedemption);
    }

    if (!isActionRow)
    {
        if (!usesOriginalCurrency && !isAmountUsable)
        {
            aContext.addInvalidFieldDiagnostic(amountField,
                                               amountText,
                                               term::kRowKindBondRedemption);
        }

        // With original_currency the cash amount is not stored, but it must still be a number.
        const auto cashAmountText = aCsvRow["amount"].get<std::string>();

        if (usesOriginalCurrency && !parseMoney(cashAmountText))
        {
            aContext.addInvalidFieldDiagnostic("amount",
                                               cashAmountText,
                                               term::kRowKindBondRedemption);
        }

        if (!feePaid)
        {
            aContext.addInvalidFieldDiagnostic("fee",
                                               aCsvRow["fee"].get<std::string>(),
                                               term::kRowKindBondRedemption);
        }

        if (!taxPaid && !taxText.empty())
        {
            aContext.addInvalidFieldDiagnostic("tax", taxText, term::kRowKindBondRedemption);
        }

        if (columnCurrency == Currency::Unknown)
        {
            aContext.addInvalidFieldDiagnostic("currency",
                                               aCsvRow["currency"].get<std::string>(),
                                               term::kRowKindBondRedemption);
        }

        if (usesOriginalCurrency && !isAmountUsable)
        {
            aContext.addInvalidFieldDiagnostic(amountField,
                                               amountText,
                                               term::kRowKindBondRedemption);
        }

        if (usesOriginalCurrency && !amountAndCurrency.mCurrency)
        {
            aContext.addInvalidFieldDiagnostic("original_currency",
                                               getAmountCurrencyValue(aCsvRow),
                                               term::kRowKindBondRedemption);
        }

        if (!amountAndCurrency.mExchangeRate && !rateText.empty())
        {
            aContext.addInvalidFieldDiagnostic("fx_rate", rateText, term::kRowKindBondRedemption);
        }
    }

    // A value in a column the row kind does not use is never dropped silently.
    const auto warnIfFilled = [&aCsvRow, &aContext](std::string_view aField) {
        if (aCsvRow[std::string{aField}].get<std::string>().empty())
        {
            return;
        }

        aContext.addDiagnostic(
            DiagnosticSeverity::Warning,
            DiagnosticCode::InconsistentValue,
            makeDiagnosticMessage(MessageKey::InconsistentValueRedemptionUnusedField,
                                  {textParam("field", std::string{aField})}),
            std::string{aField});
    };

    // The sign check uses only a valid field. A maturity takes units out, a cancelled maturity
    // gives them back, a payout has no negative units, and a reversal has none at all.
    bool isUnitsSignWrong = false;

    if (units && isUsable(units->mValue))
    {
        switch (kind)
        {
        case BondRedemptionKind::Maturity:
            isUnitsSignWrong = units->mValue > 0;
            break;
        case BondRedemptionKind::MaturityCancelled:
        case BondRedemptionKind::Payment:
            isUnitsSignWrong = units->mValue < 0;
            break;
        case BondRedemptionKind::PaymentReversal:
            isUnitsSignWrong = true;
            break;
        }
    }

    if (isUnitsSignWrong)
    {
        aContext.rejectRow(DiagnosticCode::InconsistentValue,
                           makeDiagnosticMessage(MessageKey::InconsistentValueRedemptionSign,
                                                 {textParam("field", "shares")}),
                           "shares");
    }

    if (aContext.mRowRejected)
    {
        return;
    }

    // Only a kept row gets the warning: its message says the row was kept.
    if (isActionRow)
    {
        for (const std::string_view field : {"amount",
                                             "fee",
                                             "tax",
                                             "currency",
                                             "original_amount",
                                             "original_currency",
                                             "fx_rate"})
        {
            warnIfFilled(field);
        }
    }
    else
    {
        warnIfFilled("price");
    }

    BondRedemptionEvent event{
        .mMetadata = aContext.metadata(*date),
        .mKind = kind,
        .mName = name,
        .mIsin = isin,
    };

    if (hasUnits)
    {
        event.mUnits = units->mValue < 0 ? -units->mValue : units->mValue;
    }

    if (isActionRow)
    {
        event.mRedemptionPrice = price;
    }
    else
    {
        event.mAmount = *signedAmount < 0 ? -*signedAmount : *signedAmount;
        event.mFeePaid = *feePaid;
        event.mFeeCurrency = columnCurrency;
        event.mTaxPaid = taxPaid;
        event.mExchangeRate = amountAndCurrency.mExchangeRate;
        event.mCurrency = *amountAndCurrency.mCurrency;
    }

    aEvents.emplace_back(std::move(event));
}

void TradeRepublicParser::parsePrivateMarketRow(
    const csv::CSVRow& aCsvRow,
    std::vector<PrivateMarketEvent>& aPrivateMarketEvents,
    const RowParsedValues& aParsedValues,
    const RowContext& aContext) {
    const auto date = parseCalendarDate(aCsvRow["date"].get<std::string>());
    const auto eventType = parsePrivateMarketEventType(aParsedValues.mType);
    const auto amount = parseMoney(aCsvRow["amount"].get<std::string>());
    const auto feePaid = parseFeePaid(aCsvRow["fee"].get<std::string>());
    const auto currency = parseCurrency(aCsvRow["currency"].get<std::string>());

    // Every invalid field is reported, in the column order of the export.
    if (!date)
    {
        aContext.addInvalidFieldDiagnostic("date",
                                           aCsvRow["date"].get<std::string>(),
                                           term::kRowKindPrivateMarket);
    }

    if (!eventType)
    {
        aContext.addInvalidFieldDiagnostic("type",
                                           aParsedValues.mType,
                                           term::kRowKindPrivateMarket);
    }

    if (!amount)
    {
        aContext.addInvalidFieldDiagnostic("amount",
                                           aCsvRow["amount"].get<std::string>(),
                                           term::kRowKindPrivateMarket);
    }

    if (!feePaid)
    {
        aContext.addInvalidFieldDiagnostic("fee",
                                           aCsvRow["fee"].get<std::string>(),
                                           term::kRowKindPrivateMarket);
    }

    if (currency == Currency::Unknown)
    {
        aContext.addInvalidFieldDiagnostic("currency",
                                           aCsvRow["currency"].get<std::string>(),
                                           term::kRowKindPrivateMarket);
    }

    if (aContext.mRowRejected)
    {
        return;
    }

    // The row stays a cash-only event. Units or a price would be lost, so the row is flagged.
    for (const auto* field : {"shares", "price"})
    {
        if (!aCsvRow[field].get<std::string>().empty())
        {
            aContext.addDiagnostic(
                DiagnosticSeverity::Warning,
                DiagnosticCode::UnsupportedAssetClass,
                makeDiagnosticMessage(MessageKey::UnsupportedAssetClassPrivateMarketUnits),
                field);
            break;
        }
    }

    const auto isin = aCsvRow["symbol"].get<std::string>();
    aPrivateMarketEvents.emplace_back(PrivateMarketEvent{
        .mMetadata = aContext.metadata(*date),
        .mType = *eventType,
        .mName = aCsvRow["name"].get<std::string>(),
        .mIsin = isin.empty() ? std::nullopt : std::optional<Isin>{isin},
        .mAssetClass = parseAssetClass(aParsedValues.mAssetClass),
        .mAmount = *amount,
        .mFeePaid = *feePaid,
        .mCurrency = currency,
        .mDescription = aCsvRow["description"].get<std::string>(),
    });
}

std::optional<Money> TradeRepublicParser::parseMoney(std::string_view aValue) {
    const auto imported = importFixedPoint(aValue, MONEY_SCALE);

    if (const auto* value = std::get_if<ParsedFixedPoint>(&imported))
    {
        return value->mValue;
    }

    return std::nullopt;
}

std::optional<UnitPrice> TradeRepublicParser::parseUnitPrice(std::string_view aValue) {
    const auto imported = importFixedPoint(aValue, UNIT_PRICE_SCALE);

    if (const auto* value = std::get_if<ParsedFixedPoint>(&imported))
    {
        return value->mValue;
    }

    return std::nullopt;
}

std::optional<ExchangeRate> TradeRepublicParser::parseExchangeRate(std::string_view aValue) {
    // Preserve broker import rounding; official user input is validated separately.
    const auto imported = importExchangeRate(aValue, true);

    if (const auto* value = std::get_if<ExchangeRate>(&imported))
    {
        return *value;
    }

    return std::nullopt;
}

std::optional<Units> TradeRepublicParser::normalizeTradeUnits(TradeSide aTradeSide,
                                                              Units aSignedUnits) {
    if (aSignedUnits == 0 || aSignedUnits == std::numeric_limits<Units>::min())
    {
        return std::nullopt;
    }

    const bool hasExpectedSign = (aTradeSide == TradeSide::Buy && aSignedUnits > 0) ||
                                 (aTradeSide == TradeSide::Sell && aSignedUnits < 0);

    if (!hasExpectedSign)
    {
        return std::nullopt;
    }

    return std::abs(aSignedUnits);
}

std::optional<Money> TradeRepublicParser::normalizeTradeAmount(TradeSide aTradeSide,
                                                               Money aSignedAmount) {
    if (aSignedAmount == 0 || aSignedAmount == std::numeric_limits<Money>::min())
    {
        return std::nullopt;
    }

    const bool hasExpectedSign = (aTradeSide == TradeSide::Buy && aSignedAmount < 0) ||
                                 (aTradeSide == TradeSide::Sell && aSignedAmount > 0);
    if (!hasExpectedSign)
    {
        return std::nullopt;
    }

    return std::abs(aSignedAmount);
}

std::optional<Money> TradeRepublicParser::parseTaxPaid(std::string_view aValue) {
    if (aValue.empty())
    {
        return std::nullopt;
    }

    const auto imported = importFixedPoint(aValue, MONEY_SCALE);
    const auto* value = std::get_if<ParsedFixedPoint>(&imported);
    const auto signedTax = value ? std::optional<Money>{value->mValue} : std::nullopt;

    if (!signedTax || *signedTax > 0 || *signedTax == std::numeric_limits<Money>::min())
    {
        return std::nullopt;
    }

    return std::abs(*signedTax);
}

std::optional<Money> TradeRepublicParser::parseFeePaid(std::string_view aValue) {
    if (aValue.empty())
    {
        return Money{0};
    }

    // A fee is information only: one below half a tick is stored as 0 instead of rejecting the row.
    const auto imported = importFixedPoint(aValue, MONEY_SCALE, ValuePolicy::Signed, false);
    const auto* value = std::get_if<ParsedFixedPoint>(&imported);

    if (!value || value->mValue == std::numeric_limits<Money>::min())
    {
        return std::nullopt;
    }

    // The sign comes from the source text: a tiny positive fee is stored as 0 but is still wrong.
    if (value->mSourceNonzero && !value->mSourceNegative)
    {
        return std::nullopt;
    }

    return std::abs(value->mValue);
}

Currency TradeRepublicParser::parseCurrency(std::string_view aValue) {
    return parseCurrencyCode(aValue);
}

AssetClass TradeRepublicParser::parseAssetClass(std::string_view aValue) {
    if (aValue == "STOCK")
        return AssetClass::Stock;
    if (aValue == "FUND")
        return AssetClass::Fund;
    if (aValue == "BOND")
        return AssetClass::Bond;
    if (aValue == "DERIVATIVE")
        return AssetClass::Derivative;
    if (aValue == "CRYPTO")
        return AssetClass::Crypto;
    if (aValue == "PRIVATE_FUND")
        return AssetClass::PrivateFund;
    return AssetClass::Unknown;
}

std::optional<BenefitType> TradeRepublicParser::parseBenefitType(std::string_view aValue) {
    if (aValue == "BENEFITS_SAVEBACK")
        return BenefitType::Saveback;
    if (aValue == "STOCKPERK")
        return BenefitType::StockPerk;
    if (aValue == "BONUS")
        return BenefitType::Bonus;
    if (aValue == "REFERRAL")
        return BenefitType::Referral;
    return std::nullopt;
}

std::optional<PrivateMarketEventType>
TradeRepublicParser::parsePrivateMarketEventType(std::string_view aValue) {
    if (aValue == "PRIVATE_MARKET_BUY")
        return PrivateMarketEventType::Buy;
    if (aValue == "PRIVATE_MARKET_SELL")
        return PrivateMarketEventType::Sell;
    return std::nullopt;
}

std::optional<TradeSide> TradeRepublicParser::parseTradeSide(std::string_view aValue) {
    if (aValue == "BUY" || aValue == "SAVINGS_PLAN_EXECUTED" ||
        aValue == "BENEFITS_SPARE_CHANGE_EXECUTION" || aValue == "BENEFITS_SAVEBACK_EXECUTION")
        return TradeSide::Buy;
    if (aValue == "SELL")
        return TradeSide::Sell;
    return std::nullopt;
}

} // namespace taxbroker::tr
