#include "SplineValidation.h"
#include <limits>
int main(){
    if(!ale::SplineTimingValid(275,2,256,274.f/30,255.f/30,30.f/255,1.f/30))return 1;
    if(!ale::SplineTimingValid(101,1,256,100.f/30,255.f/30,30.f/255,1.f/30))return 2;
    if(ale::SplineTimingValid(275,1,256,274.f/30,255.f/30,30.f/255,1.f/30))return 3;
    if(ale::SplineTimingValid(275,2,256,274.f/30,255.f/30,0,1.f/30))return 4;
    if(ale::SplineTimingValid(275,2,256,274.f/30,255.f/30,30.f/255,std::numeric_limits<float>::quiet_NaN()))return 5;
    if(!ale::SplineBlockValid(1000,2000,3000,400,99,4,500))return 6;
    if(ale::SplineBlockValid(1000,2000,3000,400,99,4,1500))return 7;
    if(ale::SplineBlockValid(1000,2000,3000,400,99,4,399))return 8;
    if(!ale::SplineBlockValid(1000,2000,3000,396,99,0,0))return 9;
    if(ale::SplineBlockValid(1000,2000,3000,396,99,4,500))return 10;
    if(ale::SplineBlockValid(1000,2000,3000,400,99,4,1000))return 11;
    if(ale::SplineBlockValid(1000,2000,1999,400,99,4,500))return 12;
    return 0;
}
