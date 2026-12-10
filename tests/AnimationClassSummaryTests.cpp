#include "AnimationClassSummary.h"
int main(){
    ale::PackView view;
    view.objects={{0,"hkaSplineCompressedAnimation"},{32,"hkaAnimationBinding"},
        {64,"hkaDefaultAnimatedReferenceFrame"},{96,"hkaInterleavedUncompressedAnimation"},
        {128,"hkaAnimationBinding"},{160,"hkRootLevelContainer"}};
    if(ale::SummarizeAnimationClasses(view).spline)return 1;
    view.fixups=true;
    auto s=ale::SummarizeAnimationClasses(view);
    if(s.spline!=1||s.interleaved!=1||s.binding!=2||s.referenceFrame!=1)return 2;
    return 0;
}
