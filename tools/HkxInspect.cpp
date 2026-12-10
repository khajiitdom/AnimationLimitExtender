#include "CatalogBinding.h"
#include "InterleavedRead.h"
#include "InterleavedVerify.h"
#include "AnimationClassSummary.h"
#include "ReferenceFrameRead.h"
#include "AnnotationRead.h"
#include "SplineBlockDecode.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>
namespace fs=std::filesystem;
int main(int argc,char** argv){
    if(argc<2){std::cerr<<"Usage: ALEHkxInspect <file.hkx> [file.hkx ...]\n";return 2;}
    unsigned accepted=0,unsupported=0,decoded=0,referenceDecoded=0,referenceRejected=0;
    std::size_t splinePoseDecoded=0,splinePoseRejected=0,splineBlocksDecoded=0,splineFloatFiles=0,splineFloatSamples=0;
    std::size_t referenceSamples=0,annotationFiles=0,annotationRejected=0,annotationEvents=0,annotationOutside=0,timelineEvents=0;
    for(int i=1;i<argc;++i){
        const fs::path path(argv[i]);
        std::error_code ec;
        const auto size=fs::file_size(path,ec);
        if(ec||size<64||size>ale::PackMax){
            std::cout<<path<<" : unreadable or outside size limit\n";++unsupported;continue;
        }
        std::ifstream in(path,std::ios::binary);
        std::vector<unsigned char> bytes(static_cast<std::size_t>(size));
        if(!in.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()))){
            std::cout<<path<<" : read failed\n";++unsupported;continue;
        }
        auto parsed=ale::InspectPack(bytes,true);
        if(!parsed.fixups){
            std::cout<<path<<" : unsupported pack: "<<parsed.error<<"\n";++unsupported;continue;
        }
        const auto metadata=ale::SummarizeAnimationClasses(parsed);
        std::cout<<path<<" : splineObjects="<<metadata.spline
            <<" interleavedObjects="<<metadata.interleaved
            <<" bindingObjects="<<metadata.binding
            <<" referenceFrameObjects="<<metadata.referenceFrame<<"\n";
        if(metadata.spline||metadata.interleaved){
            auto annotations=ale::ReadAnnotations(bytes,parsed);
            if(!annotations){++annotationRejected;std::cout<<"  annotations=unsupported\n";}
            else{
                ++annotationFiles;
                annotationEvents+=annotations->eventCount;
                annotationOutside+=annotations->outsideDuration;
                auto timeline=annotations->inRangeTimeline();
                auto events=ale::CollectAnimationEvents(timeline,annotations->duration,
                    annotations->duration,annotations->duration,true);
                if(!events||events->size()!=timeline.size()){
                    ++annotationRejected;
                    std::cout<<"  annotationTimeline=unsupported\n";
                }else timelineEvents+=events->size();
                std::cout<<"  annotationTracks="<<annotations->tracks.size()
                    <<" rawEvents="<<annotations->eventCount
                    <<" outsideDuration="<<annotations->outsideDuration
                    <<" inRangeEvents="<<timeline.size()<<"\n";
            }
        }
        if(metadata.referenceFrame){
            auto ref=ale::ReadReferenceFrame(bytes,parsed);
            if(!ref){++referenceRejected;std::cout<<"  referenceFrame=unsupported\n";}
            else{
                ++referenceDecoded;referenceSamples+=ref->track.samples.size();
                const auto& first=ref->track.samples.front();
                const auto& last=ref->track.samples.back();
                std::cout<<"  referenceFrame=decoded samples="<<ref->track.samples.size()
                    <<" up="<<ref->up[0]<<","<<ref->up[1]<<","<<ref->up[2]
                    <<" forward="<<ref->forward[0]<<","<<ref->forward[1]<<","<<ref->forward[2]
                    <<" rawDelta="<<last.translation[0]-first.translation[0]<<","
                    <<last.translation[1]-first.translation[1]<<","<<last.translation[2]-first.translation[2]
                    <<" rawAngleDelta="<<last.yaw-first.yaw<<"\n";
            }
        }
        if(metadata.spline==0&&metadata.interleaved>0){
            auto clip=ale::ReadInterleavedPose(bytes,parsed);
            if(!clip||!ale::VerifyInterleavedFrames(*clip)){
                std::cout<<"  interleaved extraction unsupported\n";++unsupported;continue;
            }
            std::cout<<"  interleaved frames="<<clip->frames<<" tracks="<<clip->tracks
                <<" offlineSamples="<<clip->frames<<"\n";
            ++decoded;++accepted;continue;
        }
        auto pack=ale::RelocatePack(bytes,parsed);
        if(!pack.linked){
            std::cout<<path<<" : unsupported binding: "<<pack.error<<"\n";++unsupported;continue;
        }
        auto layout=ale::CheckBindingLayout(pack,parsed,ale::BindingLayoutPolicy::OfflineInspection);
        std::cout<<path<<" : tracks="<<pack.tracks<<" floatTracks="<<pack.floatTracks
            <<" duration="<<pack.duration<<" type="<<pack.type
            <<" transformMap="<<pack.transformMap<<" floatMap="<<pack.floatMap;
        if(!layout){
            std::cout<<" layout=unsupported\n";++unsupported;continue;
        }
        std::cout<<" frames="<<layout->frames<<" blocks="<<layout->blocks
            <<" compressedBytes="<<layout->compressedBytes
            <<" mapping="<<(layout->implicitTransformMap?"omitted":"explicit")
            <<" layout=accepted\n";
        if(layout->implicitTransformMap)
            std::cout<<"  skeletonMapping=unverified (omitted map; bone order must be confirmed)\n";
        bool poseOK=true;
        std::size_t clipFloatSamples=0;
        const auto maxFrames=ale::PackU32(pack.bytes.data()+pack.animation+0x40);
        for(std::uint32_t i=0;i<layout->blocks;++i){
            const auto begin=ale::PackU32(pack.bytes.data()+layout->blockOffsets+4ULL*i);
            const auto end=i+1<layout->blocks?
                ale::PackU32(pack.bytes.data()+layout->blockOffsets+4ULL*(i+1)):layout->compressedBytes;
            const auto transformEnd=pack.floatTracks?
                ale::PackU32(pack.bytes.data()+layout->floatOffsets+4ULL*i):end-begin;
            const auto firstFrame=std::uint64_t(i)*(maxFrames-1);
            const auto lastFrame=std::min<std::uint64_t>(maxFrames-1,layout->frames-1-firstFrame);
            auto block=ale::DecodeSplineBlock(
                std::span<const unsigned char>(bytes.data()+layout->compressed+begin,end-begin),
                pack.tracks,pack.floatTracks,layout->mask,transformEnd,double(lastFrame));
            if(!block||!block->sample(0)||!block->sample(double(lastFrame)*.5)||
               !block->sample(double(lastFrame))){
                poseOK=false;std::cout<<"  splineTransformBlock="<<i<<" unsupported\n";break;
            }
            ++splineBlocksDecoded;
            clipFloatSamples+=block->floats.size()*3;
        }
        if(poseOK){
            ++splinePoseDecoded;
            if(pack.floatTracks)++splineFloatFiles;
            splineFloatSamples+=clipFloatSamples;
        }else ++splinePoseRejected;
        std::cout<<"  splinePose="<<(poseOK?"sampled":"unsupported")
            <<" floatTracksDecoded="<<(poseOK?pack.floatTracks:0)<<"\n";
        ++accepted;
    }
    std::cout<<"structuralAccepted="<<accepted<<" unsupported="<<unsupported
        <<" decoded="<<decoded<<" referenceDecoded="<<referenceDecoded
        <<" referenceRejected="<<referenceRejected<<" referenceSamples="<<referenceSamples
        <<" annotationFiles="<<annotationFiles<<" annotationRejected="<<annotationRejected
        <<" annotationEvents="<<annotationEvents<<" annotationOutside="<<annotationOutside
        <<" timelineEvents="<<timelineEvents<<" splinePoseDecoded="<<splinePoseDecoded
        <<" splinePoseRejected="<<splinePoseRejected<<" splineBlocksDecoded="<<splineBlocksDecoded
        <<" splineFloatFiles="<<splineFloatFiles<<" splineFloatSamples="<<splineFloatSamples
        <<" playbackVerified=0\n";
    return (unsupported||referenceRejected||annotationRejected||splinePoseRejected)?1:0;
}
