#pragma once

namespace taxbroker {

/// Sets the console to UTF-8 for the lifetime of the object and puts the old code pages back in
/// the destructor, so `č`, `š` and `ž` are not garbled in `cmd` and PowerShell (the setting
/// belongs to the console window, which outlives the program). Windows only: it does nothing on
/// other platforms and when the program has no console.
class ConsoleCodePage {
  public:
    /// What to switch: the program that asks questions reads the console too.
    enum class Streams {
        OutputOnly,     ///< Only the output code page.
        InputAndOutput, ///< The input and the output code page.
    };

    /// Switches the code pages that aStreams names to UTF-8.
    explicit ConsoleCodePage(Streams aStreams);
    ~ConsoleCodePage();

    ConsoleCodePage(const ConsoleCodePage&) = delete;
    ConsoleCodePage& operator=(const ConsoleCodePage&) = delete;

  private:
#if defined(_WIN32)
    unsigned int mOldOutput{0}; ///< The output code page before; 0 when there is no console.
    unsigned int mOldInput{0};  ///< The input code page before; 0 when there is no console.
    bool mOutputChanged{false}; ///< True when this object set the output code page.
    bool mInputChanged{false};  ///< True when this object set the input code page.
#endif
};

} // namespace taxbroker
