#pragma once

#if defined(_WIN32)

#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>

namespace taxbroker {

/// Makes closing the console window stop the server like Ctrl+C. The handler asks the server to
/// stop and waits a limited time for the clean end. Only one object exists at a time.
class ConsoleCloseStop {
  public:
    /// Registers the console handler; `aWaitLimit` is the longest wait for `finished`.
    explicit ConsoleCloseStop(std::chrono::milliseconds aWaitLimit);
    ~ConsoleCloseStop();

    ConsoleCloseStop(const ConsoleCloseStop&) = delete;
    ConsoleCloseStop& operator=(const ConsoleCloseStop&) = delete;

    /// Sets the function that asks the server to stop. Until it is set, a close is not handled:
    /// the system ends the process, as nothing has to be cleaned up yet.
    void setStop(std::function<void()> aStop);

    /// Called by main when the server is done and the log is shut down.
    void finished();

    /// Handles one console control event (a DWORD); true when the event was a close that this
    /// object answered. Other events (Ctrl+C, Ctrl+Break, logoff, shutdown) go on to the next
    /// handler, which the C runtime turns into SIGINT.
    bool handleEvent(unsigned long aEvent);

    /// What the system handler calls: finds the one registered object and runs `handleEvent`. The
    /// destructor waits for a running call, so the object is never used after it is destroyed.
    static bool dispatch(unsigned long aEvent);

  private:
    std::chrono::milliseconds mWaitLimit;
    std::mutex mMutex;
    std::condition_variable mChanged;
    std::function<void()> mStop; ///< Empty until `setStop`.
    bool mStopRequested = false; ///< True after the first close.
    bool mFinished = false;      ///< True after `finished`.
};

} // namespace taxbroker

#endif
