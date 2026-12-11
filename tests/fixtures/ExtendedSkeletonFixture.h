#pragma once
#include "SkeletonRead.h"
namespace ale::test {
// Synthetic values with topology/counts from stage 175 v0.10.44.
// No game HKX, actual bone names, reference poses, user paths or raw logs.
// The 97-node prefix is a hypothesis fixture, not source animation evidence.
inline SkeletonData ExtendedSkeletonFixture(){
    SkeletonData s;s.name="SyntheticRoot";
    constexpr int parents[]={-1,0,0,0,0,4,5,6,7,5,9,10,5,12,13,5,15,16,5,18,19,5,21,22,4,24,25,26,27,28,26,30,31,0,0,26,35,36,29,32,38,39,38,39,27,30,24,38,39,36,8,11,29,29,28,54,32,32,31,58,26,5,26,26,5,5,5,38,67,68,38,70,71,38,73,74,38,76,77,38,79,80,39,82,83,39,85,86,39,88,89,39,91,92,39,94,95,-1,0,-1,99,100,-1,102,103,26,105,106,107,108,26,110,111,112,113,25};
    for(int p:parents){
        s.boneNames.push_back("Bone"+std::to_string(s.boneNames.size()));
        s.parents.push_back(p);s.lockTranslation.push_back(false);
        DecodedTransform t;t.translation={double(s.reference.size()),0,0};
        s.reference.push_back(t);
    }
    for(unsigned i=0;i<8;++i){
        s.floatNames.push_back("Float"+std::to_string(i));
        s.referenceFloats.push_back(double(i));
    }
    return s;
}
inline SkeletonData PrefixHypothesis(const SkeletonData& target){
    auto s=target;
    s.boneNames.resize(97);s.parents.resize(97);s.lockTranslation.resize(97);
    s.reference.resize(97);return s;
}
}
