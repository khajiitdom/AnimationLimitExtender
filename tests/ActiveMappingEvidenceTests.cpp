#include "ActiveMappingEvidence.h"
#include <iostream>
int main(){
    using namespace ale;using S=ActiveMappingStatus;
    auto fail=[](int n){std::cerr<<"Active mapping observation "<<n<<'\n';return n;};
    ActiveMappingObservation a;
    a.slot.skeletonName="SyntheticRoot";a.slot.transforms=99;
    a.slot.floats=4;a.slot.floatMap={4,5,6,7};a.control=a.slot;
    a.transformWeights=99;a.floatWeights=4;
    a.clipUsesControlBinding=a.sameSlotBinding=a.sameAnimation=true;
    if(InspectActiveMapping(a)!=S::Unverified)return fail(1);
    a.stableIdentity=true;
    if(InspectActiveMapping(a)!=S::OmittedMap)return fail(2);
    a.mapperPresent=true;
    if(InspectActiveMapping(a)!=S::MapperPresent)return fail(3);
    a.mapperPresent=false;a.sameSlotBinding=false;
    if(InspectActiveMapping(a)!=S::DivergentBinding)return fail(4);
    a.sameSlotBinding=true;a.clipUsesControlBinding=false;
    if(InspectActiveMapping(a)!=S::DivergentBinding)return fail(5);
    a.clipUsesControlBinding=true;
    for(unsigned i=0;i<99;++i)a.control.transformMap.push_back(static_cast<std::uint16_t>(i));
    if(InspectActiveMapping(a)!=S::DivergentBinding)return fail(6);
    a.slot=a.control;
    if(InspectActiveMapping(a)!=S::ExplicitMap)return fail(7);
    a.control.transformMap[98]=65535;
    if(InspectActiveMapping(a)!=S::UnsupportedShape)return fail(8);
    a.control=a.slot;a.transformWeights=98;
    if(InspectActiveMapping(a)!=S::UnsupportedShape)return fail(9);
    a.transformWeights=99;a.control.floatMap={4,4,6,7};
    if(InspectActiveMapping(a)!=S::UnsupportedShape)return fail(10);
    a.control=a.slot;a.control.blend=1;
    if(InspectActiveMapping(a)!=S::UnsupportedShape)return fail(11);
    a.control=a.slot;a.slot.transformMap.clear();a.control.transformMap.clear();
    a.control.transforms=a.slot.transforms=242;a.transformWeights=242;
    if(InspectActiveMapping(a)!=S::OmittedMap)return fail(12);
    std::cout<<"PASS active mapping metadata classifications; no effective bone map inferred\n";
    return 0;
}
