#pragma once
#include "ScalarSpline.h"
#include <array>
namespace ale {
// Portable decoded animation representation; not a Havok binary decoder.
struct DecodedCurve {
    std::vector<double> knots, controls;
    std::size_t degree=0;
    std::optional<double> sample(double time)const {
        return EvaluateScalarSpline(knots,controls,degree,time);
    }
};
using Vec3=std::array<double,3>;
using Quaternion=std::array<double,4>; // x,y,z,w
struct DecodedTransform {
    Vec3 translation{0,0,0};
    Quaternion rotation{0,0,0,1};
    Vec3 scale{1,1,1};
};
inline std::optional<Quaternion> NormalizeQuaternion(Quaternion q){
    double max=0;
    for(double v:q){if(!std::isfinite(v))return {};max=std::max(max,std::abs(v));}
    if(max==0)return {};
    double norm=0;
    for(double& v:q){v/=max;norm+=v*v;}
    norm=std::sqrt(norm);
    for(double& v:q)v/=norm;
    return q;
}
struct DecodedTransformTrack {
    // Missing curves use the supplied reference pose, not an assumed
    // identity. Rotation curves must be supplied as a complete group.
    std::array<std::optional<DecodedCurve>,3> translation,scale;
    std::array<std::optional<DecodedCurve>,4> rotation;
    DecodedTransform reference;
    std::optional<DecodedTransform> sample(double time)const {
        if(!std::isfinite(time))return {};
        DecodedTransform out=reference;
        auto sampleGroup=[&](const auto& curves,auto& values){
            for(std::size_t i=0;i<curves.size();++i){
                if(curves[i]){
                    auto v=curves[i]->sample(time);
                    if(!v)return false;
                    values[i]=*v;
                }
                if(!std::isfinite(values[i]))return false;
            }
            return true;
        };
        const auto count=std::count_if(rotation.begin(),rotation.end(),
            [](const auto& c){return c.has_value();});
        if(count!=0&&count!=4)return {};
        if(!sampleGroup(translation,out.translation)||!sampleGroup(scale,out.scale)||
           !sampleGroup(rotation,out.rotation))return {};
        auto q=NormalizeQuaternion(out.rotation);
        if(!q)return {};
        out.rotation=*q;
        return out;
    }
};
struct DecodedPoseClip {
    double duration=0;
    std::vector<DecodedTransformTrack> tracks;
    std::vector<DecodedCurve> floats;
    struct Pose {std::vector<DecodedTransform> transforms;std::vector<double> floats;};
    std::optional<Pose> sample(double time)const {
        if(!std::isfinite(duration)||duration<=0||!std::isfinite(time)||
           time<0||time>duration||tracks.empty()||tracks.size()>4096||floats.size()>4096)return {};
        Pose out;
        out.transforms.reserve(tracks.size());out.floats.reserve(floats.size());
        for(const auto& t:tracks){auto p=t.sample(time);if(!p)return {};out.transforms.push_back(*p);}
        for(const auto& c:floats){auto v=c.sample(time);if(!v)return {};out.floats.push_back(*v);}
        return out;
    }
};
}
