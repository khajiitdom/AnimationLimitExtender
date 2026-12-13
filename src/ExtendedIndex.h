#pragma once
#include "AdditionalIds.h"
#include <cstdint>
#include <optional>
#include <vector>
namespace ale {
// Research-only shadow table. Entries are numeric observations, not owning
// Havok pointers. Scope each instance to one locked observation; never cache
// across graph destruction or use these observations for native playback.
class ExtendedIndexTable {
public:
    using Id=std::uint32_t;
    static constexpr Id limit=AdditionalIds::defaultEnd, nativeCount=65534;
    struct Entry {
        std::uintptr_t wrapper=0, binding=0, animation=0;
        bool operator==(const Entry&) const = default;
    };
    explicit ExtendedIndexTable(Id count) : entries_(count<=limit?count:0) {}
    bool put(Id id, Entry entry) {
        if (!validId(id) || id>=entries_.size() || !entry.wrapper) return false;
        auto& slot=entries_.at(id);
        if(slot)return false;
        slot=entry; return true;
    }
    std::optional<Entry> lookup(Id id) const {
        if (!validId(id) || id>=entries_.size()) return std::nullopt;
        return entries_.at(id);
    }
    static std::optional<std::uint16_t> nativeIndex(Id id) {
        if (id>=nativeCount) return std::nullopt;
        return static_cast<std::uint16_t>(id);
    }
private:
    static constexpr bool validId(Id id) noexcept {
        return id<limit && (id<nativeCount || id>=AdditionalIds::first);
    }
    std::vector<std::optional<Entry>> entries_;
};
}
