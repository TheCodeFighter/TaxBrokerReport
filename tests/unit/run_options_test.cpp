#include "../support/log_capture.hpp"

#include "taxbroker/application_run.hpp"

#include <gtest/gtest.h>

#include <optional>
#include <string>
#include <string_view>

namespace {
using namespace taxbroker;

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

    EXPECT_EQ(options.mParseWorkerLimit, 1U); // The default on Linux.
    EXPECT_TRUE(options.mParseStartOrder.empty());
    EXPECT_EQ(log.text(), "");
}

TEST(RunOptionsTest, AnEmptyVariableKeepsTheDefaultWithoutAWarning) {
    const LogCapture log;

    const ApplicationRunOptions options = runOptionsFromEnvironment(lookupOf(std::string{}));

    EXPECT_EQ(options.mParseWorkerLimit, 1U);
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

    EXPECT_EQ(options.mParseWorkerLimit, 1U);
    EXPECT_TRUE(options.mParseStartOrder.empty());
    EXPECT_EQ(log.count("TBR_PARSE_WORKERS is not a whole number from 1 to 16"), 1U);
    EXPECT_EQ(log.text().find("17"), std::string::npos);
}

TEST(RunOptionsTest, ZeroKeepsTheDefaultAndWarns) {
    const LogCapture log;

    const ApplicationRunOptions options = runOptionsFromEnvironment(lookupOf(std::string{"0"}));

    EXPECT_EQ(options.mParseWorkerLimit, 1U);
    EXPECT_TRUE(options.mParseStartOrder.empty());
    EXPECT_EQ(log.count("TBR_PARSE_WORKERS is not a whole number from 1 to 16"), 1U);
}

TEST(RunOptionsTest, AMinusSignKeepsTheDefaultAndWarns) {
    const LogCapture log;

    const ApplicationRunOptions options = runOptionsFromEnvironment(lookupOf(std::string{"-4"}));

    EXPECT_EQ(options.mParseWorkerLimit, 1U);
    EXPECT_TRUE(options.mParseStartOrder.empty());
    EXPECT_EQ(log.count("TBR_PARSE_WORKERS is not a whole number from 1 to 16"), 1U);
}

TEST(RunOptionsTest, APlusSignKeepsTheDefaultAndWarns) {
    const LogCapture log;

    const ApplicationRunOptions options = runOptionsFromEnvironment(lookupOf(std::string{"+4"}));

    EXPECT_EQ(options.mParseWorkerLimit, 1U);
    EXPECT_TRUE(options.mParseStartOrder.empty());
    EXPECT_EQ(log.count("TBR_PARSE_WORKERS is not a whole number from 1 to 16"), 1U);
}

TEST(RunOptionsTest, ALeadingSpaceKeepsTheDefaultAndWarns) {
    const LogCapture log;

    const ApplicationRunOptions options = runOptionsFromEnvironment(lookupOf(std::string{" 4"}));

    EXPECT_EQ(options.mParseWorkerLimit, 1U);
    EXPECT_TRUE(options.mParseStartOrder.empty());
    EXPECT_EQ(log.count("TBR_PARSE_WORKERS is not a whole number from 1 to 16"), 1U);
}

TEST(RunOptionsTest, ATrailingLetterKeepsTheDefaultAndWarns) {
    const LogCapture log;

    const ApplicationRunOptions options = runOptionsFromEnvironment(lookupOf(std::string{"4x"}));

    EXPECT_EQ(options.mParseWorkerLimit, 1U);
    EXPECT_TRUE(options.mParseStartOrder.empty());
    EXPECT_EQ(log.count("TBR_PARSE_WORKERS is not a whole number from 1 to 16"), 1U);
}

TEST(RunOptionsTest, AWordKeepsTheDefaultAndWarns) {
    const LogCapture log;

    const ApplicationRunOptions options = runOptionsFromEnvironment(lookupOf(std::string{"four"}));

    EXPECT_EQ(options.mParseWorkerLimit, 1U);
    EXPECT_TRUE(options.mParseStartOrder.empty());
    EXPECT_EQ(log.count("TBR_PARSE_WORKERS is not a whole number from 1 to 16"), 1U);
    EXPECT_EQ(log.text().find("four"), std::string::npos);
}

TEST(RunOptionsTest, ANumberTooLongToStoreKeepsTheDefaultAndWarns) {
    const LogCapture log;

    const ApplicationRunOptions options =
        runOptionsFromEnvironment(lookupOf(std::string{"99999999999999999999"}));

    EXPECT_EQ(options.mParseWorkerLimit, 1U);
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
