#include "CooperativeCandidates.h"
#include <iostream>
#include <limits>
int main(){
    ale::CooperativeCandidates store;
    const auto a=store.record(ALE_OAR_BINDING_V1,"DefaultFemale",13,"a.hkx",5);
    const auto b=store.record(ALE_INJECTOR_BINDING_V1,"DefaultFemale",13,"a.hkx",5);
    const auto c=store.record(ALE_INJECTOR_MOTION_V1,"DefaultFemale",13,"a.hkx",5);
    const auto d=store.record(ALE_OAR_BINDING_V1,"DefaultMale",11,"a.hkx",5);
    if(a!=65536||b!=65537||c!=65538||d!=65539||
       store.record(ALE_OAR_BINDING_V1,"DefaultFemale",13,"a.hkx",5)!=a)return 1;
    ALECandidateInfoV1 info{};
    if(store.copy(a,&info,nullptr,0,nullptr,0)!=ALE_CANDIDATE_SMALL_V1||
       info.kind!=ALE_OAR_BINDING_V1||info.projectBytes!=14||info.nameBytes!=6)return 2;
    char project[32]="untouched",name[32]="untouched";
    if(store.copy(b,&info,project,32,name,1)!=ALE_CANDIDATE_SMALL_V1||
       std::string_view(project)!="untouched"||std::string_view(name)!="untouched")return 3;
    if(store.copy(c,&info,project,32,name,32)!=ALE_CANDIDATE_OK_V1||
       info.kind!=ALE_INJECTOR_MOTION_V1||std::string_view(project)!="DefaultFemale"||
       std::string_view(name)!="a.hkx")return 4;
    if(store.record(0,"p",1,"a",1)||store.record(4,"p",1,"a",1)||
       store.record(1,"p",1,"x\0y",3)||store.record(1,nullptr,1,"a",1)||
       store.copy(65535,&info,nullptr,0,nullptr,0)!=ALE_CANDIDATE_UNKNOWN_V1||
       store.copy(1065536,&info,nullptr,0,nullptr,0)!=ALE_CANDIDATE_UNKNOWN_V1)return 5;
    std::string owned="temporary.hkx";
    const auto e=store.record(1,"p",1,owned.data(),static_cast<std::uint32_t>(owned.size()));
    owned.clear();
    if(store.copy(e,&info,project,32,name,32)!=ALE_CANDIDATE_OK_V1||
       std::string_view(name)!="temporary.hkx")return 6;
    std::cout<<"PASS cooperative candidate API: distinct producer namespaces, deduplication, owned strings and bounded copy; not native playback\n";
}
