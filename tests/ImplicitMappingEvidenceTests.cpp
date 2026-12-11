#include "ImplicitMappingEvidence.h"
#include <iostream>
#include <sstream>
int main(){
    using namespace ale;
    auto fail=[](int n){std::cerr<<"Implicit mapping evidence "<<n<<'\n';return n;};
    SplineClip clip;clip.duration=1;clip.frames=2;clip.maxFrames=2;
    DecodedPoseClip block;block.duration=1;block.tracks.resize(4);
    for(unsigned i=0;i<4;++i){
        DecodedCurve c;c.degree=1;c.knots={0,0,1,1};
        c.controls={double(i+1),double((i+1)*2)};
        block.tracks[i].translation[0]=c;
    }
    clip.blocks.push_back(block);
    // Independently calculated reference in target bone order, deliberately
    // reordered, with one duplicate trajectory and one missing source track.
    TimedPoseReference ref;ref.duration=1;ref.tracks=4;ref.times={0,.5,1};
    for(double t:ref.times)for(unsigned k:{3u,1u,3u,2u}){
        DecodedTransform p;p.translation={k*(1+t),0,0};
        p.rotation={0,0,0,-1};ref.transforms.push_back(p);
    }
    auto inspect=[&](const TimedPoseReference& r,bool confirmed=true){
        return InspectImplicitMapping(clip,r,1e-8,1e-6,1e-8,confirmed);
    };
    auto report=inspect(ref);
    if(!report||report->tracks.size()!=4||report->bones!=4||report->samples!=3)return fail(1);
    if(report->tracks[0].candidates!=std::vector<std::uint16_t>{1}||
       report->tracks[0].prefixMatches||
       report->tracks[1].candidates!=std::vector<std::uint16_t>{3}||
       report->tracks[2].candidates!=std::vector<std::uint16_t>{0,2}||
       !report->tracks[2].prefixMatches||
       !report->tracks[3].candidates.empty())return fail(2);
    if(inspect(ref,false))return fail(3);
    auto bad=ref;bad.times[1]=0;
    if(inspect(bad))return fail(4);
    bad=ref;bad.transforms[0].rotation={0,0,0,0};
    if(inspect(bad))return fail(5);
    // More tracks than bones is a diagnostic, not an out-of-bounds map.
    bad=ref;bad.tracks=2;bad.transforms.clear();
    for(double t:bad.times)for(unsigned k:{1u,2u}){
        DecodedTransform p;p.translation={k*(1+t),0,0};bad.transforms.push_back(p);
    }
    auto fewer=inspect(bad);
    if(!fewer||!fewer->tracks[0].prefixMatches||
       !fewer->tracks[1].prefixMatches||!fewer->tracks[2].candidates.empty())return fail(6);
    clip.blocks[0].tracks[3]=clip.blocks[0].tracks[0];
    auto collision=inspect(bad);
    if(!collision||!collision->tracks[0].collision||!collision->tracks[3].collision)return fail(7);
    std::istringstream wrong("ALE_POSE_REFERENCE_V1 1 3 1 0");
    if(ReadTimedPoseReference(wrong,"ALE_BONE_REFERENCE_V1"))return fail(8);
    std::cout<<"PASS implicit mapping research: non-prefix, ambiguous, unmatched, collision and provenance gate\n";
    return 0;
}
