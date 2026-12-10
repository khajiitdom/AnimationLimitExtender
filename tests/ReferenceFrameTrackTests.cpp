#include "ReferenceFrameTrack.h"
#include <limits>
int main(){
    using namespace ale;
    std::vector<float> values{0,0,0,0,2,4,6,2,4,8,12,4};
    auto t=ImportReferenceFrameSamples(values,2);
    if(!t||t->samples.size()!=3)return 1;
    auto p=t->sample(.5);
    if(!p||p->translation!=Vec3{1,2,3}||p->yaw!=1)return 2;
    auto e=t->sample(2);
    if(!e||e->translation!=Vec3{4,8,12}||e->yaw!=4)return 3;
    if(t->sample(-1)||t->sample(3))return 4;
    if(ImportReferenceFrameSamples(values,0))return 5;
    values[4]=std::numeric_limits<float>::infinity();
    if(ImportReferenceFrameSamples(values,2))return 6;
    values[4]=2;values.pop_back();
    if(ImportReferenceFrameSamples(values,2))return 7;
    return 0;
}
