#pragma once
#include <cstdint>
#include <limits>
#include <optional>
namespace ale {
// Logical namespace only. Native indices are not allocated or modified here.
struct AdditionalIds {
    using Id=std::uint32_t;
    static constexpr Id first=65536;
    static constexpr Id defaultCapacity=1000000;
    static constexpr Id maxCapacity=std::numeric_limits<Id>::max()-first;
    static constexpr std::optional<Id> fromOrdinal(std::uint64_t ordinal,Id capacity=defaultCapacity) noexcept {
        if(capacity>maxCapacity||ordinal>=capacity)return std::nullopt;
        return first+static_cast<Id>(ordinal);
    }
    static constexpr std::optional<Id> ordinal(Id id,Id capacity=defaultCapacity) noexcept {
        if(capacity>maxCapacity||id<first||id-first>=capacity)return std::nullopt;
        return id-first;
    }
    // Inventory capacity is derived from the deduplicated candidate count.
    // Reject unrepresentable counts instead of silently truncating assets.
    static constexpr std::optional<Id> capacityForCount(std::uint64_t count) noexcept {
        if(count>maxCapacity)return std::nullopt;
        return static_cast<Id>(count);
    }
    static constexpr Id defaultEnd=first+defaultCapacity;
};
}
