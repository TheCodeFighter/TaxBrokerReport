#include "../support/chrono_printers.hpp"

#include "taxbroker/event_metadata.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <optional>

namespace {

using namespace taxbroker;

Date makeDate(int aYear, unsigned aMonth, unsigned aDay) {
    const auto calendarDate =
        std::chrono::year{aYear} / std::chrono::month{aMonth} / std::chrono::day{aDay};
    return Date{std::chrono::sys_days{calendarDate}.time_since_epoch()};
}

TEST(ChronoPrintersTest, PrintsADateWithTwoDigitMonthAndDay) {
    EXPECT_EQ(testing::PrintToString(makeDate(2024, 1, 15)), "2024-01-15");
    EXPECT_EQ(testing::PrintToString(makeDate(2025, 11, 4)), "2025-11-04");
}

TEST(ChronoPrintersTest, PrintsDatesAroundTheEpochAndLeapDay) {
    EXPECT_EQ(testing::PrintToString(makeDate(1970, 1, 1)), "1970-01-01");
    EXPECT_EQ(testing::PrintToString(makeDate(1969, 12, 31)), "1969-12-31");
    EXPECT_EQ(testing::PrintToString(makeDate(2024, 2, 29)), "2024-02-29");
}

TEST(ChronoPrintersTest, PrintsAnOptionalDateAndAnEmptyOptional) {
    EXPECT_EQ(testing::PrintToString(std::optional<Date>{makeDate(2024, 3, 1)}), "(2024-03-01)");
    EXPECT_EQ(testing::PrintToString(std::optional<Date>{}), "(nullopt)");
}

TEST(ChronoPrintersTest, PrintsASourceTimestampWithTimeOfDayAndMilliseconds) {
    const SourceTimestamp stamp{
        std::chrono::sys_days{std::chrono::year{2024} / std::chrono::month{3} / std::chrono::day{9}}
            .time_since_epoch() +
        std::chrono::hours{7} + std::chrono::minutes{5} + std::chrono::seconds{3} +
        std::chrono::milliseconds{42}};

    EXPECT_EQ(testing::PrintToString(stamp), "2024-03-09 07:05:03.042");
}

TEST(ChronoPrintersTest, PrintsAWeekdayByName) {
    EXPECT_EQ(testing::PrintToString(std::chrono::Sunday), "Sun");
    EXPECT_EQ(testing::PrintToString(std::chrono::Wednesday), "Wed");
    EXPECT_EQ(testing::PrintToString(std::chrono::Saturday), "Sat");
}

TEST(ChronoPrintersTest, PrintsADurationWithItsCountAndPeriod) {
    EXPECT_EQ(testing::PrintToString(std::chrono::milliseconds{5}), "5[1/1000]s");
    EXPECT_EQ(testing::PrintToString(std::chrono::seconds{120}), "120[1/1]s");
    EXPECT_EQ(testing::PrintToString(std::chrono::hours{2}), "2[3600/1]s");
}

} // namespace
