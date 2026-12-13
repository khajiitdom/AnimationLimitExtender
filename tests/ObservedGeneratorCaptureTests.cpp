#include "fixtures/GeneratorPoseFixture.h"
#include "fixtures/ExtendedSkeletonFixture.h"
#include <iostream>
int main(){
    using namespace ale;using S=ClipCaptureStatus;using O=ClipOutputOrigin;
    auto fail=[](int n){std::cerr<<"Observed generator capture "<<n<<'\n';return n;};
    auto target=test::ExtendedSkeletonFixture();
    auto asset=std::make_shared<PreparedSplinePlayback>();
    asset->binding.skeletonName=target.name;asset->binding.transforms=2;
    asset->annotations.duration=1;
    asset->clip.duration=1;asset->clip.frames=2;asset->clip.maxFrames=2;
    DecodedPoseClip block;block.duration=1;block.tracks.resize(2);
    DecodedCurve a;a.degree=1;a.knots={0,0,1,1};a.controls={1000,1002};
    DecodedCurve b=a;b.controls={2000,2004};
    block.tracks[0].translation[0]=a;block.tracks[1].translation[0]=b;
    asset->clip.blocks={block};
    IsolatedClipCapture capture;ClipCaptureKey key{1,2,3,4};
    auto begin=[&](){return capture.begin(key,asset,target,O::SyntheticIsolated,true,ClipCaptureMode::Observed);};
    auto append=[&](const IsolatedClipCapture::Ticket& ticket,double time,std::uint64_t sequence,
        bool bad=false,bool stale=false,bool changedTime=false,bool changedEvaluation=false){
        std::vector<GraphPoseLanes> lanes(116);
        for(std::size_t i=0;i<lanes.size();++i)lanes[i]={float(i),0,0,0,0,0,0,1,1,1,1,0};
        lanes[115][0]=float(1000+2*time+(bad?1:0));
        lanes[7][0]=float(2000+4*time);
        auto bytes=test::GeneratorPoseFixture(lanes);
        GeneratorCaptureEvidence e{key,key,time,time,true,true,true,true,sequence,sequence};
        if(stale)++e.after.graphGeneration;
        if(changedTime)e.timeAfter+=.001;
        if(changedEvaluation)++e.evaluationAfter;
        return AppendGeneratorPose(capture,ticket,O::SyntheticIsolated,e,116,bytes,bytes);
    };
    constexpr float times[]={.07f,.19f,.28f,.42f,.56f,.73f,.89f};
    auto fill=[&](const IsolatedClipCapture::Ticket& ticket,bool bad=false){
        for(unsigned i=0;i<7;++i)if(!append(ticket,times[i],i+1,bad&&i==3))return false;
        return true;
    };
    auto t=begin();
    if(!t||capture.nextTime(*t)||!capture.awaitingObserved(*t)||!fill(*t))return fail(1);
    auto r=capture.compare(*t);
    if(r.status!=S::OmittedCompared||r.samples!=7||r.coverage!=ReferenceCoverage::ObservedWindow||
       r.firstTime!=times[0]||r.lastTime!=times[6]||capture.awaitingObserved(*t))return fail(2);
    if(r.candidate!=std::vector<std::uint16_t>{115,7})return fail(14);
    auto preview=capture.previewCompared(*t,.5);
    if(!preview||preview->bones.size()!=2||preview->bones[0].index!=115||
       preview->bones[1].index!=7||preview->bones[0].translation[0]!=1001||
       preview->bones[1].translation[0]!=2002||!preview->floats.empty()||
       !preview->projectedEvents.empty()||preview->rawMotionDelta||
       capture.previewCompared(*t,0)||capture.previewCompared(*t,1))return fail(15);
    auto old=*t;capture.invalidate();t=begin();
    if(!t||capture.previewCompared(old,.5)||capture.previewCompared(*t,.5))return fail(16);
    if(!t||append(old,times[0],1)||!fill(*t,true)||capture.compare(*t).status!=S::Mismatch||
       !capture.compare(*t).candidate.empty()||capture.previewCompared(*t,.5))return fail(3);
    capture.invalidate();t=begin();
    if(!t||!append(*t,times[0],1)||append(*t,times[1],1)||capture.compare(*t).status!=S::Rejected)return fail(4);
    capture.invalidate();t=begin();
    if(!t||append(*t,times[0],1,false,true)||capture.compare(*t).status!=S::Rejected)return fail(5);
    capture.invalidate();t=begin();
    if(!t||append(*t,times[0],1,false,false,true)||capture.compare(*t).status!=S::Rejected)return fail(6);
    capture.invalidate();t=begin();
    if(!t||append(*t,times[0],1,false,false,false,true)||capture.compare(*t).status!=S::Rejected)return fail(7);
    capture.invalidate();t=begin();
    if(!t||!append(*t,times[1],1)||append(*t,times[0],2)||capture.compare(*t).status!=S::Rejected)return fail(8);
    capture.invalidate();t=begin();
    if(!t||append(*t,.123456789,1)||capture.compare(*t).status!=S::Rejected)return fail(9);
    capture.invalidate();t=begin();
    if(!t)return fail(10);
    for(unsigned i=0;i<7;++i)if(!append(*t,float(i)*.01f,i+1))return fail(11);
    if(capture.compare(*t).status!=S::Incomplete)return fail(12);
    capture.invalidate();asset->binding.transformMap={115,7};t=begin();
    if(!t||!fill(*t)||capture.compare(*t).status!=S::ExplicitCompared||
       !capture.previewCompared(*t,.5))return fail(13);
    std::cout<<"PASS actual observed timestamps, disjoint fit/holdout, evaluation/lifetime rejection; synthetic only\n";
}
