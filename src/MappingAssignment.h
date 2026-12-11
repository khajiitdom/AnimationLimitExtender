#pragma once
#include "ImplicitMappingEvidence.h"
namespace ale {
// Offline combinatorial research. A unique assignment under the supplied
// trajectory tolerances is not proof of native bone mapping or provenance.
enum class MappingAssignmentStatus { Invalid, NoCompleteAssignment, Ambiguous, Unique };
struct MappingAssignment {
    MappingAssignmentStatus status=MappingAssignmentStatus::Invalid;
    std::size_t matched=0;
    // Exposed only for a unique complete assignment. Never auto-authorized.
    std::vector<std::uint16_t> candidate;
};
inline const char* MappingAssignmentName(MappingAssignmentStatus s){
    switch(s){
        case MappingAssignmentStatus::Invalid:return "invalid";
        case MappingAssignmentStatus::NoCompleteAssignment:return "no-complete-assignment";
        case MappingAssignmentStatus::Ambiguous:return "ambiguous";
        case MappingAssignmentStatus::Unique:return "unique-candidate";
    }
    return "unknown";
}
inline MappingAssignment ResolveMappingAssignment(const ImplicitMappingReport& report){
    MappingAssignment result;
    const auto n=report.tracks.size(),m=report.bones;
    if(!n||!m||n>512||m>512||report.samples<3||report.samples>32)return result;
    for(const auto& row:report.tracks){
        if(row.candidates.size()>m)return result;
        std::vector<bool> seen(m);
        for(auto b:row.candidates){
            if(b>=m||seen[b])return result;
            seen[b]=true;
        }
    }
    // Augmenting paths find maximum cardinality, including cases where a
    // locally ambiguous track becomes forced by another track's assignment.
    std::vector<int> owner(m,-1),assigned(n,-1);
    auto augment=[&](auto&& self,std::size_t t,std::vector<bool>& visited)->bool{
        for(auto b:report.tracks[t].candidates){
            if(visited[b])continue;
            visited[b]=true;
            if(owner[b]<0||self(self,static_cast<std::size_t>(owner[b]),visited)){
                owner[b]=static_cast<int>(t);assigned[t]=b;return true;
            }
        }
        return false;
    };
    for(std::size_t t=0;t<n;++t){
        std::vector<bool> visited(m);
        if(augment(augment,t,visited))++result.matched;
    }
    if(result.matched!=n){result.status=MappingAssignmentStatus::NoCompleteAssignment;return result;}
    // An alternative complete assignment must differ by an alternating
    // cycle or an alternating path ending at an unused bone. Any edge to
    // an unused bone already permits a different complete assignment.
    // Otherwise test the directed dependency graph for a cycle.
    std::vector<unsigned char> color(n,0);
    auto alternative=[&](auto&& self,std::size_t t)->bool{
        color[t]=1;
        for(auto b:report.tracks[t].candidates){
            if(b==assigned[t])continue;
            if(owner[b]<0)return true;
            auto u=static_cast<std::size_t>(owner[b]);
            if(color[u]==1||(color[u]==0&&self(self,u)))return true;
        }
        color[t]=2;return false;
    };
    for(std::size_t t=0;t<n;++t)
        if(!color[t]&&alternative(alternative,t)){
            result.status=MappingAssignmentStatus::Ambiguous;return result;
        }
    result.status=MappingAssignmentStatus::Unique;
    for(auto b:assigned)result.candidate.push_back(static_cast<std::uint16_t>(b));
    return result;
}
}
