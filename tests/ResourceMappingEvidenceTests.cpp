#include "ResourceMappingEvidence.h"
#include "fixtures/ExtendedSkeletonFixture.h"
#include <iostream>
int main(){
    using namespace ale;
    auto fail=[](int n){std::cerr<<"Resource mapping regression "<<n<<'\n';return n;};
    auto live=test::ExtendedSkeletonFixture();
    auto rag=live;rag.name="Ragdoll";
    SkeletonCollection collection;collection.objects=2;
    collection.entries={{64,rag,{}},{4096,live,{}}};
    auto asset=std::make_shared<PreparedSplinePlayback>();
    asset->binding.skeletonName=live.name;asset->binding.transforms=2;
    asset->binding.floats=1;asset->binding.floatMap={7};
    asset->annotations.duration=1;
    asset->annotations.tracks={{live.boneNames[0],{{.5,"hit"}}},{live.boneNames[115],{}}};
    asset->annotations.eventCount=1;
    asset->clip.duration=1;asset->clip.frames=2;asset->clip.maxFrames=2;
    DecodedPoseClip block;block.duration=1;block.tracks.resize(2);
    DecodedCurve f;f.degree=1;f.knots={0,0,1,1};f.controls={0,2};
    block.floats.push_back(f);asset->clip.blocks.push_back(block);
    auto inspect=[&](){return InspectResourceMapping(collection,live,asset,2000000,
        AdditionalIds::first+1500000);};
    auto good=inspect();
    if(good.selection!=RigSelectionStatus::Unique||good.selectedOffset!=4096||
       good.objects.size()!=2||!good.privateFrames||
       good.privateFrames->status!=CatalogFrameStatus::Passed||
       good.privateFrames->bones!=2||good.privateFrames->floats!=1)return fail(1);
    asset->annotations.tracks[0].name.clear();
    auto unnamed=inspect();
    if(unnamed.selection!=RigSelectionStatus::Unique||unnamed.privateFrames)return fail(2);
    asset->annotations.tracks[0].name=live.boneNames[0];
    collection.entries[0].skeleton=live;
    if(inspect().selection!=RigSelectionStatus::Ambiguous||inspect().privateFrames)return fail(3);
    collection.entries[0].skeleton.reset();
    auto partial=inspect();
    if(partial.selection!=RigSelectionStatus::Incomplete||partial.objects.size()!=1||
       partial.privateFrames)return fail(4);
    collection.entries[0].skeleton=rag;
    collection.entries[1].skeleton=test::PrefixHypothesis(live);
    asset->binding.transforms=97;
    auto subset=inspect();
    if(subset.selection!=RigSelectionStatus::NoMatch||subset.privateFrames||
       !subset.objects[1].sourceTrackCountMatches||
       subset.objects[1].identity.status!=RigIdentityStatus::Subset)return fail(5);
    std::cout<<"PASS resource identity corroboration, named frame gate, ambiguous and incomplete resources, unnamed subset rejection\n";
    return 0;
}
