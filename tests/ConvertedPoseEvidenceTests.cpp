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
    auto preview=ComparedConversionPreview::create(asset,target,key,samples,true,true,true,true);
    if(!preview)return fail(13);
    auto changed=key;++changed.graphGeneration;
    auto frame=preview->sample(key,1);
    if(!frame||frame->bones.size()!=2||frame->bones[0].index!=115||
       frame->bones[1].index!=7||frame->bones[0].translation[0]!=1001||
       frame->bones[1].translation[0]!=2002||!frame->floats.empty()||
       !frame->projectedEvents.empty()||frame->rawMotionDelta||
       preview->sample(changed,1)||preview->sample(key,-1)||preview->sample(key,3))return fail(14);
    if(good.status!=S::Compared||good.candidate!=std::vector<std::uint16_t>{115,7}||
       good.coveredBones!=2||good.comparedSamples!=3)return fail(1);
    if(run(false).status!=S::Invalid||run(true,false).status!=S::Invalid||
       run(true,true,false).status!=S::Invalid||run(true,true,true,false).status!=S::Invalid)return fail(2);
    asset.binding.transformMap={115,7};
    if(run().status!=S::Compared||run().comparedSamples!=7)return fail(3);
    asset.binding.transformMap={7,115};
    if(run().status!=S::Mismatch||!run().candidate.empty()||
       ComparedConversionPreview::create(asset,target,key,samples,true,true,true,true))return fail(4);
    // The preview keeps the original validated map even after caller edits.
    auto retained=preview->sample(key,1);
    if(!retained||retained->bones[0].index!=115||retained->bones[1].index!=7)return fail(15);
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
    // Exercise runtime-sized synthetic fixtures with non-prefix coverage.
    // Reference lanes for all uncovered bones are deliberately invalid.
    for(std::size_t tracks:{97u,99u}){
        PreparedSplinePlayback large;
        large.binding.skeletonName=target.name;large.binding.transforms=tracks;
        large.clip.duration=2;large.clip.frames=2;large.clip.maxFrames=2;large.annotations.duration=2;
        DecodedPoseClip full;full.duration=1;full.tracks.resize(tracks);
        for(std::size_t i=0;i<tracks;++i){
            DecodedCurve c;c.degree=1;c.knots={0,0,1,1};
            const double start=1000+10*double(i);
            c.controls={start,start+2};full.tracks[i].translation[0]=c;
        }
        large.clip.blocks={std::move(full)};
        std::vector<ConvertedPoseSample> batch;
        for(double time:{0.,.25,.5,1.,1.5,1.75,2.}){
            ConvertedPoseSample s;s.before=s.after=key;s.timeBefore=s.timeAfter=time;
            s.coverageFirst.resize(116);
            GraphPoseLanes unwritten;unwritten.fill(std::numeric_limits<float>::quiet_NaN());
            s.first.assign(116,unwritten);
            for(std::size_t i=0;i<tracks;++i){
                const auto bone=(i*5+7)%116;
                s.coverageFirst[bone]=1;
                s.first[bone]={float(1000+10*double(i)+time),0,0,0,0,0,0,1,1,1,1,0};
            }
            s.second=s.first;s.coverageSecond=s.coverageFirst;batch.push_back(std::move(s));
        }
        auto big=ComparedConversionPreview::create(large,target,key,batch,true,true,true,true);
        if(!big)return fail(16);
        auto result=big->sample(key,.75);
        if(!result||result->bones.size()!=tracks)return fail(17);
        for(std::size_t i=0;i<tracks;++i)
            if(result->bones[i].index!=(i*5+7)%116||
               result->bones[i].translation[0]!=float(1000+10*double(i)+.75))return fail(18);
        batch[3].first[7][0]+=1;batch[3].second=batch[3].first;
        if(ComparedConversionPreview::create(large,target,key,batch,true,true,true,true))return fail(19);
    }
    std::cout<<"PASS sparse conversion evidence, disjoint holdout, owned preview, 97/99 tracks, uncovered values, provenance and mismatch gates; synthetic only\n";
}
