#include "MappedPlaybackEvidence.h"
#include "fixtures/ExtendedSkeletonFixture.h"
#include <iostream>
int main(){
    using namespace ale;using S=MappedPlaybackStatus;
    auto fail=[](int n){std::cerr<<"Mapped playback evidence "<<n<<'\n';return n;};
    auto target=test::ExtendedSkeletonFixture();
    PreparedSplinePlayback asset;
    asset.binding.skeletonName=target.name;asset.binding.transforms=2;
    asset.binding.floats=1;asset.binding.floatMap={7};
    asset.annotations.duration=1;asset.annotations.tracks.resize(2);
    asset.annotations.tracks[0].events={{.5,"hit"}};asset.annotations.eventCount=1;
    asset.clip.duration=1;asset.clip.frames=2;asset.clip.maxFrames=2;
    DecodedPoseClip block;block.duration=1;block.tracks.resize(2);
    for(unsigned i=0;i<2;++i){
        DecodedCurve c;c.degree=1;c.knots={0,0,1,1};
        c.controls={1000.+i*100,1002.+i*100};
        block.tracks[i].translation[0]=c;
    }
    DecodedCurve f;f.degree=1;f.knots={0,0,1,1};f.controls={0,2};
    block.floats.push_back(f);asset.clip.blocks.push_back(block);
    auto reference=[&](std::vector<double> times){
        TimedPoseReference ref;ref.duration=1;ref.tracks=116;ref.times=std::move(times);
        for(double t:ref.times){
            auto poses=target.reference;
            poses[115].translation={1000+2*t,0,0};
            poses[0].translation={1100+2*t,0,0};
            ref.transforms.insert(ref.transforms.end(),poses.begin(),poses.end());
        }
        return ref;
    };
    auto fit=reference({0,.25,.75,1}),holdout=reference({0,.5,1});
    auto run=[&](bool confirmed=true){
        return VerifyMappedPlayback(asset,target,fit,holdout,.001,.001,.001,confirmed);
    };
    auto good=run();
    if(good.status!=S::Passed||good.bones!=2||good.floatSlots!=1||
       good.samples!=3||!asset.binding.transformMap.empty())return fail(1);
    if(run(false).status!=S::InvalidInput)return fail(2);
    holdout.transforms[116+115].translation[0]+=.1;
    if(run().status!=S::HoldoutMismatch)return fail(3);
    holdout=reference({0,.25,1});
    if(run().status!=S::InvalidInput)return fail(4);
    holdout=reference({0,.5,1});
    asset.annotations.tracks[0].name=target.boneNames[0];
    if(run().status!=S::ConflictingNames)return fail(5);
    asset.annotations.tracks[0].name.clear();
    for(std::size_t i=0;i<fit.times.size();++i)fit.transforms[i*116+96]=fit.transforms[i*116+115];
    if(run().status!=S::NoUniqueMapping)return fail(6);
    fit=reference({0,.25,.75,1});
    asset.binding.floatMap={8};
    if(run().status!=S::InvalidFrame)return fail(7);
    std::cout<<"PASS held-out mapped playback, sparse float-width poses and rejection gates\n";
    return 0;
}
