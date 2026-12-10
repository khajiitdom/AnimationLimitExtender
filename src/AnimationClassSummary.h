#pragma once
#include "PackfileView.h"
namespace ale {
struct AnimationClassSummary {
    std::size_t spline=0,interleaved=0,binding=0,referenceFrame=0;
};
inline AnimationClassSummary SummarizeAnimationClasses(const PackView& parsed){
    AnimationClassSummary out;
    if(!parsed.fixups)return out;
    for(const auto& object:parsed.objects){
        if(object.name=="hkaSplineCompressedAnimation")++out.spline;
        else if(object.name=="hkaInterleavedUncompressedAnimation")++out.interleaved;
        else if(object.name=="hkaAnimationBinding")++out.binding;
        else if(object.name=="hkaDefaultAnimatedReferenceFrame")++out.referenceFrame;
    }
    return out;
}
}
