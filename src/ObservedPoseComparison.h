#pragma once
#include "PoseComparison.h"
#include <array>

namespace ale {
// Numeric copy of an already sampled hkQsTransform: translation xyzw,
// rotation xyzw, scale xyzw. Padding lanes 3 and 11 are not pose values.
// No native pointers, engine methods, or ownership in this helper.
using SampledTransformLanes=std::array<float,12>;
// Exploratory stage 176 classification, not certified Havok tolerances.
inline bool WithinObservedPoseTolerance(const PoseComparison& p){
    return p.frames>0&&p.tracks>0&&p.within(.01,.1,.001,.001);
}
class ObservedPoseComparison {
    PoseComparison result_;
    std::vector<double> times_;
    bool failed_=false;
public:
    bool observe(const SplineClip& clip,double time,
        std::span<const SampledTransformLanes> transforms,
        std::span<const float> floats){
        if(failed_||times_.size()>=64||transforms.empty()||
           transforms.size()>4096||floats.size()>4096||
           (!times_.empty()&&(result_.tracks!=transforms.size()||
                              result_.floatTracks!=floats.size()))){
            failed_=true;return false;
        }
        auto actual=clip.sample(time);
        if(!actual){failed_=true;return false;}
        std::vector<DecodedTransform> expected;
        expected.reserve(transforms.size());
        for(const auto& lanes:transforms){
            DecodedTransform t;
            for(unsigned j=0;j<3;++j){t.translation[j]=lanes[j];t.scale[j]=lanes[8+j];}
            for(unsigned j=0;j<4;++j)t.rotation[j]=lanes[4+j];
            expected.push_back(t);
        }
        std::vector<double> expectedFloats(floats.begin(),floats.end());
        auto next=result_;
        if(!AccumulatePoseErrors(next,times_.size(),*actual,expected,expectedFloats)){
            failed_=true;return false;
        }
        times_.push_back(time);
        next.frames=times_.size();next.tracks=transforms.size();next.floatTracks=floats.size();
        result_=next;return true;
    }
    bool complete(std::size_t expected)const noexcept{
        return !failed_&&expected>0&&times_.size()==expected;
    }
    const PoseComparison& result()const noexcept{return result_;}
    const std::vector<double>& times()const noexcept{return times_;}
};
}
