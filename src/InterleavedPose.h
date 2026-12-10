#pragma once
#include "DecodedPose.h"
namespace ale {
// Frame-major portable pose data, already decoded. No serialized HKX
// layout or native engine object is assumed.
struct InterleavedPoseClip {
    double duration=0;
    std::size_t frames=0,tracks=0,floatTracks=0;
    std::vector<DecodedTransform> transforms;
    std::vector<double> floats;
    std::optional<DecodedPoseClip::Pose> sample(double time)const {
        if(!std::isfinite(duration)||duration<=0||!std::isfinite(time)||
           time<0||time>duration||frames<2||frames>1000000||
           !tracks||tracks>4096||floatTracks>4096||
           transforms.size()/tracks!=frames||transforms.size()%tracks||
           (floatTracks?(floats.size()/floatTracks!=frames||floats.size()%floatTracks):!floats.empty()))
            return {};
        const double position=(time/duration)*double(frames-1);
        const auto lo=std::min(static_cast<std::size_t>(position),frames-1);
        const auto hi=std::min(lo+1,frames-1);
        const double t=position-double(lo);
        DecodedPoseClip::Pose out;
        out.transforms.reserve(tracks);out.floats.reserve(floatTracks);
        for(std::size_t i=0;i<tracks;++i){
            const auto& a=transforms[lo*tracks+i];
            const auto& b=transforms[hi*tracks+i];
            DecodedTransform value;
            for(std::size_t j=0;j<3;++j){
                if(!std::isfinite(a.translation[j])||!std::isfinite(b.translation[j])||
                   !std::isfinite(a.scale[j])||!std::isfinite(b.scale[j]))return {};
                value.translation[j]=std::lerp(a.translation[j],b.translation[j],t);
                value.scale[j]=std::lerp(a.scale[j],b.scale[j],t);
                if(!std::isfinite(value.translation[j])||!std::isfinite(value.scale[j]))return {};
            }
            auto qa=NormalizeQuaternion(a.rotation),qb=NormalizeQuaternion(b.rotation);
            if(!qa||!qb)return {};
            double dot=0;
            for(std::size_t j=0;j<4;++j)dot+=(*qa)[j]*(*qb)[j];
            if(dot<0){for(auto& v:*qb)v=-v;dot=-dot;}
            dot=std::clamp(dot,0.0,1.0);
            Quaternion q{};
            if(dot>.9995){
                for(std::size_t j=0;j<4;++j)q[j]=std::lerp((*qa)[j],(*qb)[j],t);
            }else{
                const double angle=std::acos(dot),denom=std::sin(angle);
                const double wa=std::sin((1-t)*angle)/denom,wb=std::sin(t*angle)/denom;
                for(std::size_t j=0;j<4;++j)q[j]=wa*(*qa)[j]+wb*(*qb)[j];
            }
            auto normalized=NormalizeQuaternion(q);
            if(!normalized)return {};
            value.rotation=*normalized;out.transforms.push_back(value);
        }
        for(std::size_t i=0;i<floatTracks;++i){
            const auto a=floats[lo*floatTracks+i],b=floats[hi*floatTracks+i];
            if(!std::isfinite(a)||!std::isfinite(b))return {};
            const auto v=std::lerp(a,b,t);
            if(!std::isfinite(v))return {};
            out.floats.push_back(v);
        }
        return out;
    }
};
}
