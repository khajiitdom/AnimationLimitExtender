#include "PoseMapping.h"
#include <array>
int main(){
    using ale::ResolvePoseMapping;
    if(ResolvePoseMapping(97,97,{},false))return 1;
    auto identity=ResolvePoseMapping(97,97,{},true);
    if(!identity||identity->size()!=97)return 2;
    for(std::size_t i=0;i<97;++i)if((*identity)[i]!=i)return 3;
    if(ResolvePoseMapping(97,156,{},true))return 4;
    std::array<std::uint16_t,3> explicitMap{4,0,2};
    auto explicitResult=ResolvePoseMapping(3,5,explicitMap,false);
    if(!explicitResult||(*explicitResult)[0]!=4||(*explicitResult)[1]!=0||(*explicitResult)[2]!=2)return 5;
    explicitMap[2]=4;if(ResolvePoseMapping(3,5,explicitMap,false))return 6;
    explicitMap[2]=5;if(ResolvePoseMapping(3,5,explicitMap,false))return 7;
    if(ResolvePoseMapping(2,5,explicitMap,false))return 8;
    if(ResolvePoseMapping(0,0,{},true))return 9;
    return 0;
}
