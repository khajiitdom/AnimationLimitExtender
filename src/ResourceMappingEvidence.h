#pragma once
#include "RigIdentityEvidence.h"
#include "CatalogFrameProbe.h"
namespace ale {
// Read-only comparison of resource objects and a copied live animation
// skeleton. No inference of an unnamed asset's source order from shape.
struct ResourceMappingReport {
    struct Object {
        std::size_t offset=0,bones=0,floats=0;
        RigIdentityEvidence identity;
        bool sourceTrackCountMatches=false;
        SkeletonEvidence namedEvidence=SkeletonEvidence::ShapeMismatch;
    };
    std::vector<Object> objects;
    RigSelectionStatus selection=RigSelectionStatus::Incomplete;
    std::optional<std::size_t> selectedOffset;
    std::optional<CatalogFrameReport> privateFrames;
};
inline ResourceMappingReport InspectResourceMapping(
    const SkeletonCollection& collection,const SkeletonData& live,
    std::shared_ptr<const PreparedSplinePlayback> asset,
    AdditionalIds::Id capacity,AdditionalIds::Id id){
    ResourceMappingReport out;
    if(!asset||!ValidateSkeletonSnapshot(live))return out;
    const auto selection=ResolveRigIdentity(collection,live);
    out.selection=selection.status;out.selectedOffset=selection.offset;
    for(const auto& entry:collection.entries){
        if(!entry.skeleton)continue;
        const auto& rig=*entry.skeleton;
        ResourceMappingReport::Object row;
        row.offset=entry.offset;row.bones=rig.boneNames.size();row.floats=rig.floatNames.size();
        row.identity=CompareRigIdentity(rig,live);
        row.sourceTrackCountMatches=asset->binding.transforms==row.bones;
        if(ValidateSkeletonSnapshot(rig))
            row.namedEvidence=CheckSkeletonEvidence(*asset,rig);
        out.objects.push_back(std::move(row));
    }
    // A resource identity match is only corroboration. Retain the
    // existing named-track gate on BOTH snapshots; no fallback for
    // omitted transform maps, no guessed prefix, no graph writes.
    if(selection.status!=RigSelectionStatus::Unique||!selection.offset)return out;
    const auto it=std::find_if(collection.entries.begin(),collection.entries.end(),
        [&](const auto& e){return e.offset==*selection.offset;});
    if(it==collection.entries.end()||!it->skeleton||
       CheckSkeletonEvidence(*asset,*it->skeleton)!=SkeletonEvidence::Matched||
       CheckSkeletonEvidence(*asset,live)!=SkeletonEvidence::Matched)return out;
    out.privateFrames=ProbeCatalogFrames(std::move(asset),capacity,id,live);
    return out;
}
}
