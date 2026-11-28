#pragma once

// Windows only: a junction (a folder link that needs no special right) for the tests.

#if defined(_WIN32)

#include <cstdlib>
#include <filesystem>
#include <string>

namespace taxbroker::test {

/// Makes a junction with `mklink /J`. False when it failed. Mechanical setup only.
inline bool makeJunction(const std::filesystem::path& aLink, const std::filesystem::path& aTarget) {
    const std::string command =
        "mklink /J \"" + aLink.string() + "\" \"" + aTarget.string() + "\" > nul";

    return std::system(command.c_str()) == 0 && std::filesystem::exists(aLink);
}

} // namespace taxbroker::test

#endif
