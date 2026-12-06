#pragma once
#include <cstdint>
#include <optional>
#include <vector>
#include <limits>

namespace ale {
// Engine-independent catalogue only. A virtual ID is NOT a native slot.
// One instance per project generation; no engine pointers or slot eviction.
class VirtualRegistry {
public:
    using Id = std::uint32_t;
    static constexpr Id target = 200000;
    static constexpr Id nativeCount = 65534;
    explicit VirtualRegistry(Id existing) {
        if (existing > target) return;
        entries_.resize(existing);
        for (Id i = 0; i < existing; ++i) {
            if (i < nativeCount) entries_[i] = static_cast<std::uint16_t>(i);
        }
        valid_ = true;
    }
    [[nodiscard]] bool valid() const noexcept { return valid_; }
    [[nodiscard]] Id size() const noexcept { return static_cast<Id>(entries_.size()); }
    [[nodiscard]] std::optional<Id> append() {
        if (!valid_ || size() >= target) return std::nullopt;
        const auto id = size();
        entries_.emplace_back(std::nullopt);
        return id;
    }
    [[nodiscard]] std::optional<std::uint16_t> nativeSlot(Id id) const noexcept {
        if (!valid_ || id >= size()) return std::nullopt;
        return entries_[id];
    }
private:
    bool valid_ = false;
    std::vector<std::optional<std::uint16_t>> entries_;
};
}
