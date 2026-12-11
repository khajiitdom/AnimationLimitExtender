#pragma once
#include "SkeletonRetryWindow.h"
#include <chrono>
#include <memory>
#include <utility>

namespace ale {
// Single main-thread owner. Clock and payload are injected so the simulator
// uses the actual production retry state machine without Skyrim or wall time.
template<class Payload,class Clock=std::chrono::steady_clock>
class SkeletonRetryController {
    using Time=typename Clock::time_point;
    std::shared_ptr<const Payload> payload_;
    SkeletonRetryWindow window_;
    std::uint64_t epoch_=0;
    unsigned attempts_=0;
    Time deadline_{},next_{};
    bool active_=false;
public:
    struct Attempt {unsigned number;bool final;};
    const auto& payload() const noexcept {return payload_;}
    bool active() const noexcept {return active_;}
    unsigned attempts() const noexcept {return attempts_;}
    std::uint64_t epoch() const noexcept {return epoch_;}
    bool currentTask(std::uint64_t epoch) const noexcept {return epoch==epoch_;}
    void clear() noexcept {
        active_=false;payload_.reset();attempts_=0;window_.reset();
    }
    void acquire(std::shared_ptr<const Payload> payload) noexcept {
        clear();payload_=std::move(payload);
    }
    void preLoad() noexcept {
        ++epoch_;active_=false;attempts_=0;
    }
    bool resume(Time now) noexcept {
        if(!payload_||active_||!window_.begin(epoch_))return false;
        attempts_=0;deadline_=now+std::chrono::seconds(30);
        next_=now;active_=true;return true;
    }
    std::optional<Attempt> poll(Time now) noexcept {
        if(!active_||!payload_||(now<next_&&now<deadline_))return {};
        next_=now+std::chrono::seconds(2);
        ++attempts_;
        return Attempt{attempts_,attempts_>=8||now>=deadline_};
    }
    SkeletonRetryDisposition finish(bool completed,bool final) noexcept {
        const auto disposition=FinishSkeletonAttempt(completed,final);
        if(disposition==SkeletonRetryDisposition::Release)clear();
        else if(disposition==SkeletonRetryDisposition::Park)active_=false;
        return disposition;
    }
};
}
