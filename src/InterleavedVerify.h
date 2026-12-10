#pragma once
#include "InterleavedPose.h"
namespace ale {
// Compare sampled keyframes with decoded frame data. This checks the
// portable evaluator, not equivalence to the game engine.
inline bool VerifyInterleavedFrames(const InterleavedPoseClip& clip){
    if(clip.frames<2||clip.frames>1000000||!clip.tracks||
       clip.tracks>4096||clip.floatTracks>4096||
       clip.transforms.size()/clip.tracks!=clip.frames||
       clip.transforms.size()%clip.tracks||
       (clip.floatTracks?(clip.floats.size()/clip.floatTracks!=clip.frames||
       clip.floats.size()%clip.floatTracks):!clip.floats.empty())||
       !std::isfinite(clip.duration)||clip.duration<=0)return false;
    auto near=[](double a,double b){
        return std::isfinite(a)&&std::isfinite(b)&&
            std::abs(a-b)<=1e-7*std::max({1.0,std::abs(a),std::abs(b)});
    };
    for(std::size_t i=0;i<clip.frames;++i){
        const auto time=clip.duration*(double(i)/double(clip.frames-1));
        const auto pose=clip.sample(time);
        if(!pose||pose->transforms.size()!=clip.tracks||
           pose->floats.size()!=clip.floatTracks)return false;
        for(std::size_t j=0;j<clip.tracks;++j){
            const auto& a=clip.transforms[i*clip.tracks+j];
            const auto& b=pose->transforms[j];
            for(unsigned k=0;k<3;++k)
                if(!near(a.translation[k],b.translation[k])||!near(a.scale[k],b.scale[k]))return false;
            auto q=NormalizeQuaternion(a.rotation);
            if(!q)return false;
            double dot=0;
            for(unsigned k=0;k<4;++k)dot+=(*q)[k]*b.rotation[k];
            if(!near(std::abs(dot),1.0))return false;
        }
        for(std::size_t j=0;j<clip.floatTracks;++j)
            if(!near(clip.floats[i*clip.floatTracks+j],pose->floats[j]))return false;
    }
    return true;
}
}
