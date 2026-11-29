#pragma once

#include <chrono>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace taxbroker {

/// Opens a file in the default browser; true when that could be started. The tests pass their own.
using BrowserOpener = std::function<bool(const std::filesystem::path&)>;

/// Starts the program of this system that opens the file in the browser: `xdg-open` on Linux,
/// `/usr/bin/open` on macOS, the shell's "open" verb on Windows. True when the program started;
/// it may still fail later (no desktop), so the caller also prints the link. The file path is the
/// only argument; the browser link (with its token) is never passed.
[[nodiscard]] bool openInBrowser(const std::filesystem::path& aFile);

#if !defined(_WIN32)
/// Starts `aProgram` with `aFile` as its only argument, no standard streams and, on macOS, no
/// other open file of the server (`POSIX_SPAWN_CLOEXEC_DEFAULT`). For the tests; the openers use it
/// too. True when the program started.
[[nodiscard]] bool openWithProgram(const std::filesystem::path& aProgram,
                                   const std::filesystem::path& aFile);

/// Starts `aProgram` (a path) with the arguments, no standard streams, like `openWithProgram`.
/// True when the program started; a thread reaps it when it ends.
[[nodiscard]] bool spawnProgram(const std::filesystem::path& aProgram,
                                const std::vector<std::string>& aArguments);

/// Starts `aProgram` and waits at most `aLimit` for it to end; true only when it ended by itself
/// with exit code 0. A program still running after the limit is left to its reaping thread.
[[nodiscard]] bool runProgramAndWait(const std::filesystem::path& aProgram,
                                     const std::vector<std::string>& aArguments,
                                     std::chrono::milliseconds aLimit);
#endif

#if defined(__linux__)
/// Runs a program (a path) and returns its standard output, or nothing when it did not start,
/// failed, ended after `aLimit` (it is killed) or wrote more than `aMaxBytes`.
[[nodiscard]] std::optional<std::string>
runProgramForOutput(const std::filesystem::path& aProgram,
                    const std::vector<std::string>& aArguments,
                    std::chrono::milliseconds aLimit,
                    std::size_t aMaxBytes);
#endif

} // namespace taxbroker
