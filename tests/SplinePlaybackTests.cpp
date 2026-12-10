#include "SplinePlayback.h"
#include <iostream>
int main(){
    using namespace ale;
    SplineClip clip;clip.duration=2;clip.frames=3;clip.maxFrames=3;
    DecodedPoseClip block;block.duration=2;DecodedTransformTrack track;
    DecodedCurve c;c.degree=1;c.knots={0,0,2,2};c.controls={0,2};
    track.translation[0]=c;block.tracks.push_back(track);clip.blocks.push_back(block);
    ExtractedAnnotations a;a.duration=2;
    a.tracks.push_back({"",{{0,"start"},{.5,"hit"},{2,"end"},{3,"outside"}}});
    a.eventCount=4;a.outsideDuration=1;
    ExtractedReferenceFrame m;m.track.duration=2;
    m.track.samples={{{0,0,0},0},{{4,0,0},1}};
    auto fail=[](int n){std::cerr<<"Playback step check "<<n<<'\n';return n;};
    auto step=AdvanceSplinePlayback(clip,a,&m,0,.5,false);
    if(!step||step->time!=.5||step->loops||step->finished||
       step->pose.transforms[0].translation[0]!=.5||step->events.size()!=1||
       step->events[0].name!="hit"||!step->rawMotionDelta||
       step->rawMotionDelta->translation[0]!=1)return fail(1);
    step=AdvanceSplinePlayback(clip,a,&m,1.5,1,true);
    if(!step||step->time!=.5||step->loops!=1||step->events.size()!=3||
       step->events[0].name!="end"||step->events[1].name!="start"||
       step->events[2].name!="hit"||step->rawMotionDelta->translation[0]!=2||
       step->rawMotionDelta->yaw!=.5)return fail(2);
    step=AdvanceSplinePlayback(clip,a,&m,1.5,3,true);
    if(!step||step->loops!=2||step->time!=.5||step->events.size()!=6||
       step->rawMotionDelta->translation[0]!=6)return fail(3);
    step=AdvanceSplinePlayback(clip,a,nullptr,1.5,3,false);
    if(!step||step->time!=2||!step->finished||step->events.size()!=1||
       step->rawMotionDelta)return fail(4);
    step=AdvanceSplinePlayback(clip,a,&m,2,0,true);
    if(!step||step->time!=2||step->loops||!step->events.empty())return fail(5);
    step=AdvanceSplinePlayback(clip,a,&m,1.5,.5,true);
    if(!step||step->time!=0||step->loops!=1||step->events.size()!=2)return fail(6);
    if(AdvanceSplinePlayback(clip,a,&m,0,-1,true)||
       AdvanceSplinePlayback(clip,a,&m,0,130,true))return fail(7);
    SkeletonData skeleton;skeleton.name="Root";skeleton.reference.resize(1);
    SplinePoseBinding binding;binding.skeletonName="Root";binding.transforms=1;
    if(AdvanceSplinePlayback(clip,a,&m,0,.5,false,&binding,&skeleton,false))return fail(8);
    step=AdvanceSplinePlayback(clip,a,&m,0,.5,false,&binding,&skeleton,true);
    if(!step||step->pose.transforms[0].translation[0]!=.5)return fail(9);
    return 0;
}
