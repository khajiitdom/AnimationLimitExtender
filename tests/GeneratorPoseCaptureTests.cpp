#include "fixtures/GeneratorPoseFixture.h"
#include <iostream>
int main(){
    using namespace ale;using S=GeneratorPoseStatus;
    auto fail=[](int n){std::cerr<<"Generator pose "<<n<<'\n';return n;};
    std::vector<GraphPoseLanes> p(116,{0,0,0,0,0,0,0,1,1,1,1,0});
    p[115][0]=17;
    const auto good=test::GeneratorPoseFixture(p);
    auto decode=[&](auto const& bytes){return DecodeGeneratorPose(bytes,116);};
    auto r=decode(good);
    if(r.status!=S::Observed||r.bones!=p||r.capacity!=116||r.fraction!=1)return fail(1);
    if(DecodeGeneratorPose(good,115).status!=S::CountMismatch)return fail(2);
    auto b=good;b.pop_back();if(decode(b).status!=S::InvalidBuffer)return fail(3);
    auto changed=[&]<class T>(std::size_t at,T x){auto q=good;std::memcpy(q.data()+at,&x,sizeof(x));return q;};
    for(std::uint8_t flags:{1,2,4,8})
        if(decode(changed(60,flags)).status!=S::Unsupported)return fail(4);
    if(decode(changed(61,std::uint8_t(0))).status!=S::Unsupported||
       decode(changed(54,std::int16_t(16))).status!=S::Unsupported||
       decode(changed(56,0.f)).status!=S::Unsupported)return fail(5);
    if(decode(changed(52,std::int16_t(32))).status!=S::InvalidBuffer||
       decode(changed(48,std::int16_t(117))).status!=S::InvalidBuffer||
       decode(changed(50,std::int16_t(-1))).status!=S::InvalidBuffer||
       decode(changed(4,std::int32_t(128))).status!=S::InvalidBuffer)return fail(6);
    const auto nan=std::numeric_limits<float>::quiet_NaN();
    if(decode(changed(64,nan)).status!=S::InvalidBuffer||
       decode(changed(64+28,0.f)).status!=S::InvalidBuffer||
       decode(changed(64+12,nan)).status!=S::Observed)return fail(7);
    std::cout<<"PASS dense generator pose copy; unsupported layout rejected; synthetic only\n";
}
