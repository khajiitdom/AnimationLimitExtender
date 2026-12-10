#include "SplineBlockDecode.h"
#include <iostream>
int main(){
    using namespace ale;
    std::vector<unsigned char> b{8,0x10,1,1, 1,0,1,0,0,1,1,0};
    auto put=[&](std::uint64_t v,unsigned n){for(unsigned i=0;i<n;++i)b.push_back(static_cast<unsigned char>(v>>(8*i)));};
    auto real=[&](float v){put(std::bit_cast<std::uint32_t>(v),4);};
    real(0);real(10);put(0,1);put(255,1);put(0,2);
    put(0xbfff,2);put(0xbfff,2);put(0x3fff,2);put(0,2);
    real(2);
    auto fail=[](int n){std::cerr<<"Spline block test "<<n<<'\n';return n;};
    auto clip=DecodeSplineTransformBlock(b,1,4,1);
    if(!clip)return fail(1);
    auto p=clip->sample(.5);
    if(!p||p->transforms[0].translation!=Vec3{5,0,0}||
       p->transforms[0].rotation!=Quaternion{0,0,0,1}||
       p->transforms[0].scale!=Vec3{2,1,1})return fail(2);
    if(!clip->sample(0)||!clip->sample(1))return fail(3);
    auto bad=b;bad.pop_back();if(DecodeSplineTransformBlock(bad,1,4,1))return fail(4);
    bad=b;bad[0]=0;if(DecodeSplineTransformBlock(bad,1,4,1))return fail(5);
    bad=b;bad[1]=0x11;if(DecodeSplineTransformBlock(bad,1,4,1))return fail(6);
    bad=b;bad[6]=8;if(DecodeSplineTransformBlock(bad,1,4,1))return fail(7);
    std::vector<unsigned char> identity(8,0);
    auto id=DecodeSplineTransformBlock(identity,2,8,1);
    if(!id||!id->sample(.5)||id->tracks.size()!=2)return fail(8);
    // Two identity transforms and four static float tracks.
    std::vector<unsigned char> full(12,0);
    for(unsigned i=8;i<12;++i)full[i]=3;
    auto appendFloat=[&](float x){
        auto w=std::bit_cast<std::uint32_t>(x);
        for(unsigned i=0;i<4;++i)full.push_back(static_cast<unsigned char>(w>>(8*i)));
    };
    appendFloat(1);appendFloat(.99999994f);appendFloat(-2);appendFloat(0);
    auto complete=DecodeSplineBlock(full,2,4,12,12,1);
    if(!complete)return fail(9);
    for(double time:{0.,.5,1.}){
        auto pose=complete->sample(time);
        if(!pose||pose->transforms.size()!=2||pose->floats!=
            std::vector<double>{1,double(.99999994f),-2,0})return fail(10);
    }
    auto malformed=full;malformed[8]=7;
    if(DecodeSplineBlock(malformed,2,4,12,12,1))return fail(11);
    malformed=full;malformed.pop_back();
    if(DecodeSplineBlock(malformed,2,4,12,12,1))return fail(12);
    if(DecodeSplineBlock(full,2,4,8,12,1)||
       DecodeSplineBlock(full,2,4,12,8,1))return fail(13);
    malformed=full;malformed[14]=0x80;malformed[15]=0x7f;
    if(DecodeSplineBlock(malformed,2,4,12,12,1))return fail(14);
    return 0;
}
