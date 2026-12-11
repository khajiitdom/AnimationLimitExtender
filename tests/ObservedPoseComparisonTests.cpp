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
    std::cout<<"PASS observed-pose comparison, padding exclusion, error peaks, malformed output rejection\n";
    return 0;
}
