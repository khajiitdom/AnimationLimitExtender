#include "PrivatePoseAdapter.h"
#include "AdditionalIds.h"
#include "fixtures/ExtendedSkeletonFixture.h"
#include <iostream>
int main(){
    using namespace ale;using S=PrivatePoseStatus;
    auto fail=[](int n){std::cerr<<"Private pose adapter "<<n<<'\n';return n;};
    auto target=test::ExtendedSkeletonFixture();target.lockTranslation[115]=true;
    PrivatePoseBuffer before;
    before.bones.resize(116);before.floats.resize(8);
    for(std::size_t i=0;i<before.bones.size();++i)
        before.bones[i].translation={float(i),-3.f,-4.f};
    for(std::size_t i=0;i<before.floats.size();++i)before.floats[i]=float(i+20);
    auto asset=std::make_shared<PreparedSplinePlayback>();
    asset->binding.skeletonName=target.name;asset->binding.transforms=2;
    asset->binding.transformMap={115,0};asset->binding.floats=2;asset->binding.floatMap={7,4};
    asset->annotations.duration=1;asset->annotations.eventCount=1;
    asset->annotations.tracks={{target.boneNames[115],{{.5,"test"}}},{target.boneNames[0],{}}};
    asset->clip.duration=1;asset->clip.frames=2;asset->clip.maxFrames=2;
    DecodedPoseClip block;block.duration=1;block.tracks.resize(2);
    DecodedCurve c;c.degree=1;c.knots={0,0,1,1};c.controls={0,2};
    block.tracks[0].reference.translation={4,5,6};
    block.tracks[0].reference.scale={2,2,2};
    block.tracks[1].translation[0]=c;
    block.floats={c,c};asset->clip.blocks={block};
    constexpr auto id=AdditionalIds::first+1500000u;
    IndependentRegistry<PreparedSplinePlayback> registry(1,AdditionalIds::first+2000000u);
    if(!registry.insert(1,id,asset))return fail(1);
    auto session=IndependentPlaybackSession::open(registry,1,id,target,false);
    if(!session)return fail(2);
    PlaybackSessionTable table;
    auto ticket=table.attach({1,1,1},std::move(*session));
    if(!ticket)return fail(3);
    auto p=table.prepare(*ticket,.5);
    if(!p)return fail(4);
    auto dest=before;
    auto forged=*p;forged.frame=std::make_shared<const PlaybackFrame>(*p->frame);
    if(ApplyPreparedPrivatePose(table,forged,*ticket,asset->binding,target,dest).status!=S::StaleTicket||
       dest!=before)return fail(5);
    auto invalid=*p->frame;invalid.floats.back().value=std::numeric_limits<float>::infinity();
    if(StagePrivatePose(invalid,asset->binding,target,before,dest).status!=S::InvalidFrame||
       dest!=before)return fail(6);
    invalid=*p->frame;invalid.bones.back().index=115;
    if(StagePrivatePose(invalid,asset->binding,target,before,dest).status!=S::InvalidFrame||
       dest!=before)return fail(7);
    invalid=*p->frame;invalid.bones.back().rotation={0,0,0,0};
    if(StagePrivatePose(invalid,asset->binding,target,before,dest).status!=S::InvalidFrame||
       dest!=before)return fail(8);
    auto omitted=asset->binding;omitted.transformMap.clear();
    if(StagePrivatePose(*p->frame,omitted,target,before,dest).status!=S::InvalidMapping||
       dest!=before)return fail(9);
    auto result=ApplyPreparedPrivatePose(table,*p,*ticket,asset->binding,target,dest);
    if(result.status!=S::Applied||result.bonesWritten!=2||result.floatsWritten!=2||
       result.lockedTranslationsPreserved!=1||
       dest.bones[115].translation!=before.bones[115].translation||
       dest.bones[115].scale!=std::array<float,3>{2,2,2}||
       dest.bones[0].translation[0]!=1||dest.floats[7]!=1||dest.floats[4]!=1)return fail(10);
    for(std::size_t i=1;i<115;++i)if(dest.bones[i]!=before.bones[i])return fail(11);
    for(std::size_t i=0;i<8;++i)if(i!=4&&i!=7&&dest.floats[i]!=before.floats[i])return fail(12);
    const auto saved=dest;
    if(ApplyPreparedPrivatePose(table,*p,*ticket,asset->binding,target,dest).status!=S::StaleTicket||
       dest!=saved)return fail(13);
    auto next=table.prepare(*ticket,.25);
    if(!next||next->frame->time!=.75)return fail(14);
    if(table.invalidateGraph(1,1)!=1||
       ApplyPreparedPrivatePose(table,*next,*ticket,asset->binding,target,dest).status!=S::StaleTicket||
       dest!=saved)return fail(15);
    std::cout<<"PASS private pose staging, explicit non-prefix transport, untouched channels, experimental translation locks, stale and invalid frame rejection\n";
    return 0;
}
