#pragma once

#include <filesystem>
#include <functional>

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
#endif

} // namespace taxbroker
