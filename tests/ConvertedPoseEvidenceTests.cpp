#include "ConvertedPoseEvidence.h"
#include "fixtures/ExtendedSkeletonFixture.h"
#include <iostream>
int main(){
    using namespace ale;using S=ConversionEvidenceStatus;
    auto fail=[](int n){std::cerr<<"Converted pose evidence "<<n<<'\n';return n;};
    auto target=test::ExtendedSkeletonFixture();
    PreparedSplinePlayback asset;
    asset.binding.skeletonName=target.name;asset.binding.transforms=2;
    asset.clip.duration=2;asset.clip.frames=2;asset.clip.maxFrames=2;asset.annotations.duration=2;
    DecodedPoseClip block;block.duration=1;block.tracks.resize(2);
    DecodedCurve a;a.degree=1;a.knots={0,0,1,1};a.controls={1000,1002};
    DecodedCurve b=a;b.controls={2000,2004};
    block.tracks[0].translation[0]=a;block.tracks[1].translation[0]=b;asset.clip.blocks={block};
    ClipCaptureKey key{1,2,3,4};
    std::vector<ConvertedPoseSample> samples;
    for(double time:{0.,.25,.5,1.,1.5,1.75,2.}){
        ConvertedPoseSample s;s.before=s.after=key;s.timeBefore=s.timeAfter=time;
        s.coverageFirst.resize(116);s.coverageFirst[115]=s.coverageFirst[7]=1;
        s.coverageSecond=s.coverageFirst;
        GraphPoseLanes unwritten;unwritten.fill(std::numeric_limits<float>::quiet_NaN());
        s.first.assign(116,unwritten);
        s.first[115]={float(1000+time),0,0,0,0,0,0,1,1,1,1,0};
        s.first[7]={float(2000+2*time),0,0,0,0,0,0,1,1,1,1,0};
        s.second=s.first;samples.push_back(std::move(s));
    }
    auto run=[&](bool independent=true,bool coverage=true,bool original=true,bool lifetime=true){
        return CompareConvertedPose(asset,target,key,samples,independent,coverage,original,lifetime);
    };
    auto good=run();
    if(good.status!=S::Compared||good.candidate!=std::vector<std::uint16_t>{115,7}||
       good.coveredBones!=2||good.comparedSamples!=3)return fail(1);
    if(run(false).status!=S::Invalid||run(true,false).status!=S::Invalid||
       run(true,true,false).status!=S::Invalid||run(true,true,true,false).status!=S::Invalid)return fail(2);
    asset.binding.transformMap={115,7};
    if(run().status!=S::Compared||run().comparedSamples!=7)return fail(3);
    asset.binding.transformMap={7,115};
    if(run().status!=S::Mismatch||!run().candidate.empty())return fail(4);
    asset.binding.transformMap.clear();
    auto saved=samples;
    samples[3].first[115][0]+=1;samples[3].second=samples[3].first;
    if(run().status!=S::Mismatch||!run().candidate.empty())return fail(5);
    samples=saved;samples[2].coverageSecond[7]=0;
    if(run().status!=S::Invalid)return fail(6);
    samples=saved;samples[2].coverageFirst[7]=0;samples[2].coverageSecond=samples[2].coverageFirst;
    if(run().status!=S::Invalid)return fail(7);
    samples=saved;samples[2].second[7][0]+=1;
    if(run().status!=S::Invalid)return fail(8);
    samples=saved;++samples[2].after.graphGeneration;
    if(run().status!=S::Invalid)return fail(9);
    samples=saved;samples[1].timeAfter+=.01;
    if(run().status!=S::Invalid)return fail(10);
    samples=saved;
    for(auto& s:samples){s.coverageFirst[0]=s.coverageSecond[0]=1;}
    if(run().status!=S::Unsupported)return fail(11);
    samples=saved;asset.clip.blocks[0].tracks[1]=asset.clip.blocks[0].tracks[0];
    for(auto& s:samples){s.first[7]=s.first[115];s.second=s.first;}
    if(run().status!=S::Ambiguous||!run().candidate.empty())return fail(12);
    std::cout<<"PASS sparse conversion evidence, disjoint holdout, uncovered values, provenance and mismatch gates; synthetic only\n";
}
