#include "server/app_window.hpp"

#include "taxbroker/environment.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

#if !defined(_WIN32)
#include <sys/stat.h>
#endif

namespace {
using namespace taxbroker;

/// An environment with only the given variables.
EnvLookup environmentOf(const std::map<std::string, std::string>& aValues) {
    return [aValues](const std::string_view aName) -> std::optional<std::string> {
        const std::map<std::string, std::string>::const_iterator found =
            aValues.find(std::string(aName));

        if (found == aValues.end())
        {
            return std::nullopt;
        }

        return found->second;
    };
}

TEST(AppWindowTest, FileUrlOfAPlainPath) {
#if defined(_WIN32)
    GTEST_SKIP() << "A POSIX path";
#else
    EXPECT_EQ(fileUrlFromPath("/run/user/1000/taxbroker/launch.html"),
              "file:///run/user/1000/taxbroker/launch.html");
#endif
}

TEST(AppWindowTest, FileUrlEncodesSpacesAndNonAsciiLetters) {
#if defined(_WIN32)
    GTEST_SKIP() << "A POSIX path";
#else
    // The letter c with a caron is the two UTF-8 bytes C4 8D.
    EXPECT_EQ(fileUrlFromPath(pathFromUtf8("/home/ana/Moji dokumenti/\xC4\x8D.html")),
              "file:///home/ana/Moji%20dokumenti/%C4%8D.html");
#endif
}

TEST(AppWindowTest, FileUrlEncodesHashPercentAndQuestionMark) {
#if defined(_WIN32)
    GTEST_SKIP() << "A POSIX path";
#else
    // A hash would start a fragment, a question mark a query, a percent sign an escape.
    EXPECT_EQ(fileUrlFromPath("/tmp/a#b%c?d.html"), "file:///tmp/a%23b%25c%3Fd.html");
#endif
}

TEST(AppWindowTest, FileUrlRejectsARelativePath) {
    EXPECT_THROW((void)fileUrlFromPath("launch.html"), std::invalid_argument);
}

#if defined(_WIN32)

TEST(AppWindowTest, FileUrlOfAWindowsPath) {
    // The capital C with a caron is the two UTF-8 bytes C4 8C.
    EXPECT_EQ(fileUrlFromPath(pathFromUtf8("C:\\Users\\Ana \xC4\x8C\\AppData\\Local\\"
                                           "TaxBrokerReport\\launch.html")),
              "file:///C:/Users/Ana%20%C4%8C/AppData/Local/TaxBrokerReport/launch.html");
}

#endif

TEST(AppWindowTest, AppWindowArgumentsInOrder) {
    const std::vector<std::string> arguments =
        appWindowArguments("file:///run/user/1000/taxbroker/launch.html",
                           "/home/ana/.local/state/taxbroker/browser");

    ASSERT_EQ(arguments.size(), 4U);

    EXPECT_EQ(arguments[0], "--app=file:///run/user/1000/taxbroker/launch.html");
    EXPECT_EQ(arguments[1], "--user-data-dir=/home/ana/.local/state/taxbroker/browser");
    EXPECT_EQ(arguments[2], "--no-first-run");
    EXPECT_EQ(arguments[3], "--no-default-browser-check");
}

#if defined(_WIN32)

TEST(AppWindowTest, CommandLineQuotesEveryPart) {
    const std::wstring line = windowsCommandLine(
        "C:\\Program Files\\Edge\\msedge.exe",
        {"--app=file:///C:/a%20b/launch.html", "--user-data-dir=C:\\Users\\Ana\\x\\"});

    // The trailing backslash of the last part is doubled before the closing quote.
    EXPECT_EQ(line,
              L"\"C:\\Program Files\\Edge\\msedge.exe\" "
              L"\"--app=file:///C:/a%20b/launch.html\" "
              L"\"--user-data-dir=C:\\Users\\Ana\\x\\\\\"");
}

TEST(AppWindowTest, FindsEdgeInAppPaths) {
    const std::optional<std::filesystem::path> browser = findAppBrowser();

    // Edge is on the Windows runner image.
    ASSERT_TRUE(browser.has_value());
    EXPECT_EQ(browser->filename().string(), "msedge.exe");
    EXPECT_TRUE(std::filesystem::exists(*browser));
}

#endif

// The list of the Linux names, as the tests below use it.
const std::vector<std::string> kList = {"google-chrome-stable",
                                        "google-chrome",
                                        "microsoft-edge-stable",
                                        "microsoft-edge",
                                        "brave-browser",
                                        "chromium"};

TEST(AppWindowTest, LinuxNamesAreInTheDocumentedOrder) {
    EXPECT_EQ(linuxBrowserNames(), kList);
}

TEST(AppWindowTest, DefaultChromiumBrowserMovesToTheFront) {
    const std::vector<std::string> result = withDefaultFirst(kList, {"brave-browser"});

    // Brave first; the others keep their order.
    const std::vector<std::string> expected = {"brave-browser",
                                               "google-chrome-stable",
                                               "google-chrome",
                                               "microsoft-edge-stable",
                                               "microsoft-edge",
                                               "chromium"};

    EXPECT_EQ(result, expected);
}

TEST(AppWindowTest, DefaultFirefoxLeavesTheOrder) {
    EXPECT_EQ(withDefaultFirst(kList, {"firefox"}), kList);
}

TEST(AppWindowTest, NoDefaultLeavesTheOrder) {
    EXPECT_EQ(withDefaultFirst(kList, {}), kList);
}

TEST(AppWindowTest, DesktopIdMapsToProgramNames) {
    const std::vector<std::string> edge = {"microsoft-edge-stable", "microsoft-edge"};
    const std::vector<std::string> chrome = {"google-chrome-stable", "google-chrome"};
    const std::vector<std::string> chromium = {"chromium"};
    const std::vector<std::string> none;

    EXPECT_EQ(programNamesForDesktopId("microsoft-edge.desktop"), edge);
    EXPECT_EQ(programNamesForDesktopId("chromium.desktop"), chromium);
    EXPECT_EQ(programNamesForDesktopId("firefox.desktop"), none);

    // `xdg-settings` ends its answer with a newline.
    EXPECT_EQ(programNamesForDesktopId("google-chrome.desktop\n"), chrome);
}

TEST(AppWindowTest, SnapProgramsAreRecognised) {
    EXPECT_TRUE(isSnapPath("/snap/chromium/3000/usr/lib/chromium/chrome"));

    // The real path of `/snap/bin/chromium`, a link to the snap program.
    EXPECT_TRUE(isSnapPath("/usr/bin/snap"));
    EXPECT_FALSE(isSnapPath("/usr/bin/microsoft-edge"));
}

#if !defined(_WIN32)

/// A new empty folder for one test.
std::filesystem::path newFolder(const std::string& aName) {
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / aName;

    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);

    return folder;
}

/// A script with the given text in the folder; `aMode` is its permissions.
void writeScript(const std::filesystem::path& aFolder,
                 const std::string& aName,
                 const std::string& aBody,
                 const std::filesystem::perms aMode) {
    const std::filesystem::path script = aFolder / aName;

    std::ofstream(script) << "#!/bin/sh\n" << aBody;
    std::filesystem::permissions(script, aMode);
}

/// Reads the whole fake-browser report from the pipe: the fake writes it and ends, so the test
/// waits without a sleep.
std::vector<std::string> readLines(const std::filesystem::path& aPipe) {
    std::ifstream reader(aPipe);
    std::vector<std::string> lines;
    std::string line;

    while (std::getline(reader, line))
    {
        lines.push_back(line);
    }

    return lines;
}

#if defined(__linux__)

TEST(AppWindowTest, FindsTheFirstBrowserOfTheListInPath) {
    const std::filesystem::path folder = newFolder("tbr_app_window_first");
    writeScript(folder, "chromium", "", std::filesystem::perms::owner_all);
    writeScript(folder, "microsoft-edge", "", std::filesystem::perms::owner_all);

    const std::optional<std::filesystem::path> browser =
        findAppBrowser(environmentOf({{"PATH", folder.string()}}), linuxBrowserNames());

    // Edge comes before Chromium in the list.
    ASSERT_TRUE(browser.has_value());
    EXPECT_EQ(*browser, folder / "microsoft-edge");

    std::error_code ignored;
    std::filesystem::remove_all(folder, ignored);
}

TEST(AppWindowTest, FindsNoBrowserWhenOnlyFirefoxIsInPath) {
    const std::filesystem::path folder = newFolder("tbr_app_window_firefox");
    writeScript(folder, "firefox", "", std::filesystem::perms::owner_all);

    const std::optional<std::filesystem::path> browser =
        findAppBrowser(environmentOf({{"PATH", folder.string()}}), linuxBrowserNames());

    EXPECT_FALSE(browser.has_value());

    std::error_code ignored;
    std::filesystem::remove_all(folder, ignored);
}

TEST(AppWindowTest, SkipsAFileThatIsNotExecutable) {
    const std::filesystem::path folder = newFolder("tbr_app_window_mode");
    writeScript(folder,
                "google-chrome",
                "",
                std::filesystem::perms::owner_read | std::filesystem::perms::owner_write);

    const std::optional<std::filesystem::path> browser =
        findAppBrowser(environmentOf({{"PATH", folder.string()}}), linuxBrowserNames());

    EXPECT_FALSE(browser.has_value());

    std::error_code ignored;
    std::filesystem::remove_all(folder, ignored);
}

TEST(AppWindowTest, SkipsEmptyAndRelativePathEntries) {
    const std::filesystem::path folder = newFolder("tbr_app_window_entries");
    writeScript(folder, "brave-browser", "", std::filesystem::perms::owner_all);

    // The first entry is empty, the second relative.
    const std::optional<std::filesystem::path> browser =
        findAppBrowser(environmentOf({{"PATH", ":bin:" + folder.string()}}), linuxBrowserNames());

    ASSERT_TRUE(browser.has_value());
    EXPECT_EQ(*browser, folder / "brave-browser");

    std::error_code ignored;
    std::filesystem::remove_all(folder, ignored);
}

TEST(AppWindowTest, FindsNoBrowserWhenPathIsNotSet) {
    EXPECT_FALSE(findAppBrowser(environmentOf({}), linuxBrowserNames()).has_value());
}

TEST(AppWindowTest, ADefaultBrowserLookupThatFailsKeepsTheFixedOrder) {
    const std::filesystem::path folder = newFolder("tbr_app_window_settings_fail");
    const std::filesystem::path pipe = folder / "chrome.pipe";

    ASSERT_EQ(::mkfifo(pipe.c_str(), 0600), 0);

    // xdg-settings prints a name and then fails: its answer is not used.
    writeScript(folder,
                "xdg-settings",
                "echo brave-browser.desktop\nexit 1\n",
                std::filesystem::perms::owner_all);
    writeScript(folder,
                "google-chrome-stable",
                "echo started > '" + pipe.string() + "'\n",
                std::filesystem::perms::owner_all);

    const BrowserOpener opener =
        makeAppWindowOpener(environmentOf({{"PATH", folder.string()}}),
                            folder / "state" / "browser",
                            [](const std::filesystem::path&) { return false; });

    EXPECT_TRUE(opener(folder / "launch.html"));

    const std::vector<std::string> lines = readLines(pipe);

    ASSERT_EQ(lines.size(), 1U);
    EXPECT_EQ(lines[0], "started");

    std::error_code ignored;
    std::filesystem::remove_all(folder, ignored);
}

TEST(AppWindowTest, ARelativeLaunchFileGivesTheTab) {
    const std::filesystem::path folder = newFolder("tbr_app_window_relative");
    const std::filesystem::path marker = folder / "chrome.marker";

    writeScript(folder,
                "google-chrome-stable",
                "echo started > '" + marker.string() + "'\n",
                std::filesystem::perms::owner_all);

    std::vector<std::filesystem::path> fallbackFiles;
    const BrowserOpener opener =
        makeAppWindowOpener(environmentOf({{"PATH", folder.string()}}),
                            folder / "state" / "browser",
                            [&fallbackFiles](const std::filesystem::path& aFile) {
                                fallbackFiles.push_back(aFile);

                                return true;
                            });

    // A file URL needs an absolute path: the browser is not started, the tab opens.
    EXPECT_TRUE(opener("launch.html"));

    ASSERT_EQ(fallbackFiles.size(), 1U);
    EXPECT_EQ(fallbackFiles[0], std::filesystem::path("launch.html"));
    EXPECT_FALSE(std::filesystem::exists(marker));

    std::error_code ignored;
    std::filesystem::remove_all(folder, ignored);
}

TEST(AppWindowTest, ProgramOutputIsReturned) {
    const std::filesystem::path folder = newFolder("tbr_app_window_output");
    writeScript(folder, "fake", "echo \"$1 $2\"\n", std::filesystem::perms::owner_all);

    const std::optional<std::string> output = runProgramForOutput(folder / "fake",
                                                                  {"get", "default-web-browser"},
                                                                  std::chrono::milliseconds{5000},
                                                                  256);

    ASSERT_TRUE(output.has_value());
    EXPECT_EQ(*output, "get default-web-browser\n");

    std::error_code ignored;
    std::filesystem::remove_all(folder, ignored);
}

TEST(AppWindowTest, ProgramOutputIsNothingAfterAFailure) {
    const std::filesystem::path folder = newFolder("tbr_app_window_failure");
    writeScript(folder, "fake", "echo text\nexit 1\n", std::filesystem::perms::owner_all);

    EXPECT_FALSE(
        runProgramForOutput(folder / "fake", {}, std::chrono::milliseconds{5000}, 256).has_value());

    std::error_code ignored;
    std::filesystem::remove_all(folder, ignored);
}

TEST(AppWindowTest, ProgramOutputIsNothingWhenItIsTooLong) {
    const std::filesystem::path folder = newFolder("tbr_app_window_long");

    // 20 characters, a limit of 10 bytes.
    writeScript(folder, "fake", "echo 12345678901234567890\n", std::filesystem::perms::owner_all);

    EXPECT_FALSE(
        runProgramForOutput(folder / "fake", {}, std::chrono::milliseconds{5000}, 10).has_value());

    std::error_code ignored;
    std::filesystem::remove_all(folder, ignored);
}

TEST(AppWindowTest, ProgramOutputIsNothingWhenItIsTooSlow) {
    const std::filesystem::path folder = newFolder("tbr_app_window_slow");
    writeScript(folder, "fake", "sleep 5\necho late\n", std::filesystem::perms::owner_all);

    const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    const std::optional<std::string> output =
        runProgramForOutput(folder / "fake", {}, std::chrono::milliseconds{100}, 256);
    const std::chrono::steady_clock::duration elapsed = std::chrono::steady_clock::now() - start;

    // The program is killed at the limit: the call does not wait 5 seconds.
    EXPECT_FALSE(output.has_value());
    EXPECT_LT(elapsed, std::chrono::seconds{3});

    std::error_code ignored;
    std::filesystem::remove_all(folder, ignored);
}

TEST(AppWindowTest, ProgramOutputIsNothingWhenTheProgramKeepsRunningAfterItsOutput) {
    const std::filesystem::path folder = newFolder("tbr_app_window_lingers");

    // The output is closed at once, the program runs on for 5 seconds.
    writeScript(folder,
                "fake",
                "echo text\nexec >&-\nsleep 5\n",
                std::filesystem::perms::owner_all);

    const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    const std::optional<std::string> output =
        runProgramForOutput(folder / "fake", {}, std::chrono::milliseconds{300}, 256);
    const std::chrono::steady_clock::duration elapsed = std::chrono::steady_clock::now() - start;

    // The program is killed at the limit: the call does not wait 5 seconds.
    EXPECT_FALSE(output.has_value());
    EXPECT_LT(elapsed, std::chrono::seconds{3});

    std::error_code ignored;
    std::filesystem::remove_all(folder, ignored);
}

TEST(AppWindowTest, ProgramOutputIsNothingForAMissingProgram) {
    EXPECT_FALSE(runProgramForOutput("/nonexistent-folder/xdg-settings",
                                     {},
                                     std::chrono::milliseconds{1000},
                                     256)
                     .has_value());
}

TEST(AppWindowTest, WindowAppIdOfEdgeIsTheMeasuredOne) {
    // The id that Edge gave a real app window of this launch file (read from its Wayland
    // `set_app_id` request).
    const std::optional<std::string> appId =
        linuxWindowAppId("/usr/bin/microsoft-edge",
                         "/tmp/claude-1000/appid.EIDn/run/taxbroker/launch.html");

    ASSERT_TRUE(appId.has_value());
    EXPECT_EQ(*appId, "msedge-__tmp_claude-1000_appid.EIDn_run_taxbroker_launch.html-Default");
}

TEST(AppWindowTest, WindowAppIdPrefixFollowsTheBrowser) {
    const std::filesystem::path launch = "/run/user/1000/taxbroker/launch.html";

    EXPECT_EQ(linuxWindowAppId("/usr/bin/google-chrome-stable", launch),
              "chrome-__run_user_1000_taxbroker_launch.html-Default");
    EXPECT_EQ(linuxWindowAppId("/usr/bin/microsoft-edge-stable", launch),
              "msedge-__run_user_1000_taxbroker_launch.html-Default");
    EXPECT_EQ(linuxWindowAppId("/usr/bin/brave-browser", launch),
              "brave-__run_user_1000_taxbroker_launch.html-Default");
    EXPECT_EQ(linuxWindowAppId("/usr/bin/chromium", launch),
              "chromium-__run_user_1000_taxbroker_launch.html-Default");
}

TEST(AppWindowTest, WindowAppIdIsNothingWhenItCannotBeKnown) {
    // An unknown browser.
    EXPECT_FALSE(
        linuxWindowAppId("/usr/bin/firefox", "/run/user/1000/taxbroker/launch.html").has_value());

    // A relative launch file.
    EXPECT_FALSE(linuxWindowAppId("/usr/bin/chromium", "launch.html").has_value());

    // A space in the path: the browser may write it differently.
    EXPECT_FALSE(
        linuxWindowAppId("/usr/bin/chromium", "/run/user/1000/my dir/launch.html").has_value());
}

TEST(AppWindowTest, WindowDesktopEntryNamesTheIconAndTheWindowClass) {
    EXPECT_EQ(linuxWindowDesktopEntry("msedge-__a_launch.html-Default"),
              "[Desktop Entry]\n"
              "Type=Application\n"
              "Name=TaxBrokerReport\n"
              "Icon=taxbroker\n"
              "NoDisplay=true\n"
              "StartupWMClass=msedge-__a_launch.html-Default\n");
}

TEST(AppWindowTest, StartWritesTheDesktopEntryOnceBeforeTheBrowser) {
    const std::filesystem::path folder = newFolder("tbr_app_window_entry");

    // The launch file need not exist: only its path is used.
    const std::filesystem::path launch = "/run/user/1000/taxbroker/launch.html";

    writeScript(folder, "microsoft-edge", "exit 0\n", std::filesystem::perms::owner_all);

    const EnvLookup env =
        environmentOf({{"PATH", folder.string()}, {"XDG_DATA_HOME", (folder / "data").string()}});
    const BrowserOpener opener =
        makeAppWindowOpener(env, folder / "state" / "browser", [](const std::filesystem::path&) {
            return false;
        });

    EXPECT_TRUE(opener(launch));

    const std::filesystem::path entry =
        folder / "data" / "applications" /
        "msedge-__run_user_1000_taxbroker_launch.html-Default.desktop";
    std::ifstream reader(entry);
    const std::string text((std::istreambuf_iterator<char>(reader)),
                           std::istreambuf_iterator<char>());

    EXPECT_EQ(text,
              "[Desktop Entry]\n"
              "Type=Application\n"
              "Name=TaxBrokerReport\n"
              "Icon=taxbroker\n"
              "NoDisplay=true\n"
              "StartupWMClass=msedge-__run_user_1000_taxbroker_launch.html-Default\n");

    // A second start leaves the file as it is.
    const std::filesystem::file_time_type written = std::filesystem::last_write_time(entry);

    EXPECT_TRUE(opener(launch));
    EXPECT_EQ(std::filesystem::last_write_time(entry), written);

    std::error_code ignored;
    std::filesystem::remove_all(folder, ignored);
}

TEST(AppWindowTest, StartWithoutADataFolderStillOpensTheWindow) {
    const std::filesystem::path folder = newFolder("tbr_app_window_nodata");

    writeScript(folder, "microsoft-edge", "exit 0\n", std::filesystem::perms::owner_all);

    // No HOME and no XDG_DATA_HOME: no place for the icon file; the window still starts.
    const BrowserOpener opener =
        makeAppWindowOpener(environmentOf({{"PATH", folder.string()}}),
                            folder / "state" / "browser",
                            [](const std::filesystem::path&) { return false; });

    EXPECT_TRUE(opener("/run/user/1000/taxbroker/launch.html"));

    std::error_code ignored;
    std::filesystem::remove_all(folder, ignored);
}

TEST(AppWindowTest, OpensTheAppWindowWithTheFourArguments) {
    const std::filesystem::path folder = newFolder("tbr_app_window_open");
    const std::filesystem::path pipe = folder / "report.pipe";

    ASSERT_EQ(::mkfifo(pipe.c_str(), 0600), 0);

    // The fake browser writes its argument count and each argument on a line.
    writeScript(folder,
                "google-chrome-stable",
                "{ echo $#; for argument in \"$@\"; do echo \"$argument\"; done; } > '" +
                    pipe.string() + "'\n",
                std::filesystem::perms::owner_all);

    int fallbackCalls = 0;
    const BrowserOpener opener =
        makeAppWindowOpener(environmentOf({{"PATH", folder.string()}}),
                            folder / "state" / "browser",
                            [&fallbackCalls](const std::filesystem::path&) {
                                ++fallbackCalls;

                                return false;
                            });

    EXPECT_TRUE(opener(folder / "run" / "taxbroker" / "launch.html"));

    const std::vector<std::string> lines = readLines(pipe);

    EXPECT_EQ(fallbackCalls, 0);

    ASSERT_EQ(lines.size(), 5U);

    EXPECT_EQ(lines[0], "4");
    EXPECT_EQ(lines[1], "--app=file://" + folder.string() + "/run/taxbroker/launch.html");
    EXPECT_EQ(lines[2], "--user-data-dir=" + folder.string() + "/state/browser");
    EXPECT_EQ(lines[3], "--no-first-run");
    EXPECT_EQ(lines[4], "--no-default-browser-check");

    // The profile folder is made, for the user only.
    const std::filesystem::perms mode =
        std::filesystem::status(folder / "state" / "browser").permissions();

    EXPECT_EQ(mode & std::filesystem::perms::mask, std::filesystem::perms::owner_all);

    std::error_code ignored;
    std::filesystem::remove_all(folder, ignored);
}

TEST(AppWindowTest, FallsBackToTheTabWhenNoBrowserIsFound) {
    const std::filesystem::path folder = newFolder("tbr_app_window_none");
    const std::filesystem::path launchFile = folder / "launch.html";

    std::vector<std::filesystem::path> fallbackFiles;
    const BrowserOpener opener =
        makeAppWindowOpener(environmentOf({{"PATH", folder.string()}}),
                            folder / "state" / "browser",
                            [&fallbackFiles](const std::filesystem::path& aFile) {
                                fallbackFiles.push_back(aFile);

                                return true;
                            });

    // The result of the fallback is the result of the opener.
    EXPECT_TRUE(opener(launchFile));

    ASSERT_EQ(fallbackFiles.size(), 1U);
    EXPECT_EQ(fallbackFiles[0], launchFile);

    // No browser, no profile folder.
    EXPECT_FALSE(std::filesystem::exists(folder / "state"));

    std::error_code ignored;
    std::filesystem::remove_all(folder, ignored);
}

TEST(AppWindowTest, DefaultBrowserFromAFakeXdgSettings) {
    const std::filesystem::path folder = newFolder("tbr_app_window_default");
    const std::filesystem::path pipe = folder / "brave.pipe";
    const std::filesystem::path chromeMarker = folder / "chrome.marker";

    ASSERT_EQ(::mkfifo(pipe.c_str(), 0600), 0);

    // The user's default is Brave; Chrome is first in the fixed list.
    writeScript(folder,
                "xdg-settings",
                "echo brave-browser.desktop\n",
                std::filesystem::perms::owner_all);
    writeScript(folder,
                "google-chrome-stable",
                "echo started > '" + chromeMarker.string() + "'\n",
                std::filesystem::perms::owner_all);
    writeScript(folder,
                "brave-browser",
                "echo started > '" + pipe.string() + "'\n",
                std::filesystem::perms::owner_all);

    const BrowserOpener opener =
        makeAppWindowOpener(environmentOf({{"PATH", folder.string()}}),
                            folder / "state" / "browser",
                            [](const std::filesystem::path&) { return false; });

    EXPECT_TRUE(opener(folder / "launch.html"));

    const std::vector<std::string> lines = readLines(pipe);

    ASSERT_EQ(lines.size(), 1U);
    EXPECT_EQ(lines[0], "started");
    EXPECT_FALSE(std::filesystem::exists(chromeMarker));

    std::error_code ignored;
    std::filesystem::remove_all(folder, ignored);
}

#endif

TEST(AppWindowTest, RunProgramAndWaitReturnsFalseAfterTheLimit) {
    const std::filesystem::path folder = newFolder("tbr_app_window_wait");
    writeScript(folder, "slow", "sleep 2\n", std::filesystem::perms::owner_all);

    const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    const bool result = runProgramAndWait(folder / "slow", {}, std::chrono::milliseconds{100});
    const std::chrono::steady_clock::duration elapsed = std::chrono::steady_clock::now() - start;

    EXPECT_FALSE(result);
    EXPECT_LT(elapsed, std::chrono::seconds{1});

    std::error_code ignored;
    std::filesystem::remove_all(folder, ignored);
}

TEST(AppWindowTest, RunProgramAndWaitIsTrueOnlyForExitCodeZero) {
    const std::filesystem::path folder = newFolder("tbr_app_window_exit");
    writeScript(folder, "good", "exit 0\n", std::filesystem::perms::owner_all);
    writeScript(folder, "bad", "exit 1\n", std::filesystem::perms::owner_all);

    EXPECT_TRUE(runProgramAndWait(folder / "good", {}, std::chrono::milliseconds{5000}));
    EXPECT_FALSE(runProgramAndWait(folder / "bad", {}, std::chrono::milliseconds{5000}));
    EXPECT_FALSE(runProgramAndWait(folder / "missing", {}, std::chrono::milliseconds{5000}));

    std::error_code ignored;
    std::filesystem::remove_all(folder, ignored);
}

#if defined(__APPLE__)

/// A fake `open` that appends its arguments to a log and exits 1 for the bundle ids in `aFailing`.
std::filesystem::path writeFakeOpen(const std::filesystem::path& aFolder,
                                    const std::string& aFailingId) {
    writeScript(aFolder,
                "fake-open",
                "echo \"$*\" >> '" + (aFolder / "open.log").string() + "'\nif [ \"$2\" = '" +
                    aFailingId + "' ]; then exit 1; fi\nexit 0\n",
                std::filesystem::perms::owner_all);

    return aFolder / "fake-open";
}

TEST(AppWindowTest, TriesTheNextBundleIdWhenOpenFails) {
    const std::filesystem::path folder = newFolder("tbr_app_window_mac_next");
    const std::filesystem::path fakeOpen = writeFakeOpen(folder, "com.google.Chrome");

    int fallbackCalls = 0;
    const BrowserOpener opener = makeAppWindowOpenerWithOpenProgram(
        folder / "state" / "browser",
        [&fallbackCalls](const std::filesystem::path&) {
            ++fallbackCalls;

            return false;
        },
        fakeOpen);

    EXPECT_TRUE(opener(folder / "launch.html"));
    EXPECT_EQ(fallbackCalls, 0);

    const std::vector<std::string> lines = readLines(folder / "open.log");
    const std::string tail = " -n --args --app=file://" + folder.string() +
                             "/launch.html --user-data-dir=" + folder.string() +
                             "/state/browser --no-first-run --no-default-browser-check";

    // Chrome fails, then Edge starts (the Mac of a developer may have another default browser).
    ASSERT_GE(lines.size(), 2U);
    EXPECT_EQ(lines[lines.size() - 2], "-b com.google.Chrome" + tail);
    EXPECT_EQ(lines[lines.size() - 1], "-b com.microsoft.edgemac" + tail);

    std::error_code ignored;
    std::filesystem::remove_all(folder, ignored);
}

TEST(AppWindowTest, FallsBackWhenNoBundleIdOpens) {
    const std::filesystem::path folder = newFolder("tbr_app_window_mac_none");

    writeScript(folder, "fake-open", "exit 1\n", std::filesystem::perms::owner_all);

    int fallbackCalls = 0;
    const BrowserOpener opener = makeAppWindowOpenerWithOpenProgram(
        folder / "state" / "browser",
        [&fallbackCalls](const std::filesystem::path&) {
            ++fallbackCalls;

            return true;
        },
        folder / "fake-open");

    EXPECT_TRUE(opener(folder / "launch.html"));
    EXPECT_EQ(fallbackCalls, 1);

    std::error_code ignored;
    std::filesystem::remove_all(folder, ignored);
}

#endif

#endif

} // namespace
