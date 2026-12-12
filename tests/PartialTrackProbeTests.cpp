#include "PartialTrackProbe.h"
#include "IndependentPlaybackSession.h"
#include "AdditionalIds.h"
#include "fixtures/ExtendedSkeletonFixture.h"
#include <iostream>
int main(){
    using namespace ale;using S=PartialTrackStatus;
    auto fail=[](int n){std::cerr<<"Partial track prototype "<<n<<'\n';return n;};
    auto female=test::ExtendedSkeletonFixture(),male=female;
    for(unsigned i=0;i<10;++i){
        male.boneNames.push_back("Extra"+std::to_string(i));
        male.parents.push_back(0);male.lockTranslation.push_back(false);
        male.reference.emplace_back();
    }
    PreparedSplinePlayback asset;asset.binding.skeletonName=female.name;
    asset.binding.floats=4;asset.binding.floatMap={7,4,6,5};
    asset.annotations.duration=1;asset.annotations.eventCount=1;
    asset.clip.duration=1;asset.clip.frames=2;asset.clip.maxFrames=2;
    DecodedPoseClip block;block.duration=1;
    DecodedCurve c;c.degree=1;c.knots={0,0,1,1};c.controls={0,2};
    block.floats.assign(4,c);asset.clip.blocks={block};
    auto setTracks=[&](unsigned count){
        asset.binding.transforms=count;
        asset.annotations.tracks.assign(count,{});
        asset.annotations.tracks[0].events={{.5,"test"}};
        auto& tracks=asset.clip.blocks[0].tracks;
        tracks.resize(count);
        for(unsigned i=0;i<count;++i){
            tracks[i].reference.translation={double(i+1),2,3};
            tracks[i].translation[0]=c;
        }
    };
    for(unsigned n:{97u,99u,107u,116u}){
        setTracks(n);
        for(const auto* rig:{&female,&male}){
            auto report=ProbePartialTrackHypothesis(asset,female,*rig);
            if(report.status!=S::Passed||report.samples!=5||report.animatedBones!=n||
               report.untouchedBones!=rig->reference.size()-n||
               report.animatedFloats!=4||report.untouchedFloats!=4||
               report.projectedEvents!=1||
               report.candidate!=PrefixCandidateStatus::UnnamedHypothesis||
               !asset.binding.transformMap.empty())return fail(1);
        }
    }
    setTracks(242);
    if(ProbePartialTrackHypothesis(asset,female,male).status!=S::Rejected)return fail(2);
    setTracks(97);
    asset.annotations.tracks[0].name=female.boneNames[1];
    if(ProbePartialTrackHypothesis(asset,female,male).status!=S::Rejected)return fail(3);
    asset.annotations.tracks[0].name.clear();
    // Non-finite or out-of-float-range source data must not pass.
    asset.clip.blocks[0].tracks[0].translation[0]->controls={0,1e100};
    if(ProbePartialTrackHypothesis(asset,female,male).status!=S::FrameRejected)return fail(4);
    asset.clip.blocks[0].tracks[0].translation[0]=c;
    // Successful offline experiment must not admit an unnamed clip
    // to the existing regular playback session.
    auto owned=std::make_shared<const PreparedSplinePlayback>(asset);
    IndependentRegistry<PreparedSplinePlayback> registry(1,AdditionalIds::first+2000000u);
    constexpr auto id=AdditionalIds::first+1500000u;
    if(!registry.insert(1,id,owned)||
       IndependentPlaybackSession::open(registry,1,id,female,false)||
       IndependentPlaybackSession::open(registry,1,id,male,false))return fail(5);
    asset.binding.floatMap={7,4,6,7};
    if(ProbePartialTrackHypothesis(asset,female,male).status!=S::Rejected)return fail(6);
    std::cout<<"PASS partial-track isolated sparse prototype: 97/99/107/116, untouched channels, 242 rejection, unchanged normal admission\n";
    return 0;
}
