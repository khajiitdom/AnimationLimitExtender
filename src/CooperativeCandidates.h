#pragma once
#include "ALECandidateAPI.h"
#include "AdditionalIds.h"
#include <string>
#include <string_view>
#include <map>
#include <vector>
#include <mutex>
#include <tuple>
#include <cstring>
namespace ale {
// Process-scoped, exact producer identities. A project label is NOT a native
// project generation; no inference of cross-producer equivalence.
class CooperativeCandidates {
    using Key=std::tuple<std::uint32_t,std::string,std::string>;
    std::mutex mutex_;
    std::map<Key,std::uint32_t> keys_;
    std::vector<const Key*> ordered_;
    static bool textValid(std::string_view s){
        return !s.empty()&&s.size()<=4096&&s.find('\0')==s.npos&&
            s.find('\n')==s.npos&&s.find('\r')==s.npos;
    }
public:
    std::uint32_t record(std::uint32_t kind,const char* project,std::uint32_t pn,
                         const char* name,std::uint32_t nn)noexcept{
        if(kind<ALE_OAR_BINDING_V1||kind>ALE_INJECTOR_MOTION_V1||
           !project||!name||!pn||!nn||pn>4096||nn>4096)return 0;
        try{
            const std::string_view p(project,pn),n(name,nn);
            if(!textValid(p)||!textValid(n))return 0;
            Key k{kind,std::string(p),std::string(n)};
            std::lock_guard lock(mutex_);
            if(auto i=keys_.find(k);i!=keys_.end())return i->second;
            auto token=AdditionalIds::fromOrdinal(ordered_.size());
            if(!token)return 0;
            auto [i,inserted]=keys_.emplace(std::move(k),*token);
            if(!inserted)return i->second;
            try{ordered_.push_back(&i->first);}
            catch(...){keys_.erase(i);throw;}
            return *token;
        }catch(...){return 0;}
    }
    std::uint32_t copy(std::uint32_t token,ALECandidateInfoV1* info,
        char* project,std::uint32_t pc,char* name,std::uint32_t nc)noexcept{
        if(!info||(!project&&pc)||(!name&&nc))return ALE_CANDIDATE_INVALID_V1;
        *info={};
        try{
            std::lock_guard lock(mutex_);
            auto ordinal=AdditionalIds::ordinal(token);
            if(!ordinal||*ordinal>=ordered_.size())return ALE_CANDIDATE_UNKNOWN_V1;
            const auto& [kind,p,n]=*ordered_[*ordinal];
            *info={kind,static_cast<std::uint32_t>(p.size()+1),static_cast<std::uint32_t>(n.size()+1)};
            if(pc<info->projectBytes||nc<info->nameBytes)return ALE_CANDIDATE_SMALL_V1;
            std::memcpy(project,p.c_str(),info->projectBytes);
            std::memcpy(name,n.c_str(),info->nameBytes);
            return ALE_CANDIDATE_OK_V1;
        }catch(...){return ALE_CANDIDATE_ERROR_V1;}
    }
};
}
