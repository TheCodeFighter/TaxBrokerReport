#include "report_command.hpp"
#include "taxbroker/console_code_page.hpp"
#include "taxbroker/logging.hpp"

#include <spdlog/spdlog.h>

#if defined(_WIN32)
#include <windows.h>
#endif

#include <exception>
#include <iostream>
#include <string>
#include <vector>

namespace {

/// Runs the command; an exception never leaves, so the console guard and the logger always end.
int runGuarded(const std::vector<std::string>& aArguments) {
    // UTF-8 in the console for the run (questions are answered in it too); the old code pages
    // come back when the guard ends.
    const taxbroker::ConsoleCodePage console(taxbroker::ConsoleCodePage::Streams::InputAndOutput);

    try
    {
        return taxbroker::cli::runCli(aArguments, std::cin, std::cout, std::cerr);
    } catch (const std::exception&)
    {
        // The text of the exception is not printed or logged: it may name a file of the user.
        LOG_ERROR("an unexpected exception stopped the command");
    } catch (...)
    { LOG_ERROR("an unexpected error stopped the command"); }

    std::cerr << "taxbroker: an unexpected error stopped the program.\n";

    return 1;
}

} // namespace

int main(int aArgc, char** aArgv) {
#if defined(_WIN32)
    // Only the system folder for DLLs loaded while the program runs; a failure is ignored (the
    // link flag still covers the imported DLLs).
    ::SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
#endif

    const std::vector<std::string> arguments(aArgv + 1, aArgv + aArgc);

    // Called just one time!
    taxbroker::InitializeLogger();

    const int exitCode = runGuarded(arguments);

    // Called just one time!
    spdlog::shutdown();

    return exitCode;
}
