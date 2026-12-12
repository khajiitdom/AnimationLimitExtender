#include "RigResourceEvidence.h"
#include <iostream>
int main(){
    using namespace ale;
    auto fail=[](int n){std::cerr<<"Rig resource evidence "<<n<<'\n';return n;};
    auto fixed=RigResourceCandidates("");
    if(fixed.size()!=2||RigResourceCandidates("Character Assets/Skeleton.hkx")!=fixed)return fail(1);
    auto declared=RigResourceCandidates("Data/Meshes/Actors/Character/Rigs/Custom.hkx");
    if(declared.size()!=3||declared.front()!="meshes\\actors\\character\\rigs\\custom.hkx")return fail(2);
    for(auto bad:{"../escape.hkx","C:/rig.hkx","/rig.hkx","meshes/other/rig.hkx","rig.nif","rig//x.hkx","rig/./x.hkx","rig/.. /x.hkx","rig:stream.hkx"})
        if(RigResourceCandidates(bad)!=fixed)return fail(3);
    unsigned reads=0;
    auto missing=ReadSkeletonResource([&](auto&){++reads;return false;});
    if(missing.collection.complete()||missing.reason!="header-open-or-read"||reads!=1)return fail(4);
    auto badMagic=ReadSkeletonResource([](auto&){return true;});
    if(badMagic.reason!="unsupported-magic")return fail(5);
    constexpr unsigned char magic[]={0x57,0xe0,0xe0,0x57,0x10,0xc0,0xc0,0x10};
    reads=0;
    auto partial=ReadSkeletonResource([&](auto& b){
        ++reads;
        if(b.size()!=64)return false;
        std::copy(std::begin(magic),std::end(magic),b.begin());b[20]=1;return true;
    });
    if(partial.reason!="section-prefix-read"||reads!=2)return fail(6);
    auto malformed=ReadSkeletonResource([&](auto& b){
        std::copy(std::begin(magic),std::end(magic),b.begin());b[20]=1;return true;
    });
    if(malformed.reason!="layout:unsupported header/layout")return fail(7);
    std::cout<<"PASS graph rig candidate normalization and resource read diagnostics\n";
    return 0;
}
