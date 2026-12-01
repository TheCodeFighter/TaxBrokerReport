#include "../support/log_capture.hpp"
#include "taxbroker/build_info.hpp"

#include <gtest/gtest.h>

#include <string>
#include <string_view>

namespace {
using namespace taxbroker;

#if defined(_WIN32)
constexpr std::string_view kSystem = "windows";
constexpr std::string_view kProcessors[] = {"x86_64", "aarch64"};
#elif defined(__APPLE__)
constexpr std::string_view kSystem = "macos";
constexpr std::string_view kProcessors[] = {"aarch64", "x86_64"};
#else
constexpr std::string_view kSystem = "linux";
constexpr std::string_view kProcessors[] = {"x86_64", "aarch64"};
#endif

TEST(BuildInfoTest, TheVersionIsTheProjectVersion) {
    EXPECT_EQ(buildVersion(), "2.0.0");
    EXPECT_EQ(buildInfoText(), "TaxBrokerReport 2.0.0");
}

TEST(BuildInfoTest, TheVersionLabelAddsTheReleaseStageForTheFooterTheLogAndTheSupportReport) {
    // The stage is `beta` while TBR_RELEASE_STAGE in CMakeLists.txt says so; the version number
    // and `--version` (buildInfoText) never carry it, so the packages keep `2.0.0`.
    EXPECT_EQ(buildVersionLabel(), "2.0.0 (beta)");
    EXPECT_EQ(buildInfoText(), "TaxBrokerReport 2.0.0");
}

TEST(BuildInfoTest, ThePlatformTextHoldsOnlyCompileTimeFacts) {
    const std::string text = buildPlatformText();

    // The build type, then the operating system and the processor.
    const std::string system = std::string{kSystem} + " ";

    EXPECT_TRUE(text.starts_with("debug, " + system) || text.starts_with("release, " + system))
        << text;
    EXPECT_TRUE(text.ends_with(" x86_64") || text.ends_with(" aarch64")) << text;
}

TEST(BuildInfoTest, TheBuildTypeAndTheSystemAreTheTwoPartsOfThePlatformText) {
    EXPECT_TRUE(buildTypeName() == "debug" || buildTypeName() == "release");
    EXPECT_TRUE(buildSystemName() == std::string{kSystem} + " " + std::string{kProcessors[0]} ||
                buildSystemName() == std::string{kSystem} + " " + std::string{kProcessors[1]})
        << buildSystemName();
    EXPECT_EQ(buildPlatformText(), std::string{buildTypeName()} + ", " + buildSystemName());
}

TEST(BuildInfoTest, TheStartLineNamesTheProgramAndNothingPrivate) {
    LogCapture log;

    logProgramStart("report");

    EXPECT_EQ(log.count("TaxBrokerReport 2.0.0 (beta) started: report ("), 1U);
    EXPECT_EQ(log.count("/"), 0U); // no path
    EXPECT_EQ(log.count(", " + std::string{kSystem} + " "), 1U);
}

} // namespace
