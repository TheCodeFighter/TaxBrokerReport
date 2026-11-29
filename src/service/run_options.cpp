#include "taxbroker/application_run.hpp"

#include "taxbroker/logging.hpp"

#include <cstddef>
#include <optional>
#include <string>

namespace taxbroker {

namespace {

/// The value of a text of decimal digits only (no sign, no spaces) when it is 1 to 16, or nothing.
std::optional<std::size_t> parseWorkerLimit(const std::string& aText) {
    if (aText.empty())
    {
        return std::nullopt;
    }

    std::size_t number = 0;

    for (const char digit : aText)
    {
        if (digit < '0' || digit > '9')
        {
            return std::nullopt;
        }

        number = number * 10 + static_cast<std::size_t>(digit - '0');

        // Stops before a long text can overflow.
        if (number > kMaxParseWorkerLimit)
        {
            return std::nullopt;
        }
    }

    if (number < 1)
    {
        return std::nullopt;
    }

    return number;
}

} // namespace

ApplicationRunOptions runOptionsFromEnvironment(const EnvLookup& aEnv) {
    ApplicationRunOptions options;
    const std::optional<std::string> value = aEnv("TBR_PARSE_WORKERS");

    if (!value.has_value() || value->empty())
    {
        return options;
    }

    const std::optional<std::size_t> limit = parseWorkerLimit(*value);

    if (!limit.has_value())
    {
        // Name only: a value could be anything.
        LOG_WARNING("TBR_PARSE_WORKERS is not a whole number from 1 to 16; the default is used.");

        return options;
    }

    options.mParseWorkerLimit = *limit;

    return options;
}

} // namespace taxbroker
