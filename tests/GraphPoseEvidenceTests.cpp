#include "GraphPoseEvidence.h"
#include "fixtures/ExtendedSkeletonFixture.h"
#include <iostream>
#include <limits>
int main(){
    using namespace ale;using S=GraphPoseStatus;
    auto fail=[](int n){std::cerr<<"Graph pose evidence "<<n<<'\n';return n;};
    const auto target=test::ExtendedSkeletonFixture();
    std::vector<GraphPoseLanes> first(116);
    for(std::size_t i=0;i<first.size();++i){
        first[i]={float(i),0,0,0,0,0,0,1,1,1,1,0};
    }
    first[115][0]+=2;first[7][4]=1;first[7][7]=0;
    auto second=first;
    // Padding is not a semantic channel; it may differ or be nonfinite.
    second[0][3]=std::numeric_limits<float>::quiet_NaN();
    second[0][11]=1;
    auto run=[&](bool stable=true){return InspectGraphPose(target,first,second,stable);};
    auto good=run();
    if(good.status!=S::Observed||good.bones.size()!=116||good.changedBones!=2||
       good.bones[115].translation[0]!=117||good.referenceErrors.translation.track!=115||
       good.referenceErrors.translation.value!=2||good.referenceErrors.rotationDegrees.track!=7)return fail(1);
    if(run(false).status!=S::Unstable||!run(false).bones.empty())return fail(2);
    second[115][0]+=1;
    if(run().status!=S::Unstable||!run().bones.empty())return fail(3);
    second=first;second.pop_back();
    if(run().status!=S::CountMismatch)return fail(4);
    first[5][8]=std::numeric_limits<float>::infinity();second=first;
    if(run().status!=S::InvalidValues||!run().bones.empty())return fail(5);
    first[5][8]=1;first[5][7]=0;second=first;
    if(run().status!=S::InvalidValues)return fail(6);
    first[5][7]=1;second=first;
    auto duplicate=target;duplicate.boneNames[1]=duplicate.boneNames[0];
    if(InspectGraphPose(duplicate,first,second,true).status!=S::InvalidTarget)return fail(7);
    std::cout<<"PASS copied graph pose shape, stability, numeric lanes, per-bone reference deltas; no clip mapping inferred\n";
    return 0;
}
