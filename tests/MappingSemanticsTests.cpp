#include "ActiveMappingEvidence.h"
#include "fixtures/ExtendedSkeletonFixture.h"
#include <iostream>
int main(){
    using namespace ale;using I=MappingMetadataIssue;using S=MappingShape;
    auto fail=[](int n){std::cerr<<"Mapping semantics "<<n<<'\n';return n;};
    auto rig=test::ExtendedSkeletonFixture();
    SplinePoseBinding b;b.skeletonName=rig.name;
    auto shape=[&](){return DescribeMappingShape(b,rig).shape;};
    for(auto count:{97u,99u,107u}){
        b.transforms=count;
        if(shape()!=S::OmittedPartial||
           ResolvePoseMapping(count,rig.reference.size(),{},true))return fail(1);
    }
    b.transforms=116;
    if(shape()!=S::OmittedEqual||ResolvePoseMapping(116,116,{},false))return fail(2);
    b.transforms=242;
    if(shape()!=S::OmittedOversized)return fail(3);
    // Synthetic nonsequential indices representative of observed
    // 18/19-track explicit maps. No game asset or raw log required.
    b.transformMap={8,9,10,51,52,11,49,50,12,45,39,47,42,46,40,43,44,41};
    b.transforms=b.transformMap.size();
    if(shape()!=S::ExplicitNonPrefix||
       !ResolvePoseMapping(b.transforms,116,b.transformMap,false))return fail(4);
    b.transformMap.insert(b.transformMap.begin(),0);++b.transforms;
    if(shape()!=S::ExplicitNonPrefix)return fail(5);
    b.transformMap.back()=116;
    if(shape()!=S::ExplicitOutsideTarget)return fail(6);
    b.transformMap.back()=65535;
    if(InspectMappingMetadata(b)!=I::TransformIndex)return fail(7);
    b.transformMap.back()=8;
    if(InspectMappingMetadata(b)!=I::DuplicateTransform)return fail(8);
    b.transformMap.pop_back();
    if(InspectMappingMetadata(b)!=I::TransformMapCount)return fail(9);
    b.transformMap={0,1};b.transforms=2;
    if(shape()!=S::ExplicitIdentityPrefix)return fail(10);
    b.floats=2;b.floatMap={4,7};
    if(shape()!=S::ExplicitIdentityPrefix)return fail(11);
    b.floatMap={4,8};
    if(shape()!=S::FloatOutsideTarget)return fail(12);
    b.floatMap={4,4};
    if(InspectMappingMetadata(b)!=I::DuplicateFloat)return fail(13);
    b.floatMap={4};
    if(InspectMappingMetadata(b)!=I::FloatMapCount)return fail(14);
    b.floatMap={4,65535};
    if(InspectMappingMetadata(b)!=I::FloatIndex)return fail(15);
    b.floatMap={4,7};b.skeletonName="OtherRig";
    if(shape()!=S::SkeletonNameMismatch)return fail(16);
    b.skeletonName=rig.name;
    ActiveMappingObservation a;a.slot=b;a.control=b;a.stableIdentity=true;
    a.clipUsesControlBinding=a.sameSlotBinding=a.sameAnimation=true;
    a.transformWeights=2;a.floatWeights=2;
    a.control.blend=1;
    auto details=DescribeActiveMapping(a);
    if(details.status!=ActiveMappingStatus::UnsupportedShape||
       details.slotIssue!=I::None||details.controlIssue!=I::BlendUnsupported)return fail(17);
    a.control=a.slot;a.floatWeights=1;
    details=DescribeActiveMapping(a);
    if(!details.floatWeightMismatch||details.transformWeightMismatch||
       details.controlIssue!=I::None||details.status!=ActiveMappingStatus::UnsupportedShape)return fail(18);
    a.stableIdentity=false;details=DescribeActiveMapping(a);
    if(details.status!=ActiveMappingStatus::Unverified||details.floatWeightMismatch)return fail(19);
    std::cout<<"PASS explicit and omitted map shape classification, bounds, malformed metadata and active reason details; no effective mapping inferred\n";
    return 0;
}
