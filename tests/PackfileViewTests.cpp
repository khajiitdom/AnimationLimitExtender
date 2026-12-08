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
    return 0;
}
