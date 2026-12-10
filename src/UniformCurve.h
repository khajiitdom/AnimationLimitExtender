#pragma once
#include "DecodedPose.h"
#include <cstdint>
namespace ale {
// Portable unsigned uniform quantization. The caller supplies format metadata.
// This is not an implementation of the Havok compressed HKX layout.
inline std::optional<DecodedCurve> DecodeUniformCurve(
    std::span<const std::uint8_t> bytes, unsigned bits,
    double minimum,double maximum,std::span<const double> knots,
    std::size_t degree) {
    if((bits!=8&&bits!=16)||!std::isfinite(minimum)||
       !std::isfinite(maximum)||minimum>maximum||degree>7)return {};
    const std::size_t stride=bits/8;
    if(bytes.empty()||bytes.size()%stride)return {};
    const auto count=bytes.size()/stride;
    if(count>1000000||count<=degree||knots.size()!=count+degree+1)return {};
    if(!std::all_of(knots.begin(),knots.end(),[](double x){return std::isfinite(x);})||
       !std::is_sorted(knots.begin(),knots.end())||!(knots[degree]<knots[count]))return {};
    DecodedCurve out;
    out.degree=degree;
    out.knots.assign(knots.begin(),knots.end());
    out.controls.reserve(count);
    const double divisor=bits==8?255.0:65535.0;
    for(std::size_t i=0;i<bytes.size();i+=stride){
        unsigned q=bytes[i];
        if(stride==2)q|=unsigned(bytes[i+1])<<8;
        const double value=std::lerp(minimum,maximum,double(q)/divisor);
        if(!std::isfinite(value))return {};
        out.controls.push_back(value);
    }
    return out;
}
}
