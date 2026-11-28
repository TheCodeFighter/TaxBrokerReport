#pragma once

#include "taxbroker/state_folder.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace taxbroker {

/// The page that tells a user who started the program without a terminal that it did not start:
/// fixed HTML without script, Slovenian first and then English. It holds the error line
/// (HTML-escaped), the version, what to do and the ways to report it. The log location text
/// (`logLocationText`, with `~/` for the home folder, no user name) is escaped into it; when it is
/// empty the page names `taxbroker.log` only.
[[nodiscard]] std::string makeStartFailurePage(std::string_view aError,
                                               std::string_view aVersion,
                                               std::string_view aLogLocation);

/// The folders the page is tried in, in order. Linux: the runtime folder first, then the state
/// folder; Windows and macOS: the state folder only (the runtime folder is ignored). A missing
/// folder is left out.
[[nodiscard]] std::vector<std::filesystem::path>
pageFoldersFor(const std::optional<std::filesystem::path>& aRuntime,
               const std::optional<std::filesystem::path>& aState);

/// Writes the page as `start_failed.html` readable by the user only: on Linux in
/// `$XDG_RUNTIME_DIR/taxbroker/` for an absolute `XDG_RUNTIME_DIR`, else in the state folder; on
/// Windows and macOS in the state folder.
/// Returns its path, or nothing when no folder can be made or the file cannot be written (a
/// symbolic link at its place is refused).
[[nodiscard]] std::optional<std::filesystem::path>
writeStartFailurePage(const EnvLookup& aEnv, std::string_view aError, std::string_view aVersion);

/// Deletes an old `start_failed.html` from the same folder; nothing happens when there is none.
void removeStartFailurePage(const EnvLookup& aEnv);

} // namespace taxbroker
