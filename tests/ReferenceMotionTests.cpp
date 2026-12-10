#include "ReferenceMotion.h"
#include <limits>
int main(){
    using namespace ale;
    const double s=std::sqrt(.5);
    const ReferenceMotion identity{},turn{{0,0,0},{0,0,s,s}},step{{2,0,0},{0,0,0,1}};
    auto near=[](double a,double b){return std::abs(a-b)<1e-9;};
    auto combined=ComposeMotion(turn,step);
    if(!combined||!near(combined->translation[0],0)||!near(combined->translation[1],2))return 1;
    auto inverse=InverseMotion(*combined);
    if(!inverse)return 2;
    auto reset=ComposeMotion(*combined,*inverse);
    if(!reset||!near(reset->translation[0],0)||!near(reset->translation[1],0)||!near(std::abs(reset->rotation[3]),1))return 3;
    auto relative=RelativeMotion(turn,*combined);
    if(!relative||!near(relative->translation[0],2)||!near(relative->translation[1],0))return 4;
    auto loop=ReferenceMotionDelta(identity,step,identity,turn,true);
    if(!loop||!near(loop->translation[1],2)||!near(loop->translation[0],0))return 5;
    auto plain=ReferenceMotionDelta(identity,step,identity,turn,false);
    if(!plain||plain->translation!=step.translation)return 6;
    auto invalid=step;invalid.rotation={0,0,0,0};
    if(RelativeMotion(identity,invalid))return 7;
    invalid=step;invalid.translation[0]=std::numeric_limits<double>::infinity();
    if(ComposeMotion(identity,invalid))return 8;
    auto sign=turn;for(auto& v:sign.rotation)v=-v;
    auto same=RelativeMotion(turn,sign);
    if(!same||!near(std::abs(same->rotation[3]),1))return 9;
    return 0;
}
