#pragma once
#include "GraphPoseEvidence.h"
#include "ClipProducerEvidence.h"
#include "MappedPlaybackEvidence.h"
#include "MappingSemantics.h"
#include <limits>
namespace ale {
// Portable capture protocol for a future independently evaluated,
// bone-indexed clip producer. These logical identifiers are issued by
// the caller; equality does NOT establish engine object ownership.
enum class ClipOutputOrigin { SyntheticIsolated, ExternalIsolated, RawTracks, EvaluatedGraph };
struct ClipCaptureKey {
    std::uint64_t asset=0,rig=0,graphGeneration=0,clipInstance=0;
    bool operator==(const ClipCaptureKey&)const=default;
};
enum class ClipCaptureStatus { Incomplete, Rejected, ExplicitCompared, OmittedCompared, Mismatch, Ambiguous };
enum class ClipCaptureMode { Scheduled, Observed };
struct ClipCaptureReport {
    ClipCaptureStatus status=ClipCaptureStatus::Incomplete;
    std::size_t samples=0;
    PoseComparison errors;
    MappedPlaybackStatus mappedStatus=MappedPlaybackStatus::InvalidInput;
    ClipOutputOrigin origin=ClipOutputOrigin::SyntheticIsolated;
    ReferenceCoverage coverage=ReferenceCoverage::FullClip;
    double firstTime=0,lastTime=0;
    // Diagnostic candidate, not an authorized native mapping.
    std::vector<std::uint16_t> candidate;
};
// Capture uses independent producer values, never a pose assembled from
// the candidate track map by ALE. For omitted maps, split fit/holdout
// timestamps and reuse the existing unique-assignment validator.
// A successful report is conditional on caller-provided provenance.
class IsolatedClipCapture {
public:
    struct Ticket {
        ClipCaptureKey key;
        std::uint64_t serial=0;
        bool operator==(const Ticket&)const=default;
    };
private:
    std::uint64_t next_=1;
    std::optional<Ticket> active_;
    std::shared_ptr<const PreparedSplinePlayback> asset_;
    SkeletonData target_;
    ClipOutputOrigin origin_=ClipOutputOrigin::SyntheticIsolated;
    std::vector<double> schedule_;
    TimedPoseReference samples_;
    bool failed_=false;
    ClipCaptureMode mode_=ClipCaptureMode::Scheduled;
    bool nativeFloatClock_=false;
    std::uint64_t lastEvaluation_=0;
    static bool isolated(ClipOutputOrigin o){
        return o==ClipOutputOrigin::SyntheticIsolated||o==ClipOutputOrigin::ExternalIsolated;
    }
    TimedPoseReference subset(std::initializer_list<std::size_t> indices)const{
        TimedPoseReference out;
        out.duration=samples_.duration;out.tracks=samples_.tracks;
        for(auto i:indices){
            out.times.push_back(samples_.times[i]);
            const auto begin=samples_.transforms.begin()+i*out.tracks;
            out.transforms.insert(out.transforms.end(),begin,begin+out.tracks);
        }
        return out;
    }
public:
    IsolatedClipCapture()=default;
    IsolatedClipCapture(const IsolatedClipCapture&)=delete;
    IsolatedClipCapture& operator=(const IsolatedClipCapture&)=delete;
    void invalidate() noexcept{
        active_.reset();asset_.reset();target_=SkeletonData{};
        schedule_.clear();samples_=TimedPoseReference{};failed_=false;
        lastEvaluation_=0;mode_=ClipCaptureMode::Scheduled;nativeFloatClock_=false;
    }
    bool invalidate(const Ticket& t){
        if(!active_||*active_!=t)return false;
        invalidate();return true;
    }
    std::optional<Ticket> begin(ClipCaptureKey key,
        std::shared_ptr<const PreparedSplinePlayback> asset,const SkeletonData& target,
        ClipOutputOrigin origin,bool nativeFloatClock=false,ClipCaptureMode mode=ClipCaptureMode::Scheduled){
        if(active_||!key.asset||!key.rig||!key.graphGeneration||!key.clipInstance||
           !asset||!isolated(origin)||next_==(std::numeric_limits<std::uint64_t>::max)()||
           !ValidateSkeletonSnapshot(target)||!UniqueRigNames(target)||
           target.reference.size()>512)return {};
        const auto shape=DescribeMappingShape(asset->binding,target).shape;
        using M=MappingShape;
        if(shape!=M::ExplicitIdentityPrefix&&shape!=M::ExplicitNonPrefix&&
           shape!=M::OmittedPartial&&shape!=M::OmittedEqual)return {};
        const auto d=asset->clip.duration;
        if(!std::isfinite(d)||d<=0)return {};
        auto times=ClipSampleSchedule(d,nativeFloatClock);
        if(!times)return {};
        target_=target;asset_=std::move(asset);origin_=origin;schedule_=std::move(*times);
        mode_=mode;nativeFloatClock_=nativeFloatClock;lastEvaluation_=0;
        samples_=TimedPoseReference{};samples_.duration=d;samples_.tracks=target.reference.size();
        failed_=false;active_=Ticket{key,next_++};return active_;
    }
    bool awaitingObserved(const Ticket& t)const{
        return active_&&*active_==t&&!failed_&&mode_==ClipCaptureMode::Observed&&samples_.times.size()<7;
    }
    std::optional<double> nextTime(const Ticket& t)const{
        if(mode_!=ClipCaptureMode::Scheduled)return {};
        if(!active_||*active_!=t||failed_||samples_.times.size()>=schedule_.size())return {};
        return schedule_[samples_.times.size()];
    }
    // Both identity snapshots and time observations must be taken on
    // the same producer-owned evaluation. Samples use bone order, not
    // raw track order. Reject stale calls without touching a newer batch.
    bool append(const Ticket& ticket,ClipCaptureKey before,ClipCaptureKey after,
        ClipOutputOrigin origin,double timeBefore,double timeAfter,
        std::span<const GraphPoseLanes> first,std::span<const GraphPoseLanes> second,
        bool producerIsolationAsserted){
        if(!active_||*active_!=ticket||failed_)return false;
        const auto expected=nextTime(ticket);
        if(!expected||before!=ticket.key||after!=ticket.key||
           origin!=origin_||!isolated(origin)||!producerIsolationAsserted||
           timeBefore!=*expected||timeAfter!=*expected){
            failed_=true;return false;
        }
        auto graph=InspectGraphPose(target_,first,second,true);
        if(graph.status!=GraphPoseStatus::Observed){failed_=true;return false;}
        samples_.transforms.insert(samples_.transforms.end(),graph.bones.begin(),graph.bones.end());
        samples_.times.push_back(*expected);return true;
    }
    // Passive samples arrive at their actual producer-confirmed time, not
    // at interpolated or activation times. Evaluation IDs are issued by
    // the caller, not inferred from pointer values; they must agree
    // across both copies and increase strictly within one capture.
    bool appendObserved(const Ticket& ticket,ClipCaptureKey before,ClipCaptureKey after,
        ClipOutputOrigin origin,double timeBefore,double timeAfter,
        std::uint64_t evaluationBefore,std::uint64_t evaluationAfter,
        std::span<const GraphPoseLanes> first,std::span<const GraphPoseLanes> second,
        bool producerIsolationAsserted){
        if(!awaitingObserved(ticket))return false;
        if(before!=ticket.key||after!=ticket.key||origin!=origin_||!producerIsolationAsserted||
           !evaluationBefore||evaluationBefore!=evaluationAfter||evaluationBefore<=lastEvaluation_||
           !std::isfinite(timeBefore)||timeBefore!=timeAfter||timeBefore<0||
           timeBefore>samples_.duration||
           (nativeFloatClock_&&double(static_cast<float>(timeBefore))!=timeBefore)||
           (!samples_.times.empty()&&timeBefore<=samples_.times.back())){
            failed_=true;return false;
        }
        auto graph=InspectGraphPose(target_,first,second,true);
        if(graph.status!=GraphPoseStatus::Observed){failed_=true;return false;}
        samples_.transforms.insert(samples_.transforms.end(),graph.bones.begin(),graph.bones.end());
        samples_.times.push_back(timeBefore);lastEvaluation_=evaluationBefore;return true;
    }
    ClipCaptureReport compare(const Ticket& ticket)const{
        using S=ClipCaptureStatus;
        ClipCaptureReport out;out.origin=origin_;
        if(!active_||*active_!=ticket||failed_){out.status=S::Rejected;return out;}
        out.samples=samples_.times.size();
        if(mode_==ClipCaptureMode::Observed)out.coverage=ReferenceCoverage::ObservedWindow;
        if(out.samples){
            out.firstTime=samples_.times.front();out.lastTime=samples_.times.back();
        }
        if(out.samples!=schedule_.size())return out;
        // A narrow observed window is insufficient even if the samples
        // match. Half-duration is a conservative research threshold,
        // not a full-clip certification. No endpoints are synthesized.
        if(mode_==ClipCaptureMode::Observed&&out.lastTime-out.firstTime<samples_.duration*.5)
            return out;
        const auto& binding=asset_->binding;
        if(binding.transformMap.empty()){
            auto result=VerifyMappedPlayback(*asset_,target_,subset({0,2,4,6}),
                mode_==ClipCaptureMode::Observed?subset({1,3,5}):subset({0,1,3,5,6}),
                .01,.1,.001,true,out.coverage);
            out.mappedStatus=result.status;out.errors=result.errors;
            if(result.status==MappedPlaybackStatus::Passed)out.candidate=std::move(result.candidate);
            out.status=result.status==MappedPlaybackStatus::Passed?S::OmittedCompared:
                result.status==MappedPlaybackStatus::NoUniqueMapping?S::Ambiguous:
                result.status==MappedPlaybackStatus::HoldoutMismatch?S::Mismatch:S::Rejected;
            return out;
        }
        if(!asset_->annotations.tracks.empty()&&asset_->annotations.tracks.size()!=binding.transforms){
            out.status=S::Rejected;return out;
        }
        for(std::size_t i=0;i<binding.transforms&&!asset_->annotations.tracks.empty();++i){
            const auto& name=asset_->annotations.tracks[i].name;
            if(!name.empty()&&name!=target_.boneNames[binding.transformMap[i]]){
                out.status=S::Rejected;return out;
            }
        }
        // Compare explicit track-to-bone assignment at every independent
        // captured time. Unmapped bones and graph float output are not
        // certified by this bone-only comparison.
        out.errors.tracks=binding.transforms;
        for(std::size_t i=0;i<out.samples;++i){
            auto raw=asset_->clip.sample(samples_.times[i]);
            if(!raw||raw->transforms.size()!=binding.transforms){out.status=S::Rejected;return out;}
            raw->floats.clear();
            std::vector<DecodedTransform> expected;
            for(auto index:binding.transformMap)expected.push_back(samples_.transforms[i*samples_.tracks+index]);
            if(!AccumulatePoseErrors(out.errors,i,*raw,expected,{})){
                out.status=S::Rejected;return out;
            }
            ++out.errors.frames;
        }
        out.status=out.errors.within(.01,.1,.001,0)?S::ExplicitCompared:S::Mismatch;
        if(out.status==S::ExplicitCompared)out.candidate=binding.transformMap;
        return out;
    }
    // Stateless private pose preview, computed from the capture's own
    // asset lease and copied rig. Recompute evidence; never accept a
    // caller-supplied map/report, extrapolate past observed coverage, or
    // dispatch events/root motion. No native consumer or publication.
    std::optional<PlaybackFrame> previewCompared(const Ticket& ticket,double time)const{
        const auto report=compare(ticket);
        if((report.status!=ClipCaptureStatus::ExplicitCompared&&
            report.status!=ClipCaptureStatus::OmittedCompared)||
           !std::isfinite(time)||time<report.firstTime||time>report.lastTime||
           report.candidate.size()!=asset_->binding.transforms)return {};
        auto binding=asset_->binding;binding.transformMap=report.candidate;
        auto pose=SampleBoundSplinePose(asset_->clip,binding,time,target_.reference,
            target_.referenceFloats,target_.name,false);
        if(!pose)return {};
        SplinePlaybackStep step;step.time=time;step.pose=std::move(*pose);
        auto frame=MakePlaybackFrame(step,binding,target_);
        if(!frame)return {};
        // Bone-only evidence: unverified float slots do not escape preview.
        frame->floats.clear();
        return frame;
    }
};
}
