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
    raw[64]=0;
    v.objects.push_back({64,"hkRootLevelContainer"});
    auto root=ale::RelocatePack(raw,v);
    if(!root.relocated||root.finishOverlaps.size()!=1)return 8;
    v.objects[0].name="hkaAnimationContainer";
    if(!ale::RelocatePack(raw,v).relocated)return 9;
    v.objects[0].name="hkaAnimationBinding";
    auto conflict=ale::RelocatePack(raw,v);
    if(conflict.relocated||conflict.finishOverlaps.size()!=1)return 10;
    v.objects[0].name="hkaSplineCompressedAnimation";
    if(ale::RelocatePack(raw,v).relocated)return 11;
    // Full synthetic binding/animation graph, no vtables or engine objects.
    std::vector<unsigned char> graph(256,0);
    ale::PackView g;
    g.fixups=true;g.extent=256;
    g.sections.push_back({"__data__",64,192,192,192,192,192,192});
    g.objects={{64,"hkaAnimationBinding"},{144,"hkaSplineCompressedAnimation"}};
    g.pointers={{88,144}};
    const float duration=1.25f;
    std::memcpy(graph.data()+144+0x14,&duration,4);
    graph[144+0x10]=5;
    auto linked=ale::RelocatePack(graph,g);
    if(!linked.relocated||!linked.linked||linked.duration!=duration||linked.type!=5)return 12;
    g.pointers[0].target=152;
    if(ale::RelocatePack(graph,g).linked)return 13;
    return 0;
}
