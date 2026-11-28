#include "taxbroker/console_code_page.hpp"

#if defined(_WIN32)
#include <windows.h>
#endif

namespace taxbroker {

#if defined(_WIN32)

ConsoleCodePage::ConsoleCodePage(Streams aStreams) {
    // Both calls give 0 when the program has no console (started without a window).
    mOldOutput = ::GetConsoleOutputCP();
    mOldInput = ::GetConsoleCP();

    if (mOldOutput != 0)
    {
        mOutputChanged = ::SetConsoleOutputCP(CP_UTF8) != 0;
    }

    if (aStreams == Streams::InputAndOutput && mOldInput != 0)
    {
        mInputChanged = ::SetConsoleCP(CP_UTF8) != 0;
    }
}

ConsoleCodePage::~ConsoleCodePage() {
    if (mOutputChanged)
    {
        ::SetConsoleOutputCP(mOldOutput);
    }

    if (mInputChanged)
    {
        ::SetConsoleCP(mOldInput);
    }
}

#else

ConsoleCodePage::ConsoleCodePage(Streams) {}

ConsoleCodePage::~ConsoleCodePage() = default;

#endif

} // namespace taxbroker
