#include "PoseComparison.h"
#include <iostream>
int main(){
    using namespace ale;
    SplineClip clip;clip.duration=2;clip.frames=3;clip.maxFrames=3;
    DecodedPoseClip b;b.duration=2;DecodedTransformTrack track;
    DecodedCurve c;c.degree=1;c.knots={0,0,2,2};c.controls={0,2};
    track.translation[0]=c;b.tracks.push_back(track);
    DecodedCurve fc;fc.knots={0,2};fc.controls={1};b.floats.push_back(fc);
    clip.blocks.push_back(b);
    InterleavedPoseClip ref;ref.duration=2;ref.frames=3;ref.tracks=1;ref.floatTracks=1;
    ref.transforms.resize(3);ref.floats={1,1,1};
    for(unsigned i=0;i<3;++i)ref.transforms[i].translation[0]=i;
    ref.transforms[1].rotation={0,0,0,-1};
    auto fail=[](int n){std::cerr<<"Pose comparison check "<<n<<'\n';return n;};
    auto equal=CompareSplineToInterleaved(clip,ref);
    if(!equal||!equal->within(0,0,0,0)||equal->frames!=3)return fail(1);
    ref.transforms[1].translation={1,3,4};
    ref.transforms[2].rotation={0,0,1,0};
    ref.transforms[0].scale={1,1,2};ref.floats[2]=1.25;
    auto diff=CompareSplineToInterleaved(clip,ref);
    if(!diff||diff->translation.value!=5||diff->translation.frame!=1||
       std::abs(diff->rotationDegrees.value-180)>1e-10||
       diff->rotationDegrees.frame!=2||diff->scale.value!=1||
       diff->floats.value!=.25)return fail(2);
    if(diff->within(4,180.1,1,.25)||!diff->within(5,180.1,1,.25))return fail(3);
    ref.duration=3;if(CompareSplineToInterleaved(clip,ref))return fail(4);ref.duration=2;
    ref.transforms[0].rotation={0,0,0,0};
    if(CompareSplineToInterleaved(clip,ref))return fail(5);
    return 0;
}
