#include "server/console_close.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <thread>

#include <windows.h>

namespace {
using namespace taxbroker;

/// Counts the stop calls; `finishes` decides whether the stop also ends the wait at once.
struct StopCounter {
    std::atomic<int> calls{0};

    std::function<void()> stop(ConsoleCloseStop& aClose, bool aFinishes) {
        return [this, &aClose, aFinishes]() {
            ++calls;

            if (aFinishes)
            {
                aClose.finished();
            }
        };
    }
};

TEST(ConsoleCloseTest, CloseStopsTheServerAndWaitsForTheEnd) {
    ConsoleCloseStop consoleClose(std::chrono::milliseconds(4000));
    StopCounter counter;
    consoleClose.setStop(counter.stop(consoleClose, true));

    EXPECT_TRUE(consoleClose.handleEvent(CTRL_CLOSE_EVENT));
    EXPECT_EQ(counter.calls.load(), 1);
}

TEST(ConsoleCloseTest, CtrlCIsLeftToTheNextHandler) {
    ConsoleCloseStop consoleClose(std::chrono::milliseconds(4000));
    StopCounter counter;
    consoleClose.setStop(counter.stop(consoleClose, true));

    EXPECT_FALSE(consoleClose.handleEvent(CTRL_C_EVENT));
    EXPECT_FALSE(consoleClose.handleEvent(CTRL_BREAK_EVENT));
    EXPECT_FALSE(consoleClose.handleEvent(CTRL_LOGOFF_EVENT));
    EXPECT_FALSE(consoleClose.handleEvent(CTRL_SHUTDOWN_EVENT));
    EXPECT_EQ(counter.calls.load(), 0);
}

TEST(ConsoleCloseTest, CloseBeforeTheServerListensIsLeftToTheSystem) {
    ConsoleCloseStop consoleClose(std::chrono::milliseconds(4000));

    EXPECT_FALSE(consoleClose.handleEvent(CTRL_CLOSE_EVENT));
}

TEST(ConsoleCloseTest, CloseReturnsAfterTheLimitWhenTheEndNeverComes) {
    ConsoleCloseStop consoleClose(std::chrono::milliseconds(50));
    StopCounter counter;
    consoleClose.setStop(counter.stop(consoleClose, false));

    const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();

    EXPECT_TRUE(consoleClose.handleEvent(CTRL_CLOSE_EVENT));

    const std::chrono::steady_clock::duration took = std::chrono::steady_clock::now() - start;

    EXPECT_EQ(counter.calls.load(), 1);

    // The wait is 50 ms: at least that long, and far below the 4 s of the program.
    EXPECT_GE(took, std::chrono::milliseconds(50));
    EXPECT_LT(took, std::chrono::seconds(4));
}

TEST(ConsoleCloseTest, SecondCloseDoesNotStopTwice) {
    ConsoleCloseStop consoleClose(std::chrono::milliseconds(4000));
    StopCounter counter;
    consoleClose.setStop(counter.stop(consoleClose, true));

    EXPECT_TRUE(consoleClose.handleEvent(CTRL_CLOSE_EVENT));
    EXPECT_TRUE(consoleClose.handleEvent(CTRL_CLOSE_EVENT));
    EXPECT_EQ(counter.calls.load(), 1);
}

TEST(ConsoleCloseTest, DestroyWaitsForARunningClose) {
    std::unique_ptr<ConsoleCloseStop> consoleClose =
        std::make_unique<ConsoleCloseStop>(std::chrono::milliseconds(400));
    StopCounter counter;
    consoleClose->setStop(counter.stop(*consoleClose, false));

    // The close runs on another thread, as in Windows; the stop never ends the wait.
    std::thread handler([]() { EXPECT_TRUE(ConsoleCloseStop::dispatch(CTRL_CLOSE_EVENT)); });

    // The stop was called, so the handler thread is inside its 400 ms wait.
    while (counter.calls.load() != 1)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }

    const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();

    consoleClose.reset();

    const std::chrono::steady_clock::duration took = std::chrono::steady_clock::now() - start;

    handler.join();

    // The destructor waited for the rest of the wait: at least 200 ms is certain.
    EXPECT_GE(took, std::chrono::milliseconds(200));
}

} // namespace
