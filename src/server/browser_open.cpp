#include "browser_open.hpp"

#include "taxbroker/environment.hpp"

#if defined(_WIN32)
#include <windows.h>

#include <objbase.h>
#include <shellapi.h>

#include <string>
#else
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <fcntl.h>
#include <memory>
#include <mutex>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <string>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <vector>

extern char** environ;
#endif

namespace taxbroker {

#if defined(_WIN32)

bool openInBrowser(const std::filesystem::path& aFile) {
    // The shell may need COM on this thread. The call ends it only when it started it here (S_OK
    // or S_FALSE); a thread that had another mode keeps it.
    const HRESULT initialized =
        ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    const bool startedCom = initialized == S_OK || initialized == S_FALSE;

    // The file name as UTF-16; the browser link is never an argument (the file holds it).
    const std::wstring file = aFile.wstring();

    SHELLEXECUTEINFOW info{};
    info.cbSize = sizeof(info);
    info.fMask = SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI | SEE_MASK_NOCLOSEPROCESS;
    info.lpVerb = L"open";
    info.lpFile = file.c_str();
    info.nShow = SW_SHOWNORMAL;

    // No error dialog: a failure is the false result, which the caller logs.
    const BOOL started = ::ShellExecuteExW(&info);

    if (info.hProcess != nullptr)
    {
        ::CloseHandle(info.hProcess);
    }

    if (startedCom)
    {
        ::CoUninitialize();
    }

    return started != FALSE;
}

#else

namespace {

/// What the thread that reaps a child tells the caller that waits for it.
struct ChildState {
    std::mutex mMutex;
    std::condition_variable mChanged;
    bool mEnded = false;     ///< The child ended (any status).
    bool mSucceeded = false; ///< It ended by itself with exit code 0.
};

/// Starts `aProgram` (a path, or a name searched in PATH when `aSearchPath`) with the arguments
/// after its own name. The standard input and error are `/dev/null`; the standard output is too,
/// or `aOutputFd` when it is not negative. Returns the child, or -1 when it did not start.
pid_t spawnChild(const std::string& aProgram,
                 const bool aSearchPath,
                 const std::vector<std::string>& aArguments,
                 const int aOutputFd) {
    // The argument list needs writable text; posix_spawn does not change it. The first argument
    // is the program's own name, as a shell would pass it.
    std::string program = aProgram;
    std::vector<std::string> texts = aArguments;
    std::vector<char*> arguments;
    arguments.reserve(texts.size() + 2);
    arguments.push_back(program.data());

    for (std::size_t index = 0; index < texts.size(); ++index)
    {
        arguments.push_back(texts[index].data());
    }

    arguments.push_back(nullptr);

    // The child gets no standard streams: its messages would mix into the server output.
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, "/dev/null", O_WRONLY, 0);

    if (aOutputFd >= 0)
    {
        posix_spawn_file_actions_adddup2(&actions, aOutputFd, STDOUT_FILENO);
    }
    else
    {
        posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
    }

    posix_spawnattr_t attributes;
    posix_spawnattr_init(&attributes);

#if defined(POSIX_SPAWN_CLOEXEC_DEFAULT)
    // macOS: the browser program gets none of the server's other open files (the listening
    // socket, the log file) except the three standard streams above.
    posix_spawnattr_setflags(&attributes, POSIX_SPAWN_CLOEXEC_DEFAULT);
#endif

    pid_t child = 0;
    const int error = aSearchPath ? posix_spawnp(&child,
                                                 aProgram.c_str(),
                                                 &actions,
                                                 &attributes,
                                                 arguments.data(),
                                                 environ)
                                  : posix_spawn(&child,
                                                aProgram.c_str(),
                                                &actions,
                                                &attributes,
                                                arguments.data(),
                                                environ);

    posix_spawnattr_destroy(&attributes);
    posix_spawn_file_actions_destroy(&actions);

    return error == 0 ? child : -1;
}

/// Waits for the child to end; true when it ended by itself with exit code 0.
bool waitForChild(const pid_t aChild) {
    int status = 0;

    // Waiting ends the zombie.
    while (waitpid(aChild, &status, 0) < 0)
    {
        if (errno != EINTR)
        {
            return false;
        }
    }

    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

/// Starts `aProgram` with the arguments. A thread reaps the child: the program may run as long as
/// the browser.
bool startProgram(const std::string& aProgram,
                  const bool aSearchPath,
                  const std::vector<std::string>& aArguments) {
    const pid_t child = spawnChild(aProgram, aSearchPath, aArguments, -1);

    if (child < 0)
    {
        return false;
    }

    std::thread([child]() { (void)waitForChild(child); }).detach();

    return true;
}

} // namespace

bool spawnProgram(const std::filesystem::path& aProgram,
                  const std::vector<std::string>& aArguments) {
    return startProgram(utf8FromPath(aProgram), false, aArguments);
}

bool runProgramAndWait(const std::filesystem::path& aProgram,
                       const std::vector<std::string>& aArguments,
                       const std::chrono::milliseconds aLimit) {
    const pid_t child = spawnChild(utf8FromPath(aProgram), false, aArguments, -1);

    if (child < 0)
    {
        return false;
    }

    // A thread reaps the child, so one that outlives the limit is still reaped.
    const std::shared_ptr<ChildState> state = std::make_shared<ChildState>();

    std::thread([child, state]() {
        const bool succeeded = waitForChild(child);
        const std::lock_guard<std::mutex> lock(state->mMutex);

        state->mEnded = true;
        state->mSucceeded = succeeded;
        state->mChanged.notify_all();
    }).detach();

    std::unique_lock<std::mutex> lock(state->mMutex);
    state->mChanged.wait_for(lock, aLimit, [&state]() { return state->mEnded; });

    return state->mEnded && state->mSucceeded;
}

#if defined(__linux__)

std::optional<std::string> runProgramForOutput(const std::filesystem::path& aProgram,
                                               const std::vector<std::string>& aArguments,
                                               const std::chrono::milliseconds aLimit,
                                               const std::size_t aMaxBytes) {
    int pipeEnds[2] = {-1, -1};

    if (::pipe2(pipeEnds, O_CLOEXEC) != 0)
    {
        return std::nullopt;
    }

    const pid_t child = spawnChild(utf8FromPath(aProgram), false, aArguments, pipeEnds[1]);

    // The child has its own copy of the write end; ours must close, or the read never ends.
    ::close(pipeEnds[1]);

    if (child < 0)
    {
        ::close(pipeEnds[0]);

        return std::nullopt;
    }

    const std::chrono::steady_clock::time_point deadline =
        std::chrono::steady_clock::now() + aLimit;
    std::string output;
    bool complete = false;

    while (output.size() <= aMaxBytes)
    {
        const std::chrono::milliseconds left =
            std::chrono::duration_cast<std::chrono::milliseconds>(deadline -
                                                                  std::chrono::steady_clock::now());

        if (left.count() <= 0)
        {
            break;
        }

        pollfd waiting{pipeEnds[0], POLLIN, 0};
        const int ready = ::poll(&waiting, 1, static_cast<int>(left.count()));

        if (ready < 0 && errno == EINTR)
        {
            continue;
        }

        if (ready <= 0)
        {
            break;
        }

        char buffer[128];
        const ssize_t count = ::read(pipeEnds[0], buffer, sizeof(buffer));

        if (count < 0 && errno == EINTR)
        {
            continue;
        }

        if (count < 0)
        {
            break;
        }

        if (count == 0)
        {
            complete = true;

            break;
        }

        output.append(buffer, static_cast<std::size_t>(count));
    }

    ::close(pipeEnds[0]);

    // The output ended: the program should end at once. It gets until the deadline, so one that
    // closes its output and keeps running cannot hold the start of the browser.
    bool ended = false;
    bool succeeded = false;

    while (complete && output.size() <= aMaxBytes)
    {
        int status = 0;
        const pid_t done = ::waitpid(child, &status, WNOHANG);

        if (done == child)
        {
            ended = true;
            succeeded = WIFEXITED(status) && WEXITSTATUS(status) == 0;

            break;
        }

        if (done < 0 && errno != EINTR)
        {
            // Already reaped or lost: nothing is left to kill or wait for.
            ended = true;

            break;
        }

        if (std::chrono::steady_clock::now() >= deadline)
        {
            break;
        }

        ::poll(nullptr, 0, 5);
    }

    // A child that did not end by itself (too slow, too much output) is killed, then reaped here.
    if (!ended)
    {
        ::kill(child, SIGKILL);
        (void)waitForChild(child);
    }

    if (!complete || !succeeded || output.size() > aMaxBytes)
    {
        return std::nullopt;
    }

    return output;
}

#endif

bool openWithProgram(const std::filesystem::path& aProgram, const std::filesystem::path& aFile) {
    return startProgram(utf8FromPath(aProgram), false, {utf8FromPath(aFile)});
}

#if defined(__APPLE__)

bool openInBrowser(const std::filesystem::path& aFile) {
    return openWithProgram("/usr/bin/open", aFile);
}

#elif defined(__linux__)

bool openInBrowser(const std::filesystem::path& aFile) {
    return startProgram("xdg-open", true, {utf8FromPath(aFile)});
}

#else

bool openInBrowser(const std::filesystem::path&) {
    return false;
}

#endif

#endif

} // namespace taxbroker
