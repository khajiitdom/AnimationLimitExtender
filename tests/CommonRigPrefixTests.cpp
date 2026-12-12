#include "CommonRigPrefix.h"
#include "fixtures/ExtendedSkeletonFixture.h"
#include <iostream>
int main(){
    using namespace ale;using S=PrefixCandidateStatus;
    auto fail=[](int n){std::cerr<<"Common rig prefix "<<n<<'\n';return n;};
    auto female=test::ExtendedSkeletonFixture(),male=female;
    // 116/126 observed dimensions, synthetic extra bones and transforms.
    for(unsigned i=0;i<10;++i){
        male.boneNames.push_back("Extra"+std::to_string(i));
        male.parents.push_back(0);male.lockTranslation.push_back(false);
        male.reference.emplace_back();
    }
    auto common=InspectCommonRigPrefix(female,male);
    if(!common.valid||common.bones!=116||common.floatSlots!=8||
       !common.referenceCompared||common.referenceErrors.translation.value!=0||
       InspectCommonRigPrefix(male,female).bones!=116)return fail(1);
    PreparedSplinePlayback asset;asset.binding.skeletonName=female.name;
    asset.binding.transforms=97;asset.binding.floats=4;asset.binding.floatMap={4,5,6,7};
    auto run=[&](){return InspectPrefixCandidate(asset,female,male);};
    if(run().status!=S::UnnamedHypothesis)return fail(2);
    for(unsigned tracks:{99u,107u,116u}){
        asset.binding.transforms=tracks;
        if(run().status!=S::UnnamedHypothesis)return fail(3);
    }
    asset.binding.transforms=242;
    if(run().status!=S::OutsideCommonPrefix)return fail(4);
    asset.binding.transforms=97;asset.annotations.tracks.resize(97);
    asset.annotations.tracks[0].name=female.boneNames[0];
    if(run().status!=S::PartiallyNamedHypothesis)return fail(5);
    asset.annotations.tracks[96].name=female.boneNames[95];
    if(run().status!=S::ConflictingNames)return fail(6);
    for(unsigned i=0;i<97;++i)asset.annotations.tracks[i].name=female.boneNames[i];
    if(run().status!=S::FullyNamedCandidate)return fail(7);
    male.reference[5].translation[0]+=1;male.lockTranslation[6]=true;
    auto differences=run();
    if(differences.status!=S::FullyNamedCandidate||differences.lockMismatches!=1||
       differences.referenceErrors.translation.value!=1||
       differences.referenceErrors.translation.track!=5)return fail(8);
    male.parents[96]=0;
    if(run().status!=S::OutsideCommonPrefix||InspectCommonRigPrefix(female,male).bones!=96)return fail(9);
    male.parents[96]=female.parents[96];
    std::swap(male.floatNames[6],male.floatNames[7]);
    if(run().status!=S::OutsideCommonPrefix)return fail(10);
    std::swap(male.floatNames[6],male.floatNames[7]);
    asset.binding.floatMap={4,4,6,7};
    if(run().status!=S::Invalid)return fail(11);
    asset.binding.floatMap={4,5,6,7};asset.binding.transformMap={0};
    if(run().status!=S::ExplicitMapPresent)return fail(12);
    asset.binding.transformMap.clear();male.boneNames[125]=male.boneNames[0];
    if(run().status!=S::Invalid)return fail(13);
    std::cout<<"PASS common rig prefix diagnostics, partial names, 242-track rejection and reference differences; no mapping authorization\n";
    return 0;
}
