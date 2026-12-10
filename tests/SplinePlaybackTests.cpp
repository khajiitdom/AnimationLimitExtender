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
    PreparedSplinePlayback prepared{clip,binding,a,m};
    auto owned=prepared.advance(1.5,1,true);
    if(!owned||owned->loops!=1||owned->events.size()!=3||
       owned->pose.transforms[0].translation[0]!=.5)return fail(10);
    // Serialized source fixture: one spline block with one identity track
    // and no annotation tracks or extracted motion.
    std::vector<unsigned char> bytes(1024);
    PackView view;view.fixups=true;view.extent=bytes.size();
    view.sections.push_back({"data",0,1024,1024,1024,1024,1024,1024});
    view.objects={{0,"hkaSplineCompressedAnimation"},{192,"hkaAnimationBinding"}};
    auto put=[&](std::size_t o,auto v){std::memcpy(bytes.data()+o,&v,sizeof(v));};
    put(0x10,5u);put(0x14,1.f);put(0x18,1u);
    put(0x38,2u);put(0x3c,1u);put(0x40,2u);put(0x44,4u);
    put(0x48,1.f);put(0x4c,1.f);put(0x50,1.f);
    put(0x60,1u);put(0x70,1u);put(0xa0,16u);
    view.pointers={{192+0x18,0},{0x58,336},{0x68,352},{0x98,384}};
    auto pack=RelocatePack(bytes,view);
    auto asset=PrepareSplinePlayback(bytes,view,pack);
    if(!asset||!asset->binding.transformMap.empty()||asset->motion||
       !asset->annotations.tracks.empty())return fail(11);
    auto sampled=asset->advance(0,.5,false);
    if(!sampled||sampled->pose.transforms.size()!=1||
       sampled->pose.transforms[0].rotation!=Quaternion{0,0,0,1})return fail(12);
    // Decoded asset owns its values independently of serialized storage.
    bytes.clear();pack=PackRelocated{};view=PackView{};
    if(!asset->advance(.75,.5,true))return fail(13);
    return 0;
}
