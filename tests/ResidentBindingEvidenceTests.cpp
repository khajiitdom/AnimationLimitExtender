#include "ResidentBindingEvidence.h"
#include "fixtures/ExtendedSkeletonFixture.h"
#include <iostream>
int main(){
    using namespace ale;
    using E=ResidentBindingEvidence;
    auto fail=[](int n){std::cerr<<"Resident binding evidence "<<n<<'\n';return n;};
    const auto target=test::ExtendedSkeletonFixture();
    SplinePoseBinding binding;
    binding.skeletonName=target.name;binding.transforms=99;
    binding.floats=4;binding.floatMap={4,5,6,7};
    auto observed=binding;
    if(InspectResidentBinding(binding,observed,target,false)!=E::UnverifiedIdentity||
       InspectResidentBinding(binding,observed,target,true)!=E::OmittedTransformMap)return fail(1);
    // Both observed v0.10.52 shapes remain unresolved without an explicit map.
    binding.transforms=242;binding.floats=0;binding.floatMap.clear();observed=binding;
    if(InspectResidentBinding(binding,observed,target,true)!=E::OmittedTransformMap)return fail(2);
    binding.transforms=116;observed=binding;
    if(InspectResidentBinding(binding,observed,target,true)!=E::OmittedTransformMap)return fail(3);
    binding.transforms=2;binding.transformMap={0,115};binding.floats=1;binding.floatMap={7};
    observed=binding;
    if(InspectResidentBinding(binding,observed,target,true)!=E::ExplicitMapCandidate)return fail(4);
    observed.transformMap[1]=96;
    if(InspectResidentBinding(binding,observed,target,true)!=E::MetadataMismatch)return fail(5);
    observed=binding;auto invalid=target;invalid.name="Other";
    if(InspectResidentBinding(binding,observed,invalid,true)!=E::InvalidTarget)return fail(6);
    binding.transformMap={0,116};observed=binding;
    if(InspectResidentBinding(binding,observed,target,true)!=E::InvalidMap)return fail(7);
    binding.transformMap={0,0};observed=binding;
    if(InspectResidentBinding(binding,observed,target,true)!=E::InvalidMap)return fail(8);
    binding.transformMap={0,115};binding.floatMap={8};observed=binding;
    if(InspectResidentBinding(binding,observed,target,true)!=E::InvalidMap)return fail(9);
    binding.floats=2;binding.floatMap={7,7};observed=binding;
    if(InspectResidentBinding(binding,observed,target,true)!=E::InvalidMap)return fail(10);
    binding.floats=0;binding.floatMap.clear();binding.blend=1;observed=binding;
    if(InspectResidentBinding(binding,observed,target,true)!=E::InvalidMap)return fail(11);
    std::cout<<"PASS resident binding evidence: no implicit order inference, metadata and target checks\n";
    return 0;
}
