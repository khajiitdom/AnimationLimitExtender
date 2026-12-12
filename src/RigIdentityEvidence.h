#pragma once
#include "SkeletonRead.h"
#include "PoseComparison.h"
#include <set>
namespace ale {
// Structural evidence about the graph's declared rig resource only.
// Even a unique identical resource skeleton does not establish the
// export rig of a particular animation or authorize graph publication.
enum class RigIdentityStatus { Invalid, NameMismatch, HierarchyMismatch, Subset,
    Reordered, SlotMismatch, LockMismatch, ReferenceMismatch, Match };
struct RigIdentityEvidence {
    RigIdentityStatus status=RigIdentityStatus::Invalid;
    std::size_t mappedBones=0;
    PoseComparison referenceErrors;
};
inline bool UniqueRigNames(const SkeletonData& s){
    return std::set<std::string>(s.boneNames.begin(),s.boneNames.end()).size()==s.boneNames.size()&&
        std::set<std::string>(s.floatNames.begin(),s.floatNames.end()).size()==s.floatNames.size();
}
inline RigIdentityEvidence CompareRigIdentity(const SkeletonData& resource,const SkeletonData& live){
    using S=RigIdentityStatus;
    RigIdentityEvidence out;
    if(!ValidateSkeletonSnapshot(resource)||!ValidateSkeletonSnapshot(live)||
       !UniqueRigNames(resource)||!UniqueRigNames(live))return out;
    if(resource.name!=live.name){out.status=S::NameMismatch;return out;}
    auto map=CompareSkeletonHierarchy(resource,live);
    if(!map){out.status=S::HierarchyMismatch;return out;}
    out.mappedBones=map->size();
    if(map->size()!=live.boneNames.size()){out.status=S::Subset;return out;}
    if(resource.boneNames!=live.boneNames){out.status=S::Reordered;return out;}
    if(resource.floatNames!=live.floatNames){out.status=S::SlotMismatch;return out;}
    if(resource.lockTranslation!=live.lockTranslation){out.status=S::LockMismatch;return out;}
    DecodedPoseClip::Pose actual;
    actual.transforms=resource.reference;actual.floats=resource.referenceFloats;
    out.referenceErrors.tracks=actual.transforms.size();
    out.referenceErrors.floatTracks=actual.floats.size();
    if(!AccumulatePoseErrors(out.referenceErrors,0,actual,live.reference,live.referenceFloats))return out;
    out.referenceErrors.frames=1;
    // Exploratory tolerances, not a certification of equivalent engine rigs.
    // Scaled runtime poses may legitimately differ from serialized poses.
    out.status=out.referenceErrors.within(.01,.1,.001,.001)?S::Match:S::ReferenceMismatch;
    return out;
}
inline const char* RigIdentityName(RigIdentityStatus s){
    switch(s){
        case RigIdentityStatus::Invalid:return "invalid";
        case RigIdentityStatus::NameMismatch:return "name-mismatch";
        case RigIdentityStatus::HierarchyMismatch:return "hierarchy-mismatch";
        case RigIdentityStatus::Subset:return "subset";
        case RigIdentityStatus::Reordered:return "reordered";
        case RigIdentityStatus::SlotMismatch:return "float-slot-mismatch";
        case RigIdentityStatus::LockMismatch:return "lock-translation-mismatch";
        case RigIdentityStatus::ReferenceMismatch:return "reference-pose-mismatch";
        case RigIdentityStatus::Match:return "matching-snapshot";
    }
    return "unknown";
}
enum class RigSelectionStatus { Incomplete, NoMatch, Ambiguous, Unique };
struct RigSelection {
    RigSelectionStatus status=RigSelectionStatus::Incomplete;
    std::vector<RigIdentityEvidence> evidence;
    std::optional<std::size_t> offset;
};
inline RigSelection ResolveRigIdentity(const SkeletonCollection& collection,const SkeletonData& live){
    RigSelection out;
    if(!collection.complete()||!ValidateSkeletonSnapshot(live)||!UniqueRigNames(live))return out;
    std::set<std::size_t> offsets;
    for(const auto& entry:collection.entries)
        if(!offsets.insert(entry.offset).second)return out;
    unsigned matches=0;
    for(const auto& entry:collection.entries){
        out.evidence.push_back(CompareRigIdentity(*entry.skeleton,live));
        if(out.evidence.back().status==RigIdentityStatus::Match){
            ++matches;out.offset=entry.offset;
        }
    }
    if(matches==1)out.status=RigSelectionStatus::Unique;
    else{
        out.offset.reset();
        out.status=matches?RigSelectionStatus::Ambiguous:RigSelectionStatus::NoMatch;
    }
    return out;
}
inline const char* RigSelectionName(RigSelectionStatus s){
    switch(s){
        case RigSelectionStatus::Incomplete:return "incomplete";
        case RigSelectionStatus::NoMatch:return "no-match";
        case RigSelectionStatus::Ambiguous:return "ambiguous";
        case RigSelectionStatus::Unique:return "unique-snapshot-candidate";
    }
    return "unknown";
}
}
