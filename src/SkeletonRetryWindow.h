#pragma once
#include <cstdint>
#include <optional>

namespace ale {
// Main-thread-only gate. An exhausted window cannot rearm in the same
// load generation. A newer load may retry the retained private payload.
// This owns no native objects and does not schedule work.
class SkeletonRetryWindow {
    std::optional<std::uint64_t> lastEpoch_;
public:
    bool begin(std::uint64_t epoch) noexcept {
        if(lastEpoch_ && epoch<=*lastEpoch_)return false;
        lastEpoch_=epoch;
        return true;
    }
    void reset() noexcept {lastEpoch_.reset();}
};
enum class SkeletonRetryDisposition { Continue, Park, Release };
constexpr SkeletonRetryDisposition FinishSkeletonAttempt(
    bool animationSnapshotComplete,bool budgetExhausted) noexcept {
    if(animationSnapshotComplete)return SkeletonRetryDisposition::Release;
    return budgetExhausted?SkeletonRetryDisposition::Park:SkeletonRetryDisposition::Continue;
}
}
