#include "parsers/ecb_rate_file.hpp"

#include <spdlog/spdlog.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace taxbroker;
} // namespace

/// Turns logging off once, so the fuzzer output stays readable.
extern "C" int LLVMFuzzerInitialize(int*, char***) {
    spdlog::set_level(spdlog::level::off);

    return 0;
}

/// Reads one input as an ECB rate file the user supplied, alone and together with the built-in
/// years. None of the loads may crash.
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* aData, std::size_t aSize) {
    const std::vector<InputFile> files{
        {.mName = "exr_2025.csv",
         .mContent = std::string(reinterpret_cast<const char*>(aData), aSize)},
    };

    const OfficialRateLoadResult loaded = loadEcbRateFiles(files);

    std::size_t count = loaded.mTable.mRates.size() + loaded.mDiagnostics.size();
    const OfficialRateLoadResult withBuiltIn = loadOfficialRates(files);
    count += withBuiltIn.mTable.mFiles.size();

    // The count only keeps the loads from being optimised away.
    return count == static_cast<std::size_t>(-1) ? 1 : 0;
}
