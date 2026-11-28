#pragma once

#include "browser_open.hpp"

#include "taxbroker/state_folder.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace taxbroker {

/// The `file://` URL of an absolute path: the UTF-8 bytes with every byte outside
/// `A-Z a-z 0-9 - . _ ~ /` written as `%XX` (upper-case hex); on Windows `\` becomes `/` and the
/// drive gets a `/` before it (`file:///C:/...`). Throws `std::invalid_argument` for a relative
/// path.
[[nodiscard]] std::string fileUrlFromPath(const std::filesystem::path& aFile);

/// The arguments that open the page as an app window with a private profile, in this order:
/// `--app=<url>`, `--user-data-dir=<profile>`, `--no-first-run`, `--no-default-browser-check`.
[[nodiscard]] std::vector<std::string> appWindowArguments(std::string_view aFileUrl,
                                                          const std::filesystem::path& aProfile);

/// The list with the entries that are also in `aDefaults` moved to the front, in the order of
/// `aDefaults`. A list that has none of them stays as it is.
[[nodiscard]] std::vector<std::string> withDefaultFirst(const std::vector<std::string>& aList,
                                                        const std::vector<std::string>& aDefaults);

/// The program names of the Chromium browser whose desktop id `xdg-settings` printed (a trailing
/// newline is ignored); empty for any other id, such as Firefox.
[[nodiscard]] std::vector<std::string> programNamesForDesktopId(std::string_view aDesktopId);

/// True when the real path of a program is under `/snap/` or is `/usr/bin/snap` (where every
/// `/snap/bin` command links): a snap browser cannot write its profile in a hidden folder of the
/// user's home, so the app does not start it.
[[nodiscard]] bool isSnapPath(const std::filesystem::path& aProgram);

/// The Linux browser program names in the order the app tries them.
[[nodiscard]] std::vector<std::string> linuxBrowserNames();

#if defined(__linux__)
/// The Wayland `app_id` that a Chromium browser gives the app window of `aLaunchFile`, which the
/// desktop uses to find the icon: `<browser>-__<path with / as _>-Default`, for example
/// `msedge-__run_user_1000_taxbroker_launch.html-Default`. The browser is told by its program name.
/// Nothing for an unknown browser or a path with other characters than `A-Z a-z 0-9 . _ - /`.
[[nodiscard]] std::optional<std::string> linuxWindowAppId(const std::filesystem::path& aBrowser,
                                                          const std::filesystem::path& aLaunchFile);

/// The text of the hidden `.desktop` file that gives the window of `aAppId` the app's icon.
[[nodiscard]] std::string linuxWindowDesktopEntry(std::string_view aAppId);

/// The first name of `aNames` that is a regular executable file in a folder of `PATH` (an empty or
/// relative entry is skipped), not a snap program. The names are the outer loop: an earlier name
/// wins over a later one in an earlier folder.
[[nodiscard]] std::optional<std::filesystem::path>
findAppBrowser(const EnvLookup& aEnv, const std::vector<std::string>& aNames);
#endif

#if defined(_WIN32)
/// Every browser of `msedge.exe`, `chrome.exe`, `brave.exe` that the `App Paths` registry key
/// (current user, then the machine) names and that exists, in this order.
[[nodiscard]] std::vector<std::filesystem::path> findAppBrowsers();

/// The first of `findAppBrowsers`, or nothing.
[[nodiscard]] std::optional<std::filesystem::path> findAppBrowser();

/// The command line for `CreateProcessW`: every part in quotes by the `CommandLineToArgvW` rules.
[[nodiscard]] std::wstring windowsCommandLine(const std::filesystem::path& aProgram,
                                              const std::vector<std::string>& aArguments);
#endif

/// An opener that shows the launch file in an app window of a Chromium browser with the private
/// profile folder `aProfile`. When no such browser is found or it does not start, it logs that and
/// returns the result of `aFallback` (the default browser). The link with the token is never an
/// argument: only the launch file is.
[[nodiscard]] BrowserOpener
makeAppWindowOpener(const EnvLookup& aEnv, std::filesystem::path aProfile, BrowserOpener aFallback);

#if defined(__APPLE__)
/// The same with a program other than `/usr/bin/open`, for the tests.
[[nodiscard]] BrowserOpener makeAppWindowOpenerWithOpenProgram(std::filesystem::path aProfile,
                                                               BrowserOpener aFallback,
                                                               std::filesystem::path aOpenProgram);
#endif

} // namespace taxbroker
