#include "PackfileView.h"
int main(){
    std::vector<unsigned char> b(128,0);
    const unsigned char magic[]{0x57,0xe0,0xe0,0x57,0x10,0xc0,0xc0,0x10};
    std::copy(std::begin(magic),std::end(magic),b.begin());
    b[12]=8;b[16]=8;b[17]=1;b[20]=1;
    b[84]=112;
    for(int i=88;i<=108;i+=4)b[i]=16;
    auto p=ale::InspectPack(b,true);
    if(!p.tables||!p.fixups||p.extent!=128)return 1;
    b[108]=8;
    if(ale::InspectPack(b,true).tables)return 2;
    b[108]=16;b.resize(127);
    if(ale::InspectPack(b,true).fixups)return 3;
    // Isolated valid relocation and rejection of duplicate pointer sources.
    std::vector<unsigned char> raw(128,0);
    ale::PackView v;
    v.fixups=true;v.extent=128;
    v.sections.push_back({"__data__",64,64,64,64,64,64,64});
    v.pointers.push_back({64,80});
    auto relocated=ale::RelocatePack(raw,v);
    if(!relocated.relocated||relocated.linked)return 4;
    std::uintptr_t ptr=0;
    std::memcpy(&ptr,relocated.bytes.data()+64,8);
    if(ptr!=reinterpret_cast<std::uintptr_t>(relocated.bytes.data()+80))return 5;
    v.pointers.push_back({64,88});
    if(ale::RelocatePack(raw,v).relocated)return 6;
    v.pointers.pop_back();raw[64]=1;
    if(ale::RelocatePack(raw,v).relocated)return 7;
    return 0;
}
