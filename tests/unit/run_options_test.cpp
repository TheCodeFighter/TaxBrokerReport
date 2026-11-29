#include "../support/log_capture.hpp"

#include "taxbroker/application_run.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace {
using namespace taxbroker;

// The default the reader keeps, written out per platform: 4 on Windows, 1 on Linux and macOS.
#if defined(_WIN32)
constexpr std::size_t kPlatformDefault = 4;
#else
constexpr std::size_t kPlatformDefault = 1;
#endif

/// A lookup that knows only `TBR_PARSE_WORKERS`, with the given value or none.
EnvLookup lookupOf(const std::optional<std::string>& aValue) {
    return [aValue](std::string_view aName) -> std::optional<std::string> {
        if (aName == "TBR_PARSE_WORKERS")
        {
            return aValue;
        }

        return std::nullopt;
    };
}

TEST(RunOptionsTest, TheVariableNotSetKeepsTheDefault) {
    const LogCapture log;

    const ApplicationRunOptions options = runOptionsFromEnvironment(lookupOf(std::nullopt));

    EXPECT_EQ(options.mParseWorkerLimit, kPlatformDefault);
    EXPECT_TRUE(options.mParseStartOrder.empty());
    EXPECT_EQ(log.text(), "");
}

TEST(RunOptionsTest, AnEmptyVariableKeepsTheDefaultWithoutAWarning) {
    const LogCapture log;

    const ApplicationRunOptions options = runOptionsFromEnvironment(lookupOf(std::string{}));

    EXPECT_EQ(options.mParseWorkerLimit, kPlatformDefault);
    EXPECT_TRUE(options.mParseStartOrder.empty());
    EXPECT_EQ(log.text(), "");
}

TEST(RunOptionsTest, OneIsTheSequentialLimit) {
    const LogCapture log;

    const ApplicationRunOptions options = runOptionsFromEnvironment(lookupOf(std::string{"1"}));

    EXPECT_EQ(options.mParseWorkerLimit, 1U);
    EXPECT_TRUE(options.mParseStartOrder.empty());
    EXPECT_EQ(log.text(), "");
}

TEST(RunOptionsTest, FourSetsTheLimit) {
    const LogCapture log;

    const ApplicationRunOptions options = runOptionsFromEnvironment(lookupOf(std::string{"4"}));

    EXPECT_EQ(options.mParseWorkerLimit, 4U);
    EXPECT_TRUE(options.mParseStartOrder.empty());
    EXPECT_EQ(log.text(), "");
}

TEST(RunOptionsTest, SixteenIsTheHighestLimit) {
    const LogCapture log;

    const ApplicationRunOptions options = runOptionsFromEnvironment(lookupOf(std::string{"16"}));

    EXPECT_EQ(options.mParseWorkerLimit, 16U);
    EXPECT_TRUE(options.mParseStartOrder.empty());
    EXPECT_EQ(log.text(), "");
}

TEST(RunOptionsTest, ASeventeenKeepsTheDefaultAndWarnsWithoutTheValue) {
    const LogCapture log;

    const ApplicationRunOptions options = runOptionsFromEnvironment(lookupOf(std::string{"17"}));

    EXPECT_EQ(options.mParseWorkerLimit, kPlatformDefault);
    EXPECT_TRUE(options.mParseStartOrder.empty());
    EXPECT_EQ(log.count("TBR_PARSE_WORKERS is not a whole number from 1 to 16"), 1U);

    // Only the text from the message on: the timestamp before it holds 17 at second 17.
    const std::string logText = log.text();
    const std::size_t messageStart = logText.find("TBR_PARSE_WORKERS");

    ASSERT_NE(messageStart, std::string::npos);
    EXPECT_EQ(logText.find("17", messageStart), std::string::npos);
}

TEST(RunOptionsTest, ZeroKeepsTheDefaultAndWarns) {
    const LogCapture log;

    const ApplicationRunOptions options = runOptionsFromEnvironment(lookupOf(std::string{"0"}));

    EXPECT_EQ(options.mParseWorkerLimit, kPlatformDefault);
    EXPECT_TRUE(options.mParseStartOrder.empty());
    EXPECT_EQ(log.count("TBR_PARSE_WORKERS is not a whole number from 1 to 16"), 1U);
}

TEST(RunOptionsTest, AMinusSignKeepsTheDefaultAndWarns) {
    const LogCapture log;

    const ApplicationRunOptions options = runOptionsFromEnvironment(lookupOf(std::string{"-4"}));

    EXPECT_EQ(options.mParseWorkerLimit, kPlatformDefault);
    EXPECT_TRUE(options.mParseStartOrder.empty());
    EXPECT_EQ(log.count("TBR_PARSE_WORKERS is not a whole number from 1 to 16"), 1U);
}

TEST(RunOptionsTest, APlusSignKeepsTheDefaultAndWarns) {
    const LogCapture log;

    const ApplicationRunOptions options = runOptionsFromEnvironment(lookupOf(std::string{"+4"}));

    EXPECT_EQ(options.mParseWorkerLimit, kPlatformDefault);
    EXPECT_TRUE(options.mParseStartOrder.empty());
    EXPECT_EQ(log.count("TBR_PARSE_WORKERS is not a whole number from 1 to 16"), 1U);
}

TEST(RunOptionsTest, ALeadingSpaceKeepsTheDefaultAndWarns) {
    const LogCapture log;

    const ApplicationRunOptions options = runOptionsFromEnvironment(lookupOf(std::string{" 4"}));

    EXPECT_EQ(options.mParseWorkerLimit, kPlatformDefault);
    EXPECT_TRUE(options.mParseStartOrder.empty());
    EXPECT_EQ(log.count("TBR_PARSE_WORKERS is not a whole number from 1 to 16"), 1U);
}

TEST(RunOptionsTest, ATrailingLetterKeepsTheDefaultAndWarns) {
    const LogCapture log;

    const ApplicationRunOptions options = runOptionsFromEnvironment(lookupOf(std::string{"4x"}));

    EXPECT_EQ(options.mParseWorkerLimit, kPlatformDefault);
    EXPECT_TRUE(options.mParseStartOrder.empty());
    EXPECT_EQ(log.count("TBR_PARSE_WORKERS is not a whole number from 1 to 16"), 1U);
}

TEST(RunOptionsTest, AWordKeepsTheDefaultAndWarns) {
    const LogCapture log;

    const ApplicationRunOptions options = runOptionsFromEnvironment(lookupOf(std::string{"four"}));

    EXPECT_EQ(options.mParseWorkerLimit, kPlatformDefault);
    EXPECT_TRUE(options.mParseStartOrder.empty());
    EXPECT_EQ(log.count("TBR_PARSE_WORKERS is not a whole number from 1 to 16"), 1U);
    EXPECT_EQ(log.text().find("four"), std::string::npos);
}

TEST(RunOptionsTest, ANumberTooLongToStoreKeepsTheDefaultAndWarns) {
    const LogCapture log;

    const ApplicationRunOptions options =
        runOptionsFromEnvironment(lookupOf(std::string{"99999999999999999999"}));

    EXPECT_EQ(options.mParseWorkerLimit, kPlatformDefault);
    EXPECT_TRUE(options.mParseStartOrder.empty());
    EXPECT_EQ(log.count("TBR_PARSE_WORKERS is not a whole number from 1 to 16"), 1U);
}

TEST(RunOptionsTest, ALeadingZeroIsStillAWholeNumber) {
    const LogCapture log;

    const ApplicationRunOptions options = runOptionsFromEnvironment(lookupOf(std::string{"04"}));

    EXPECT_EQ(options.mParseWorkerLimit, 4U);
    EXPECT_TRUE(options.mParseStartOrder.empty());
    EXPECT_EQ(log.text(), "");
}

TEST(RunOptionsTest, ALeadingZeroBeforeSixteenIsStillAWholeNumber) {
    const LogCapture log;

    const ApplicationRunOptions options = runOptionsFromEnvironment(lookupOf(std::string{"016"}));

    EXPECT_EQ(options.mParseWorkerLimit, 16U);
    EXPECT_TRUE(options.mParseStartOrder.empty());
    EXPECT_EQ(log.text(), "");
}

} // namespace
