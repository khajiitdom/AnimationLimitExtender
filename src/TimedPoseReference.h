#pragma once
#include "PoseComparison.h"
#include <istream>
#include <string>
#include <string_view>

namespace ale {
// External exact-time reference samples, in source track order. The format
// deliberately contains no native pointers and does not certify provenance.
// Frames need not be evenly spaced or align to compressed keyframes.
struct TimedPoseReference {
    double duration=0;
    std::size_t tracks=0,floatTracks=0;
    std::vector<double> times;
    std::vector<DecodedTransform> transforms;
    std::vector<double> floats;
};
inline bool ValidTimedReferenceShape(double duration,std::size_t count,
    std::size_t tracks,std::size_t floats){
    return std::isfinite(duration)&&duration>0&&count>=2&&count<=1000000&&
        tracks>0&&tracks<=4096&&floats<=4096&&
        count<=1000000/tracks&&(!floats||count<=1000000/floats);
}
inline std::optional<TimedPoseReference> ReadTimedPoseReference(std::istream& in,
    std::string_view expectedHeader="ALE_POSE_REFERENCE_V1"){
    TimedPoseReference r;
    std::string version;std::size_t count=0;
    if(!(in>>version>>r.duration>>count>>r.tracks>>r.floatTracks)||
       version!=expectedHeader||
       !ValidTimedReferenceShape(r.duration,count,r.tracks,r.floatTracks))return {};
    r.times.reserve(count);r.transforms.reserve(count*r.tracks);
    r.floats.reserve(count*r.floatTracks);
    auto read=[&](double& value){return bool(in>>value)&&std::isfinite(value);};
    for(std::size_t i=0;i<count;++i){
        double t=0;
        if(!read(t)||t<0||t>r.duration||(!r.times.empty()&&t<=r.times.back()))return {};
        r.times.push_back(t);
        for(std::size_t j=0;j<r.tracks;++j){
            DecodedTransform v;
            for(auto& x:v.translation)if(!read(x))return {};
            for(auto& x:v.rotation)if(!read(x))return {};
            for(auto& x:v.scale)if(!read(x))return {};
            if(!NormalizeQuaternion(v.rotation))return {};
            r.transforms.push_back(v);
        }
        for(std::size_t j=0;j<r.floatTracks;++j){
            double v;if(!read(v))return {};r.floats.push_back(v);
        }
    }
    in>>std::ws;
    if(!in.eof()||in.bad()||r.times.front()!=0||r.times.back()!=r.duration)return {};
    return r;
}
inline std::optional<PoseComparison> CompareSplineToTimedReference(
    const SplineClip& clip,const TimedPoseReference& r){
    const auto n=r.times.size();
    if(!ValidTimedReferenceShape(r.duration,n,r.tracks,r.floatTracks)||
       clip.duration!=r.duration||r.times.front()!=0||r.times.back()!=r.duration||
       r.transforms.size()!=n*r.tracks||r.floats.size()!=n*r.floatTracks)return {};
    PoseComparison result;result.frames=n;result.tracks=r.tracks;result.floatTracks=r.floatTracks;
    for(std::size_t i=0;i<n;++i){
        const auto t=r.times[i];
        if(!std::isfinite(t)||t<0||t>r.duration||(i&&t<=r.times[i-1]))return {};
        auto pose=clip.sample(t);
        if(!pose||!AccumulatePoseErrors(result,i,*pose,
            std::span<const DecodedTransform>(r.transforms).subspan(i*r.tracks,r.tracks),
            std::span<const double>(r.floats).subspan(i*r.floatTracks,r.floatTracks)))return {};
    }
    return result;
}
}
