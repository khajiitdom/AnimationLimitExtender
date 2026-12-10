#pragma once
#include "DecodedPose.h"
namespace ale {
// Offline rigid reference-frame motion in local coordinates.
// Quaternion convention: x,y,z,w; composition applies b then a.
struct ReferenceMotion {Vec3 translation{0,0,0};Quaternion rotation{0,0,0,1};};
inline Quaternion MotionMultiply(const Quaternion& a,const Quaternion& b){
    return {a[3]*b[0]+a[0]*b[3]+a[1]*b[2]-a[2]*b[1],
            a[3]*b[1]-a[0]*b[2]+a[1]*b[3]+a[2]*b[0],
            a[3]*b[2]+a[0]*b[1]-a[1]*b[0]+a[2]*b[3],
            a[3]*b[3]-a[0]*b[0]-a[1]*b[1]-a[2]*b[2]};
}
inline Quaternion MotionConjugate(const Quaternion& q){return {-q[0],-q[1],-q[2],q[3]};}
inline Vec3 MotionRotate(const Quaternion& q,const Vec3& v){
    const auto r=MotionMultiply(MotionMultiply(q,{v[0],v[1],v[2],0}),MotionConjugate(q));
    return {r[0],r[1],r[2]};
}
inline std::optional<ReferenceMotion> CheckedMotion(ReferenceMotion m){
    for(double v:m.translation)if(!std::isfinite(v))return {};
    auto q=NormalizeQuaternion(m.rotation);if(!q)return {};
    m.rotation=*q;return m;
}
inline std::optional<ReferenceMotion> ComposeMotion(const ReferenceMotion& a,const ReferenceMotion& b){
    auto x=CheckedMotion(a),y=CheckedMotion(b);if(!x||!y)return {};
    auto t=MotionRotate(x->rotation,y->translation);
    for(unsigned i=0;i<3;++i)t[i]+=x->translation[i];
    return CheckedMotion({t,MotionMultiply(x->rotation,y->rotation)});
}
inline std::optional<ReferenceMotion> InverseMotion(const ReferenceMotion& a){
    auto x=CheckedMotion(a);if(!x)return {};
    auto q=MotionConjugate(x->rotation);
    const Vec3 negative{-x->translation[0],-x->translation[1],-x->translation[2]};
    return CheckedMotion({MotionRotate(q,negative),q});
}
inline std::optional<ReferenceMotion> RelativeMotion(const ReferenceMotion& from,const ReferenceMotion& to){
    auto inv=InverseMotion(from);if(!inv)return {};
    return ComposeMotion(*inv,to);
}
inline std::optional<ReferenceMotion> ReferenceMotionDelta(
    const ReferenceMotion& from,const ReferenceMotion& to,
    const ReferenceMotion& start,const ReferenceMotion& end,bool wrapped){
    if(!wrapped)return RelativeMotion(from,to);
    auto tail=RelativeMotion(from,end),head=RelativeMotion(start,to);
    if(!tail||!head)return {};
    return ComposeMotion(*tail,*head);
}
}
