#pragma once
#include "DecodedPose.h"
#include <span>
namespace ale {
// Portable decoded reference-frame samples: xyz translation and yaw.
// This representation does not assume a particular serialized HKX layout.
struct ReferenceFrameSample {Vec3 translation;double yaw;};
struct ReferenceFrameTrack {
    double duration=0;
    std::vector<ReferenceFrameSample> samples;
    std::optional<ReferenceFrameSample> sample(double time)const{
        if(!std::isfinite(duration)||duration<=0||!std::isfinite(time)||
           time<0||time>duration||samples.size()<2||samples.size()>1000000)return {};
        const double frame=(time/duration)*double(samples.size()-1);
        const auto lo=static_cast<std::size_t>(frame);
        const auto hi=std::min(lo+1,samples.size()-1);
        const double u=frame-double(lo);
        ReferenceFrameSample out{};
        for(unsigned j=0;j<3;++j){
            const auto a=samples[lo].translation[j],b=samples[hi].translation[j];
            if(!std::isfinite(a)||!std::isfinite(b))return {};
            out.translation[j]=std::lerp(a,b,u);
        }
        if(!std::isfinite(samples[lo].yaw)||!std::isfinite(samples[hi].yaw))return {};
        out.yaw=std::lerp(samples[lo].yaw,samples[hi].yaw,u);
        if(!std::isfinite(out.yaw))return {};
        return out;
    }
};
// Import a decoded scalar array of xyzw reference-frame values. Yaw is
// preserved unwrapped; axis conversion requires explicit format evidence.
inline std::optional<ReferenceFrameTrack> ImportReferenceFrameSamples(
    std::span<const float> values,double duration){
    if(!std::isfinite(duration)||duration<=0||values.size()%4||
       values.size()/4<2||values.size()/4>1000000)return {};
    ReferenceFrameTrack out;out.duration=duration;
    out.samples.reserve(values.size()/4);
    for(std::size_t i=0;i<values.size();i+=4){
        for(unsigned j=0;j<4;++j)if(!std::isfinite(values[i+j]))return {};
        out.samples.push_back({{values[i],values[i+1],values[i+2]},values[i+3]});
    }
    return out;
}
}
