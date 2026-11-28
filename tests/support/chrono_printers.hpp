#pragma once

// How GoogleTest prints a date in a failed comparison. Without this, libc++ prints a
// `std::chrono` time point with `std::format`, which needs `std::to_chars` for floating point
// and that is only available from macOS 13.3 (the build targets macOS 11.0). The header is
// force-included into every test target (see tests/CMakeLists.txt), so every `EXPECT_EQ` on a
// `Date`, `SourceTimestamp`, weekday or duration sees it.
//
// `PrintTo` is found through argument-dependent lookup, so it has to be in `std::chrono`, the
// namespace of the time point. That is the only place GoogleTest looks for a standard type.
// Adding a declaration to `std` is not allowed by the C++ standard, so this is a known exception:
// it is test-only, and ADL finds a printer for `Date` and `SourceTimestamp` nowhere else.

#include <chrono>
#include <iomanip>
#include <ostream>
#include <ratio>

namespace std::chrono {

/// Prints `YYYY-MM-DD`, followed by ` HH:MM:SS.mmm` when the time point is finer than a day.
template <class Duration> void PrintTo(const sys_time<Duration>& aTime, std::ostream* aOut) {
    const auto wholeDays = floor<days>(aTime);
    const year_month_day date{wholeDays};

    const auto savedFill = aOut->fill('0');
    *aOut << std::setw(4) << int(date.year()) << '-' << std::setw(2) << unsigned(date.month())
          << '-' << std::setw(2) << unsigned(date.day());

    if constexpr (!std::ratio_greater_equal_v<typename Duration::period, std::ratio<86400>>)
    {
        const hh_mm_ss<milliseconds> time{duration_cast<milliseconds>(aTime - wholeDays)};
        *aOut << ' ' << std::setw(2) << time.hours().count() << ':' << std::setw(2)
              << time.minutes().count() << ':' << std::setw(2) << time.seconds().count() << '.'
              << std::setw(3) << time.subseconds().count();
    }

    aOut->fill(savedFill);
}

/// Prints a weekday as its English short name, or its number when it is not 0 to 6.
inline void PrintTo(const weekday& aWeekday, std::ostream* aOut) {
    const unsigned number = aWeekday.c_encoding();
    if (number < 7)
    {
        constexpr const char* kNames[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
        *aOut << kNames[number];
    }
    else
    {
        *aOut << number << " is not a weekday";
    }
}

/// Prints a duration as its count and its period, for example `5[1/1000]s` for 5 milliseconds.
template <class Rep, class Period>
void PrintTo(const duration<Rep, Period>& aDuration, std::ostream* aOut) {
    *aOut << aDuration.count() << '[' << Period::num << '/' << Period::den << "]s";
}

} // namespace std::chrono
