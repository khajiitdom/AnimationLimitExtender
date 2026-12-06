#pragma once
#include <cstdint>

namespace ale {
// These facts must be supplied by an owning, synchronized native backend,
// never inferred from a sampled callback or a null animation pointer.
struct ReleaseEvidence {
    bool reservedByALE = false;
    bool sameGeneration = false;
    bool exclusiveAccess = false;
    bool pendingWorkDrained = false;
    bool nativeReferencesDrained = false;
    bool registrationDetached = false;
    bool bindingAbsent = false;
    [[nodiscard]] constexpr bool reusable() const noexcept {
        return reservedByALE && sameGeneration && exclusiveAccess &&
            pendingWorkDrained && nativeReferencesDrained &&
            registrationDetached && bindingAbsent;
    }
};
// An observed transition is descriptive only, not proof of release.
enum class Residency : std::uint8_t { unknown, absent, resident, partial };
struct BindingObservation {
    std::uintptr_t set = 0, wrapper = 0, binding = 0, animation = 0;
    Residency state = Residency::unknown;
};
enum class Transition : std::uint8_t { unknown, changedIdentity, absent, cleared, retained, loaded, partial };
constexpr Transition compare(const BindingObservation& a, const BindingObservation& b) noexcept {
    if (!a.set || !a.wrapper || !b.set || !b.wrapper ||
        a.state == Residency::unknown || b.state == Residency::unknown) return Transition::unknown;
    if (a.set != b.set || a.wrapper != b.wrapper) return Transition::changedIdentity;
    if (a.state == Residency::partial || b.state == Residency::partial) return Transition::partial;
    if (b.state == Residency::absent)
        return a.state == Residency::resident ? Transition::cleared : Transition::absent;
    return a.state == Residency::resident ? Transition::retained : Transition::loaded;
}
constexpr const char* describe(Transition t) noexcept {
    switch (t) {
    case Transition::changedIdentity: return "changed identity";
    case Transition::absent: return "already absent";
    case Transition::cleared: return "resident to absent";
    case Transition::retained: return "still resident";
    case Transition::loaded: return "absent to resident";
    case Transition::partial: return "partial binding";
    default: return "unknown";
    }
}
}
