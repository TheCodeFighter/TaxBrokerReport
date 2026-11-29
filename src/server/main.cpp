#include "app_window.hpp"
#include "browser_open.hpp"
#include "console_close.hpp"
#include "server.hpp"
#include "server_config.hpp"
#include "state_folder.hpp"

#include "taxbroker/build_info.hpp"
#include "taxbroker/input_file.hpp"
#include "taxbroker/logging.hpp"

#include "taxbroker/console_code_page.hpp"

#include <spdlog/spdlog.h>

#if defined(_WIN32)
#include <windows.h>
#endif

#include <chrono>
#include <cstdint>
#include <exception>
#include <functional>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

int main(int aArgc, char** aArgv) {
#if defined(_WIN32)
    // Only the system folder for DLLs loaded while the program runs; a failure is ignored (the
    // link flag still covers the imported DLLs).
    ::SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
#endif

    const std::vector<std::string> arguments(aArgv + 1, aArgv + aArgc);

    // Before the logger: the version starts nothing (no log file, no server, no launch file).
    if (taxbroker::isVersionRequest(arguments))
    {
        std::cout << taxbroker::buildInfoText() << '\n';

        return 0;
    }

    // Called just one time!
    taxbroker::InitializeLogger();
    taxbroker::logProgramStart("server");

    taxbroker::ServerHooks hooks;
    hooks.mOpener = taxbroker::openInBrowser;
    hooks.mHandleSignals = true;
    hooks.mMaxFileBytes = taxbroker::kMaxInputFileBytes;
    hooks.mRunOptions = taxbroker::runOptionsFromEnvironment(taxbroker::systemEnvironment());

    hooks.mNoLoginLimit = taxbroker::kNoLoginLimit;
    hooks.mIdleLimit = taxbroker::kIdleLimit;
    hooks.mClosedPageLimit = taxbroker::kClosedPageLimit;

#if defined(_WIN32)
    // Closing the console window stops the server like Ctrl+C. The handler waits at most 4 seconds
    // for the clean end (launch file removed, log shut down); Windows ends the process about 5
    // seconds after the close event whatever the handler does.
    taxbroker::ConsoleCloseStop consoleClose(std::chrono::milliseconds{4000});
    hooks.mOnListening = [&consoleClose](std::uint16_t, std::function<void()> aStop) {
        consoleClose.setStop(std::move(aStop));
    };
#endif

    // UTF-8 in the console for the run; the server reads no console input.
    const taxbroker::ConsoleCodePage console(taxbroker::ConsoleCodePage::Streams::OutputOnly);

    int exitCode = 1;

    try
    {
#if TAXBROKER_APP_WINDOW
        // An app window of a Chromium browser with a private profile; else the default browser
        // tab. Without a state folder (a bad HOME) the tab stays, and the server starts as before.
        try
        {
            hooks.mOpener = taxbroker::makeAppWindowOpener(
                taxbroker::systemEnvironment(),
                taxbroker::stateFolder(taxbroker::systemEnvironment()) / "browser",
                taxbroker::openInBrowser);
        } catch (const std::exception&)
        {
            // The text may name a folder of the user: it is not logged.
        }
#endif

        exitCode =
            taxbroker::StartServer(taxbroker::systemEnvironment(), std::cout, std::cerr, hooks);
    } catch (const std::exception&)
    {
        // The text of the exception is not printed or logged: it may name a file of the user.
        LOG_ERROR("an unexpected exception stopped the server");
        std::cerr << "taxbroker_server: an unexpected error stopped the program.\n";
    } catch (...)
    {
        LOG_ERROR("an unexpected error stopped the server");
        std::cerr << "taxbroker_server: an unexpected error stopped the program.\n";
    }

    // Called just one time!
    spdlog::shutdown();

#if defined(_WIN32)
    consoleClose.finished();
#endif

    return exitCode;
}
