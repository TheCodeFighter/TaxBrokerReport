#pragma once

#include "taxbroker/application_request.hpp"
#include "taxbroker/application_result.hpp"
#include "taxbroker/decision_session.hpp"
#include "taxbroker/diagnostics.hpp"
#include "taxbroker/reference_catalogue.hpp"
#include "taxbroker/state_folder.hpp"

#include <cstddef>
#include <memory>
#include <optional>
#include <variant>
#include <vector>

namespace taxbroker {

/// The first error of a supplied ECB rate file. A broken file fails the run before any
/// calculation, because a gap would otherwise show up as a missing rate.
struct RateFileFault {
    ParseDiagnostic mDiagnostic; ///< The error, with the file name only.
};

/// A supplied file that makes the run impossible: a rate file or a reference file that is not
/// valid. No result exists for it.
using ApplicationInputFault = std::variant<RateFileFault, ReferenceFileFault>;

/// The default most files parsed at the same time: 4 on Windows, where four large files were
/// measured about 16% faster on the pool, and 1 (one file at a time) on Linux and macOS, where
/// the pool was slower or not faster by at least 10% in every round
/// (docs/developer/development/development.md).
#if defined(_WIN32)
inline constexpr std::size_t kDefaultParseWorkerLimit = 4;
#else
inline constexpr std::size_t kDefaultParseWorkerLimit = 1;
#endif

/// What a run is started with besides the request.
struct ApplicationRunOptions {
    /// The most files parsed at the same time; 1 (and 0) parse one file at a time on the calling
    /// thread.
    std::size_t mParseWorkerLimit{kDefaultParseWorkerLimit};
    /// The order in which the files are taken for parsing, by position in the request; empty
    /// takes them in request order. Tests use it to change the order the parsers finish in; the
    /// results stay in request order. Any other value than every position once is an
    /// `std::invalid_argument`.
    std::vector<std::size_t> mParseStartOrder;
};

/// The highest `TBR_PARSE_WORKERS` accepted.
inline constexpr std::size_t kMaxParseWorkerLimit = 16;

/// The options of a run from the environment: `TBR_PARSE_WORKERS`, a whole number from 1 to 16
/// (digits only), sets the worker limit. Not set or empty keeps the default; any other value keeps
/// the default and logs one warning that names the variable, never the value.
[[nodiscard]] ApplicationRunOptions runOptionsFromEnvironment(const EnvLookup& aEnv);

/// One run of the application service: loads the supplied files, parses, merges, prepares the year
/// and calculates every report in a decision session, in a fixed order; only the parsers run at the
/// same time. It is the public entry point; the stages behind it are not part of the API.
class ApplicationRun final {
  public:
    /// Starts a run. A supplied file that is not valid gives a fault and no run.
    [[nodiscard]] static std::variant<ApplicationInputFault, ApplicationRun>
    start(ApplicationRequest aRequest);

    /// As above, with the options of the run.
    [[nodiscard]] static std::variant<ApplicationInputFault, ApplicationRun>
    start(ApplicationRequest aRequest, const ApplicationRunOptions& aOptions);

    /// A new run with new input. The recorded answers stay and are marked as from an earlier run,
    /// and an answer given for the revision before it is stale. A supplied file that is not valid
    /// gives the fault and the run stays as it was; an empty optional means success.
    [[nodiscard]] std::optional<ApplicationInputFault> restart(ApplicationRequest aRequest);

    /// As above, with the options of the new run.
    [[nodiscard]] std::optional<ApplicationInputFault>
    restart(ApplicationRequest aRequest, const ApplicationRunOptions& aOptions);

    ApplicationRun(const ApplicationRun&) = delete;
    ApplicationRun& operator=(const ApplicationRun&) = delete;
    /// Moves a run; the run it was moved from must not be used afterwards.
    ApplicationRun(ApplicationRun&&) noexcept;
    /// Moves a run into this one; the run it was moved from must not be used afterwards.
    ApplicationRun& operator=(ApplicationRun&&) noexcept;
    ~ApplicationRun();

    /// The request of the current run; a successful restart ends the life of an earlier reference.
    [[nodiscard]] const ApplicationRequest& request() const;

    /// The result of the last calculation that succeeded.
    [[nodiscard]] const ApplicationResult& result() const;

    /// Answers and deletions recalculate through it.
    [[nodiscard]] DecisionSession& session();

  private:
    /// The data of the current run and its decision session; defined in the source file.
    struct Impl;

    explicit ApplicationRun(std::unique_ptr<Impl> aImpl);

    std::unique_ptr<Impl> mImpl;
};

} // namespace taxbroker
