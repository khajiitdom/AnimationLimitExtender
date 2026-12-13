#include "GeneratorCaptureSession.h"
#include "fixtures/GeneratorPoseFixture.h"
#include "fixtures/ExtendedSkeletonFixture.h"
#include <iostream>
#include <string_view>
namespace {
using namespace ale;
using F=CaptureFeed;using O=ClipOutputOrigin;using S=ClipCaptureStatus;
std::shared_ptr<PreparedSplinePlayback> MakeAsset(const SkeletonData& target,double duration){
    auto asset=std::make_shared<PreparedSplinePlayback>();
    asset->binding.skeletonName=target.name;asset->binding.transforms=2;
    asset->annotations.duration=duration;
    asset->annotations.tracks={{target.boneNames[115],{{duration*.25,"quarter"},{duration*.75,"three-quarter"}}},
        {target.boneNames[7],{{duration*.5,"half"}}}};
    asset->annotations.eventCount=3;
    asset->clip.duration=duration;asset->clip.frames=2;asset->clip.maxFrames=2;
    // SplineClip samples decoded blocks in local keyframe units, not
    // seconds. A two-keyframe block always spans one frame interval.
    DecodedPoseClip block;block.duration=1;block.tracks.resize(2);
    DecodedCurve a;a.degree=1;a.knots={0,0,1,1};a.controls={1000,1002};
    DecodedCurve b=a;b.controls={2000,2004};
    block.tracks[0].translation[0]=a;block.tracks[1].translation[0]=b;
    asset->clip.blocks={block};
    asset->motion.emplace();asset->motion->track.duration=duration;
    asset->motion->track.samples={{{0,0,0},0},{{4,0,0},1}};
    return asset;
}
struct Scenario {
    std::string_view name;
    float duration;
    double speed;
    std::vector<double> deltas;
    bool complete;
};
bool CaptureScenario(const Scenario& s,const SkeletonData& target){
    auto asset=MakeAsset(target,s.duration);
    GeneratorCaptureSession session;
    ClipCaptureKey key{1,2,3,4};
    auto ticket=session.attach(42,key,asset,target,O::SyntheticIsolated);
    if(!ticket)return false;
    double clock=0;
    std::uint64_t seq=0;
    bool complete=false;
    std::vector<double> acceptedTimes;
    for(std::size_t i=0;i<20000&&clock<=s.duration;++i){
        const auto time=static_cast<float>(clock);
        std::vector<GraphPoseLanes> lanes(116);
        for(std::size_t j=0;j<lanes.size();++j)
            lanes[j]={float(j),0,0,0,0,0,0,1,1,1,1,0};
        // Independent analytic trajectories; no ALE sampling in fixture.
        lanes[115][0]=float(1000+2*double(time)/s.duration);
        lanes[7][0]=float(2000+4*double(time)/s.duration);
        auto bytes=test::GeneratorPoseFixture(lanes);
        ++seq;
        GeneratorCaptureEvidence e{key,key,time,time,true,true,true,true,seq,seq};
        auto result=session.feed(*ticket,O::SyntheticIsolated,e,bytes,bytes);
        if(result==F::Rejected||result==F::Stale)return false;
        if(result==F::Accepted||result==F::Complete)acceptedTimes.push_back(time);
        if(result==F::Complete){complete=true;break;}
        clock+=s.deltas[i%s.deltas.size()]*s.speed;
    }
    auto report=session.compare(*ticket);
    if(complete!=s.complete){
        std::cerr<<"capture completion mismatch: expected="<<s.complete<<" actual="<<complete
                 <<" samples="<<report.samples<<" times:";
        for(double time:acceptedTimes)std::cerr<<" "<<time;
        std::cerr<<"\n";return false;
    }
    if(complete){
        if(report.status!=S::OmittedCompared||report.samples!=7||
           report.coverage!=ReferenceCoverage::ObservedWindow||
           report.lastTime-report.firstTime<double(s.duration)*.09*6)return false;
        if(acceptedTimes.size()!=7)return false;
        for(std::size_t i=1;i<acceptedTimes.size();++i)
            if(acceptedTimes[i]<=acceptedTimes[i-1]||
               acceptedTimes[i]-acceptedTimes.front()<double(s.duration)*.09*static_cast<double>(i))
                return false;
        // The actual failing frame-drop sequence must produce all seven
        // without accumulating overshoot from prior admission times.
        if(s.name=="occasional frame drops"&&report.lastTime>.55)return false;
    }else if(report.status!=S::Incomplete||report.samples>=7)return false;
    std::cout<<s.name<<": "<<(complete?"compared":"incomplete as expected")
             <<" samples="<<report.samples<<"\n";
    return true;
}
// Test the portable playback core separately from passive capture.
// Identical elapsed animation time must preserve events, loops,
// sampled transforms and raw motion regardless of frame partition.
bool PlaybackScenario(const Scenario& s,const SkeletonData& target,bool loop){
    const auto asset=MakeAsset(target,s.duration);
    // Independently check the fixture's time-to-keyframe normalization,
    // including the short/long clip endpoints and midpoint.
    for(double fraction:{0.,.5,1.}){
        auto pose=asset->clip.sample(double(s.duration)*fraction);
        if(!pose||pose->transforms.size()!=2||
           std::abs(pose->transforms[0].translation[0]-(1000+2*fraction))>1e-8||
           std::abs(pose->transforms[1].translation[0]-(2000+4*fraction))>1e-8){
            std::cerr<<"fixture time-to-keyframe mismatch duration="<<s.duration
                     <<" fraction="<<fraction<<"\n";return false;
        }
    }
    const double total=double(s.duration)*2.125;
    auto reference=asset->advance(0,total,loop);
    if(!reference||!reference->rawMotionDelta)return false;
    double remaining=total,time=0,dx=0,yaw=0;
    unsigned loops=0;
    std::vector<std::string> events;
    std::optional<SplinePlaybackStep> step;
    for(std::size_t i=0;remaining>0&&i<20000;++i){
        const double dt=std::min(remaining,s.deltas[i%s.deltas.size()]*s.speed);
        step=asset->advance(time,dt,loop);
        if(!step||!step->rawMotionDelta)return false;
        time=step->time;loops+=step->loops;
        dx+=step->rawMotionDelta->translation[0];yaw+=step->rawMotionDelta->yaw;
        for(const auto& event:step->events)events.push_back(event.name);
        remaining-=dt;
    }
    std::vector<std::string> expected;
    for(const auto& event:reference->events)expected.push_back(event.name);
    const auto near=[](double a,double b){return std::abs(a-b)<1e-8;};
    return remaining==0&&step&&step->finished==reference->finished&&
        loops==reference->loops&&near(time,reference->time)&&events==expected&&
        near(dx,reference->rawMotionDelta->translation[0])&&near(yaw,reference->rawMotionDelta->yaw)&&
        near(step->pose.transforms[0].translation[0],reference->pose.transforms[0].translation[0])&&
        near(step->pose.transforms[1].translation[0],reference->pose.transforms[1].translation[0]);
}
}
int main(){
    const auto target=ale::test::ExtendedSkeletonFixture();
    std::vector<Scenario> cases;
    for(int fps:{5,10,15,20,30,60,120,144,240}){
        cases.push_back({"fixed FPS",1,1,{1.0/fps},fps>=10});
    }
    cases.push_back({"15-60 FPS fluctuating",1,1,{1./15,1./60,1./30,1./20},true});
    cases.push_back({"occasional frame drops",1,1,{1./60,.12,1./30,1./60},true});
    cases.push_back({"severe frame drops",1,1,{.25},false});
    cases.push_back({"short 125ms at 30 FPS",.125f,1,{1./30},false});
    cases.push_back({"long 4s at 15 FPS",4,1,{1./15},true});
    cases.push_back({"half speed at 15 FPS",1,.5,{1./15},true});
    cases.push_back({"double speed at 15 FPS",1,2,{1./15},true});
    cases.push_back({"quadruple speed at 15 FPS",1,4,{1./15},false});
    for(std::size_t i=0;i<cases.size();++i){
        const auto& s=cases[i];
        std::cout<<"case "<<i+1<<" ";
        if(!CaptureScenario(s,target)){
            std::cerr<<"capture regression failed case "<<i+1<<" "<<s.name<<"\n";return 1;
        }
        for(bool loop:{false,true})if(!PlaybackScenario(s,target,loop)){
            std::cerr<<"playback regression failed case "<<i+1<<" "<<s.name
                     <<" looping="<<loop<<"\n";return 1;
        }
    }
    std::cout<<"PASS "<<cases.size()<<" capture scenarios and "<<cases.size()*2
             <<" portable playback partitions; synthetic only\n";
}
