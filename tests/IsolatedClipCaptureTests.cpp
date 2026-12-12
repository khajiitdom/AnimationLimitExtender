#include "IsolatedClipCapture.h"
#include "fixtures/ExtendedSkeletonFixture.h"
#include "fixtures/GeneratorPoseFixture.h"
#include <iostream>
int main(){
    using namespace ale;using O=ClipOutputOrigin;using S=ClipCaptureStatus;
    auto fail=[](int n){std::cerr<<"Isolated clip capture "<<n<<'\n';return n;};
    auto target=test::ExtendedSkeletonFixture();
    auto asset=std::make_shared<PreparedSplinePlayback>();
    asset->binding.skeletonName=target.name;asset->binding.transforms=2;
    asset->binding.transformMap={115,7};
    asset->annotations.duration=1;
    asset->annotations.tracks={{target.boneNames[115],{}},{target.boneNames[7],{}}};
    asset->clip.duration=1;asset->clip.frames=2;asset->clip.maxFrames=2;
    DecodedPoseClip block;block.duration=1;block.tracks.resize(2);
    DecodedCurve a;a.degree=1;a.knots={0,0,1,1};a.controls={1000,1002};
    DecodedCurve b=a;b.controls={2000,2004};
    block.tracks[0].translation[0]=a;block.tracks[1].translation[0]=b;
    asset->clip.blocks={block};
    IsolatedClipCapture capture;
    ClipCaptureKey key{1,2,3,4};
    auto begin=[&](const std::shared_ptr<const PreparedSplinePlayback>& p){
        return capture.begin(key,p,target,O::SyntheticIsolated);
    };
    // Analytic fixture generates independently indexed values directly;
    // do not invoke the decoder or adapter to synthesize expected output.
    auto lanes=[&](double t,bool mismatch=false,bool ambiguous=false){
        std::vector<GraphPoseLanes> result(116);
        for(std::size_t i=0;i<result.size();++i)result[i]={float(i),0,0,0,0,0,0,1,1,1,1,0};
        result[115][0]=float(1000+2*t+(mismatch?1:0));
        result[7][0]=float(2000+4*t);
        if(ambiguous)result[114]=result[115];
        return result;
    };
    auto fill=[&](IsolatedClipCapture::Ticket ticket,bool bad=false,bool ambiguous=false){
        while(auto time=capture.nextTime(ticket)){
            auto p=lanes(*time,bad&&*time==.5,ambiguous);
            if(!capture.append(ticket,key,key,O::SyntheticIsolated,*time,*time,p,p,true))return false;
        }
        return true;
    };
    if(capture.begin(key,asset,target,O::RawTracks)||
       capture.begin(key,asset,target,O::EvaluatedGraph))return fail(1);
    auto t=begin(asset);if(!t||capture.compare(*t).status!=S::Incomplete)return fail(2);
    if(begin(asset)||!fill(*t)||capture.compare(*t).status!=S::ExplicitCompared)return fail(3);
    if(!capture.invalidate(*t))return fail(4);
    auto omitted=std::make_shared<PreparedSplinePlayback>(*asset);
    omitted->binding.transformMap.clear();
    t=begin(omitted);if(!t||!fill(*t)||capture.compare(*t).status!=S::OmittedCompared)return fail(5);
    auto old=*t;if(!capture.invalidate(old))return fail(6);
    t=begin(omitted);if(!t||t->serial==old.serial)return fail(7);
    auto p=lanes(0);
    if(capture.append(old,key,key,O::SyntheticIsolated,0,0,p,p,true)||
       capture.invalidate(old)||!fill(*t,true)||capture.compare(*t).status!=S::Mismatch)return fail(8);
    capture.invalidate();t=begin(omitted);
    if(!t||!fill(*t,false,true)||capture.compare(*t).status!=S::Ambiguous)return fail(9);
    capture.invalidate();t=begin(omitted);
    if(!t)return fail(10);
    auto other=key;++other.graphGeneration;
    if(capture.append(*t,key,other,O::SyntheticIsolated,0,0,p,p,true)||
       capture.nextTime(*t)||capture.compare(*t).status!=S::Rejected)return fail(11);
    capture.invalidate();t=begin(omitted);
    if(!t||capture.append(*t,key,key,O::SyntheticIsolated,0,.01,p,p,true)||
       capture.compare(*t).status!=S::Rejected)return fail(12);
    capture.invalidate();t=begin(omitted);
    if(!t||capture.append(*t,key,key,O::EvaluatedGraph,0,0,p,p,true))return fail(13);
    capture.invalidate();t=begin(omitted);
    if(!t||capture.append(*t,key,key,O::SyntheticIsolated,0,0,p,p,false))return fail(14);
    capture.invalidate();t=begin(omitted);
    auto changed=p;changed[7][0]+=1;
    if(!t||capture.append(*t,key,key,O::SyntheticIsolated,0,0,p,changed,true))return fail(15);
    capture.invalidate();
    t=begin(omitted);
    if(!t)return fail(16);
    auto appendGenerator=[&](const IsolatedClipCapture::Ticket& ticket,double when,bool isolated=true,bool mismatch=false){
        auto bytes=test::GeneratorPoseFixture(lanes(when));
        auto second=test::GeneratorPoseFixture(lanes(when,mismatch));
        GeneratorCaptureEvidence e{key,key,when,when,true,true,isolated,true};
        return AppendGeneratorPose(capture,ticket,O::SyntheticIsolated,e,116,bytes,second);
    };
    while(auto when=capture.nextTime(*t))
        if(!appendGenerator(*t,*when))return fail(17);
    if(capture.compare(*t).status!=S::OmittedCompared)return fail(18);
    old=*t;capture.invalidate();t=begin(asset);
    if(!t||appendGenerator(old,0)||!appendGenerator(*t,0))return fail(19);
    if(appendGenerator(*t,.125,false)||capture.nextTime(*t))return fail(20);
    t=begin(asset);
    if(!t||appendGenerator(*t,0,true,true)||capture.compare(*t).status!=S::Rejected)return fail(21);
    capture.invalidate();
    std::cout<<"PASS isolated clip capture protocol: explicit, omitted unique fit/holdout, ambiguity, time and lifetime rejection; synthetic only\n";
    return 0;
}
