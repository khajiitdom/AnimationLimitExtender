#include "ScalarSpline.h"
#include <array>
#include <limits>
int main(){
    using ale::EvaluateScalarSpline;
    const std::array<double,4> linear{0,0,1,1};
    const std::array<double,2> values{2,6};
    auto near=[](auto v,double want){return v&&std::abs(*v-want)<1e-10;};
    if(!near(EvaluateScalarSpline(linear,values,1,0),2)||
       !near(EvaluateScalarSpline(linear,values,1,.25),3)||
       !near(EvaluateScalarSpline(linear,values,1,1),6))return 1;
    const std::array<double,6> quadratic{0,0,0,1,1,1};
    const std::array<double,3> q{0,0,4};
    if(!near(EvaluateScalarSpline(quadratic,q,2,.5),1))return 2;
    const std::array<double,6> multi{0,0,.5,.5,1,1};
    const std::array<double,4> m{0,2,8,10};
    if(!near(EvaluateScalarSpline(multi,m,1,.25),1)||
       !near(EvaluateScalarSpline(multi,m,1,.5),8)||
       !near(EvaluateScalarSpline(multi,m,1,.75),9))return 3;
    auto bad=linear;bad[2]=-1;
    if(EvaluateScalarSpline(bad,values,1,.5)||
       EvaluateScalarSpline(linear,values,1,-.1)||
       EvaluateScalarSpline(linear,values,2,.5)||
       EvaluateScalarSpline(linear,values,1,std::numeric_limits<double>::quiet_NaN()))return 4;
    auto invalid=values;invalid[1]=std::numeric_limits<double>::infinity();
    if(EvaluateScalarSpline(linear,invalid,1,.5))return 5;
    return 0;
}
