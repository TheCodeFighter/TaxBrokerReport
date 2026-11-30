#pragma once

#include "processors/fifo_matcher.hpp"
#include "processors/quantity_reconciliation.hpp"
#include "taxbroker/application_result.hpp"
#include "taxbroker/decision_session.hpp"

#include <optional>
#include <string>
#include <vector>

namespace taxbroker {

/// Split rows of one ISIN from different brokers at most this many days apart may be one split
/// booked on different dates: the question asks whether they are, or the identity question asks
/// which rows are one action. The rows of one action are never further apart.
inline constexpr int kDifferentDatesWindowDays = kBrokerDateMarginDays;
static_assert(kDifferentDatesWindowDays == kSameActionWindowDays);

enum class CorporateActionState {
    Applied,
    RatioConfirmed,
    WaitingForRatio,
    WaitingForEarlierAction,
    Cancelled,
    /// The rows may be one action or several (one broker twice on a day, or several brokers a few
    /// days apart) and the identity question is open.
    WaitingForIdentity,
    /// The user grouped the rows into actions that start on the same day, so their order is
    /// unknown.
    SameDayOrderAmbiguous,
    /// A merger, which the app does not support.
    Unsupported,
    /// No open units just before the action, so there is nothing to ask about.
    NoPosition,
    /// The open units just before the action do not fit Units, so no question can be asked.
    NumericFailure,
};

/// One economic action: every action row of one ISIN on one date (one per broker and account), the
/// rows of two brokers on two dates at most kDifferentDatesWindowDays apart, or the rows the user
/// grouped as one action. A state of WaitingForIdentity holds all rows of the open question.
struct ResolvedCorporateAction {
    Isin mIsin;
    std::string mName;
    /// The date of the broker's rows (the first row's date for rows on two dates).
    Date mEffectiveDate;
    std::vector<StatementEventReference> mEvents;
    CorporateActionState mState{CorporateActionState::WaitingForRatio};
    /// Set only for Applied and RatioConfirmed. Supplied by the user, never by the broker.
    std::optional<SplitRatio> mRatio;
    std::optional<Date> mConfirmedDate;

    bool operator==(const ResolvedCorporateAction&) const = default;
};

struct CorporateActionResult {
    std::vector<ResolvedCorporateAction> mActions;
    std::vector<ProcessingDiagnostic> mDiagnostics;
    std::vector<RequestInput> mRequests;
};

class CorporateActionResolver final {
  public:
    /// The corporate actions of each ISIN with a sale in the selected year whose class may reach
    /// Doh-KDVP: applied ones with a user-ratio warning, the first one the pool stopped at (or a
    /// January split row a loss window needs) with its ratio question, and the others waiting or
    /// with their error. The grouping and date rules are in
    /// docs/developer/architecture/architecture.md and fifo.md.
    [[nodiscard]] static CorporateActionResult
    resolve(const MergedStatement& aStatement,
            const ReportingYearLedger& aLedger,
            const FifoMatchingResult& aFifo,
            const std::vector<ConfirmedCorporateAction>& aConfirmedActions,
            RunDecisions& aDecisions);
};

/// The FIFO pools with their corporate actions and quantity corrections applied, and the results
/// of the corporate-action and quantity stages.
struct CapitalPools {
    FifoMatchingResult mFifo;
    CorporateActionResult mActions;
    QuantityReconciliationResult mQuantities;
    /// The loss rule, the report builder and the gates must read this one, not the original.
    std::optional<MergedStatement> mCorrectedStatement;

    /// The statement the stages after the pools must use: the corrected one, or aOriginal.
    [[nodiscard]] const MergedStatement& statement(const MergedStatement& aOriginal) const {
        return mCorrectedStatement ? *mCorrectedStatement : aOriginal;
    }
};

/// Matches the FIFO pools, resolves their corporate actions and reconciles tiny quantity
/// shortages until no new answer or correction is found: each confirmed action is applied, the
/// pool continues, and the next action of the ISIN is asked with the position after the earlier
/// one; a sale with a tiny shortage is corrected and the pool continues. The CLI and the debug
/// tools use this: one FifoMatcher and one CorporateActionResolver call would leave a confirmed
/// action unapplied.
[[nodiscard]] CapitalPools matchCapitalPools(const MergedStatement& aStatement,
                                             const ReportingYearLedger& aLedger,
                                             RunDecisions& aDecisions);

} // namespace taxbroker
