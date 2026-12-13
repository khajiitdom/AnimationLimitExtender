#include "GeneratorCaptureSession.h"
#include "fixtures/GeneratorPoseFixture.h"
#include "fixtures/ExtendedSkeletonFixture.h"
#include <iostream>
int main(){
    using namespace ale;using F=CaptureFeed;using O=ClipOutputOrigin;using S=ClipCaptureStatus;
    auto fail=[](int n){std::cerr<<"Generator capture session "<<n<<'\n';return n;};
    auto target=test::ExtendedSkeletonFixture();
    auto asset=std::make_shared<PreparedSplinePlayback>();
    asset->binding.skeletonName=target.name;asset->binding.transforms=2;
    asset->annotations.duration=1;asset->clip.duration=1;asset->clip.frames=2;asset->clip.maxFrames=2;
    DecodedPoseClip block;block.duration=1;block.tracks.resize(2);
    DecodedCurve a;a.degree=1;a.knots={0,0,1,1};a.controls={1000,1002};
    DecodedCurve b=a;b.controls={2000,2004};
    block.tracks[0].translation[0]=a;block.tracks[1].translation[0]=b;asset->clip.blocks={block};
    GeneratorCaptureSession session;ClipCaptureKey key{1,2,3,4};
    auto begin=[&](){return session.attach(42,key,asset,target,O::SyntheticIsolated);};
    auto feed=[&](const GeneratorCaptureSession::Ticket& ticket,float time,std::uint64_t serial,
                  bool confirmed=true,bool validBuffer=true){
        std::vector<GraphPoseLanes> pose(116);
        for(std::size_t i=0;i<pose.size();++i)pose[i]={float(i),0,0,0,0,0,0,1,1,1,1,0};
        pose[115][0]=1000+2*time;pose[7][0]=2000+4*time;
        auto bytes=test::GeneratorPoseFixture(pose);
        if(!validBuffer)bytes.clear();
        GeneratorCaptureEvidence e{key,key,time,time,true,true,confirmed,true,serial,serial};
        return session.feed(ticket,O::SyntheticIsolated,e,bytes,bytes);
    };
    auto t=begin();if(!t||begin())return fail(1);
    unsigned accepted=0,skipped=0;
    for(unsigned i=0;i<=60;++i){
        auto r=feed(*t,float(i)/60.f,i+1);
        if(r==F::Rejected||r==F::Stale)return fail(2);
        if(r==F::Accepted)++accepted;
        if(r==F::Skipped)++skipped;
        if(r==F::Complete){++accepted;break;}
    }
    auto report=session.compare(*t);
    if(accepted!=7||skipped<20||report.status!=S::OmittedCompared||
       report.lastTime-report.firstTime<.54)return fail(3);
    auto preview=session.previewCompared(*t,.5);
    if(!preview||preview->bones.size()!=2||preview->bones[0].index!=115||
       preview->bones[0].translation[0]!=1001||session.previewCompared(*t,1))return fail(11);
    auto old=*t;
    if(session.invalidateGraph(42,4)||session.invalidateGraph(99,3)||!session.invalidateGraph(42,3))return fail(4);
    if(session.previewCompared(old,.5))return fail(12);
    ++key.graphGeneration;t=begin();
    if(!t||feed(old,0,1)!=F::Stale||session.detach(old)||feed(*t,0,1)!=F::Accepted)return fail(5);
    if(feed(*t,.01f,2,true,false)!=F::Skipped)return fail(6);
    if(feed(*t,.02f,3,false)!=F::Rejected||session.compare(*t).status!=S::Rejected)return fail(7);
    session.clear();t=begin();
    if(!t||feed(*t,.5f,1)!=F::Accepted||feed(*t,.4f,2)!=F::Rejected)return fail(8);
    session.clear();t=begin();
    if(!t||feed(*t,0,1)!=F::Accepted||feed(*t,.01f,2)!=F::Skipped||
       feed(*t,.02f,2)!=F::Rejected)return fail(9);
    session.clear();t=begin();
    if(!t||feed(*t,0,1,true,false)!=F::Rejected||!session.detach(*t))return fail(10);
    std::cout<<"PASS bounded frame admission, dense 60Hz capture, stale and lifecycle rejection; synthetic only\n";
}
