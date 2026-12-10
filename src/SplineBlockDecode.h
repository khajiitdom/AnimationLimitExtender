#pragma once
#include "DecodedPose.h"
#include <bit>
#include <cstdint>
namespace ale {
// Offline HKX transform-block decoding. Format reference:
// https://github.com/BadDogSkyrim/PyNifly/blob/main/docs/hkx_animation_format.md
// https://github.com/Meowmaritus/MVDX2/blob/master/MVDX2/Havok/SplineCompressedAnimation.cs
// Independent implementation using ALE's existing spline evaluator.
// Native engine semantics and unsupported quaternion encodings
// are not silently substituted.
class SplineBlockReader {
    std::span<const unsigned char> data;
    std::size_t pos;
public:
    SplineBlockReader(std::span<const unsigned char> b,std::size_t start):data(b),pos(start){}
    std::size_t remaining()const{return pos<=data.size()?data.size()-pos:0;}
    bool align(unsigned n){
        const auto pad=(n-pos%n)%n;
        if(pad>remaining())return false;
        pos+=pad;return true;
    }
    std::optional<std::uint64_t> word(unsigned n){
        if(n>8||n>remaining())return {};
        std::uint64_t v=0;
        for(unsigned i=0;i<n;++i)v|=std::uint64_t(data[pos++])<<(8*i);
        return v;
    }
    std::optional<double> real(){
        auto v=word(4);if(!v)return {};
        const double x=std::bit_cast<float>(std::uint32_t(*v));
        if(!std::isfinite(x))return {};
        return x;
    }
    std::optional<DecodedCurve> knots(){
        auto n=word(2),p=word(1);
        if(!n||!p||*n>4095||*p>7||*p>*n)return {};
        DecodedCurve c;c.degree=std::size_t(*p);
        const auto count=std::size_t(*n+1);
        c.knots.reserve(count+c.degree+1);
        for(std::size_t i=0;i<count+c.degree+1;++i){
            auto k=word(1);if(!k)return {};
            c.knots.push_back(double(*k));
        }
        if(!std::is_sorted(c.knots.begin(),c.knots.end())||
           c.knots[c.degree]>=c.knots[count])return {};
        c.controls.reserve(count);return c;
    }
    bool vector(unsigned flags,unsigned format,Vec3& base,
                std::array<std::optional<DecodedCurve>,3>& curves){
        if(flags&0x88)return false;
        const unsigned dynamic=(flags>>4)&7;
        if((flags&dynamic)!=0)return false;
        std::optional<DecodedCurve> prototype;
        if(dynamic){
            if(format>1)return false;
            prototype=knots();if(!prototype||!align(4))return false;
        }
        Vec3 low{},high{};
        for(unsigned j=0;j<3;++j){
            if(dynamic&(1u<<j)){
                auto a=real(),b=real();if(!a||!b||*a>*b)return false;
                low[j]=*a;high[j]=*b;curves[j]=*prototype;
            }else if(flags&(1u<<j)){
                auto v=real();if(!v)return false;base[j]=*v;
            }
        }
        if(dynamic){
            const auto count=prototype->knots.size()-prototype->degree-1;
            for(std::size_t i=0;i<count;++i)for(unsigned j=0;j<3;++j){
                if(!curves[j])continue;
                auto q=word(format+1);if(!q)return false;
                curves[j]->controls.push_back(std::lerp(low[j],high[j],
                    double(*q)/(format?65535.0:255.0)));
            }
        }
        return align(4);
    }
    std::optional<Quaternion> quaternion(unsigned format){
        Quaternion q{};
        if(format==5){
            for(auto& x:q){auto v=real();if(!v)return {};x=*v;}
            return NormalizeQuaternion(q);
        }
        unsigned missing=0;bool negative=false;
        std::array<double,3> stored{};
        if(format==2){
            auto a=word(2),b=word(2),c=word(2);if(!a||!b||!c)return {};
            missing=unsigned((*a>>15)&1)|unsigned((*b>>14)&2);
            negative=(*c&0x8000)!=0;
            const std::uint64_t words[]{*a,*b,*c};
            for(unsigned i=0;i<3;++i)
                stored[i]=(double(words[i]&0x7fff)-16383.0)*0.000043161;
        }else if(format==1){
            auto v=word(5);if(!v)return {};
            missing=unsigned((*v>>36)&3);negative=((*v>>38)&1)!=0;
            for(unsigned i=0;i<3;++i)
                stored[i]=(double((*v>>(12*i))&0xfff)-2047.0)*0.000345436;
        }else return {};
        double sum=0;unsigned j=0;
        for(unsigned i=0;i<4;++i)if(i!=missing){q[i]=stored[j++];sum+=q[i]*q[i];}
        if(sum>1.001)return {};
        q[missing]=(negative?-1.0:1.0)*std::sqrt(std::max(0.0,1.0-sum));
        return NormalizeQuaternion(q);
    }
    bool rotation(unsigned flags,unsigned format,DecodedTransformTrack& track){
        if(!flags)return true;
        const bool dynamic=(flags&0xf0)!=0;
        if(format!=1&&format!=2&&format!=5)return false;
        const unsigned alignment=format==1?1:format==2?2:4;
        if(!dynamic){
            if(!align(alignment))return false;
            auto q=quaternion(format);if(!q)return false;
            track.reference.rotation=*q;return align(4);
        }
        auto c=knots();if(!c||!align(alignment))return false;
        const auto count=c->knots.size()-c->degree-1;
        for(auto& axis:track.rotation)axis=*c;
        for(std::size_t i=0;i<count;++i){
            auto q=quaternion(format);if(!q)return false;
            for(unsigned j=0;j<4;++j)track.rotation[j]->controls.push_back((*q)[j]);
        }
        return align(4);
    }
};
inline std::optional<DecodedPoseClip> DecodeSplineTransformBlock(
    std::span<const unsigned char> data,std::size_t tracks,std::size_t mask,
    double lastFrame){
    if(!tracks||tracks>4096||mask<tracks*4||mask>data.size()||mask%4||
       !std::isfinite(lastFrame)||lastFrame<=0||lastFrame>255)return {};
    SplineBlockReader r(data,mask);
    DecodedPoseClip out;out.duration=lastFrame;out.tracks.reserve(tracks);
    for(std::size_t i=0;i<tracks;++i){
        const auto q=data[i*4];DecodedTransformTrack t;
        if(!r.vector(data[i*4+1],q&3,t.reference.translation,t.translation)||
           !r.rotation(data[i*4+2],(q>>2)&15,t)||
           !r.vector(data[i*4+3],q>>6,t.reference.scale,t.scale))return {};
        out.tracks.push_back(std::move(t));
    }
    if(r.remaining()>15)return {};
    return out;
}
 // Decode the complete block for the static float-mask layout observed in
 // the supplied Skyrim BFCO corpus. Preserve constant float channels as
 // degree-zero curves over the block's frame domain.
inline std::optional<DecodedPoseClip> DecodeSplineBlock(
    std::span<const unsigned char> data,std::size_t tracks,std::size_t floatTracks,
    std::size_t mask,std::size_t floatOffset,double lastFrame){
    if(!tracks||tracks>4096||floatTracks>4096||
       mask<tracks*4+floatTracks||mask>data.size())return {};
    if(!floatTracks)return DecodeSplineTransformBlock(data,tracks,mask,lastFrame);
    if(floatOffset<mask||floatOffset>data.size()||floatOffset%4||
       floatTracks*4>data.size()-floatOffset)return {};
    auto clip=DecodeSplineTransformBlock(data.first(floatOffset),tracks,mask,lastFrame);
    if(!clip)return {};
    SplineBlockReader reader(data,floatOffset);
    clip->floats.reserve(floatTracks);
    for(std::size_t i=0;i<floatTracks;++i){
        // Only mask 0x03 is certified by the supplied samples.
        if(data[tracks*4+i]!=3)return {};
        auto value=reader.real();if(!value)return {};
        DecodedCurve c;c.degree=0;c.knots={0,lastFrame};c.controls={*value};
        clip->floats.push_back(std::move(c));
    }
    if(reader.remaining()>15)return {};
    return clip;
}
}
