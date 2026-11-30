#pragma once

#include <algorithm>
#include <cctype>
#include <chrono>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ratio>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace taxbroker {

enum class Broker {
    Unknown,
    TradeRepublic,
    InteractiveBrokers,
};

/// The broker's name for a person: used in questions and in diagnostics for data that has no
/// instrument of its own, such as interest on cash.
[[nodiscard]] constexpr std::string_view brokerName(const Broker aBroker) {
    switch (aBroker)
    {
    case Broker::TradeRepublic:
        return "Trade Republic";
    case Broker::InteractiveBrokers:
        return "Interactive Brokers";
    case Broker::Unknown:
        break;
    }

    return "an unknown broker";
}

using DayDuration = std::chrono::duration<std::int64_t, std::ratio<86400>>;

/// Broker-reported tax date; never derive it from the normalized timestamp.
using Date = std::chrono::time_point<std::chrono::system_clock, DayDuration>;

/// UTC-normalized source instant; finer source precision is truncated.
using SourceTimestamp = std::chrono::sys_time<std::chrono::milliseconds>;

/// A source file name without any directory; the path of a file is never kept.
class SourceFilename {
  public:
    SourceFilename() = default;

    /// The last part of the path, or nothing when it is empty, a single dot or two dots (for
    /// example for a path that ends in a separator). On Windows, a drive letter in front of the
    /// name (like C: before name.csv) is dropped too; elsewhere such a name is a legal file name
    /// and is kept.
    [[nodiscard]] static std::optional<SourceFilename> tryFromPath(std::string_view aPath) {
        const auto separator = aPath.find_last_of("/\\");
        auto basename = aPath.substr(separator == std::string_view::npos ? 0 : separator + 1);

#ifdef _WIN32
        if (separator == std::string_view::npos && basename.size() >= 2 && basename[1] == ':' &&
            std::isalpha(static_cast<unsigned char>(basename[0])) != 0)
        {
            basename.remove_prefix(2);
        }
#endif

        if (basename.empty() || basename == "." || basename == "..")
        {
            return std::nullopt;
        }

        return SourceFilename{std::string{basename}};
    }

    /// Like `tryFromPath`, but throws std::invalid_argument for a name that is not valid.
    [[nodiscard]] static SourceFilename fromPath(std::string_view aPath) {
        auto filename = tryFromPath(aPath);

        if (!filename)
        {
            throw std::invalid_argument{"Source filename must have a non-empty basename"};
        }

        return std::move(*filename);
    }

    /// The file name as text.
    [[nodiscard]] const std::string& value() const noexcept {
        return mValue;
    }

    bool operator==(const SourceFilename&) const = default;

  private:
    explicit SourceFilename(std::string aValue) : mValue(std::move(aValue)) {}

    std::string mValue;
};

/// Scoped to one complete input request; source index follows request order, not completion order.
struct StableInputSequence {
    std::size_t mSourceIndex{};
    std::size_t mEventIndex{};

    /// Orders by source index, then by event index.
    auto operator<=>(const StableInputSequence&) const = default;
};

/// Where an event came from: the broker, the file, the row and the position in the request.
struct SourceReference {
    Broker mBroker{Broker::Unknown};
    SourceFilename mFilename;
    /// One-based logical record (CSV headers count as row 1) or, for an XML file, the line of the
    /// element's start tag.
    std::size_t mSourceRow{};
    std::optional<std::string> mTransactionId;
    StableInputSequence mInputSequence;

    bool operator==(const SourceReference&) const = default;
};

/// Orders source references by input sequence, file name, row, broker and transaction ID.
struct StableSourceOrder {
    /// Returns true when the left source comes before the right one.
    [[nodiscard]] bool operator()(const SourceReference& aLeft,
                                  const SourceReference& aRight) const {
        if (aLeft.mInputSequence != aRight.mInputSequence)
        {
            return aLeft.mInputSequence < aRight.mInputSequence;
        }
        if (aLeft.mFilename.value() != aRight.mFilename.value())
        {
            return aLeft.mFilename.value() < aRight.mFilename.value();
        }
        if (aLeft.mSourceRow != aRight.mSourceRow)
        {
            return aLeft.mSourceRow < aRight.mSourceRow;
        }
        if (aLeft.mBroker != aRight.mBroker)
        {
            return aLeft.mBroker < aRight.mBroker;
        }
        return aLeft.mTransactionId < aRight.mTransactionId;
    }
};

/// The tax date, the times and the source rows that every event carries.
struct EventMetadata {
    Date mTaxDate{};
    /// UTC time from the source; none when the source gives no time.
    std::optional<SourceTimestamp> mSourceTimestamp;
    /// Explicit ordering fallback; absent uses mSourceTimestamp. This is not broker time evidence.
    std::optional<SourceTimestamp> mOrderingTimestamp;
    std::vector<SourceReference> mSources; ///< The source rows; `primarySource` throws if empty.

    bool operator==(const EventMetadata&) const = default;
};

[[nodiscard]] inline const SourceReference& primarySource(const EventMetadata& aMetadata) {
    if (aMetadata.mSources.empty())
    {
        throw std::logic_error{"Event metadata has no source reference"};
    }
    return *std::min_element(aMetadata.mSources.begin(),
                             aMetadata.mSources.end(),
                             StableSourceOrder{});
}

/// Filename, row, and sequence do not identify a transaction across overlapping exports.
struct TransactionIdentity {
    Broker mBroker{Broker::Unknown};
    std::string mTransactionId; ///< The broker's transaction ID; not empty.

    bool operator==(const TransactionIdentity&) const = default;
};

[[nodiscard]] inline std::optional<TransactionIdentity>
transactionIdentity(const SourceReference& aSource) {
    if (!aSource.mTransactionId || aSource.mTransactionId->empty())
    {
        return std::nullopt;
    }
    return TransactionIdentity{
        .mBroker = aSource.mBroker,
        .mTransactionId = *aSource.mTransactionId,
    };
}

[[nodiscard]] inline std::optional<TransactionIdentity>
transactionIdentity(const EventMetadata& aMetadata) {
    if (aMetadata.mSources.empty())
    {
        return std::nullopt;
    }

    const auto identity = transactionIdentity(aMetadata.mSources.front());
    if (!identity)
    {
        return std::nullopt;
    }

    const bool allSourcesMatch = std::all_of(
        aMetadata.mSources.begin() + 1,
        aMetadata.mSources.end(),
        [&](const SourceReference& aSource) { return transactionIdentity(aSource) == identity; });
    return allSourcesMatch ? identity : std::nullopt;
}

/// Matching identity makes events duplicate candidates. Their kind, timing, instrument, and payload
/// must also match; source location and sequence are excluded from semantic equality.
[[nodiscard]] inline bool sameTransactionIdentity(const EventMetadata& aLeft,
                                                  const EventMetadata& aRight) {
    const auto leftIdentity = transactionIdentity(aLeft);
    return leftIdentity && leftIdentity == transactionIdentity(aRight);
}

/// On the same tax date, available ordering times precede missing times; the input sequence
/// breaks ties.
struct ChronologicalEventOrder {
    /// Returns true when the left event comes before the right one.
    [[nodiscard]] bool operator()(const EventMetadata& aLeft, const EventMetadata& aRight) const {
        if (aLeft.mTaxDate != aRight.mTaxDate)
        {
            return aLeft.mTaxDate < aRight.mTaxDate;
        }

        const auto leftTimestamp =
            aLeft.mOrderingTimestamp ? aLeft.mOrderingTimestamp : aLeft.mSourceTimestamp;
        const auto rightTimestamp =
            aRight.mOrderingTimestamp ? aRight.mOrderingTimestamp : aRight.mSourceTimestamp;
        const bool leftMissingTimestamp = !leftTimestamp.has_value();
        const bool rightMissingTimestamp = !rightTimestamp.has_value();
        if (leftMissingTimestamp != rightMissingTimestamp)
        {
            return !leftMissingTimestamp;
        }
        if (leftTimestamp != rightTimestamp)
        {
            return leftTimestamp < rightTimestamp;
        }

        if (aLeft.mSources.empty() || aRight.mSources.empty())
        {
            return !aLeft.mSources.empty() && aRight.mSources.empty();
        }
        return primarySource(aLeft).mInputSequence < primarySource(aRight).mInputSequence;
    }
};

} // namespace taxbroker
