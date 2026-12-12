#pragma once
#include "TimedPoseReference.h"
namespace ale {
// Research only: compare source tracks with independently obtained,
// bone-indexed, unblended local poses of the SAME clip at exact times.
// No mapping authorization: coincident trajectories, lockTranslation,
// retargeting, blending, or wrong reference provenance can defeat inference.
enum class ReferenceCoverage { FullClip, ObservedWindow };
struct ImplicitMappingReport {
    struct Track {
        std::vector<std::uint16_t> candidates;
        bool prefixMatches=false;
        bool collision=false;
    };
    std::size_t bones=0,samples=0;
    std::vector<Track> tracks;
};
inline std::optional<ImplicitMappingReport> InspectImplicitMapping(
    const SplineClip& clip,const TimedPoseReference& reference,
    double translationTolerance,double rotationTolerance,double scaleTolerance,
    bool independentBoneOrderAsserted,ReferenceCoverage coverage=ReferenceCoverage::FullClip){
    const auto n=reference.times.size(),bones=reference.tracks;
    const PoseComparison zero;
    if(!independentBoneOrderAsserted||
       !zero.within(translationTolerance,rotationTolerance,scaleTolerance,0)||
       !ValidTimedReferenceShape(reference.duration,n,bones,0)||
       n<3||n>32||bones>512||reference.floatTracks||!reference.floats.empty()||
       reference.transforms.size()!=n*bones||clip.duration!=reference.duration||
       (coverage==ReferenceCoverage::FullClip&&
        (reference.times.front()!=0||reference.times.back()!=clip.duration)))return {};
    auto valid=[](const DecodedTransform& p){
        for(double x:p.translation)if(!std::isfinite(x))return false;
        for(double x:p.scale)if(!std::isfinite(x))return false;
        return bool(NormalizeQuaternion(p.rotation));
    };
    for(const auto& p:reference.transforms)if(!valid(p))return {};
    std::vector<DecodedPoseClip::Pose> source;
    source.reserve(n);
    for(std::size_t i=0;i<n;++i){
        const double t=reference.times[i];
        if(!std::isfinite(t)||t<0||t>clip.duration||(i&&t<=reference.times[i-1]))return {};
        auto pose=clip.sample(t);
        if(!pose||pose->transforms.empty()||pose->transforms.size()>512||
           (i&&pose->transforms.size()!=source.front().transforms.size()))return {};
        for(const auto& p:pose->transforms)if(!valid(p))return {};
        source.push_back(std::move(*pose));
    }
    ImplicitMappingReport out;out.bones=bones;out.samples=n;
    out.tracks.resize(source.front().transforms.size());
    std::vector<unsigned> claims(bones);
    // Compare complete sampled trajectories; do not greedily assign a
    // bone to the first matching track or force unmatched tracks to fit.
    for(std::size_t t=0;t<out.tracks.size();++t){
        auto& row=out.tracks[t];
        DecodedPoseClip::Pose one;one.transforms.resize(1);
        for(std::size_t b=0;b<bones;++b){
            bool matches=true;
            for(std::size_t i=0;i<n;++i){
                one.transforms[0]=source[i].transforms[t];
                PoseComparison error;
                if(!AccumulatePoseErrors(error,i,one,
                    std::span<const DecodedTransform>(reference.transforms).subspan(i*bones+b,1),{})||
                   !error.within(translationTolerance,rotationTolerance,scaleTolerance,0)){
                    matches=false;break;
                }
            }
            if(matches){
                row.candidates.push_back(static_cast<std::uint16_t>(b));
                if(t==b)row.prefixMatches=true;
            }
        }
        if(row.candidates.size()==1)++claims[row.candidates.front()];
    }
    for(auto& row:out.tracks)
        if(row.candidates.size()==1)row.collision=claims[row.candidates.front()]>1;
    return out;
}
}
