#pragma once
#include "VirtualRegistry.h"
#include <cstdint>
#include <optional>
#include <vector>
#include <deque>
#include <limits>

namespace ale {
// Simulation only. A lease protects a logical slot while a consumer holds it.
// The owner must serialize calls and release each acquired lease exactly once.
// No engine pointers, native binding writes, or assumptions about engine lifetime.
class SlotResolver {
public:
    using Id = VirtualRegistry::Id;
    using Slot = std::uint16_t;
    struct Lease {
        Id id;
        Slot slot;
        std::uint64_t generation;
    };
    explicit SlotResolver(Id fixed, Id limit = VirtualRegistry::nativeCount)
        : fixed_(fixed), limit_(limit) {
        if (limit > VirtualRegistry::nativeCount || fixed > limit) return;
        entries_.resize(VirtualRegistry::target);
        slots_.resize(limit);
        for (Id i = 0; i < fixed; ++i) {
            entries_[i] = static_cast<Slot>(i);
            slots_[i].id = i;
        }
        for (Id i = fixed; i < limit; ++i) available_.push_back(static_cast<Slot>(i));
        valid_ = true;
    }
    [[nodiscard]] bool valid() const noexcept { return valid_; }
    [[nodiscard]] std::optional<Lease> acquire(Id id) {
        if (!valid_ || id >= entries_.size()) return std::nullopt;
        if (entries_[id]) {
            const auto slot = *entries_[id];
            auto& state = slots_[slot];
            if (state.refs == (std::numeric_limits<std::uint32_t>::max)()) return std::nullopt;
            ++state.refs;
            return Lease{id, slot, state.generation};
        }
        if (available_.empty()) return std::nullopt;
        const auto slot = available_.front();
        auto& state = slots_[slot];
        if (state.generation == (std::numeric_limits<std::uint64_t>::max)()) return std::nullopt;
        available_.pop_front();
        if (state.id) entries_[*state.id].reset();
        state.id = id;
        ++state.generation;
        state.refs = 1;
        entries_[id] = slot;
        return Lease{id, slot, state.generation};
    }
    [[nodiscard]] bool release(Lease lease) {
        if (!valid_ || lease.id >= entries_.size() || lease.slot >= limit_) return false;
        auto& state = slots_[lease.slot];
        if (state.id != lease.id || state.generation != lease.generation || state.refs == 0) return false;
        --state.refs;
        if (state.refs == 0 && lease.slot >= fixed_) {
            entries_[lease.id].reset();
            state.id.reset();
            available_.push_back(lease.slot);
        }
        return true;
    }
    [[nodiscard]] std::optional<Slot> lookup(Id id) const noexcept {
        if (!valid_ || id >= entries_.size()) return std::nullopt;
        return entries_[id];
    }
    [[nodiscard]] std::size_t available() const noexcept { return available_.size(); }
private:
    struct State {
        std::optional<Id> id;
        std::uint32_t refs = 0;
        std::uint64_t generation = 0;
    };
    Id fixed_;
    Id limit_;
    bool valid_ = false;
    std::vector<std::optional<Slot>> entries_;
    std::vector<State> slots_;
    std::deque<Slot> available_;
};
}
