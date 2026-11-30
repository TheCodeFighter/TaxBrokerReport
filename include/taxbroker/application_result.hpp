#pragma once

#include "taxbroker/exact_arithmetic.hpp"
#include "taxbroker/official_rates.hpp"
#include "taxbroker/processing_diagnostics.hpp"
#include "taxbroker/reference_catalogue.hpp"
#include "taxbroker/statement_merger.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

namespace taxbroker {

enum class ReportStatus {
    Generated,
    NoData,
    NeedsInput,
    Failed,
};

enum class OverallStatus {
    Success,
    CompletedWithWarnings,
    PartialSuccess,
    NeedsInput,
    Failed,
};

enum class NoDataReason {
    BelowDepositInterestThreshold,
    NoSelectedYearDisposals,
};

/// The documented user-decision types. Each processor adds the question data and answer of its
/// type; until then a request of that type has no question data and cannot be answered.
enum class RequestType {
    ExchangeRatesRequired,
    CorporateActionIdentityRequired,
    CorporateActionIsinChangeRequired,
    CorporateActionStockMergerRequired,
    CorporateActionRatioRequired,
    QuantityCorrectionRequired,
    LossEligibilityConfirmationRequired,
    TaxClassificationRequired,
    IncomeDetailsRequired,
    CapitalGainsFailureResolutionRequired,
    DividendsFailureResolutionRequired,
    OtherInterestFailureResolutionRequired,
    DepositInterestTotalRequired,
    DeveloperExportConfirmationRequired,
};

/// The code of the stage that found the problem; the three enums have no value in common.
using ApplicationDiagnosticCode =
    std::variant<DiagnosticCode, MergeDiagnosticCode, ProcessingDiagnosticCode>;

/// A safe location. The source index follows the request order of the files and is exposed only
/// as the run-local source ID (`source-0001` for index 0).
struct ApplicationSource {
    std::size_t mSourceIndex{};
    Broker mBroker{Broker::Unknown};
    /// Absent when the name could not be reduced to a plain filename.
    std::optional<SourceFilename> mFilename;
    /// One-based logical row; the CSV header is row 1.
    std::optional<std::size_t> mRow;
    std::optional<std::string> mTransactionId;
    /// Orders sources inside a file; never exposed.
    std::optional<std::size_t> mEventIndex;

    bool operator==(const ApplicationSource&) const = default;
};

/// One finding of a run, as the result lists it: code, message, affected reports and safe sources.
struct ApplicationDiagnostic {
    /// `diagnostic-0001` and so on, assigned after the final sort.
    std::string mId;
    DiagnosticSeverity mSeverity{DiagnosticSeverity::Error};
    PipelineStage mStage{PipelineStage::Parsing};
    /// The code of the problem; the stage decides which enum it is from.
    ApplicationDiagnosticCode mCode{DiagnosticCode::ParseError};
    /// English sentence for logs, the CLI and developer tools; the frontend uses the key.
    std::string mMessage;
    std::optional<MessageKey> mMessageKey;
    std::vector<MessageParam> mMessageParams;
    /// In the fixed report order. Empty for a row that no report of this application uses.
    std::vector<ReportType> mAffectedReports;
    /// True for an error that affects at least one report. Resolutions come with later issues.
    bool mBlocking{};
    /// Where the problem is; safe locations only, no paths or raw rows.
    std::vector<ApplicationSource> mSources;
    std::optional<Date> mTaxDate;
    std::optional<std::string> mField;
    std::optional<std::string> mInstrumentName;
    std::optional<Isin> mIsin;
    /// Set only on an error of one Doh-Obr cash-interest payment: the broker that holds the cash.
    std::optional<Broker> mCashInterestBroker;
    /// The open request that can resolve this diagnostic.
    std::optional<std::string> mRequestId;
};

enum class FailureResolution {
    ExcludeFailedInstruments,
    FailReport,
    /// Write an unsafe Doh-KDVP for incomplete history, after the confirmations of the developer
    /// export. Offered only in developer mode.
    DeveloperExport,
};

/// One investment of a failure-resolution question.
struct FailedInvestment {
    Isin mIsin;
    std::string mName;
    std::vector<ApplicationDiagnosticCode> mReasonCodes;

    bool operator==(const FailedInvestment&) const = default;
};

/// The cash interest of one broker in a failure-resolution question of Doh-Obr: a failing payment
/// of the cash a broker holds has no ISIN, so the broker is the unit that can be left out.
struct FailedBroker {
    Broker mBroker{}; ///< Always set by the creator.
    std::vector<ApplicationDiagnosticCode> mReasonCodes;

    bool operator==(const FailedBroker&) const = default;
};

/// The question data of `capital_gains_failure_resolution_required`,
/// `dividends_failure_resolution_required` and `other_interest_failure_resolution_required`: the
/// complete lists of failed investments and, for Doh-Obr only, of brokers whose cash interest
/// failed.
struct FailureResolutionQuestion {
    std::vector<FailedInvestment> mInvestments;
    /// Every broker whose cash interest failed; only for Doh-Obr.
    std::vector<FailedBroker> mBrokers;
    /// The developer export is a third choice: developer mode is on and every listed investment
    /// has only incomplete history. Only Doh-KDVP offers it.
    bool mDeveloperExportOffered{};

    bool operator==(const FailureResolutionQuestion&) const = default;
};

/// A purchase that the 30-day loss rule counts against a sale, with the units used for it.
struct KnownReplacement {
    Date mDate;
    Units mUnits{}; ///< Units of the purchase that the rule counts against the sale.

    bool operator==(const KnownReplacement&) const = default;
};

/// One sale of the year whose loss units the known replacements do not block in full.
struct LossSaleFacts {
    Date mSaleDate;
    std::optional<TransactionIdentity> mSaleTransaction; ///< Broker and transaction ID of the sale.
    Units mSaleUnits{};
    Units mLossUnits{}; ///< The units of the sale that were sold at a loss.
    Date mWindowStart;  ///< First day of the 30-day window around the sale.
    Date mWindowEnd;    ///< Last day of the 30-day window around the sale.
    std::vector<KnownReplacement> mKnownReplacements;
    Units mKnownIneligibleUnits{}; ///< Loss units that the known replacements already block.
    /// mLossUnits - mKnownIneligibleUnits, always more than 0.
    Units mOpenUnits{};
    /// The ISIN and name the sale is listed under when they differ from the question's: the sale
    /// was made before an ISIN change. Empty otherwise.
    std::optional<ListedInstrument> mSoldAs;

    bool operator==(const LossSaleFacts&) const = default;
};

/// The question data: one ISIN and every sale of the
/// year whose loss the files cannot decide. One answer covers all of them.
struct LossEligibilityQuestion {
    Isin mIsin;
    std::string mName;
    /// Every sale of the year whose loss the files cannot decide.
    std::vector<LossSaleFacts> mSales;

    bool operator==(const LossEligibilityQuestion&) const = default;
};

/// One source record of a corporate action. Any broker; the question never depends on which.
struct CorporateActionSourceFacts {
    Broker mBroker{Broker::Unknown};
    std::optional<std::string> mTransactionId;
    Date mDate;
    /// The broker's own quantity field as an exact decimal, when the record has one (Trade
    /// Republic `shares`). Its meaning is not verified, so it is shown read-only and is never a
    /// ratio.
    std::optional<std::string> mSourceValue;

    bool operator==(const CorporateActionSourceFacts&) const = default;
};

/// Effective dates that give the same open units just before the action. An action comes before
/// the trades of its day, so the units on a day are those of the trades dated before it, in the
/// units before the action.
struct EffectiveDateRange {
    Date mEarliestDate;
    Date mLatestDate;
    /// Open units across all brokers at the start of every date of the range, always above 0.
    Units mPositionBefore{};
    /// The lowest running total of the trades after the action (signed units, in ledger order),
    /// up to 31 December, or up to 11 days before the next action's row (a trade later than that
    /// may come after the next action, whose question checks it).
    /// A trade date later than that is a range of its own with the trades of that day only: they
    /// are always before the next action.
    /// The units after the action plus this must not be below 0, or a later sale lacks units.
    Units mLowestChangeAfter{};

    bool operator==(const EffectiveDateRange&) const = default;
};

/// The question data: one corporate action without a verified ratio, with every source record of
/// it and the units just before it for every date the user may give. A new source, another
/// position or a moved trade is another question.
struct CorporateActionRatioQuestion {
    Isin mIsin;
    std::string mName;
    /// The date of the broker's row, shown pre-filled; the announcement may give another one.
    Date mEffectiveDate;
    std::vector<CorporateActionSourceFacts> mSources;
    /// Open units across all brokers at the start of mEffectiveDate. Absent when a sale before
    /// that date needs more units than were held (mEarlierSaleDate): the action must then take
    /// effect on or before that sale.
    std::optional<Units> mPositionBefore;
    /// The sale before mEffectiveDate that needs more units than were held, when the row may be
    /// a later booking of an action that took effect before it.
    std::optional<Date> mEarlierSaleDate;
    /// Every date the action may have, in date order; one of them holds mEffectiveDate unless
    /// mEarlierSaleDate is set, when the last one ends on or before that sale's date. They are
    /// after the previous action of the ISIN, before its next one and up to 31 December of the
    /// selected year, or up to the end of the loss-analysis view (30 January) for an action with
    /// a row after 31 December. A date with no units before the action, or after a sale of more
    /// units than were held, is in no range.
    std::vector<EffectiveDateRange> mDateRanges;
    /// Rows of different brokers on different dates: a ratio answer also says that they are one
    /// event, and SeparateEventsAnswer says they are not.
    bool mAskSameEvent{};

    bool operator==(const CorporateActionRatioQuestion&) const = default;
};

/// The range that holds aDate, or nullptr.
[[nodiscard]] const EffectiveDateRange*
findEffectiveDateRange(const CorporateActionRatioQuestion& aQuestion, Date aDate);

/// The rows of one corporate action are booked at most this many days apart: a broker may book an
/// action some days after it took effect, and the identity question never joins rows further
/// apart.
inline constexpr int kSameActionWindowDays = 10;

/// One action row of an identity question. Any broker; the question never depends on which.
struct CorporateActionIdentityRow {
    Broker mBroker{Broker::Unknown};
    std::optional<std::string> mTransactionId;
    Date mDate;
    CorporateActionType mType{};
    /// The broker's own quantity field as an exact decimal, shown read-only like in a ratio
    /// question.
    std::optional<std::string> mSourceValue;
    /// The broker's own ID of the action, when its export has one.
    std::optional<std::string> mBrokerActionId;

    bool operator==(const CorporateActionIdentityRow&) const = default;

    /// The order of the rows in the question: date, broker, transaction ID, then the rest.
    [[nodiscard]] auto sortKey() const {
        return std::tie(mDate, mBroker, mTransactionId, mType, mSourceValue, mBrokerActionId);
    }
};

/// The question data of `corporate_action_identity_required`: action rows of one ISIN that may be
/// one action or several (rows of one broker on one day, or of two brokers a few days apart that
/// the one-split question cannot ask about). The user says which rows are one action.
struct CorporateActionIdentityQuestion {
    Isin mIsin;
    std::string mName;
    /// Two or more rows, sorted by date, broker and transaction ID (sortKey).
    std::vector<CorporateActionIdentityRow> mRows;

    bool operator==(const CorporateActionIdentityQuestion&) const = default;
};

/// The question data of `corporate_action_isin_change_required`: the rows of one action in which
/// units of one ISIN left and units of another ISIN came in. The user says whether it is the same
/// issuer and the same kind of share with no cash (then the units carry on under the new ISIN with
/// the ratio and date given), or not (then it is a merger the app does not support).
struct IsinChangeQuestion {
    Isin mOldIsin;
    std::string mOldName;
    Isin mNewIsin;
    std::string mNewName;
    Date mEffectiveDate; ///< The date of the row of the old ISIN, shown pre-filled.
    /// The dates of the earliest and of the latest row of the action; the answer's date is
    /// between them, both included.
    Date mEarliestDate;
    Date mLatestDate;
    /// Every row of the action, of both ISINs; the value is the broker's quantity, negative for
    /// units that left.
    std::vector<CorporateActionSourceFacts> mSources;
    /// The units that came in over the units that left, reduced; empty when they do not give one.
    /// An answer "same issuer" must have this ratio.
    std::optional<SplitRatio> mSuggestedRatio;

    bool operator==(const IsinChangeQuestion&) const = default;
};

/// The question data of `corporate_action_stock_merger_required`: the rows of one action in which
/// shares of one company left and shares of another company came in, with or without cash. The user
/// says how it is taxed: a sale at the market value of the new shares (plus the cash), or an
/// exchange FURS allowed to defer, in which the old lots carry on under the new ISIN.
struct StockMergerQuestion {
    Isin mOldIsin;
    std::string mOldName;
    Isin mNewIsin;
    std::string mNewName;
    Units mOldUnits{}; ///< All units that left, positive.
    Units mNewUnits{}; ///< All units that came in, positive.
    /// Currency of mCash and of the market value in the answer; always set by the creator.
    Currency mCurrency{Currency::Unknown};
    /// The cash paid with the exchange, positive, in mCurrency; 0 when the rows give none.
    Money mCash{};
    /// The market value of all new units, in mCurrency, as the broker's rows give it; empty when
    /// they give none. Shown pre-filled; never used without the answer.
    std::optional<Money> mSuggestedValue;
    Date mEffectiveDate; ///< The date of the first row of the action, shown pre-filled.
    /// The dates of the earliest and of the latest row of the action; the answer's date is
    /// between them, both included.
    Date mEarliestDate;
    Date mLatestDate;
    /// Every row of the action, of both ISINs; the value is the broker's quantity, negative for
    /// units that left.
    std::vector<CorporateActionSourceFacts> mSources;

    bool operator==(const StockMergerQuestion&) const = default;
};

/// The question data of `tax_classification_required` for a trade investment whose asset class is
/// missing, not recognized or different between rows.
struct TaxClassificationQuestion {
    Isin mIsin;
    std::string mName;
    /// The class label of each row as the file gave it.
    std::vector<std::string> mClassLabels;

    bool operator==(const TaxClassificationQuestion&) const = default;
};

enum class IncomeEventKind {
    Interest,
    Dividend,
};

/// What the user can say an income payment of unknown type is. A payment is never capital gains.
enum class IncomeTreatment {
    Dividends,
    BankDepositInterest,
    BrokerCashInterest,
    BondCoupon
};

/// The question data of `tax_classification_required` for an interest or dividend payment of
/// unknown type. One question per payment: payments of one instrument can be different things.
struct IncomeClassificationQuestion {
    IncomeEventKind mEventKind{};
    std::optional<TransactionIdentity> mTransaction;
    Date mDate;
    std::string mName; ///< Blank when the file gave none.
    std::optional<Isin> mIsin;
    /// The class label of each row as the file gave it, sorted without repeats.
    std::vector<std::string> mClassLabels;
    Money mGrossAmount{};                  ///< The gross amount in mCurrency.
    Currency mCurrency{Currency::Unknown}; ///< Always set by the creator.

    bool operator==(const IncomeClassificationQuestion&) const = default;

    /// Whether the treatment can be offered: a dividend row and a coupon need an ISIN.
    [[nodiscard]] bool offers(IncomeTreatment aTreatment) const {
        const bool needsIsin =
            aTreatment == IncomeTreatment::Dividends || aTreatment == IncomeTreatment::BondCoupon;

        return !needsIsin || mIsin.has_value();
    }
};

/// The question data of `quantity_correction_required`: one sale that needs a little more units
/// than the earlier purchases left (less than 0.00000100), without proof that it is rounding.
struct QuantityCorrectionQuestion {
    Isin mIsin;
    std::string mName;
    Date mSaleDate;
    std::optional<TransactionIdentity> mSaleTransaction; ///< Broker and transaction ID of the sale.
    Units mOriginalUnits{}; ///< The units of the sale as the file gives them.
    /// The units the earlier purchases left, always above 0 and below mOriginalUnits: the
    /// proposed quantity.
    Units mOpenUnits{};
    /// EUR per unit that values the removed units: the higher of the sale price and the highest
    /// exact value per unit of the open lots.
    ExactRational mUnitValue;
    /// The EUR impact that other roundings of the ISIN have used before this sale.
    ExactRational mBudgetUsed;

    bool operator==(const QuantityCorrectionQuestion&) const = default;
};

/// One reference row of a payer, as a payer choice question offers it.
struct PayerChoiceOption {
    std::string mName;                     ///< The legal name.
    std::string mAddress;                  ///< One line.
    std::string mCountry;                  ///< Residence country, 2 uppercase letters.
    std::optional<std::string> mTaxNumber; ///< None when the row has none.
    CatalogueSource mSource;               ///< The row it came from.

    bool operator==(const PayerChoiceOption&) const = default;
};

/// The question data of `income_details_required` for a dividend payer whose reference rows
/// disagree. The user picks one row or skips. It never blocks: a skip, or no answer, gives a payer
/// without facts, like a payer that is not found.
struct PayerChoiceQuestion {
    Isin mIsin;
    std::string mName; ///< The name of the dividend payment's instrument.
    /// The disagreeing rows, sorted by name, address, country, tax number and source row.
    std::vector<PayerChoiceOption> mOptions;

    bool operator==(const PayerChoiceQuestion&) const = default;
};

/// Where a candidate country of a payer comes from.
enum class CountryOrigin {
    Export,
    Reference,
    ExportAndReference,
};

/// One country a payer country question offers.
struct PayerCountryCandidate {
    std::string mCountry; ///< 2 uppercase letters.
    CountryOrigin mOrigin{};

    bool operator==(const PayerCountryCandidate&) const = default;
};

/// The question data of `income_details_required` for the country of a payer when the sources
/// (the broker's export, the reference row in use) name different countries. The user picks one
/// candidate, types another country or skips. It never blocks: a skip, or no answer, gives rows
/// without a country.
struct PayerCountryQuestion {
    Isin mIsin;
    std::string mName; ///< The name of the income payment's instrument.
    /// The candidates, sorted by country, two or more.
    std::vector<PayerCountryCandidate> mCandidates;

    bool operator==(const PayerCountryQuestion&) const = default;
};

/// The yearly bank-deposit interest allowance in EUR, across all qualifying banks. At or below it a
/// return is not needed; above it all reportable amounts go in Doh-DHO.
inline constexpr Money kDepositInterestAllowance = 1000 * MONEY_SCALE;

/// The question data of `deposit_interest_total_required`: the imported qualifying interest of
/// the year is above 0 and at most EUR 1,000, so only the interest of the user's other banks can
/// make it filing. The user answers whether the total with that interest is above EUR 1,000.
struct DepositInterestTotalQuestion {
    int mYear{};    ///< The reporting year.
    Money mTotal{}; ///< The imported qualifying interest in EUR, exact at 4 decimals.

    bool operator==(const DepositInterestTotalQuestion&) const = default;
};

/// What the user says a bond is. A discount or zero-coupon bond has interest on a sale or maturity.
enum class BondType {
    Ordinary,             ///< Pays coupons; the price paid at issue is the nominal value.
    DiscountOrZeroCoupon, ///< Issued below its nominal value.
};

/// The question data of `income_details_required` for a bond with a sale or maturity in the
/// reporting year: the interest of a discount or zero-coupon bond arises then, so its type must be
/// known. One question per ISIN.
struct BondTypeQuestion {
    Isin mIsin;
    std::string mName;
    Units mSoldUnits{};    ///< The units sold in the year.
    Units mMaturedUnits{}; ///< The units that matured in the year (units out minus units back).
    std::optional<Date> mMaturityDate; ///< The first maturity of the year.

    bool operator==(const BondTypeQuestion&) const = default;
};

/// The question data of `income_details_required` for the treaty text of the dividends of one payer
/// country that had foreign tax in the year and has no usable text in the reference files. The
/// answer never blocks: no answer is no claim.
struct TreatyClaimQuestion {
    int mYear{};              ///< The reporting year.
    std::string mCountry;     ///< Payer country, 2 uppercase letters.
    std::vector<Isin> mIsins; ///< ISINs of the rows with foreign tax.

    bool operator==(const TreatyClaimQuestion&) const = default;
};

/// The question data of `developer_export_confirmation_required`: one of the three confirmations
/// before an unsafe Doh-KDVP for incomplete history, with the investments it would contain. The
/// steps are asked in order; a changed list asks step 1 again.
struct DeveloperExportQuestion {
    int mStep{};                                ///< 1, 2 or 3; always set by the creator.
    std::vector<FailedInvestment> mInvestments; ///< Every affected investment, sorted by ISIN.

    bool operator==(const DeveloperExportQuestion&) const = default;
};

/// The facts an answer depends on. std::monostate for a type whose processor does not define its
/// question data yet.
using QuestionData = std::variant<std::monostate,
                                  FailureResolutionQuestion,
                                  LossEligibilityQuestion,
                                  CorporateActionRatioQuestion,
                                  CorporateActionIdentityQuestion,
                                  IsinChangeQuestion,
                                  StockMergerQuestion,
                                  TaxClassificationQuestion,
                                  QuantityCorrectionQuestion,
                                  PayerChoiceQuestion,
                                  PayerCountryQuestion,
                                  DepositInterestTotalQuestion,
                                  IncomeClassificationQuestion,
                                  BondTypeQuestion,
                                  TreatyClaimQuestion,
                                  DeveloperExportQuestion>;

/// What a stage asks the user. Only mType and mData identify the question.
struct DecisionQuestion {
    RequestType mType{};
    std::vector<ReportType> mAffectedReports;
    std::vector<SourceReference> mSources;
    std::optional<Date> mTaxDate;
    std::optional<Isin> mIsin;
    QuestionData mData;
};

/// Sorts the investments by ISIN and name and their reason codes in code order without repeats,
/// the loss sales by date and transaction with their replacements by date and units, the
/// sources of a corporate action by broker and transaction ID, and the class labels of a
/// classification question, so the order in which a stage lists them never changes the question.
[[nodiscard]] QuestionData normalizedData(QuestionData aData);

/// The answer to a failure-resolution question: what to do with the failed investments.
struct FailureResolutionAnswer {
    FailureResolution mChoice{};

    bool operator==(const FailureResolutionAnswer&) const = default;
};

/// The user confirmed one step of the developer export. Cancelling is a CancelAnswer.
struct DeveloperExportConfirmAnswer {
    bool operator==(const DeveloperExportConfirmAnswer&) const = default;
};

/// The user closed the question without an answer.
struct CancelAnswer {
    bool operator==(const CancelAnswer&) const = default;
};

/// `no` to a loss question: within the window, the investment was not bought or sold anywhere
/// outside the files; open units keep
/// their loss.
struct NoOtherActivityAnswer {
    bool operator==(const NoOtherActivityAnswer&) const = default;
};

/// `yes` to a loss question: it was, so every open unit is treated as blocked by the 30-day rule
/// (the safe side).
struct OtherActivityAnswer {
    bool operator==(const OtherActivityAnswer&) const = default;
};

/// The ratio from the announcement, new shares per old shares, its effective date, and the
/// position after the action that the user saw in the preview and confirmed. The session keeps the
/// reduced numbers. For a question with mAskSameEvent it also says that the rows are one event.
struct SplitRatioAnswer {
    std::int64_t mNewShares{}; ///< New shares per `mOldShares` old shares.
    std::int64_t mOldShares{};
    /// From the announcement; it must be in one of the question's mDateRanges.
    Date mEffectiveDate;
    /// The units after the action that the user saw in the preview and confirmed.
    Units mConfirmedUnits{};

    bool operator==(const SplitRatioAnswer&) const = default;
};

/// `no` to the question whether the rows of a ratio question with mAskSameEvent are one event.
struct SeparateEventsAnswer {
    bool operator==(const SeparateEventsAnswer&) const = default;
};

/// The answer to an identity question: for each row of the question, in its order, the number of
/// the action it belongs to (1, 2, and so on). The numbers run from 1 without gaps, and the rows
/// of one action are at most kSameActionWindowDays apart. The session accepts nothing else.
struct CorporateActionGroupingAnswer {
    /// For each row of the question, the number of its action.
    std::vector<std::size_t> mActionOfRow;

    bool operator==(const CorporateActionGroupingAnswer&) const = default;
};

/// The answer to an ISIN change question. With mSameIssuer the units carry on under the new ISIN
/// from mEffectiveDate: every old unit becomes new / old units (1 / 1 when the number does not
/// change), and the lots keep their purchase dates and values. Without it the other fields are
/// not used (the session clears them to 0 and the default date), and the change is a merger of
/// two companies.
struct IsinChangeAnswer {
    bool mSameIssuer{}; ///< True when the new ISIN is the same issuer and the same kind of share.
    std::int64_t mNewShares{}; ///< New shares per `mOldShares` old shares.
    std::int64_t mOldShares{};
    Date mEffectiveDate; ///< Between mEarliestDate and mLatestDate of the question.

    bool operator==(const IsinChangeAnswer&) const = default;
};

/// How a stock merger is taxed.
enum class StockMergerTreatment {
    Taxable,  ///< A sale of the old shares at the market value of the new ones plus the cash.
    Deferred, ///< FURS decided a deferral: the new shares keep the old purchase dates and values.
};

/// The answer to a stock merger question. Taxable: the market value of all new units (in the
/// question's currency, above 0) and the date of the sale and of the purchase. Deferred: only the
/// date; the market value is not used (the session clears it to 0).
struct StockMergerAnswer {
    StockMergerTreatment mTreatment{}; ///< Always set by the creator.
    /// Market value of all new units in the question's currency; used only when taxable.
    Money mMarketValue{};
    Date mEffectiveDate; ///< Between mEarliestDate and mLatestDate of the question.

    bool operator==(const StockMergerAnswer&) const = default;
};

/// `capital_gains` to a classification question: treat the investment as shares or fund units
/// (Doh-KDVP).
struct CapitalGainsAnswer {
    bool operator==(const CapitalGainsAnswer&) const = default;
};

/// `exclude_from_supported_reports` to a classification question: leave the investment out of the
/// reports and list it in the excluded items.
struct ExcludeFromReportsAnswer {
    bool operator==(const ExcludeFromReportsAnswer&) const = default;
};

/// The sale units to use instead of the original ones, at most the open units of the question.
struct QuantityCorrectionAnswer {
    Units mCorrectedUnits{};

    bool operator==(const QuantityCorrectionAnswer&) const = default;
};

/// The answer to a payer choice question: the position of the picked row in the question's
/// options, or no position for a skip.
struct PayerChoiceAnswer {
    /// Position of the picked row in the question's options; none for a skip.
    std::optional<std::size_t> mPickedOption;

    bool operator==(const PayerChoiceAnswer&) const = default;
};

/// The answer to a payer country question: the country (2 uppercase letters, an ISO 3166-1 code;
/// a candidate or any other), or none for a skip.
struct PayerCountryAnswer {
    std::optional<std::string> mCountry; ///< The country; none for a skip.

    bool operator==(const PayerCountryAnswer&) const = default;
};

/// The answer to a deposit interest total question: whether the year's total, with the interest
/// of the user's other Slovenian and EU banks, is above EUR 1,000.
struct DepositInterestTotalAnswer {
    bool mAboveLimit{}; ///< True: make Doh-DHO from the imported interest.

    bool operator==(const DepositInterestTotalAnswer&) const = default;
};

/// The answer to an income classification question: what the payment is. The session accepts only
/// a treatment the question offers.
struct IncomeTreatmentAnswer {
    IncomeTreatment mTreatment{}; ///< Always set by the creator.

    bool operator==(const IncomeTreatmentAnswer&) const = default;
};

/// The answer to a bond type question: what the bond is.
struct BondTypeAnswer {
    BondType mType{}; ///< Always set by the creator.

    bool operator==(const BondTypeAnswer&) const = default;
};

/// The answer to a treaty claim question: the treaty text of the claim, or none for no claim. The
/// text passes isValidTreatyStatement; the session keeps it trimmed.
struct TreatyClaimAnswer {
    std::optional<std::string> mStatement; ///< The treaty text of the claim; none for no claim.

    bool operator==(const TreatyClaimAnswer&) const = default;
};

/// The longest treaty text of a claim, in characters (UTF-8 code points).
inline constexpr std::size_t kMaxTreatyStatementLength = 100;

/// The treaty text without the spaces and no-break spaces at its start and end.
[[nodiscard]] std::string_view trimmedTreatyStatement(std::string_view aText);

/// True for a text a claim may carry once trimmed (trimmedTreatyStatement): valid UTF-8, not longer
/// than kMaxTreatyStatementLength characters, not empty, without control characters, and not the
/// word true or false (any case), which the form reads as yes or no.
[[nodiscard]] bool isValidTreatyStatement(std::string_view aText);

using AnswerValue = std::variant<FailureResolutionAnswer,
                                 CancelAnswer,
                                 NoOtherActivityAnswer,
                                 OtherActivityAnswer,
                                 SplitRatioAnswer,
                                 SeparateEventsAnswer,
                                 CorporateActionGroupingAnswer,
                                 IsinChangeAnswer,
                                 StockMergerAnswer,
                                 CapitalGainsAnswer,
                                 ExcludeFromReportsAnswer,
                                 QuantityCorrectionAnswer,
                                 PayerChoiceAnswer,
                                 PayerCountryAnswer,
                                 DepositInterestTotalAnswer,
                                 IncomeTreatmentAnswer,
                                 BondTypeAnswer,
                                 TreatyClaimAnswer,
                                 DeveloperExportConfirmAnswer>;

/// What a stage hands over about an open question to the user.
struct RequestInput {
    DecisionQuestion mQuestion;
    /// Positions in `ApplicationResultInput::mProcessingDiagnostics` that it relates to.
    std::vector<std::size_t> mProcessingDiagnostics;
};

/// A failed investment as the result shows it.
struct RequestInvestment {
    Isin mIsin;
    std::string mName;
    std::vector<ApplicationDiagnosticCode> mReasonCodes;
    /// The linked diagnostics with this ISIN, in diagnostic order.
    std::vector<std::string> mDiagnosticIds;
};

/// A broker whose cash interest failed, as the result shows it.
struct RequestBroker {
    Broker mBroker{}; ///< Always set by the creator.
    std::vector<ApplicationDiagnosticCode> mReasonCodes;
    /// The linked diagnostics of this broker's cash interest, in diagnostic order.
    std::vector<std::string> mDiagnosticIds;
};

/// An open question of the result: its ID, type, affected reports, sources and question data.
struct DecisionRequest {
    /// `request-0001` and so on, assigned after the final sort.
    std::string mId;
    RequestType mType{};
    std::uint64_t mRunRevision{};
    std::vector<ReportType> mAffectedReports;
    std::vector<ApplicationSource> mSources;
    std::optional<Date> mTaxDate;
    std::optional<Isin> mIsin;
    /// The failed investments of a failure-resolution question; empty otherwise.
    std::vector<RequestInvestment> mInvestments;
    /// The failed brokers of a Doh-Obr failure question; empty for every other question.
    std::vector<RequestBroker> mBrokers;
    /// The normalized question data. With mType it is the question an answer is bound to, never
    /// mId.
    QuestionData mData;
};

/// Listed in every result so it is never applied silently. It keeps only what identifies the
/// question: sources and rows are run-local.
struct RecordedDecision {
    /// `decision-0001` and so on, in recording order; valid for this revision only.
    std::string mId;
    RequestType mType{};
    /// The normalized question data.
    QuestionData mData;
    AnswerValue mAnswer;
    bool mFromEarlierRun{}; ///< True when the answer was given in an earlier run and carried over.
    /// A stage of this calculation asked this question.
    bool mUsed{};
};

/// The category an excluded item belongs to.
enum class ExcludedCategory {
    Bond,     ///< An ordinary debt security; only its interest is taxable.
    Crypto,   ///< A crypto asset; not part of the supported reports.
    Dividend, ///< The dividends of a Slovenian payer; the company deducts the tax itself.
    Interest, ///< Kept for the contract; no stage makes it (Slovenian coupons are reported).
    Unknown,  ///< The class was missing, not recognized or conflicting, and the user left it out.
};

/// Why an item is left out.
enum class ExcludedReason {
    DebtSecurity,      ///< Debt-security sales and redemptions are no capital gain.
    CryptoNotReported, ///< Crypto is not part of Doh-KDVP.
    UserChoice,        ///< The user answered `exclude_from_supported_reports`.
    /// A Slovenian payer deducts the final tax itself, so the payments are not reported.
    SlovenianTaxSettled,
};

/// Units of an excluded bond in the selected year. Matured units are added up by sum, never by
/// order: a cancelled maturity brings units back.
struct BondExclusionFacts {
    Units mBoughtUnits{};
    Units mSoldUnits{};                ///< The units sold in the year.
    Units mMaturedUnits{};             ///< Units out minus units back.
    std::optional<Date> mMaturityDate; ///< The date of the first maturity row.

    bool operator==(const BondExclusionFacts&) const = default;
};

/// An instrument left out of the supported reports, by a tax rule or by the user. It never
/// masquerades as a processed event, and it is not an entry of a report's `excludedInvestments`.
struct ExcludedItem {
    Isin mIsin;
    std::string mName;
    ExcludedCategory mCategory{ExcludedCategory::Unknown};
    ExcludedReason mReason{ExcludedReason::UserChoice};
    /// The class labels of the rows as the files gave them, sorted; "" for a blank class.
    std::vector<std::string> mClassLabels;
    std::optional<BondExclusionFacts> mBond; ///< Only for a bond.
    std::vector<ApplicationSource> mSources;
    /// The diagnostics that explain the exclusion, in diagnostic order.
    std::vector<std::string> mDiagnosticIds;

    /// True when a tax rule leaves the item out, false when the user did.
    [[nodiscard]] bool isTaxRule() const {
        return mReason != ExcludedReason::UserChoice;
    }
};

/// An excluded item as a stage hands it over: the sources are source references and the
/// diagnostics are positions in ApplicationResultInput::mProcessingDiagnostics.
struct ExcludedItemInput {
    /// The item; its sources and diagnostics are filled in when the result is built.
    ExcludedItem mItem;
    std::vector<SourceReference> mSources;
    /// Positions of the diagnostics that explain the exclusion.
    std::vector<std::size_t> mProcessingDiagnostics;
};

/// What the report says about one ISIN with a sale in the selected year.
enum class CapitalInvestmentState {
    Listed,       ///< Its sales have rows in the filing list; no blocking error.
    Blocked,      ///< A blocking capital error of the ISIN keeps it out of the list.
    Excluded,     ///< The user left it out of the capital report.
    LongHeldOnly, ///< Only units past the holding period; nothing to list.
};

/// One sale of an investment: its tax date and where it came from.
struct CapitalSaleFacts {
    Date mDate;
    ApplicationSource mSource;
};

/// An ISIN with a sale in the selected year, as the result shows it. In ISIN order.
struct CapitalInvestment {
    Isin mIsin;
    std::string mName;
    CapitalInvestmentState mState{}; ///< Always set by the creator (the result builder).
    /// Blocked: the codes of the blocking capital errors of the ISIN, in diagnostic order, each
    /// once. Excluded: the reason codes of the exclusion. Empty otherwise.
    std::vector<ApplicationDiagnosticCode> mReasonCodes;
    std::size_t mListedSales{};
    Units mListedUnits{};
    /// The listed units whose loss the 30-day rule blocks (F10 false).
    Units mBlockedLossUnits{};
    /// The sales of the year of the ISIN, in ledger order, each once.
    std::vector<CapitalSaleFacts> mSales;
};

/// A sale of the year of which units are past the holding period: tax free, no row.
struct LongHeldSale {
    Isin mIsin;
    std::string mName;
    Date mSaleDate;
    Units mUnits{}; ///< The units of the sale that are past the holding period.

    bool operator==(const LongHeldSale&) const = default;
};

/// What kind of payment an income row is.
enum class IncomeRowKind {
    Unknown, ///< Never in a result: the stage that makes a row always sets its kind.
    Dividend,
    DepositInterest,
    BrokerCashInterest,
    BondCoupon,
};

/// How a row's treaty claim is made.
enum class TreatyClaimKind {
    None,
    ReferenceText,
    UserText,
};

/// One row of an income form, as facts for the user: where the payer data came from, the foreign
/// tax, the treaty claim and whether evidence is to be attached in eDavki.
struct IncomeRowFacts {
    IncomeRowKind mKind{IncomeRowKind::Unknown};
    std::optional<Isin> mIsin;
    /// The broker that holds the cash; only for broker cash interest.
    std::optional<Broker> mBroker;
    std::optional<Date> mDate; ///< None for a Doh-DHO row, which sums several payments.
    Money mGross{};            ///< EUR.
    Money mForeignTax{};       ///< EUR; 0 is no tax paid.
    bool mTaxBlankInExport{};  ///< True when the export had no tax, so `mForeignTax` is 0.
    std::optional<std::string> mPayerName;
    /// Residence country of the payer, 2 uppercase letters, when known.
    std::optional<std::string> mPayerCountry;
    std::optional<CatalogueSource> mPayerRow;
    TreatyClaimKind mTreaty{TreatyClaimKind::None};
    std::optional<CatalogueSource> mTreatyRow; ///< Only for a reference text.
    /// The user attaches evidence in eDavki: a foreign tax above 0 or a treaty claim.
    bool mEvidenceRequired{};

    bool operator==(const IncomeRowFacts&) const = default;
};

/// The rows of one income form and their totals in EUR. Informational: the XML is the truth.
struct IncomeSummary {
    Money mGross{};      ///< The gross total in EUR.
    Money mForeignTax{}; ///< The foreign tax total in EUR.
    std::vector<IncomeRowFacts> mRows;

    bool operator==(const IncomeSummary&) const = default;
};

/// The imported qualifying bank-deposit interest of the year against the allowance.
struct DepositInterestSummary {
    Money mImportedQualifying{};                 ///< The imported qualifying interest in EUR.
    Money mAllowance{kDepositInterestAllowance}; ///< The allowance in EUR.
    /// The form holds only the imported interest: the user adds the other banks' interest.
    bool mAddOtherBanks{};

    bool operator==(const DepositInterestSummary&) const = default;
};

/// The amounts of one original currency in a summary: how many and their sum.
struct CurrencyTotal {
    Currency mCurrency{Currency::Unknown};
    std::size_t mCount{};        ///< How many amounts were added.
    std::optional<Money> mTotal; ///< The sum.

    bool operator==(const CurrencyTotal&) const = default;
};

/// The fees of one broker in the selected year, by original currency in currency code order.
struct BrokerFees {
    Broker mBroker{Broker::Unknown};
    std::vector<CurrencyTotal> mByCurrency; ///< By currency code.
    std::optional<Money> mEurTotal;         ///< The EUR sum.
    std::size_t mBrokerRateCount{};         ///< The fees converted with their own broker rate.

    bool operator==(const BrokerFees&) const = default;
};

/// The informational fee summary of the selected year. It never changes a form value.
struct FeeSummary {
    std::vector<BrokerFees> mBrokers;
    std::optional<Money> mEurTotal; ///< The EUR sum of all brokers.

    bool operator==(const FeeSummary&) const = default;
};

/// The benefits of one broker and type in the selected year, by original currency.
struct BrokerBenefits {
    Broker mBroker{Broker::Unknown};
    BenefitType mType{};
    std::vector<CurrencyTotal> mByCurrency;
    std::optional<Money> mEurTotal; ///< The EUR sum.

    bool operator==(const BrokerBenefits&) const = default;
};

/// The informational benefit summary of the selected year. It never changes a form value.
struct BenefitSummary {
    std::vector<BrokerBenefits> mBrokers; ///< By broker, then benefit type, in enum order.
    std::optional<Money> mEurTotal;       ///< None without a benefit or when a row has none.

    bool operator==(const BenefitSummary&) const = default;
};

/// The approximate tax of one form. It is information only and never changes a form value.
struct FormTaxEstimate {
    ReportType mForm{}; ///< Always set by the creator.
    /// The tax in EUR, rounded to cents (a multiple of 100 at 4 decimals); none when incomplete.
    std::optional<Money> mTax;
    /// The tax is above 0 and at most EUR 10: FURS does not assess it, and it counts 0 in the
    /// total.
    bool mNotAssessed{};
    /// There is no amount: the form is not complete, or its sum does not fit.
    bool mIncomplete{};

    bool operator==(const FormTaxEstimate&) const = default;
};

/// The approximate tax to pay for the selected year, per form and in total.
struct TaxEstimate {
    /// False for a year without confirmed rates when a form has data; then there are no forms and
    /// no total.
    bool mYearSupported{};
    /// The forms with data, in report order. A form without data is left out.
    std::vector<FormTaxEstimate> mForms;
    Money mTotal{};       ///< The sum of the assessed amounts of the forms; 0 for none.
    bool mTotalPartial{}; ///< A form is incomplete, so the total is a lower limit.

    bool operator==(const TaxEstimate&) const = default;
};

/// How a sale's quantity was corrected.
enum class CorrectionKind {
    RoundingEvidence, ///< The discarded source digits prove a rounding difference.
    UserConfirmed,    ///< The user confirmed the quantity.
};

/// A sale reduced to units the files can cover. The original event stays in the files.
struct AppliedCorrection {
    Isin mIsin;
    Date mSaleDate;
    ApplicationSource mSaleSource;
    Units mOriginalUnits{}; ///< The units of the sale in the file.
    Units mCorrectedUnits{};
    CorrectionKind mKind{}; ///< Always set by the creator.
    ExactRational mImpact;  ///< EUR value of the removed units, above 0.
};

/// The cumulative absolute EUR impact of the quantity roundings of one ISIN (corrections and
/// corporate-action rounding), always below EUR 0.01.
struct ReconciliationImpact {
    Isin mIsin;
    ExactRational mImpact; ///< The cumulative absolute EUR impact.
};

/// A reference file of the run and where it came from.
struct ReferenceFileSource {
    std::string mFile; ///< `payers.csv`, `relief_statements.csv`, `broker_payers.csv`.
    CatalogueOrigin mOrigin{};
    std::string mUpstreamRevision; ///< Of the built-in payers file; empty otherwise.

    bool operator==(const ReferenceFileSource&) const = default;
};

/// An ECB rate file of the run and where it came from.
struct RateFileSource {
    std::string mFile; ///< The file name, without a path.
    int mYear{};
    OfficialRateOrigin mOrigin{};
    bool mReplacesBuiltIn{}; ///< True when it replaces the built-in rates of its year.

    bool operator==(const RateFileSource&) const = default;
};

/// Where the reference data and the exchange rates of the run came from.
struct ApplicationDataSources {
    std::vector<ReferenceFileSource> mReferenceFiles; ///< Payers, relief statements, broker payers.
    std::vector<RateFileSource> mRateFiles;           ///< In the order of the loaded files.

    bool operator==(const ApplicationDataSources&) const = default;
};

/// An investment as a stage hands it over; the sources are source references. The state and the
/// reason codes are derived from the diagnostics and the exclusions when the result is built.
struct CapitalInvestmentInput {
    Isin mIsin;
    std::string mName;
    bool mListed{};
    std::size_t mListedSales{};
    Units mListedUnits{};
    Units mBlockedLossUnits{}; ///< The listed units whose loss the 30-day rule blocks.
    std::vector<std::pair<Date, SourceReference>> mSales;
};

/// A quantity correction as a stage hands it over.
struct AppliedCorrectionInput {
    Isin mIsin;
    Date mSaleDate;
    SourceReference mSaleSource;
    Units mOriginalUnits{}; ///< The units of the sale in the file.
    Units mCorrectedUnits{};
    CorrectionKind mKind{};
    ExactRational mImpact; ///< EUR value of the removed units, above 0.
};

/// What the report stage produced for one form, before the status is derived.
struct ReportInput {
    /// The generated XML document, when the report stage produced one.
    std::optional<std::string> mXml;
    /// The reason when the form has no rows and no XML.
    std::optional<NoDataReason> mNoDataReason;
    /// What the user chose for the failed investments of this form, when a stage asked.
    std::optional<FailureResolution> mFailureResolution;
    /// The investments left out of this form, only with ExcludeFailedInstruments.
    std::vector<FailedInvestment> mExcludedInvestments;
    /// The brokers whose cash interest is left out of this form, only with
    /// ExcludeFailedInstruments.
    std::vector<FailedBroker> mExcludedBrokers;
    /// The investments of an unsafe developer export, only with DeveloperExport once the three
    /// confirmations are given.
    std::vector<FailedInvestment> mUnsafeInvestments;
    /// The rows and totals of an income form; none for Doh-KDVP.
    std::optional<IncomeSummary> mIncome;
};

/// The outcome of one report: status, linked diagnostics and requests, XML and what was left out.
struct ReportResult {
    ReportStatus mStatus{ReportStatus::NoData};
    std::vector<std::string> mDiagnosticIds;
    std::vector<std::string> mRequestIds;
    /// Present only for Generated. The builder moves it in from ReportInput; read it by reference.
    std::optional<std::string> mXml;
    /// Present only for NoData, and only when the report stage gave a reason.
    std::optional<NoDataReason> mNoDataReason;
    /// Present only after the user answered the failure question of this form.
    std::optional<FailureResolution> mFailureResolution;
    /// The investments left out of this form, by ISIN and name, each with the IDs of the
    /// diagnostics that the exclusion resolved. Empty unless mFailureResolution is
    /// ExcludeFailedInstruments.
    std::vector<RequestInvestment> mExcludedInvestments;
    /// The brokers whose cash interest is left out of this form, each with the IDs of the
    /// diagnostics that the exclusion resolved. Empty unless mFailureResolution is
    /// ExcludeFailedInstruments.
    std::vector<RequestBroker> mExcludedBrokers;
    /// True when the XML is a developer export of incomplete history (Generated only).
    bool mUnsafe{};
    /// The investments of the developer export, by ISIN and name, each with the IDs of the
    /// `incomplete_history` diagnostics that it made non-blocking. Empty unless mFailureResolution
    /// is DeveloperExport.
    std::vector<RequestInvestment> mUnsafeInvestments;
    /// The rows and totals of an income form; none for Doh-KDVP.
    std::optional<IncomeSummary> mIncome;
};

/// All results of one run, in the fixed report order of ReportType.
struct ApplicationResult {
    OverallStatus mStatus{OverallStatus::Success};
    /// Every request carries the same number.
    std::uint64_t mRunRevision{};
    std::vector<ApplicationDiagnostic> mDiagnostics;
    std::vector<DecisionRequest> mRequests;
    std::array<ReportResult, 4> mReports;     ///< The reports, indexed by `ReportType`.
    std::vector<RecordedDecision> mDecisions; ///< Builder leaves mDecisions empty.
    std::vector<ExcludedItem> mExcludedItems; ///< Sorted by ISIN.
    /// The ISINs with a sale in the selected year, by ISIN.
    std::vector<CapitalInvestment> mCapitalInvestments;
    /// Units past the holding period, in ledger order.
    std::vector<LongHeldSale> mLongHeld;
    /// The official rates that converted an amount, by date, then currency code.
    std::vector<UsedOfficialRate> mUsedRates;
    /// Only when the year has qualifying bank-deposit interest from which the total is known.
    std::optional<DepositInterestSummary> mDepositInterest;
    /// The fees of the selected year; information only.
    FeeSummary mFees;
    /// The benefits of the selected year; information only.
    BenefitSummary mBenefits;
    /// The approximate tax to pay; information only.
    TaxEstimate mTaxEstimate;
    /// The applied quantity corrections, by ISIN and ledger order.
    std::vector<AppliedCorrection> mCorrections;
    /// The ISINs with a rounding impact above 0, by ISIN.
    std::vector<ReconciliationImpact> mReconciliation;
    ApplicationDataSources mDataSources;

    /// The result of one report.
    [[nodiscard]] const ReportResult& report(ReportType aType) const {
        return mReports[static_cast<std::size_t>(aType)];
    }
};

/// What the stages hand to `ApplicationResultBuilder` to build the result.
struct ApplicationResultInput {
    /// Selects the form of Trade Republic interest: before 6 December 2023 it is Doh-Obr income.
    int mReportingYear{};
    std::uint64_t mRunRevision{1};
    /// Parser and merger diagnostics, as the merger returns them.
    std::vector<StatementMergeDiagnostic> mMergeDiagnostics;
    std::vector<ProcessingDiagnostic> mProcessingDiagnostics;
    std::vector<RequestInput> mRequests;
    /// Positions in mProcessingDiagnostics of the errors that an exclusion resolved. They stay
    /// errors but no longer block.
    std::vector<std::size_t> mResolvedDiagnostics;
    /// Positions in mMergeDiagnostics of the class errors that the classification stage took
    /// over. They stay errors but no longer block; the classification stage gives its own.
    std::vector<std::size_t> mResolvedMergeDiagnostics;
    std::vector<ExcludedItemInput> mExcludedItems;
    /// The ISINs with a sale in the selected year, in any order; the builder sorts them by ISIN.
    /// Each investment's sales are in ledger order.
    std::vector<CapitalInvestmentInput> mCapitalInvestments;
    std::vector<LongHeldSale> mLongHeld;
    std::vector<UsedOfficialRate> mUsedRates;
    std::optional<DepositInterestSummary> mDepositInterest;
    FeeSummary mFees;         ///< The fee summary; information only.
    BenefitSummary mBenefits; ///< The benefit summary; information only.
    /// The amounts of the forms the stages built; the builder adds the statuses and the total.
    TaxEstimate mTaxEstimate;
    std::vector<AppliedCorrectionInput> mCorrections;
    std::vector<ReconciliationImpact> mReconciliation; ///< The rounding impact by ISIN.
    ApplicationDataSources mDataSources;
    /// Indexed by ReportType.
    std::array<ReportInput, 4> mReports;
};

/// Builds an `ApplicationResult` from the output of all stages.
class ApplicationResultBuilder final {
  public:
    /// Combines the diagnostics of every stage into the application result.
    ///
    /// Each diagnostic gets its report scope, a blocking flag, sorted safe sources, and an ID.
    /// Parser diagnostics keep their code,
    /// severity, key, parameters and message. A report is Failed when a blocking diagnostic
    /// affects it that no open request of that report resolves. XML is kept only for
    /// Generated. An open payer choice question is listed with its form but does not make it
    /// `needs_input`. Throws std::invalid_argument when a question has the question data of another
    /// type, a failure-resolution question has no investment, a loss question has no sale or
    /// a sale without open units, a ratio question has no source, no open units or a date
    /// range that does not contain its effective date, or a payer choice question has no ISIN or
    /// fewer than two rows.
    [[nodiscard]] static ApplicationResult build(ApplicationResultInput&& aInput);
};

/// True when a parse or merge error of aInput affects aReport. Such an error belongs to a file or
/// a row, not to one investment, so leaving an investment out cannot resolve it.
[[nodiscard]] bool hasSourceError(const ApplicationResultInput& aInput, ReportType aReport);

/// Appends the diagnostics and requests of one stage. The requests' diagnostic indices count from
/// the stage's first diagnostic and are shifted to the numbering of aInput.
void appendStageOutput(ApplicationResultInput& aInput,
                       std::vector<ProcessingDiagnostic>&& aDiagnostics,
                       std::vector<RequestInput>&& aRequests);

} // namespace taxbroker
