#include "server/start_failure_page.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace taxbroker;

bool contains(const std::string& aText, const std::string& aPart) {
    return aText.find(aPart) != std::string::npos;
}

TEST(StartFailurePageTest, ErrorLineWithHtmlCharactersIsEscaped) {
    const std::string page =
        makeStartFailurePage("bad <b> & \"x\" 'y'", "2.0.0", "~/x/taxbroker.log");

    EXPECT_TRUE(contains(page, "<code>bad &lt;b&gt; &amp; &quot;x&quot; &#39;y&#39;</code>"));
    EXPECT_FALSE(contains(page, "<b>"));
}

TEST(StartFailurePageTest, MailLinkHasTheVersionSubjectAndTheEncodedError) {
    const std::string page =
        makeStartFailurePage("port in use & more", "2.0.0", "~/x/taxbroker.log");

    // The subject is "TaxBrokerReport 2.0.0 did not start"; the body is the error line. The `&`
    // between the two parts is written as the entity `&amp;`; the `&` of the error as `%26`.
    EXPECT_TRUE(contains(page,
                         "href=\"mailto:tax.brokerage.report@gmail.com"
                         "?subject=TaxBrokerReport%202.0.0%20did%20not%20start"
                         "&amp;body=port%20in%20use%20%26%20more\""));
}

TEST(StartFailurePageTest, PageIsSlovenianFirstThenEnglishWithTheDisclaimerAndNoScript) {
    const std::string page = makeStartFailurePage("an error", "2.0.0", "~/x/taxbroker.log");

    const std::size_t slovenian = page.find("TaxBrokerReport se ni zagnal</h1>");
    const std::size_t english = page.find("TaxBrokerReport did not start</h1>");

    ASSERT_NE(slovenian, std::string::npos);
    ASSERT_NE(english, std::string::npos);

    EXPECT_LT(slovenian, english);
    EXPECT_TRUE(contains(page, "Različica 2.0.0"));
    EXPECT_TRUE(contains(page, "Version 2.0.0"));
    EXPECT_TRUE(contains(page, "<code>~/x/taxbroker.log</code> na <a href="));
    EXPECT_TRUE(contains(page, "<code>~/x/taxbroker.log</code> to <a href="));
    EXPECT_TRUE(contains(page, "razvijalec ne odgovarja za davčne napake"));
    EXPECT_TRUE(contains(page, "no liability for tax errors, fines or omissions"));
    EXPECT_FALSE(contains(page, "<script"));
    EXPECT_FALSE(contains(page, "src="));
}

TEST(StartFailurePageTest, TheLogLocationIsEscapedInBothLanguages) {
    // A made-up text with an ampersand and a tag: it must not reach the page unescaped.
    const std::string page = makeStartFailurePage("an error", "2.0.0", "~/a&b/<c>/taxbroker.log");

    EXPECT_TRUE(contains(page, "<code>~/a&amp;b/&lt;c&gt;/taxbroker.log</code> na <a href="));
    EXPECT_TRUE(contains(page, "<code>~/a&amp;b/&lt;c&gt;/taxbroker.log</code> to <a href="));
    EXPECT_FALSE(contains(page, "<c>"));
}

TEST(StartFailurePageTest, WithoutALogLocationThePageNamesTheFileOnly) {
    const std::string page = makeStartFailurePage("an error", "2.0.0", "");

    EXPECT_TRUE(contains(page, "<code>taxbroker.log</code> na <a href="));
    EXPECT_TRUE(contains(page, "<code>taxbroker.log</code> to <a href="));
}

TEST(StartFailurePageTest, NeitherFolderGivesNoPageFolder) {
    EXPECT_TRUE(pageFoldersFor(std::nullopt, std::nullopt).empty());
}

#if !defined(_WIN32) && !defined(__APPLE__)

TEST(StartFailurePageTest, LinuxTriesTheRuntimeFolderFirstThenTheStateFolder) {
    const std::vector<std::filesystem::path> folders =
        pageFoldersFor(std::filesystem::path("/run/user/1000/taxbroker"),
                       std::filesystem::path("/home/a/.local/state/taxbroker"));

    ASSERT_EQ(folders.size(), 2U);
    EXPECT_EQ(folders[0], std::filesystem::path("/run/user/1000/taxbroker"));
    EXPECT_EQ(folders[1], std::filesystem::path("/home/a/.local/state/taxbroker"));
}

TEST(StartFailurePageTest, LinuxUsesTheRuntimeFolderAloneWhenThereIsNoStateFolder) {
    const std::vector<std::filesystem::path> folders =
        pageFoldersFor(std::filesystem::path("/run/user/1000/taxbroker"), std::nullopt);

    ASSERT_EQ(folders.size(), 1U);
    EXPECT_EQ(folders[0], std::filesystem::path("/run/user/1000/taxbroker"));
}

TEST(StartFailurePageTest, LinuxUsesTheStateFolderAloneWhenThereIsNoRuntimeFolder) {
    const std::vector<std::filesystem::path> folders =
        pageFoldersFor(std::nullopt, std::filesystem::path("/home/a/.local/state/taxbroker"));

    ASSERT_EQ(folders.size(), 1U);
    EXPECT_EQ(folders[0], std::filesystem::path("/home/a/.local/state/taxbroker"));
}

TEST(StartFailurePageTest, WithoutAnyFolderNoPageIsWrittenAndRemovingOneIsHarmless) {
    // No XDG_RUNTIME_DIR, no XDG_STATE_HOME and no HOME: there is no folder for the page.
    const EnvLookup noFolders = [](std::string_view) -> std::optional<std::string> {
        return std::nullopt;
    };

    EXPECT_FALSE(writeStartFailurePage(noFolders, "an error", "2.0.0").has_value());

    removeStartFailurePage(noFolders);
}

#else

TEST(StartFailurePageTest, WindowsAndMacosUseTheStateFolderAndIgnoreTheRuntimeFolder) {
    const std::vector<std::filesystem::path> folders =
        pageFoldersFor(std::filesystem::path("/run/user/1000/taxbroker"),
                       std::filesystem::path("/Users/a/state"));

    ASSERT_EQ(folders.size(), 1U);
    EXPECT_EQ(folders[0], std::filesystem::path("/Users/a/state"));
}

TEST(StartFailurePageTest, WindowsAndMacosHaveNoFolderWithoutAStateFolder) {
    EXPECT_TRUE(
        pageFoldersFor(std::filesystem::path("/run/user/1000/taxbroker"), std::nullopt).empty());
}

#endif

#if defined(__APPLE__)

TEST(StartFailurePageTest, MacosWritesThePageInTheStateFolderOfAFakeHome) {
    // A temporary HOME keeps the test out of the real Library folder of the user.
    const std::filesystem::path home =
        std::filesystem::temp_directory_path() / "tbr_start_failure_macos";
    std::filesystem::remove_all(home);
    std::filesystem::create_directories(home);

    const EnvLookup environment = [&home](std::string_view aName) -> std::optional<std::string> {
        if (aName == "HOME")
        {
            return home.string();
        }

        return std::nullopt;
    };

    const std::optional<std::filesystem::path> file =
        writeStartFailurePage(environment, "an error", "2.0.0");

    ASSERT_TRUE(file.has_value());
    EXPECT_EQ(*file,
              home / "Library" / "Application Support" / "TaxBrokerReport" / "start_failed.html");
    EXPECT_TRUE(std::filesystem::exists(*file));

    removeStartFailurePage(environment);

    EXPECT_FALSE(std::filesystem::exists(*file));

    std::filesystem::remove_all(home);
}

#endif

} // namespace
