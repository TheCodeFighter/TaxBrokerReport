#pragma once

#include "taxbroker/application_result.hpp"
#include "taxbroker/diagnostic_messages.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace taxbroker {

class DecisionSession;

/// The answers a calculation may use. A stage looks up its own question.
class RunDecisions final {
  public:
    /// The answer to a question with the same type and question data, or nullptr. Marks the
    /// answer as used in this calculation.
    [[nodiscard]] const AnswerValue* find(const DecisionQuestion& aQuestion);

  private:
    friend class DecisionSession;

    /// Only what identifies the question; its sources are run-local and not kept.
    struct Entry {
        RequestType mType{};
        QuestionData mData;
        AnswerValue mAnswer;
        bool mFromEarlierRun{};
        bool mUsed{};
    };

    /// In recording order.
    std::vector<Entry> mEntries;
};

/// One complete calculation of a run from its full input. It must not keep state between calls.
using RunCalculation = std::function<ApplicationResultInput(RunDecisions&)>;

enum class AnswerRejection {
    StaleRevision,
    UnknownRequest,
    DuplicateAnswer,
    AnswerDoesNotFit,
    UnknownDecision,
    RatioNotPositive,
    RatioUnchanged,
    RatioOutOfRange,
    EffectiveDateOutOfRange,
    EffectiveDateWithoutUnits, ///< A ratio answer dated between two ranges of the question.
    PreviewMismatch,           ///< A ratio answer whose position differs from its ratio preview.
    /// A ratio answer after which a later sale, before the next action or 31 December, needs
    /// more units than are held.
    LaterSaleTooLarge,
    CorrectionNotPositive,    ///< A quantity answer that is 0 or below.
    CorrectionAboveOpenUnits, ///< A quantity answer above the open units of the question.
    CorrectionTooLarge,       ///< A quantity answer 0.00000100 units or more below the sale.
    CorrectionOverBudget,     ///< A quantity answer whose impact reaches EUR 0.01.
    GroupingIncomplete,       ///< A grouping answer without one valid number per row.
    GroupingWindow,           ///< A grouping answer with rows of one action over 10 days apart.
    IsinChangeRatioMismatch,  ///< An ISIN change answer whose ratio differs from its rows' units.
    MarketValueNotPositive,   ///< A taxable stock merger answer whose market value is 0 or below.
};

/// One answer or deletion that a call refused, with the reason.
struct RejectedAnswer {
    /// Position of the answer or of the deleted decision ID in the call.
    std::size_t mIndex{};
    AnswerRejection mReason{};
    /// English sentence for logs and the CLI.
    std::string mMessage;
    MessageKey mMessageKey{};
    std::vector<MessageParam> mMessageParams;
};

/// One answer to an open request, given for one revision of the result.
struct DecisionAnswer {
    std::string mRequestId;
    std::uint64_t mRunRevision{}; ///< The revision of the result the answer was given for.
    AnswerValue mValue;           ///< The answer; its type must fit the request.
};

/// It writes nothing to disk.
///
/// The session changes only after a calculation succeeds. If the calculation or the result
/// builder throws, the exception passes on and the session stays as it was: the answers given or
/// deleted in that call are dropped, every other recorded answer stays, and the result and its
/// revision are the previous ones.
class DecisionSession final {
  public:
    /// Starts a run with new input. The recorded answers stay and are marked as from an earlier
    /// run.
    const ApplicationResult& start(RunCalculation aCalculation);

    /// The result of the last calculation that succeeded.
    [[nodiscard]] const ApplicationResult& result() const {
        return mResult;
    }

    /// Records the answers and recalculates; the revision goes up by 1. Every answer must name an
    /// open request of the current revision, once, with an answer that fits its type; a request
    /// without question data cannot be answered. A ratio answer needs two positive, different
    /// numbers, an effective date within one of the question's ranges, the position after the
    /// action that its preview for that date gives, and enough units after it for the later
    /// sales of its range; it is recorded reduced (20 / 10 as 2 / 1). A quantity answer needs
    /// units above 0, at most the open units, less than 0.00000100 below the sale and within the
    /// EUR 0.01 budget. If one answer does not fit, the whole call is rejected and nothing
    /// changes. No answers change nothing.
    [[nodiscard]] std::vector<RejectedAnswer> answer(std::vector<DecisionAnswer> aAnswers);

    /// Deletes the named recorded answers (IDs of the current result) and recalculates; the
    /// revision goes up by 1. All or nothing, like answer().
    [[nodiscard]] std::vector<RejectedAnswer>
    deleteAnswers(const std::vector<std::string>& aDecisionIds, std::uint64_t aRunRevision);

    /// Deletes every recorded answer and recalculates. Without recorded answers nothing changes.
    [[nodiscard]] std::vector<RejectedAnswer> deleteAllAnswers(std::uint64_t aRunRevision);

  private:
    /// One calculation with aDecisions, as the next revision.
    [[nodiscard]] ApplicationResult calculate(const RunCalculation& aCalculation,
                                              RunDecisions& aDecisions) const;

    /// Keeps the answers and the result of a calculation that succeeded.
    void commit(RunDecisions&& aDecisions, ApplicationResult&& aResult);

    RunCalculation mCalculation;
    RunDecisions mDecisions;
    std::uint64_t mLastRevision{};
    ApplicationResult mResult;
};

} // namespace taxbroker
