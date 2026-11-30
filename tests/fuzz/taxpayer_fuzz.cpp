#include "taxbroker/api/taxpayer_json.hpp"

#include <spdlog/spdlog.h>

#include <cstddef>
#include <cstdint>
#include <string_view>

/// Turns logging off once, so the fuzzer output stays readable.
extern "C" int LLVMFuzzerInitialize(int*, char***) {
    spdlog::set_level(spdlog::level::off);

    return 0;
}

/// Reads one input as the taxpayer JSON of the CLI file and the profile call, and as a saved
/// profile. None of the readers may crash.
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* aData, std::size_t aSize) {
    const std::string_view text{reinterpret_cast<const char*>(aData), aSize};

    (void)taxbroker::api::parseTaxpayerJson(text);
    (void)taxbroker::api::readTaxpayerProfile(text);

    return 0;
}
