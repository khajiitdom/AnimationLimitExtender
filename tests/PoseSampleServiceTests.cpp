#include "PoseSampleService.h"
#include "fixtures/ExtendedSkeletonFixture.h"
#include <iostream>
int main(){
    using namespace ale;
    auto fail=[](int n){std::cerr<<"Pose service "<<n<<'\n';return n;};
    PoseSampleService service;
    auto target=test::ExtendedSkeletonFixture();
    PreparedSplinePlayback asset;
    asset.binding.skeletonName=target.name;asset.binding.transforms=2;
    asset.binding.transformMap={115,7};
    asset.clip.duration=2;asset.clip.frames=2;asset.clip.maxFrames=2;asset.annotations.duration=2;
    DecodedPoseClip block;block.duration=1;block.tracks.resize(2);
    DecodedCurve a;a.degree=1;a.knots={0,0,1,1};a.controls={1000,1002};
    DecodedCurve b=a;b.controls={2000,2004};
    block.tracks[0].translation[0]=a;block.tracks[1].translation[0]=b;asset.clip.blocks={block};
    ALEPoseInfoV1 info{};
    if(service.open(65536,nullptr,0,nullptr,0,nullptr,0,1,&info)!=ALE_POSE_INVALID_V1||
       service.openPrepared(65535,asset,target,target,true,info)!=ALE_POSE_INVALID_V1||
       service.openPrepared(65536,asset,target,target,false,info)!=ALE_POSE_INVALID_V1)return fail(1);
    if(service.openPrepared(65536,asset,target,target,true,info)!=ALE_POSE_OK_V1||
       !info.handle||info.logicalId!=65536||info.boneCount!=2||info.duration!=2)return fail(2);
    std::uint32_t count=0;
    ALEPoseBoneV1 output[2]{};
    output[0].index=999;
    if(service.sample(info.handle,1,output,1,&count)!=ALE_POSE_BUFFER_SMALL_V1||
       count!=2||output[0].index!=999)return fail(3);
    if(service.sample(info.handle,1,nullptr,0,&count)!=ALE_POSE_BUFFER_SMALL_V1||count!=2)return fail(4);
    if(service.sample(info.handle,1,output,2,&count)!=ALE_POSE_OK_V1||
       count!=2||output[0].index!=115||output[1].index!=7||
       output[0].translation[0]!=1001||output[1].translation[0]!=2002)return fail(5);
    asset.clip.blocks[0].tracks[0].translation[0].reset();
    if(service.sample(info.handle,1,output,2,&count)!=ALE_POSE_OK_V1||
       output[0].translation[0]!=1001)return fail(6);
    if(service.sample(info.handle,3,output,2,&count)!=ALE_POSE_INVALID_V1||
       service.sample(info.handle,-1,output,2,&count)!=ALE_POSE_INVALID_V1)return fail(7);
    const auto old=info.handle;
    if(service.close(old)!=ALE_POSE_OK_V1||service.close(old)!=ALE_POSE_STALE_V1||
       service.sample(old,1,output,2,&count)!=ALE_POSE_STALE_V1)return fail(8);
    for(unsigned i=0;i<4;++i)
        if(service.openPrepared(265535+i,asset,target,target,true,info)!=ALE_POSE_OK_V1||
           info.handle==old||info.logicalId!=265535+i)return fail(9);
    if(service.openPrepared(65536,asset,target,target,true,info)!=ALE_POSE_BUSY_V1||info.handle)return fail(10);
    std::cout<<"PASS private pose API: 32-bit ID, owned copy, bounded handles, exact sample, buffer query, stale close\n";
}
