#include "CatalogBinding.h"
#include "InterleavedRead.h"
#include "InterleavedVerify.h"
#include "AnimationClassSummary.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>
namespace fs=std::filesystem;
int main(int argc,char** argv){
    if(argc<2){std::cerr<<"Usage: ALEHkxInspect <file.hkx> [file.hkx ...]\n";return 2;}
    unsigned accepted=0,unsupported=0,decoded=0;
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
        ++accepted;
    }
    std::cout<<"structuralAccepted="<<accepted<<" unsupported="<<unsupported
        <<" decoded="<<decoded<<" playbackVerified=0\n";
    return unsupported?1:0;
}
