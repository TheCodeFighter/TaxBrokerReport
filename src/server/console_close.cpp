#include "console_close.hpp"

#if defined(_WIN32)

#include <windows.h>

#include <mutex>
#include <utility>

namespace taxbroker {

namespace {

/// The handler is a plain function, so it finds its object here. Null when none is registered.
/// `sActiveMutex` is held for the whole close event, so the destructor cannot finish while a
/// handler thread still uses the object.
ConsoleCloseStop* sActive = nullptr;
std::mutex sActiveMutex;

/// The function registered with the system; Windows calls it on its own thread.
BOOL WINAPI consoleHandler(DWORD aEvent) {
    return ConsoleCloseStop::dispatch(aEvent) ? TRUE : FALSE;
}

} // namespace

ConsoleCloseStop::ConsoleCloseStop(std::chrono::milliseconds aWaitLimit) : mWaitLimit(aWaitLimit) {
    {
        const std::lock_guard<std::mutex> lock(sActiveMutex);
        sActive = this;
    }

    // A failure leaves the system's default: a close ends the process as before.
    (void)::SetConsoleCtrlHandler(consoleHandler, TRUE);
}

ConsoleCloseStop::~ConsoleCloseStop() {
    (void)::SetConsoleCtrlHandler(consoleHandler, FALSE);

    // Waits for a close event that is still running: its wait ends at `finished` or the limit.
    const std::lock_guard<std::mutex> lock(sActiveMutex);
    sActive = nullptr;
}

bool ConsoleCloseStop::dispatch(const unsigned long aEvent) {
    const std::lock_guard<std::mutex> lock(sActiveMutex);

    return sActive != nullptr && sActive->handleEvent(aEvent);
}

void ConsoleCloseStop::setStop(std::function<void()> aStop) {
    const std::lock_guard<std::mutex> lock(mMutex);
    mStop = std::move(aStop);
}

void ConsoleCloseStop::finished() {
    {
        const std::lock_guard<std::mutex> lock(mMutex);
        mFinished = true;
    }

    mChanged.notify_all();
}

bool ConsoleCloseStop::handleEvent(const unsigned long aEvent) {
    if (aEvent != CTRL_CLOSE_EVENT)
    {
        return false;
    }

    std::unique_lock<std::mutex> lock(mMutex);

    if (!mStop)
    {
        return false;
    }

    const bool first = !mStopRequested;
    mStopRequested = true;
    const std::function<void()> stop = mStop;

    // The stop function runs without the lock: `finished` takes it.
    lock.unlock();

    if (first)
    {
        stop();
    }

    lock.lock();

    // Windows ends the process about 5 seconds after this event, whatever this returns; the wait
    // is shorter so the clean end (launch file removed, log shut down) can finish first.
    (void)mChanged.wait_for(lock, mWaitLimit, [this]() { return mFinished; });

    return true;
}

} // namespace taxbroker

#endif
