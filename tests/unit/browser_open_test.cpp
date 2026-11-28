#include "server/browser_open.hpp"

#include "../support/test_environment.hpp"

#include "taxbroker/environment.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <system_error>
#include <thread>

#if !defined(_WIN32)
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace {
using namespace taxbroker;

#if defined(__linux__)

/// Sets PATH for one test and restores it at the end.
class PathOverride {
  public:
    explicit PathOverride(const std::string& aValue) {
        const std::optional<std::string> old = readEnvironment("PATH");
        mHadOld = old.has_value();
        mOld = mHadOld ? *old : "";
        test::setTestEnvironment("PATH", aValue);
    }

    PathOverride(const PathOverride&) = delete;
    PathOverride& operator=(const PathOverride&) = delete;

    ~PathOverride() {
        if (mHadOld)
        {
            test::setTestEnvironment("PATH", mOld);
        }
        else
        {
            test::unsetTestEnvironment("PATH");
        }
    }

  private:
    std::string mOld;
    bool mHadOld = false;
};

TEST(BrowserOpenTest, StartsXdgOpenWithTheFileAsItsOnlyArgument) {
    const std::filesystem::path folder =
        std::filesystem::temp_directory_path() / "tbr_browser_open";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);

    // A fake xdg-open writes its first argument into a pipe, so the test waits without a sleep.
    const std::filesystem::path pipe = folder / "argument.pipe";
    ASSERT_EQ(::mkfifo(pipe.c_str(), 0600), 0);

    const std::filesystem::path script = folder / "xdg-open";
    std::ofstream(script) << "#!/bin/sh\nprintf '%s' \"$1\" > '" << pipe.string() << "'\n";
    std::filesystem::permissions(script, std::filesystem::perms::owner_all);

    // The fake comes first: a real xdg-open would never write to the pipe, and the test would hang.
    const PathOverride path(folder.string() + ":/usr/bin:/bin");

    EXPECT_TRUE(openInBrowser("/run/user/1000/taxbroker/launch.html"));

    std::ifstream reader(pipe);
    std::string argument;
    std::getline(reader, argument);

    EXPECT_EQ(argument, "/run/user/1000/taxbroker/launch.html");

    std::error_code ignored;
    std::filesystem::remove_all(folder, ignored);
}

TEST(BrowserOpenTest, ReturnsFalseWhenXdgOpenDoesNotExist) {
    const PathOverride path("/nonexistent-folder");

    EXPECT_FALSE(openInBrowser("/run/user/1000/taxbroker/launch.html"));
}

#endif

#if !defined(_WIN32)

TEST(BrowserOpenTest, OpenWithProgramStartsTheProgramWithTheFileAsItsOnlyArgument) {
    const std::filesystem::path folder =
        std::filesystem::temp_directory_path() / "tbr_browser_open_program";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);

    // The fake counts its arguments and writes the count and the first one into a pipe.
    const std::filesystem::path pipe = folder / "argument.pipe";
    ASSERT_EQ(::mkfifo(pipe.c_str(), 0600), 0);

    const std::filesystem::path script = folder / "fake-open";
    std::ofstream(script) << "#!/bin/sh\nprintf '%s %s' \"$#\" \"$1\" > '" << pipe.string()
                          << "'\n";
    std::filesystem::permissions(script, std::filesystem::perms::owner_all);

    EXPECT_TRUE(
        openWithProgram(script,
                        "/Users/test/Library/Application Support/TaxBrokerReport/launch.html"));

    std::ifstream reader(pipe);
    std::string text;
    std::getline(reader, text);

    // One argument, the space in the path kept.
    EXPECT_EQ(text, "1 /Users/test/Library/Application Support/TaxBrokerReport/launch.html");

    std::error_code ignored;
    std::filesystem::remove_all(folder, ignored);
}

TEST(BrowserOpenTest, OpenWithProgramReturnsFalseWhenTheProgramDoesNotExist) {
    EXPECT_FALSE(openWithProgram("/nonexistent-folder/open", "/Users/test/Library/launch.html"));
}

#endif

#if defined(__APPLE__)

TEST(BrowserOpenTest, OpenedProgramGetsNoOtherOpenFile) {
    const std::filesystem::path folder =
        std::filesystem::temp_directory_path() / "tbr_browser_open_handles";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);

    // A file opened without close-on-exec: the browser program must not get it.
    const int inherited = ::open((folder / "inherited.txt").c_str(), O_RDONLY | O_CREAT, 0600);
    ASSERT_GE(inherited, 0);

    // The fake writes "open" when the descriptor is open in it, "closed" when not.
    const std::filesystem::path pipe = folder / "state.pipe";
    ASSERT_EQ(::mkfifo(pipe.c_str(), 0600), 0);

    const std::filesystem::path script = folder / "fake-open";
    std::ofstream(script)
        << "#!/bin/sh\nif [ -e /dev/fd/" << inherited
        << " ]; then state=open; else state=closed; fi\nprintf '%s' \"$state\" > '" << pipe.string()
        << "'\n";
    std::filesystem::permissions(script, std::filesystem::perms::owner_all);

    EXPECT_TRUE(openWithProgram(script, folder / "launch.html"));

    std::ifstream reader(pipe);
    std::string state;
    std::getline(reader, state);

    EXPECT_EQ(state, "closed");

    ::close(inherited);

    std::error_code ignored;
    std::filesystem::remove_all(folder, ignored);
}

#endif

#if defined(_WIN32)

TEST(BrowserOpenTest, ShellOpenStartsTheFile) {
    const std::filesystem::path folder =
        std::filesystem::temp_directory_path() / "tbr_browser_open_shell";
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);

    // A command script (not a browser): the shell's "open" verb runs it and it writes a marker.
    // The name has a non-ASCII letter (c with a caron), so the wide name is tested too.
    const std::filesystem::path script = folder / std::filesystem::path(u8"odpri č.cmd");
    std::ofstream(script, std::ios::binary) << "@echo off\r\ncd /d \"%~dp0\"\r\necho opened> "
                                               "marker.txt\r\n";

    EXPECT_TRUE(openInBrowser(script));

    // The shell starts the script on its own: wait for the marker, at most 30 seconds.
    const std::filesystem::path marker = folder / "marker.txt";
    const std::chrono::steady_clock::time_point deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(30);
    std::string content;

    while (std::chrono::steady_clock::now() < deadline)
    {
        std::ifstream reader(marker, std::ios::binary);
        content.assign(std::istreambuf_iterator<char>(reader), std::istreambuf_iterator<char>());

        if (content == "opened\r\n")
        {
            break;
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }

    EXPECT_EQ(content, "opened\r\n");

    std::error_code ignored;
    std::filesystem::remove_all(folder, ignored);
}

TEST(BrowserOpenTest, ShellOpenReturnsFalseForAMissingFile) {
    const std::filesystem::path folder =
        std::filesystem::temp_directory_path() / "tbr_browser_open_missing";

    EXPECT_FALSE(openInBrowser(folder / "missing.html"));
}

#endif

} // namespace
