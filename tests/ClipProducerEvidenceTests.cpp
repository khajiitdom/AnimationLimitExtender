#include "ClipProducerEvidence.h"
#include <iostream>
int main(){
    using namespace ale;
    auto fail=[](int n){std::cerr<<"Clip producer evidence "<<n<<'\n';return n;};
    ClipClockFields a;a.duration=2;a.localTime=.5f;a.time=.75f;a.controlTime=.25f;a.speed=1;
    auto r=InspectClipClock(a,a,true);
    if(r.status!=ClipClockStatus::Observed||r.controlVsLocal!=-.25||r.controlVsTime!=-.5||!r.controlInDuration)return fail(1);
    auto b=a;b.controlTime+=.01f;
    if(InspectClipClock(a,b,true).status!=ClipClockStatus::Unstable||
       InspectClipClock(a,a,false).status!=ClipClockStatus::Unstable)return fail(2);
    b=a;b.time=std::numeric_limits<float>::quiet_NaN();
    if(InspectClipClock(b,b,true).status!=ClipClockStatus::Invalid)return fail(3);
    b=a;b.mode=4;if(InspectClipClock(b,b,true).status!=ClipClockStatus::Invalid)return fail(4);
    b=a;b.controlTime=-1;if(InspectClipClock(b,b,true).controlInDuration)return fail(5);
    const double d=double(1.1234567f);
    const auto f=ClipSampleSchedule(d,true),p=ClipSampleSchedule(d,false);
    if(!f||!p||f->size()!=7||f->front()!=0||f->back()!=d)return fail(6);
    for(double t:*f)if(double(float(t))!=t)return fail(7);
    if(ClipSampleSchedule(1.123456789,true)||!ClipSampleSchedule(1.123456789,false)||
       ClipSampleSchedule(0,true)||ClipSampleSchedule(std::numeric_limits<double>::infinity(),true)||
       ClipSampleSchedule(double(std::numeric_limits<float>::denorm_min()),true))return fail(8);
    std::cout<<"PASS clip clock observation and exact native-float schedule; no output provenance inferred\n";
    return 0;
}
