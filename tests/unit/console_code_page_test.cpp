#include "taxbroker/console_code_page.hpp"

#include <gtest/gtest.h>

#if defined(_WIN32)
#include <windows.h>
#endif

namespace {
using namespace taxbroker;

#if defined(_WIN32)

TEST(ConsoleCodePageTest, TheConsoleIsUtf8InsideAndTheOldCodePagesComeBack) {
    // The CI runner gives its steps a console, a local run may not: both outcomes are checked.
    const UINT outputBefore = ::GetConsoleOutputCP();
    const UINT inputBefore = ::GetConsoleCP();

    {
        const ConsoleCodePage guard(ConsoleCodePage::Streams::InputAndOutput);

        // 65001 is the code page of UTF-8; with no console both calls give 0 and stay 0.
        EXPECT_EQ(::GetConsoleOutputCP(), outputBefore == 0 ? 0U : 65001U);
        EXPECT_EQ(::GetConsoleCP(), inputBefore == 0 ? 0U : 65001U);
    }

    EXPECT_EQ(::GetConsoleOutputCP(), outputBefore);
    EXPECT_EQ(::GetConsoleCP(), inputBefore);
}

TEST(ConsoleCodePageTest, OutputOnlyLeavesTheInputCodePageAlone) {
    const UINT outputBefore = ::GetConsoleOutputCP();
    const UINT inputBefore = ::GetConsoleCP();

    {
        const ConsoleCodePage guard(ConsoleCodePage::Streams::OutputOnly);

        EXPECT_EQ(::GetConsoleOutputCP(), outputBefore == 0 ? 0U : 65001U);
        EXPECT_EQ(::GetConsoleCP(), inputBefore);
    }

    EXPECT_EQ(::GetConsoleOutputCP(), outputBefore);
    EXPECT_EQ(::GetConsoleCP(), inputBefore);
}

#else

TEST(ConsoleCodePageTest, ItDoesNothingOffWindows) {
    // Only that it can be made and ended: there is no code page to read on this platform.
    const ConsoleCodePage input(ConsoleCodePage::Streams::InputAndOutput);
    const ConsoleCodePage output(ConsoleCodePage::Streams::OutputOnly);

    SUCCEED();
}

#endif

} // namespace
