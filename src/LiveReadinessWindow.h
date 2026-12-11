#pragma once
#include <chrono>
#include <optional>
#include <cstdint>

namespace ale {
// Main-thread diagnostic readiness only. Time queued before the first
// task is scheduling delay, not evidence that the graph was unready.
// Native request timeout/ownership remains a separate contract.
template<class Clock=std::chrono::steady_clock>
class LiveReadinessWindow {
    using Time=typename Clock::time_point;
    std::optional<Time> scheduled_,started_;
    std::uint32_t attempts_=0;
public:
    enum class Decision { Inactive, FirstAttempt, Retry, Timeout };
    void schedule(Time now) noexcept {
        scheduled_=now;started_.reset();attempts_=0;
    }
    void cancel() noexcept {
        scheduled_.reset();started_.reset();attempts_=0;
    }
    std::uint32_t attempts()const noexcept{return attempts_;}
    auto schedulingDelay()const noexcept {
        return scheduled_&&started_?*started_-*scheduled_:typename Clock::duration{};
    }
    Decision admit(Time now) noexcept {
        if(!scheduled_)return Decision::Inactive;
        if(!started_){
            started_=now;attempts_=1;return Decision::FirstAttempt;
        }
        if(now-*started_>=std::chrono::seconds(90)||attempts_>=360)
            return Decision::Timeout;
        ++attempts_;return Decision::Retry;
    }
};
}
