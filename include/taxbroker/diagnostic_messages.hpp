#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace taxbroker {

/// One value per user-facing diagnostic message. The value order is the order of the definitions
/// in `diagnostic_messages.cpp`. The text ids are API values: never rename or reuse them.
enum class MessageKey {
    ParseErrorUnclosedQuote,
    ParseErrorUnreadableFile,
    ParseErrorLineBreakInField,
    InvalidHeaderOtherSeparator,
    InvalidHeaderMissingColumns,
    FieldCountMismatch,
    LocalizedNumberFormat,
    MissingFieldDatetime,
    MissingFieldRequiredField,
    MissingFieldSymbolAndName,
    MissingFieldName,
    MissingFieldAssetClass,
    InvalidValueDatetime,
    InvalidValueField,
    InconsistentValueDatetimeDate,
    InconsistentValueTradeSide,
    InconsistentValueAssetClass,
    InconsistentValueRedemptionSign,
    InconsistentValueRedemptionUnusedField,
    TradeAmountMismatch,
    UnsupportedAssetClassUnrecognized,
    UnsupportedAssetClassTaxUnsupported,
    UnsupportedAssetClassPrivateMarketUnits,
    UnsupportedAssetClassRedemptionNotBond,
    UnsupportedAssetClassInterestMapping,
    UnsupportedRowTypeRecognized,
    UnsupportedRowTypeInterestType,
    UnknownRowType,
    DuplicateSourceIndex,
    InconsistentSourceIndexNoSource,
    InconsistentSourceIndexMismatch,
    ConflictingDuplicate,
    DuplicateTransactionInFile,
    InstrumentNameConflict,
    InstrumentAssetClassConflict,
    UnrepresentableValue,
    ArithmeticOverflow,
    InvalidExchangeRate,
    CorporateActionUnrepresentable,
    InvalidReportingYear,
    IncompleteHistory,
    XmlValueOutOfRange,
    XmlSerializationFailed,
    UnsupportedTaxTreatmentCapitalClass,
    UnsupportedTaxTreatmentPrivateMarketSkipped,
    UnsupportedTaxTreatmentDiscountBond,
    UnsupportedTaxTreatmentBondTypeNotGiven,
    TaxClassificationUnknownConfirmationRequired,
    TaxClassificationUnknownCancelled,
    TaxCategoryNotReportedUserChoice,
    MissingExchangeRateTrade,
    LossEligibilityUnresolvedConfirmationRequired,
    LossEligibilityUnresolvedCancelled,
    LossEligibilityUnresolvedAssumedBlocked,
    LossEligibilityUnresolvedOtherActivity,
    LossEligibilityUnresolvedUnitsMismatch,
    CorporateActionNotAppliedLossWindow,
    AnswerRejectedStaleRevision,
    AnswerRejectedUnknownRequest,
    AnswerRejectedDuplicateAnswer,
    AnswerRejectedAnswerDoesNotFit,
    AnswerRejectedUnknownDecision,
    AnswerRejectedStaleRevisionDelete,
    AnswerRejectedDuplicateDelete,
    CorporateActionAmbiguousRatioRequired,
    CorporateActionAmbiguousCancelled,
    CorporateActionAmbiguousIdentityRequired,
    CorporateActionNotAppliedWaitingForEarlierAction,
    AnswerRejectedRatioNotPositive,
    AnswerRejectedRatioUnchanged,
    AnswerRejectedRatioOutOfRange,
    AnswerRejectedPreviewMismatch,
    AnswerRejectedEffectiveDateOutOfRange,
    AnswerRejectedEffectiveDateWithoutUnits,
    CorporateActionAppliedUserRatio,
    CorporateActionQuantityRounded,
    CorporateActionUnrepresentableRoundingBudget,
    CorporateActionUnrepresentableUnitValue,
    CorporateActionMissingPosition,
    CorporateActionAmbiguousSameDayOrder,
    UnsupportedCorporateActionMerger,
    CorporateActionAmbiguousRatioRequiredBeforeSale,
    AnswerRejectedLaterSaleTooLarge,
    InvalidHeaderRateFileColumns,
    FieldCountMismatchRateFile,
    ParseErrorUnreadableRateFile,
    InvalidValueRateFieldExpected,
    InvalidValueRateCurrency,
    InvalidValueRateDate,
    InvalidValueRateValue,
    MissingFieldRateValue,
    DuplicateRate,
    MixedRateYears,
    DuplicateRateYear,
    NoRates,
    InvalidHeaderRateFileDuplicateColumn,
    MissingExchangeRateNoRateFile,
    MissingExchangeRateNoRateOnDate,
    MissingExchangeRateRateFileEndsEarly,
    MissingExchangeRateReplacedByEur,
    OfficialRateFileIncompleteStartsLate,
    OfficialRateFileIncompleteEndsEarly,
    OfficialRateFilesRequiredNotLoaded,
    OfficialRateFilesRequiredEndsEarly,
    QuantityRoundingReconciled,
    SourceQuantityCorrected,
    IncompleteHistoryCorrectionRequired,
    IncompleteHistoryCorrectionCancelled,
    XmlBasisRoundingDifference,
    AnswerRejectedCorrectionNotPositive,
    AnswerRejectedCorrectionAboveOpenUnits,
    AnswerRejectedCorrectionTooLarge,
    AnswerRejectedCorrectionOverBudget,
    AnswerRejectedGroupingIncomplete,
    AnswerRejectedGroupingWindow,
    CorporateActionSourcesMismatchPossible,
    ReferenceFileUnknownName,
    ReferenceFileRepeatedName,
    ReferenceFileUnreadable,
    ReferenceFileUnclosedQuote,
    ReferenceFileLineBreak,
    ReferenceFileMissingColumns,
    ReferenceFileRepeatedColumn,
    ReferenceFileFieldCount,
    ReferenceFileEmptyField,
    ReferenceFileInvalidIsin,
    ReferenceFileInvalidIsinSource,
    ReferenceFileInvalidCountry,
    ReferenceFileInvalidInstrumentKind,
    ReferenceFileInvalidTreatyIncome,
    ReferenceFileInvalidVerifiedOn,
    ReferenceFileInvalidSource,
    ReferenceFileMissingSourceRevision,
    ReferenceFileDuplicateBrokerCode,
    DividendPayerNotFound,
    ForeignTaxEvidenceRequired,
    InterestPayerNotFound,
    InterestPayerNumberMissing,
    InterestPaymentNotPositive,
    SlovenianCouponTax,
    CouponAccruedInterestNotDeducted,
    BondSaleAccruedInterestNotReported,
    SlovenianPayerTaxNumberMissing,
    DepositInterestAddOtherBanks,
    DeveloperExportUnavailableUnitValueTooLarge,
    DeveloperExportUnavailableCorporateActionAfterGap,
    TaxpayerTaxNumberCheckDigit,
    TaxClassificationUnknownIncomeConfirmationRequired,
    TaxClassificationUnknownIncomeCancelled,
    TaxCategoryNotReportedUserChoiceIncome,
    TaxCategoryNotReportedUserChoiceIncomeMissingIsin,
    ParseErrorInvalidFilename,
    InputFileTooLarge,
    InputFileOutOfMemory,
    InvalidHeaderFlexQueryXmlRequired,
    InvalidHeaderDoctypeNotAllowed,
    InvalidHeaderMissingAttribute,
    UnsupportedRowTypeCancelledTrade,
    UnsupportedRowTypeNotExecution,
    UnsupportedRowTypeCurrencyConversion,
    UnsupportedRowTypeCryptoWithoutIsin,
    UnsupportedRowTypeNotDetail,
    IncomePaymentRowsDisagree,
    DividendReversalWithoutPayment,
    DividendNetNotPositive,
    SubstituteDividendPayment,
    IncomeCorrectionLaterYear,
    MarginOrLeverageRowsLeftOut,
    InterestPayerNotFoundUnknownEntity,
    DividendPayerNotFoundCountryKnown,
    InterestPayerNotFoundCountryKnown,
    PayerCountryFromIsin,
    PayerCountryUnresolvedDividend,
    PayerCountryUnresolvedInterest,
    UnsupportedCorporateActionStockMerger,
    CorporateActionAppliedCashMerger,
    CorporateActionAppliedIsinChange,
    CorporateActionInconsistentUnitsLeftAfterCashMerger,
    CorporateActionInconsistentTradeAcrossIsinChange,
    CorporateActionAmbiguousIsinChangeRequired,
    AnswerRejectedIsinChangeRatioMismatch,
    CorporateActionAppliedStockMerger,
    CorporateActionAppliedStockMergerDeferred,
    CorporateActionInconsistentUnitsLeftAfterStockMerger,
    CorporateActionAmbiguousStockMergerRequired,
    UnsupportedCorporateActionStockMergerDeferralWithCash,
    AnswerRejectedMarketValueNotPositive,
    InvalidHeaderDuplicateColumn,
    ParseErrorInternal,
};

enum class MessageParamKind {
    Number, ///< A whole number; the frontend formats it.
    Text,   ///< Shown as it is and never translated, such as one of our column names.
    Term,   ///< A term id from the `term` namespace; the frontend translates it too.
};

enum class MessageLanguage {
    English,
    Slovenian,
};

/// Term ids for values that the frontend translates inside a message.
namespace term {

inline constexpr std::string_view kRowKindTrade = "row_kind.trade";
inline constexpr std::string_view kRowKindDividend = "row_kind.dividend";
inline constexpr std::string_view kRowKindBondInterest = "row_kind.bond_interest";
inline constexpr std::string_view kRowKindBrokerInterest = "row_kind.broker_interest";
inline constexpr std::string_view kRowKindUnknownInterest = "row_kind.unknown_interest";
inline constexpr std::string_view kRowKindCorporateAction = "row_kind.corporate_action";
inline constexpr std::string_view kRowKindBenefit = "row_kind.benefit";
inline constexpr std::string_view kRowKindPrivateMarket = "row_kind.private_market";
inline constexpr std::string_view kRowKindBondRedemption = "row_kind.bond_redemption";
inline constexpr std::string_view kRowKindIncomeTax = "row_kind.income_tax";
inline constexpr std::string_view kRowKindCash = "row_kind.cash";

} // namespace term

using MessageParamValue = std::variant<std::uint64_t, std::string>;

/// One named value of a message: a whole number or a text.
struct MessageParam {
    std::string mName;
    MessageParamValue mValue; ///< A number, or a text (also for a term id).

    bool operator==(const MessageParam&) const = default;
};

[[nodiscard]] MessageParam numberParam(std::string aName, std::uint64_t aValue);
[[nodiscard]] MessageParam textParam(std::string aName, std::string aValue);
[[nodiscard]] MessageParam termParam(std::string aName, std::string_view aTerm);

/// A parameter a message takes: its name and kind.
struct MessageParamDefinition {
    std::string_view mName;
    MessageParamKind mKind{};
};

/// A message key with its id and the parameters it takes.
struct MessageDefinition {
    MessageKey mKey{};
    std::string_view mId; ///< "field_count_mismatch" or "<code>.<sub_code>".
    std::span<const MessageParamDefinition> mParams;
};

/// A message key with its parameters and the English sentence for logs, the CLI and developer
/// tools. The frontend builds its text from the key and the parameters.
struct DiagnosticMessage {
    MessageKey mKey{};
    std::vector<MessageParam> mParams;
    std::string mEnglish;
};

/// One row of the message table: a key with its English and Slovenian text.
struct MessageTableRow {
    std::string mKey;       ///< Message id, the `key` column.
    std::string mEnglish;   ///< English text, the `en` column.
    std::string mSlovenian; ///< Slovenian text, the `sl` column.
};

/// Every message key with its parameters, in MessageKey order.
[[nodiscard]] std::span<const MessageDefinition> messageDefinitions();

/// Throws std::logic_error when the key has no definition.
[[nodiscard]] const MessageDefinition& messageDefinition(MessageKey aKey);

/// Every term id, in the order of the `term` namespace.
[[nodiscard]] std::span<const std::string_view> termKeys();

/// The text of `resources/i18n/diagnostic_messages.csv`, embedded at build time.
[[nodiscard]] std::string_view diagnosticMessagesCsv();

/// Reads a message table with the header `key,en,sl`. Throws std::logic_error when the header or a
/// row does not have these three columns, or when a quote is unclosed or a text holds a line break.
[[nodiscard]] std::vector<MessageTableRow> parseMessageTable(std::string_view aCsvText);

/// The embedded table, parsed once.
[[nodiscard]] const std::vector<MessageTableRow>& messageTable();

/// Throws std::logic_error when the table has no row for the id.
[[nodiscard]] const std::string& messageText(std::string_view aId, MessageLanguage aLanguage);

/// Replaces each `{name}` of the template with the text of the parameter of that name. Throws
/// std::logic_error when the parameters differ from the definition of the key in name, order or
/// value type, when a Term is not a known term, or when the template has a `{` without a closing
/// brace or a placeholder without a parameter.
[[nodiscard]] std::string fillMessageTemplate(const std::string& aTemplate,
                                              MessageKey aKey,
                                              const std::vector<MessageParam>& aParams,
                                              MessageLanguage aLanguage);

/// Builds the sentence of a message in one language from the table; the errors are those of
/// fillMessageTemplate.
[[nodiscard]] std::string
renderMessage(MessageKey aKey, const std::vector<MessageParam>& aParams, MessageLanguage aLanguage);

/// Checks the parameters and renders the English sentence. A mismatch is a programming error.
[[nodiscard]] DiagnosticMessage makeDiagnosticMessage(MessageKey aKey,
                                                      std::vector<MessageParam> aParams = {});

} // namespace taxbroker
