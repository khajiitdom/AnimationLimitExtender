#pragma once
#include "AdditionalIds.h"
#include <cstdint>
#include <optional>
namespace ale {
// A scoped association, not a persistent pointer registry. Caller supplies
// a unique nonzero lifetime token and must retire before scope exit.
// No inference of lifetime from pointer equality, no automatic clone inheritance.
class ClipSidecar {
public:
    struct Identity {
        std::uintptr_t clip=0, character=0, behavior=0, set=0;
        std::uint64_t scope=0;
        bool operator==(const Identity&) const = default;
    };
    struct Entry {
        std::uint32_t extended=0;
        std::uint16_t observedNative=0xffff;
    };
    bool attach(Identity key, Entry entry) noexcept {
        if (active_ || retired_ || !key.clip || !key.character || !key.behavior ||
            !key.set || !key.scope || !AdditionalIds::ordinal(entry.extended) ||
            entry.observedNative>=65534) return false;
        key_=key; entry_=entry; active_=true; return true;
    }
    std::optional<Entry> resolve(Identity key, std::uint16_t native) const noexcept {
        if (!active_ || key!=key_ || native!=entry_.observedNative) return std::nullopt;
        return entry_;
    }
    void retire() noexcept { active_=false; retired_=true; key_={}; entry_={}; }
private:
    Identity key_{};
    Entry entry_{};
    bool active_=false, retired_=false;
};
}
