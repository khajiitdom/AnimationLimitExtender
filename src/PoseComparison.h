#pragma once
#include "SplineClip.h"
#include "InterleavedPose.h"
#include <numbers>
namespace ale {
// Compare the same source animation in spline and independently generated
// interleaved form. Track order and provenance must be established externally.
struct PoseErrorPeak {
    double value=0;
    std::size_t frame=0,track=0;
    void observe(double error,std::size_t f,std::size_t t){
        if(error>value){value=error;frame=f;track=t;}
    }
};
struct PoseComparison {
    std::size_t frames=0,tracks=0,floatTracks=0;
    PoseErrorPeak translation,rotationDegrees,scale,floats;
    bool within(double t,double r,double s,double f)const{
        return std::isfinite(t)&&std::isfinite(r)&&std::isfinite(s)&&std::isfinite(f)&&
            t>=0&&r>=0&&s>=0&&f>=0&&translation.value<=t&&
            rotationDegrees.value<=r&&scale.value<=s&&floats.value<=f;
    }
};
// Same error metric for exact captured samples and interleaved keyframes.
inline bool AccumulatePoseErrors(PoseComparison& result,std::size_t i,
    const DecodedPoseClip::Pose& sampled,std::span<const DecodedTransform> expected,
    std::span<const double> expectedFloats){
    if(sampled.transforms.size()!=expected.size()||sampled.floats.size()!=expectedFloats.size())return false;
    for(std::size_t j=0;j<expected.size();++j){
        const auto& a=sampled.transforms[j];
        const auto& b=expected[j];
        const double t=std::hypot(a.translation[0]-b.translation[0],
            a.translation[1]-b.translation[1],a.translation[2]-b.translation[2]);
        const double s=std::hypot(a.scale[0]-b.scale[0],
            a.scale[1]-b.scale[1],a.scale[2]-b.scale[2]);
        auto qa=NormalizeQuaternion(a.rotation),qb=NormalizeQuaternion(b.rotation);
        if(!std::isfinite(t)||!std::isfinite(s)||!qa||!qb)return false;
        double dot=0;for(unsigned k=0;k<4;++k)dot+=(*qa)[k]*(*qb)[k];
        // q and -q describe the same orientation. Chord distance avoids
        // loss of precision from acos(dot) close to one.
        double chord=0;
        for(unsigned k=0;k<4;++k){
            const double d=(*qa)[k]-(dot<0?-(*qb)[k]:(*qb)[k]);chord+=d*d;
        }
        const double angle=4*std::asin(std::min(1.,std::sqrt(chord)*.5))*
            180/std::numbers::pi_v<double>;
        if(!std::isfinite(angle))return false;
        result.translation.observe(t,i,j);result.scale.observe(s,i,j);
        result.rotationDegrees.observe(angle,i,j);
    }
    for(std::size_t j=0;j<expectedFloats.size();++j){
        const double error=std::abs(sampled.floats[j]-expectedFloats[j]);
        if(!std::isfinite(error))return false;
        result.floats.observe(error,i,j);
    }
    return true;
}
inline std::optional<PoseComparison> CompareSplineToInterleaved(
    const SplineClip& clip,const InterleavedPoseClip& reference){
    if(!std::isfinite(clip.duration)||clip.duration<=0||
       !std::isfinite(reference.duration)||reference.duration<=0||
       std::abs(clip.duration-reference.duration)>1e-5*std::max(1.,clip.duration)||
       clip.frames!=reference.frames||reference.frames<2||reference.frames>1000000||
       !reference.tracks||reference.tracks>4096||reference.floatTracks>4096||
       reference.transforms.size()!=std::uint64_t(reference.frames)*reference.tracks||
       reference.floats.size()!=std::uint64_t(reference.frames)*reference.floatTracks||
       reference.transforms.size()>1000000||reference.floats.size()>1000000)return {};
    PoseComparison result;
    result.frames=reference.frames;result.tracks=reference.tracks;
    result.floatTracks=reference.floatTracks;
    for(std::size_t i=0;i<reference.frames;++i){
        auto sampled=clip.sample(clip.duration*(double(i)/double(reference.frames-1)));
        if(!sampled||sampled->transforms.size()!=reference.tracks||
           sampled->floats.size()!=reference.floatTracks)return {};
        if(!AccumulatePoseErrors(result,i,*sampled,
            std::span<const DecodedTransform>(reference.transforms).subspan(i*reference.tracks,reference.tracks),
            std::span<const double>(reference.floats).subspan(i*reference.floatTracks,reference.floatTracks)))return {};
    }
    return result;
}
}
