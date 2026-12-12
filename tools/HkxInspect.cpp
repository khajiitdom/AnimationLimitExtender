#include "CatalogBinding.h"
#include "InterleavedRead.h"
#include "InterleavedVerify.h"
#include "AnimationClassSummary.h"
#include "ReferenceFrameRead.h"
#include "AnnotationRead.h"
#include "SplinePoseBinding.h"
#include "SkeletonRead.h"
#include "PoseComparison.h"
#include "TimedPoseReference.h"
#include "ImplicitMappingEvidence.h"
#include "MappingAssignment.h"
#include "MappedPlaybackEvidence.h"
#include <locale>
#include "SplinePlayback.h"
#include "SourceSkeletonBinding.h"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>
namespace fs=std::filesystem;
// Explicitly compare an independently produced interleaved HKX of the
// same animation, not a file inferred to match by its name.
static int CompareFiles(int argc,char** argv){
    if(argc!=8){
        std::cerr<<"Usage: ALEHkxInspect --compare spline.hkx reference.hkx translationTolerance rotationDegreesTolerance scaleTolerance floatTolerance\n";return 2;
    }
    double tolerance[4]{};
    for(unsigned i=0;i<4;++i){
        char* end=nullptr;tolerance[i]=std::strtod(argv[4+i],&end);
        if(end==argv[4+i]||*end||!std::isfinite(tolerance[i])||tolerance[i]<0)return 2;
    }
    auto read=[](const fs::path& path)->std::optional<std::vector<unsigned char>>{
        std::error_code ec;const auto size=fs::file_size(path,ec);
        if(ec||size<64||size>ale::PackMax)return {};
        std::vector<unsigned char> b(static_cast<std::size_t>(size));
        std::ifstream in(path,std::ios::binary);
        if(!in.read(reinterpret_cast<char*>(b.data()),static_cast<std::streamsize>(size)))return {};
        return b;
    };
    auto source=read(argv[2]),reference=read(argv[3]);
    if(!source||!reference){std::cerr<<"Comparison input unreadable\n";return 2;}
    auto sourceView=ale::InspectPack(*source,true);
    auto pack=ale::RelocatePack(*source,sourceView);
    auto clip=ale::ReadSplineClip(pack,sourceView);
    auto expected=ale::ReadInterleavedPose(*reference,ale::InspectPack(*reference,true));
    if(!clip||!expected){std::cerr<<"Comparison input unsupported\n";return 2;}
    auto result=ale::CompareSplineToInterleaved(*clip,*expected);
    if(!result){std::cerr<<"Incompatible dimensions or invalid samples\n";return 2;}
    auto print=[](const char* name,const ale::PoseErrorPeak& peak){
        std::cout<<name<<"="<<peak.value<<" frame="<<peak.frame<<" track="<<peak.track<<"\n";
    };
    std::cout<<"comparisonFrames="<<result->frames<<" tracks="<<result->tracks
        <<" floatTracks="<<result->floatTracks<<" sourceIdentityMustBeVerifiedExternally=1\n";
    print("maxTranslationError",result->translation);
    print("maxRotationErrorDegrees",result->rotationDegrees);
    print("maxScaleError",result->scale);
    print("maxFloatError",result->floats);
    const bool pass=result->within(tolerance[0],tolerance[1],tolerance[2],tolerance[3]);
    std::cout<<"withinSuppliedTolerance="<<pass<<" playbackVerified=0\n";
    return pass?0:1;
}
// Analyze an explicitly identified source rig against a target rig.
static int SourceRigFiles(int argc,char** argv){
    if(argc!=6||std::string_view(argv[5])!="--confirm-source-order"){
        std::cerr<<"Usage: ALEHkxInspect --source-rig animation.hkx source.hkx target.hkx --confirm-source-order\n";
        std::cerr<<"Confirmation requires independently established export-rig provenance, not matching counts.\n";
        return 2;
    }
    auto read=[](const fs::path& path)->std::optional<std::vector<unsigned char>>{
        std::error_code ec;const auto size=fs::file_size(path,ec);
        if(ec||size<64||size>ale::PackMax)return {};
        std::vector<unsigned char> bytes(static_cast<std::size_t>(size));
        std::ifstream in(path,std::ios::binary);
        if(!in.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(size)))return {};
        return bytes;
    };
    auto bytes=read(argv[2]),src=read(argv[3]),dst=read(argv[4]);
    if(!bytes||!src||!dst){std::cerr<<"Source-rig input unreadable\n";return 2;}
    auto source=ale::ReadSkeleton(*src,ale::InspectPack(*src,true));
    auto target=ale::ReadSkeleton(*dst,ale::InspectPack(*dst,true));
    auto view=ale::InspectPack(*bytes,true);
    auto pack=ale::RelocatePack(*bytes,view);
    auto asset=ale::PrepareSplinePlayback(*bytes,view,pack);
    if(!source||!target||!asset){std::cerr<<"Source-rig input unsupported\n";return 2;}
    auto binding=ale::ResolveSourceSkeletonBinding(*asset,*source,*target,true);
    if(!binding){std::cerr<<"Source-rig mapping rejected\n";return 1;}
    for(double t:{0.,asset->clip.duration*.5,asset->clip.duration})
        if(!ale::SampleBoundSplinePose(asset->clip,*binding,t,target->reference,
            target->referenceFloats,target->name,false)){
            std::cerr<<"Source-rig pose sampling rejected\n";return 1;
        }
    std::cout<<"sourceBones="<<source->boneNames.size()<<" targetBones="<<target->boneNames.size()
        <<" mappedTracks="<<binding->transformMap.size()<<" mappedFloats="<<binding->floatMap.size()
        <<" externallyAssertedSourceOrder=1 privateSamples=3 nativePlaybackVerified=0\n";
    return 0;
}
// Compare exact timestamps from an independently obtained reference.
static int CompareSampleFiles(int argc,char** argv){
    if(argc!=9||std::string_view(argv[8])!="--confirm-reference-identity"){
        std::cerr<<"Usage: ALEHkxInspect --compare-samples animation.hkx reference.txt translationTolerance rotationDegreesTolerance scaleTolerance floatTolerance --confirm-reference-identity\n";
        return 2;
    }
    double tolerance[4]{};
    for(unsigned i=0;i<4;++i){
        char* end=nullptr;tolerance[i]=std::strtod(argv[4+i],&end);
        if(end==argv[4+i]||*end||!std::isfinite(tolerance[i])||tolerance[i]<0)return 2;
    }
    std::error_code ec;const auto size=fs::file_size(argv[2],ec);
    if(ec||size<64||size>ale::PackMax)return 2;
    std::vector<unsigned char> bytes(static_cast<std::size_t>(size));
    std::ifstream file(argv[2],std::ios::binary);
    if(!file.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(size)))return 2;
    const auto refSize=fs::file_size(argv[3],ec);
    if(ec||refSize>128ULL*1024*1024)return 2;
    std::ifstream in(argv[3]);in.imbue(std::locale::classic());
    auto reference=ale::ReadTimedPoseReference(in);
    auto view=ale::InspectPack(bytes,true);
    auto pack=ale::RelocatePack(bytes,view);
    auto clip=ale::ReadSplineClip(pack,view);
    if(!reference||!clip){std::cerr<<"Reference or clip unsupported\n";return 2;}
    auto result=ale::CompareSplineToTimedReference(*clip,*reference);
    if(!result){std::cerr<<"Reference shape or pose invalid\n";return 2;}
    auto print=[&](const char* name,const ale::PoseErrorPeak& peak){
        std::cout<<name<<"="<<peak.value<<" time="<<reference->times[peak.frame]<<" track="<<peak.track<<"\n";
    };
    std::cout<<"exactSamples="<<result->frames<<" tracks="<<result->tracks
        <<" floatTracks="<<result->floatTracks<<" referenceIdentityExternallyAsserted=1\n";
    print("maxTranslationError",result->translation);print("maxRotationErrorDegrees",result->rotationDegrees);
    print("maxScaleError",result->scale);print("maxFloatError",result->floats);
    const bool pass=result->within(tolerance[0],tolerance[1],tolerance[2],tolerance[3]);
    std::cout<<"withinSuppliedTolerance="<<pass<<" nativePlaybackVerified=0\n";
    return pass?0:1;
}
static int InspectImplicitMapFiles(int argc,char** argv){
    if(argc!=8||std::string_view(argv[7])!="--confirm-independent-bone-order"){
        std::cerr<<"Usage: ALEHkxInspect --inspect-implicit-map animation.hkx bone-reference.txt translationTolerance rotationDegreesTolerance scaleTolerance --confirm-independent-bone-order\n";
        return 2;
    }
    double tolerance[3]{};
    for(unsigned i=0;i<3;++i){
        char* end=nullptr;tolerance[i]=std::strtod(argv[4+i],&end);
        if(end==argv[4+i]||*end||!std::isfinite(tolerance[i])||tolerance[i]<0)return 2;
    }
    std::error_code ec;const auto size=fs::file_size(argv[2],ec);
    if(ec||size<64||size>ale::PackMax)return 2;
    std::vector<unsigned char> bytes(static_cast<std::size_t>(size));
    std::ifstream file(argv[2],std::ios::binary);
    if(!file.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(size)))return 2;
    const auto refSize=fs::file_size(argv[3],ec);
    if(ec||refSize>128ULL*1024*1024)return 2;
    std::ifstream in(argv[3]);in.imbue(std::locale::classic());
    auto reference=ale::ReadTimedPoseReference(in,"ALE_BONE_REFERENCE_V1");
    auto view=ale::InspectPack(bytes,true);
    auto pack=ale::RelocatePack(bytes,view);
    auto binding=ale::ReadSplinePoseBinding(pack,view);
    auto clip=ale::ReadSplineClip(pack,view);
    if(!reference||!clip||!binding||binding->blend!=0||!binding->transformMap.empty()){
        std::cerr<<"Requires supported normal spline clip with omitted transform map and bone reference\n";return 2;
    }
    auto result=ale::InspectImplicitMapping(*clip,*reference,tolerance[0],tolerance[1],tolerance[2],true);
    if(!result){std::cerr<<"Invalid or unsupported comparison\n";return 2;}
    const auto assignment=ale::ResolveMappingAssignment(*result);
    std::cout<<"completeAssignment="<<ale::MappingAssignmentName(assignment.status)
        <<" matchedTracks="<<assignment.matched<<"\n";
    if(assignment.status==ale::MappingAssignmentStatus::Unique){
        std::cout<<"uniqueAssignmentCandidate=";
        for(auto b:assignment.candidate)std::cout<<b<<",";
        std::cout<<"\n";
    }
    unsigned unique=0,ambiguous=0,unmatched=0,collisions=0,prefix=0;
    for(std::size_t i=0;i<result->tracks.size();++i){
        const auto& row=result->tracks[i];
        if(row.candidates.empty())++unmatched;
        else if(row.collision)++collisions;
        else if(row.candidates.size()==1)++unique;
        else ++ambiguous;
        prefix+=row.prefixMatches;
        std::cout<<"track="<<i<<" candidates=";
        for(auto bone:row.candidates)std::cout<<bone<<",";
        std::cout<<" prefixMatch="<<row.prefixMatches<<" collision="<<row.collision<<"\n";
    }
    std::cout<<"tracks="<<result->tracks.size()<<" bones="<<result->bones<<" samples="<<result->samples
        <<" unique="<<unique<<" ambiguous="<<ambiguous<<" unmatched="<<unmatched
        <<" colliding="<<collisions<<" prefixMatches="<<prefix
        <<" referenceProvenanceExternallyAsserted=1 mappingAuthorized=0 nativePlaybackVerified=0\n";
    return 0;
}
static int VerifyMappedPlaybackFiles(int argc,char** argv){
    if(argc!=10||std::string_view(argv[9])!="--confirm-independent-bone-order"){
        std::cerr<<"Usage: ALEHkxInspect --verify-mapped-playback animation.hkx target.hkx fit.txt holdout.txt translationTolerance rotationDegreesTolerance scaleTolerance --confirm-independent-bone-order\n";
        return 2;
    }
    double tolerance[3]{};
    for(unsigned i=0;i<3;++i){
        char* end=nullptr;tolerance[i]=std::strtod(argv[6+i],&end);
        if(end==argv[6+i]||*end||!std::isfinite(tolerance[i])||tolerance[i]<0)return 2;
    }
    auto read=[](const fs::path& path)->std::optional<std::vector<unsigned char>>{
        std::error_code ec;const auto size=fs::file_size(path,ec);
        if(ec||size<64||size>ale::PackMax)return {};
        std::vector<unsigned char> bytes(static_cast<std::size_t>(size));
        std::ifstream in(path,std::ios::binary);
        if(!in.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(size)))return {};
        return bytes;
    };
    auto readRef=[](const fs::path& path)->std::optional<ale::TimedPoseReference>{
        std::error_code ec;auto size=fs::file_size(path,ec);
        if(ec||size>128ULL*1024*1024)return {};
        std::ifstream in(path);in.imbue(std::locale::classic());
        return ale::ReadTimedPoseReference(in,"ALE_BONE_REFERENCE_V1");
    };
    auto bytes=read(argv[2]),skeleton=read(argv[3]);
    auto fit=readRef(argv[4]),holdout=readRef(argv[5]);
    if(!bytes||!skeleton||!fit||!holdout)return 2;
    auto target=ale::ReadSkeleton(*skeleton,ale::InspectPack(*skeleton,true));
    auto view=ale::InspectPack(*bytes,true);
    auto pack=ale::RelocatePack(*bytes,view);
    auto asset=ale::PrepareSplinePlayback(*bytes,view,pack);
    if(!asset||!target)return 2;
    const auto result=ale::VerifyMappedPlayback(*asset,*target,*fit,*holdout,
        tolerance[0],tolerance[1],tolerance[2],true);
    const bool passed=result.status==ale::MappedPlaybackStatus::Passed;
    std::cout<<"mappedPlayback="<<(passed?"PASS":"INCONCLUSIVE")
        <<" status="<<static_cast<unsigned>(result.status)
        <<" samples="<<result.samples<<" mappedBones="<<result.bones
        <<" structurallyMappedFloatSlots="<<result.floatSlots
        <<" translationError="<<result.errors.translation.value
        <<" rotationErrorDegrees="<<result.errors.rotationDegrees.value
        <<" scaleError="<<result.errors.scale.value
        <<" externalProvenanceAsserted=1 mappingAuthorized=0 nativePlaybackVerified=0\n";
    return passed?0:1;
}
static int ListSkeletons(int argc,char** argv){
    if(argc!=3){std::cerr<<"Usage: ALEHkxInspect --list-skeletons rig.hkx\n";return 2;}
    std::error_code ec;auto size=fs::file_size(argv[2],ec);
    if(ec||size<64||size>ale::PackMax)return 2;
    std::vector<unsigned char> bytes(static_cast<std::size_t>(size));
    std::ifstream in(argv[2],std::ios::binary);
    if(!in.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(size)))return 2;
    auto collection=ale::ReadSkeletons(bytes,ale::InspectPack(bytes,true));
    std::cout<<"skeletonObjects="<<collection.objects<<" complete="<<collection.complete()
        <<" reason="<<collection.reason<<" rigRoleSelected=0\n";
    for(const auto& entry:collection.entries){
        std::cout<<"objectOffset="<<entry.offset;
        if(!entry.skeleton){std::cout<<" rejected="<<entry.reason<<"\n";continue;}
        const auto& s=*entry.skeleton;
        std::cout<<" skeleton="<<s.name<<" bones="<<s.boneNames.size()
            <<" floats="<<s.floatNames.size()<<"\n";
        for(std::size_t i=0;i<s.boneNames.size();++i)
            std::cout<<"  bone="<<i<<" parent="<<s.parents[i]<<" name="<<s.boneNames[i]<<"\n";
        for(std::size_t i=0;i<s.floatNames.size();++i)
            std::cout<<"  float="<<i<<" name="<<s.floatNames[i]<<"\n";
    }
    return collection.complete()?0:1;
}
int main(int argc,char** argv){
    if(argc>1&&std::string_view(argv[1])=="--list-skeletons")return ListSkeletons(argc,argv);
    if(argc>1&&std::string_view(argv[1])=="--verify-mapped-playback")return VerifyMappedPlaybackFiles(argc,argv);
    if(argc>1&&std::string_view(argv[1])=="--inspect-implicit-map")return InspectImplicitMapFiles(argc,argv);
    if(argc>1&&std::string_view(argv[1])=="--compare-samples")return CompareSampleFiles(argc,argv);
    if(argc>1&&std::string_view(argv[1])=="--compare")return CompareFiles(argc,argv);
    if(argc>1&&std::string_view(argv[1])=="--source-rig")return SourceRigFiles(argc,argv);
    if(argc<2){std::cerr<<"Usage: ALEHkxInspect [--skeleton file.hkx [--confirm-source-order]] <file.hkx> [file.hkx ...]\n";return 2;}
    int first=1;
    std::optional<ale::SkeletonData> target;
    bool confirmed=false;
    if(std::string_view(argv[first])=="--skeleton"){
        if(argc<4)return 2;
        std::error_code ec;
        const auto size=fs::file_size(argv[2],ec);
        if(ec||size<64||size>ale::PackMax)return 2;
        std::vector<unsigned char> bytes(static_cast<std::size_t>(size));
        std::ifstream file(argv[2],std::ios::binary);
        if(!file.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(size)))return 2;
        target=ale::ReadSkeleton(bytes,ale::InspectPack(bytes,true));
        if(!target){std::cerr<<"Skeleton layout unsupported\n";return 2;}
        first=3;
        if(first<argc&&std::string_view(argv[first])=="--confirm-source-order"){confirmed=true;++first;}
        if(first>=argc)return 2;
        std::cout<<"targetSkeleton="<<target->name<<" bones="<<target->reference.size()
            <<" floatSlots="<<target->referenceFloats.size()
            <<" sourceOrderAsserted="<<confirmed<<"\n";
    }
    std::size_t boundSampled=0,boundRejected=0,stepSampled=0,stepRejected=0;
    unsigned accepted=0,unsupported=0,decoded=0,referenceDecoded=0,referenceRejected=0;
    std::size_t splinePoseDecoded=0,splinePoseRejected=0,splineBlocksDecoded=0,splineFloatFiles=0,splineFloatSamples=0,bindingDecoded=0,bindingRejected=0;
    std::size_t referenceSamples=0,annotationFiles=0,annotationRejected=0,annotationEvents=0,annotationOutside=0,timelineEvents=0;
    for(int i=first;i<argc;++i){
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
        std::optional<ale::ExtractedAnnotations> annotations;
        std::optional<ale::ExtractedReferenceFrame> ref;
        if(metadata.spline||metadata.interleaved){
            annotations=ale::ReadAnnotations(bytes,parsed);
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
            ref=ale::ReadReferenceFrame(bytes,parsed);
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
        auto binding=ale::ReadSplinePoseBinding(pack,parsed);
        if(binding){
            ++bindingDecoded;
            std::cout<<"  bindingSkeleton="<<binding->skeletonName
                <<" blend="<<binding->blend<<" floatMap=";
            for(auto slot:binding->floatMap)std::cout<<slot<<",";
            std::cout<<" targetSkeletonVerified=0\n";
        }else{
            ++bindingRejected;
            std::cout<<"  bindingMetadata=unsupported\n";
        }
        auto clip=ale::ReadSplineClip(pack,parsed);
        bool poseOK=bool(clip);
        std::size_t clipFloatSamples=0;
        if(clip){
            for(std::size_t i=0;i<clip->blocks.size();++i){
                const auto& block=clip->blocks[i];
                if(!block.sample(0)||!block.sample(block.duration*.5)||!block.sample(block.duration)){
                    poseOK=false;break;
                }
                ++splineBlocksDecoded;
                clipFloatSamples+=block.floats.size()*3;
                const double frame=double(i)*(clip->maxFrames-1);
                const double time=clip->duration*(frame/(clip->frames-1));
                if(!clip->sample(time)){poseOK=false;break;}
            }
            if(!clip->sample(0)||!clip->sample(clip->duration*.5)||
               !clip->sample(clip->duration))poseOK=false;
        }
        if(poseOK&&annotations&&(!metadata.referenceFrame||ref)){
            const auto* motion=ref?&*ref:nullptr;
            auto firstStep=ale::AdvanceSplinePlayback(*clip,*annotations,motion,
                0,clip->duration*.5,false);
            auto loopStep=ale::AdvanceSplinePlayback(*clip,*annotations,motion,
                clip->duration*.75,clip->duration*.5,true);
            if(firstStep&&loopStep&&loopStep->loops==1)++stepSampled;
            else ++stepRejected;
            std::cout<<"  offlinePlaybackStep="<<(firstStep&&loopStep&&loopStep->loops==1?"sampled":"unsupported")<<"\n";
        }else ++stepRejected;
        if(target){
            bool boundOK=poseOK&&bool(binding);
            if(boundOK)for(double time:{0.,clip->duration*.5,clip->duration}){
                auto pose=ale::SampleBoundSplinePose(*clip,*binding,time,target->reference,
                    target->referenceFloats,target->name,confirmed);
                if(!pose){boundOK=false;break;}
            }
            if(boundOK)++boundSampled;else ++boundRejected;
            std::cout<<"  targetBoundPose="<<(boundOK?"sampled":"unverified or unsupported")<<"\n";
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
        <<" bindingDecoded="<<bindingDecoded<<" bindingRejected="<<bindingRejected
        <<" boundSampled="<<boundSampled<<" boundRejected="<<boundRejected
        <<" stepSampled="<<stepSampled<<" stepRejected="<<stepRejected
        <<" playbackVerified=0\n";
    return (unsupported||referenceRejected||annotationRejected||splinePoseRejected||bindingRejected||boundRejected||stepRejected)?1:0;
}
