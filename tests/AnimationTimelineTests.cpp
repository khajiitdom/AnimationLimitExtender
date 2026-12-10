#include "AnimationTimeline.h"
#include <limits>
int main(){
    using namespace ale;
    const std::vector<AnimationEvent> e{{0,"start"},{.25,"attack"},{.25,"sound"},{.8,"recover"},{1,"end"}};
    auto a=CollectAnimationEvents(e,1,0,.25,false);
    if(!a||a->size()!=2||(*a)[0].name!="attack"||(*a)[1].name!="sound")return 1;
    auto b=CollectAnimationEvents(e,1,.25,.8,false);
    if(!b||b->size()!=1||(*b)[0].name!="recover")return 2;
    auto c=CollectAnimationEvents(e,1,.8,.25,true);
    if(!c||c->size()!=4||(*c)[0].name!="end"||(*c)[1].name!="start"||(*c)[3].name!="sound")return 3;
    if(CollectAnimationEvents(e,1,.8,.25,false))return 4;
    auto bad=e;bad[2].time=.1;
    if(CollectAnimationEvents(bad,1,0,1,false))return 5;
    auto empty=CollectAnimationEvents(e,1,.25,.25,false);
    if(!empty||!empty->empty())return 6;
    const Vec3 start{0,0,0},end{10,2,0},from{8,1,0},to{3,1,0};
    auto d=ReferenceTranslationDelta(from,to,start,end,true);
    if(!d||*d!=Vec3{5,2,0})return 7;
    auto n=ReferenceTranslationDelta(start,end,start,end,false);
    if(!n||*n!=end)return 8;
    auto invalid=to;invalid[0]=std::numeric_limits<double>::infinity();
    if(ReferenceTranslationDelta(from,invalid,start,end,false))return 9;
    return 0;
}
