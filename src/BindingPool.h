#pragma once
#include "VirtualRegistry.h"
#include "ReleaseEvidence.h"
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <vector>
#include <limits>
#include <algorithm>

namespace ale {
// One pool per binding-set generation. The caller must serialize operations.
// Backend is a contract, NOT an implemented Havok adapter. A slot must be
// explicitly reserved by the backend; arithmetic headroom is never enough.
class BindingPool {
public:
    using Id = VirtualRegistry::Id;
    using Slot = std::uint16_t;
    struct Backend {
        virtual ~Backend() = default;
        // true only when binding is ready, and no outstanding old references exist.
        // false may leave partial state; pool quarantines the slot.
        virtual bool bind(Slot, Id) noexcept = 0;
        // true only after native unload, queued work and all references are cleared.
        virtual bool unbind(Slot, Id) noexcept = 0;
        // Default denies reuse unless the owning backend can prove every fact.
        virtual ReleaseEvidence releaseEvidence(Slot, Id) noexcept { return {}; }
    };
    struct Lease { std::uint64_t token; Id id; Slot slot; };
    BindingPool(Id fixed, const std::vector<Slot>& reserved, Backend& backend)
        : backend_(backend), fixed_(fixed) {
        if (fixed > VirtualRegistry::nativeCount) return;
        for (auto slot : reserved) {
            if (slot < fixed || slot >= VirtualRegistry::nativeCount ||
                std::find_if(slots_.begin(), slots_.end(), [slot](const State& s){return s.slot == slot;}) != slots_.end()) {
                slots_.clear(); return;
            }
            slots_.push_back(State{slot});
        }
        valid_ = true;
    }
    BindingPool(const BindingPool&) = delete;
    BindingPool& operator=(const BindingPool&) = delete;
    bool valid() const noexcept { return valid_; }
    std::size_t available() const noexcept {
        return std::count_if(slots_.begin(), slots_.end(), [](const State& s){return !s.id && !s.quarantined;});
    }
    std::size_t quarantined() const noexcept {
        return std::count_if(slots_.begin(), slots_.end(), [](const State& s){return s.quarantined;});
    }
    std::optional<Lease> acquire(Id id) {
        if (!valid_ || id < fixed_ || id >= VirtualRegistry::target ||
            next_ == (std::numeric_limits<std::uint64_t>::max)()) return {};
        auto it = std::find_if(slots_.begin(), slots_.end(), [id](const State& s){return !s.quarantined && s.id == id;});
        bool fresh = it == slots_.end();
        if (fresh) it = std::find_if(slots_.begin(), slots_.end(), [](const State& s){return !s.id && !s.quarantined;});
        if (it == slots_.end()) return {};
        const auto pos = static_cast<std::size_t>(it - slots_.begin());
        const auto token = next_++;
        // Reserve token before invoking backend so allocation failure cannot strand native state.
        leases_.emplace(token, pos);
        if (fresh) {
            if (!backend_.bind(it->slot, id)) {
                it->quarantined = true;
                leases_.erase(token);
                return {};
            }
            it->id = id;
        }
        ++it->refs;
        return Lease{token, id, it->slot};
    }
    bool release(Lease lease) noexcept {
        const auto found = leases_.find(lease.token);
        if (found == leases_.end()) return false;
        auto& s = slots_[found->second];
        if (s.id != lease.id || s.slot != lease.slot || !s.refs) return false;
        leases_.erase(found);
        if (--s.refs != 0) return true;
        if (!backend_.unbind(s.slot, *s.id) || !backend_.releaseEvidence(s.slot, *s.id).reusable()) {
            s.quarantined = true;
            return false;
        }
        s.id.reset();
        return true;
    }
    // Owners must drain before destroying the pool/backend. Never perform native
    // cleanup from a destructor with unknown engine lifetime.
    bool drained() const noexcept { return leases_.empty() && quarantined() == 0; }
private:
    struct State {
        Slot slot;
        std::optional<Id> id{};
        std::uint64_t refs = 0;
        bool quarantined = false;
    };
    Backend& backend_;
    Id fixed_;
    bool valid_ = false;
    std::uint64_t next_ = 1;
    std::vector<State> slots_;
    std::unordered_map<std::uint64_t,std::size_t> leases_;
};
}
