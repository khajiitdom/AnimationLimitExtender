#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>
#include <vector>
namespace ale {
// Engine-independent scalar B-spline evaluator. Input is already decoded.
// This does not interpret Havok's compressed byte stream.
inline std::optional<double> EvaluateScalarSpline(std::span<const double> knots,
    std::span<const double> controls,std::size_t degree,double time) {
    if(controls.empty()||controls.size()>1000000||degree>7||
       degree>=controls.size()||knots.size()!=controls.size()+degree+1||
       !std::isfinite(time))return {};
    if(!std::all_of(knots.begin(),knots.end(),[](double x){return std::isfinite(x);})||
       !std::is_sorted(knots.begin(),knots.end())||
       !std::all_of(controls.begin(),controls.end(),[](double x){return std::isfinite(x);}))return {};
    const auto n=controls.size();
    if(!(knots[degree]<knots[n])||time<knots[degree]||time>knots[n])return {};
    const auto k=time==knots[n]?n-1:std::size_t(std::upper_bound(
        knots.begin()+degree,knots.begin()+n+1,time)-knots.begin()-1);
    double d[8]{};
    for(std::size_t j=0;j<=degree;++j)d[j]=controls[k-degree+j];
    for(std::size_t r=1;r<=degree;++r){
        for(std::size_t j=degree;j>=r;--j){
            const auto i=k-degree+j;
            const auto denom=knots[i+degree-r+1]-knots[i];
            if(!std::isfinite(denom)||denom<0)return {};
            const auto alpha=denom==0?0.0:(time-knots[i])/denom;
            if(!std::isfinite(alpha)||alpha<0||alpha>1)return {};
            d[j]=std::lerp(d[j-1],d[j],alpha);
        }
    }
    return std::isfinite(d[degree])?std::optional<double>{d[degree]}:std::nullopt;
}
}
