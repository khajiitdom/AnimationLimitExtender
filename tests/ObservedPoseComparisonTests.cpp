#include "ObservedPoseComparison.h"
#include <iostream>
#include <limits>
int main(){
    using namespace ale;
    auto fail=[](int n){std::cerr<<"Observed numerical pose "<<n<<'\n';return n;};
    SplineClip clip;clip.duration=2;clip.frames=3;clip.maxFrames=3;
    DecodedPoseClip block;block.duration=2;block.tracks.resize(1);
    DecodedCurve c;c.degree=1;c.knots={0,0,2,2};c.controls={0,2};
    block.tracks[0].translation[0]=c;block.floats.push_back(c);
    clip.blocks.push_back(block);
    const float nan=std::numeric_limits<float>::quiet_NaN();
    std::array<SampledTransformLanes,1> native={{{.5f,0,0,nan,0,0,0,-1,1,1,1,nan}}};
    std::array<float,1> f={.5f};
    ObservedPoseComparison compare;
    if(!compare.observe(clip,.5,native,f)||compare.complete(2))return fail(1);
    native[0][0]=1.5f;f[0]=1.5f;
    if(!compare.observe(clip,1.5,native,f)||!compare.complete(2)||
       !compare.result().within(0,0,0,0))return fail(2);
    native[0][1]=.25f;native[0][6]=1;native[0][7]=0;
    native[0][8]=1.5f;f[0]=2;
    if(!compare.observe(clip,1.5,native,f)||!compare.complete(3))return fail(3);
    const auto& p=compare.result();
    if(p.translation.value!=.25||std::abs(p.rotationDegrees.value-180)>1e-10||
       p.scale.value!=.5||p.floats.value!=.5||p.translation.frame!=2||
       compare.times()[p.translation.frame]!=1.5)return fail(4);
    native[0][0]=nan;
    if(compare.observe(clip,1.5,native,f)||compare.complete(3)||
       compare.result().frames!=3)return fail(5);
    ObservedPoseComparison shape;
    native[0][0]=1.5f;
    if(shape.observe(clip,1.5,native,{})||shape.complete(1))return fail(6);
    ObservedPoseComparison badTime;
    if(badTime.observe(clip,3,native,f))return fail(7);
    // Stage 176 v0.10.52 observation summaries: classification regression
    // only. These maxima are not captured per-track reference samples.
    PoseComparison oar; oar.frames=13;oar.tracks=242;oar.floatTracks=0;
    oar.translation.value=1.34732965e-5;oar.rotationDegrees.value=.000184932303;
    oar.scale.value=1.999917232e-5;
    PoseComparison original;original.frames=7;original.tracks=99;original.floatTracks=4;
    original.translation.value=5.48889626e-6;original.rotationDegrees.value=.000184932303;
    if(!WithinObservedPoseTolerance(oar)||!WithinObservedPoseTolerance(original)||
       WithinObservedPoseTolerance(PoseComparison{}))return fail(8);
    for(unsigned channel=0;channel<4;++channel){
        auto bad=original;
        if(channel==0)bad.translation.value=.010001;
        if(channel==1)bad.rotationDegrees.value=.100001;
        if(channel==2)bad.scale.value=.001001;
        if(channel==3)bad.floats.value=.001001;
        if(WithinObservedPoseTolerance(bad))return fail(9);
    }
    // Full observed-track dimensions, with independently specified synthetic
    // identity transforms and float values; not replay of the real HKX.
    for(auto dims:{std::array<unsigned,3>{242,0,13},std::array<unsigned,3>{99,4,7}}){
        SplineClip fixture;fixture.duration=1;fixture.frames=2;fixture.maxFrames=2;
        DecodedPoseClip b;b.duration=1;b.tracks.resize(dims[0]);
        DecodedCurve constant;constant.knots={0,1};constant.controls={2};
        b.floats.assign(dims[1],constant);fixture.blocks.push_back(std::move(b));
        std::vector<SampledTransformLanes> lanes(dims[0],
            SampledTransformLanes{0,0,0,nan,0,0,0,-1,1,1,1,nan});
        std::vector<float> values(dims[1],2);
        ObservedPoseComparison aggregate;
        for(unsigned i=0;i<dims[2];++i)
            if(!aggregate.observe(fixture,double(i)/double(dims[2]-1),lanes,values))return fail(10);
        if(!aggregate.complete(dims[2])||!WithinObservedPoseTolerance(aggregate.result())||
           !aggregate.result().within(0,0,0,0))return fail(11);
    }
    std::cout<<"PASS observed-pose comparison, runtime-summary classification and synthetic full-track dimensions\n";
    return 0;
}
