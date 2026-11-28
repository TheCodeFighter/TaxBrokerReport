#pragma once

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace taxbroker {

/// Looks up an environment variable. The tests pass a map instead of the real environment.
using EnvLookup = std::function<std::optional<std::string>(std::string_view)>;

/// The lookup of the real process environment (`readEnvironment`, UTF-8 text).
[[nodiscard]] EnvLookup systemEnvironment();

/// The value of a variable when it is an absolute path; a relative or missing value is ignored.
[[nodiscard]] std::optional<std::filesystem::path> absoluteEnvironmentPath(const EnvLookup& aEnv,
                                                                           std::string_view aName);

/// The Linux state folder: `$XDG_STATE_HOME/taxbroker` when that is an absolute path, else
/// `$HOME/.local/state/taxbroker`. Throws `std::runtime_error` when `HOME` is not absolute.
[[nodiscard]] std::filesystem::path linuxStateFolder(const EnvLookup& aEnv);

/// The macOS folder of the program under the user's home: `Library/Application Support/
/// TaxBrokerReport`. A join only.
[[nodiscard]] std::filesystem::path macosAppFolder(const std::filesystem::path& aHome);

/// The Windows folder of the program under the local application data folder: `TaxBrokerReport`.
/// A join only.
[[nodiscard]] std::filesystem::path windowsAppFolder(const std::filesystem::path& aLocalAppData);

/// The per-user folder of the log, the launch file, the start-failure page and the profile, by
/// platform.
[[nodiscard]] std::filesystem::path stateFolder(const EnvLookup& aEnv);

/// The file path written as `~/...` when it is under an absolute `HOME` that is not the root
/// folder, else nothing. The text never holds the user's name.
[[nodiscard]] std::optional<std::string> homeRelativeText(const std::filesystem::path& aFile,
                                                          const EnvLookup& aEnv);

/// The text of the log file location for the "start failed" page, with the home folder written as
/// `~/`: `~/.local/state/taxbroker/taxbroker.log` on Linux (or the `~/` form of an absolute
/// `XDG_STATE_HOME`), `~/Library/Application Support/TaxBrokerReport/taxbroker.log` on macOS,
/// `%LOCALAPPDATA%\TaxBrokerReport\taxbroker.log` on Windows. Empty when the log folder is not
/// under `HOME` on Linux.
[[nodiscard]] std::string logLocationText(const EnvLookup& aEnv);

/// Creates the folder with its parents and sets its mode to `0700`, also when it existed. A
/// symbolic link is refused. On Windows the folder gets an access list with one entry, for the
/// user; a junction is refused too, and so is a folder of any owner but the user, the
/// Administrators group or SYSTEM. Throws `std::runtime_error` without the path in the text.
void makePrivateFolder(const std::filesystem::path& aFolder);

} // namespace taxbroker
