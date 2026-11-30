#include "parsers/reference_catalogue.hpp"

#include <spdlog/spdlog.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace taxbroker;

/// The three file names the reference loader accepts; the first input byte picks one.
constexpr std::array<std::string_view, 3> kFileNames{
    "payers.csv", "relief_statements.csv", "broker_payers.csv"};

} // namespace

/// Turns logging off once, so the fuzzer output stays readable.
extern "C" int LLVMFuzzerInitialize(int*, char***) {
    spdlog::set_level(spdlog::level::off);

    return 0;
}

/// Reads the bytes after the first one as the content of one reference file (the first byte, modulo
/// 3, picks payers, relief statements or broker payers). The other two files stay built in.
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* aData, std::size_t aSize) {
    if (aSize == 0)
    {
        return 0;
    }

    const std::string_view name = kFileNames[aData[0] % kFileNames.size()];
    const std::vector<InputFile> files{
        {.mName = std::string(name),
         .mContent = std::string(reinterpret_cast<const char*>(aData) + 1, aSize - 1)},
    };

    const ReferenceDataLoad loaded = loadReferenceData(files);

    if (loaded.mCatalogue.has_value())
    {
        // Looks up the payers and the treaty texts the way a run does.
        for (const PayerEntry& payer : loaded.mCatalogue->payers())
        {
            (void)loaded.mCatalogue->findPayer(payer.mIsin);
        }
    }

    return 0;
}
