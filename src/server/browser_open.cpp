#include "browser_open.hpp"

#include "taxbroker/environment.hpp"

#if defined(_WIN32)
#include <windows.h>

#include <objbase.h>
#include <shellapi.h>

#include <string>
#else
#include <cerrno>
#include <fcntl.h>
#include <spawn.h>
#include <string>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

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

/// Starts `aProgram` (a path, or a name searched in PATH when `aSearchPath`) with `aFile` as its
/// only argument. A thread reaps the child: the program may run as long as the browser.
bool startProgram(const std::string& aProgram, const bool aSearchPath, const std::string& aFile) {
    // The argument list needs writable text; posix_spawn does not change it. The first argument
    // is the program's own name, as a shell would pass it.
    std::string program = aProgram;
    std::string file = aFile;
    char* const arguments[] = {program.data(), file.data(), nullptr};

    // The child gets no standard streams: its messages would mix into the server output.
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, "/dev/null", O_WRONLY, 0);

    posix_spawnattr_t attributes;
    posix_spawnattr_init(&attributes);

#if defined(POSIX_SPAWN_CLOEXEC_DEFAULT)
    // macOS: the browser program gets none of the server's other open files (the listening
    // socket, the log file) except the three standard streams above.
    posix_spawnattr_setflags(&attributes, POSIX_SPAWN_CLOEXEC_DEFAULT);
#endif

    pid_t child = 0;
    const int error =
        aSearchPath
            ? posix_spawnp(&child, aProgram.c_str(), &actions, &attributes, arguments, environ)
            : posix_spawn(&child, aProgram.c_str(), &actions, &attributes, arguments, environ);

    posix_spawnattr_destroy(&attributes);
    posix_spawn_file_actions_destroy(&actions);

    if (error != 0)
    {
        return false;
    }

    std::thread([child]() {
        int status = 0;

        // Waiting ends the zombie; the result is not used.
        while (waitpid(child, &status, 0) < 0 && errno == EINTR)
        {
        }
    }).detach();

    return true;
}

} // namespace

bool openWithProgram(const std::filesystem::path& aProgram, const std::filesystem::path& aFile) {
    return startProgram(utf8FromPath(aProgram), false, utf8FromPath(aFile));
}

#if defined(__APPLE__)

bool openInBrowser(const std::filesystem::path& aFile) {
    return openWithProgram("/usr/bin/open", aFile);
}

#elif defined(__linux__)

bool openInBrowser(const std::filesystem::path& aFile) {
    return startProgram("xdg-open", true, utf8FromPath(aFile));
}

#else

bool openInBrowser(const std::filesystem::path&) {
    return false;
}

#endif

#endif

} // namespace taxbroker
