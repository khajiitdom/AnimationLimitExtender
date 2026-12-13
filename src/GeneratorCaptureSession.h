#pragma once
#include "GeneratorPoseCapture.h"
namespace ale {
// Single bounded capture coordinator for a future producer callback.
// Caller must serialize lifecycle and evaluation events. No native
// pointer ownership, callback installation or engine writes are implied.
enum class CaptureFeed { Stale, Skipped, Accepted, Complete, Rejected };
class GeneratorCaptureSession {
public:
    struct Ticket {
        std::uint64_t actor=0;
        IsolatedClipCapture::Ticket capture;
        bool operator==(const Ticket&)const=default;
    };
private:
    IsolatedClipCapture capture_;
    std::optional<Ticket> active_;
    ClipOutputOrigin origin_=ClipOutputOrigin::SyntheticIsolated;
    double duration_=0,firstAcceptedTime_=0,lastSeenTime_=0,lastAcceptedTime_=0;
    std::size_t bones_=0,accepted_=0;
    std::uint64_t lastEvaluation_=0;
    bool rejected_=false;
public:
    std::optional<Ticket> attach(std::uint64_t actor,ClipCaptureKey key,
        std::shared_ptr<const PreparedSplinePlayback> asset,const SkeletonData& target,
        ClipOutputOrigin origin){
        if(!actor||active_||!asset)return {};
        auto ticket=capture_.begin(key,asset,target,origin,true,ClipCaptureMode::Observed);
        if(!ticket)return {};
        active_=Ticket{actor,*ticket};origin_=origin;duration_=asset->clip.duration;
        bones_=target.reference.size();accepted_=0;lastEvaluation_=0;
        firstAcceptedTime_=lastSeenTime_=lastAcceptedTime_=0;rejected_=false;
        return active_;
    }
    // Skip closely spaced evaluations BEFORE copying/decoding the pose.
    // Even skipped observations must have a stable identity and clock.
    // This admission method only consumes owned copies; it is not a
    // reservation or a thread-safe callback transport.
    CaptureFeed feed(const Ticket& ticket,ClipOutputOrigin origin,
        const GeneratorCaptureEvidence& e,std::span<const std::byte> first,
        std::span<const std::byte> second){
        if(!active_||ticket!=*active_)return CaptureFeed::Stale;
        if(rejected_)return CaptureFeed::Rejected;
        if(accepted_==7)return CaptureFeed::Complete;
        auto reject=[&](){rejected_=true;capture_.invalidate(ticket.capture);return CaptureFeed::Rejected;};
        if(origin!=origin_||e.before!=ticket.capture.key||e.after!=ticket.capture.key||
           !e.actualClipConfirmed||!e.sampleTimeConfirmed||!e.isolatedBeforePostProcessing||
           !e.borrowedOutputLifetimeConfirmed||!e.evaluationBefore||
           e.evaluationBefore!=e.evaluationAfter||e.evaluationBefore<=lastEvaluation_||
           !std::isfinite(e.timeBefore)||e.timeBefore!=e.timeAfter||e.timeBefore<0||
           e.timeBefore>duration_||double(static_cast<float>(e.timeBefore))!=e.timeBefore||
           (lastEvaluation_&&e.timeBefore<lastSeenTime_))return reject();
        lastEvaluation_=e.evaluationBefore;lastSeenTime_=e.timeBefore;
        // Anchor each target to the first accepted sample rather than
        // adding the previous frame's overshoot to every later target.
        // Require distinct actual sample times, and a final span of at
        // least 54% duration. Interior gaps need not all be >= 9%.
        // Reject loops/rewinds above; never manufacture timestamps.
        if(accepted_&&(e.timeBefore<=lastAcceptedTime_||
           e.timeBefore-firstAcceptedTime_<duration_*.09*static_cast<double>(accepted_)))
            return CaptureFeed::Skipped;
        if(!AppendGeneratorPose(capture_,ticket.capture,origin,e,bones_,first,second))return reject();
        if(!accepted_)firstAcceptedTime_=e.timeBefore;
        lastAcceptedTime_=e.timeBefore;++accepted_;
        return accepted_==7?CaptureFeed::Complete:CaptureFeed::Accepted;
    }
    ClipCaptureReport compare(const Ticket& ticket)const{
        if(!active_||ticket!=*active_||rejected_){
            ClipCaptureReport r;r.status=ClipCaptureStatus::Rejected;return r;
        }
        return capture_.compare(ticket.capture);
    }
    std::optional<PlaybackFrame> previewCompared(const Ticket& ticket,double time)const{
        if(!active_||ticket!=*active_||rejected_)return {};
        return capture_.previewCompared(ticket.capture,time);
    }
    bool detach(const Ticket& ticket){
        if(!active_||ticket!=*active_)return false;
        clear();return true;
    }
    bool invalidateGraph(std::uint64_t actor,std::uint64_t generation){
        if(!active_||active_->actor!=actor||active_->capture.key.graphGeneration!=generation)return false;
        clear();return true;
    }
    void clear() noexcept {capture_.invalidate();active_.reset();rejected_=false;accepted_=0;}
};
}
