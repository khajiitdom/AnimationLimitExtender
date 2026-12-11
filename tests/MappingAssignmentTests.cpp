#include "MappingAssignment.h"
#include <iostream>
int main(){
    using namespace ale;
    using S=MappingAssignmentStatus;
    auto fail=[](int n){std::cerr<<"Mapping assignment regression "<<n<<'\n';return n;};
    auto make=[](std::size_t bones,std::initializer_list<std::vector<std::uint16_t>> rows){
        ImplicitMappingReport r;r.bones=bones;r.samples=3;
        for(const auto& row:rows)r.tracks.push_back({row,false,false});
        return r;
    };
    auto forced=ResolveMappingAssignment(make(3,{{0,1},{0}}));
    if(forced.status!=S::Unique||forced.candidate!=std::vector<std::uint16_t>{1,0})return fail(1);
    if(ResolveMappingAssignment(make(2,{{0,1},{0,1}})).status!=S::Ambiguous)return fail(2);
    if(ResolveMappingAssignment(make(3,{{0,2},{1}})).status!=S::Ambiguous)return fail(3);
    auto impossible=ResolveMappingAssignment(make(3,{{0,1},{0,1},{0,1}}));
    if(impossible.status!=S::NoCompleteAssignment||impossible.matched!=2||!impossible.candidate.empty())return fail(4);
    if(ResolveMappingAssignment(make(2,{{0},{1},{}})).status!=S::NoCompleteAssignment||
       ResolveMappingAssignment(make(2,{{0,0}})).status!=S::Invalid||
       ResolveMappingAssignment(make(2,{{2}})).status!=S::Invalid)return fail(5);
    // Independent exhaustive oracle: every bipartite graph with 1..3
    // tracks and 1..4 bones (including empty rows and overfull cases).
    // Enumerate complete injective assignments, stop after the second.
    unsigned checked=0;
    for(unsigned n=1;n<=3;++n)for(unsigned m=1;m<=4;++m)
        for(unsigned mask=0;mask<(1u<<(n*m));++mask){
            ImplicitMappingReport r;r.bones=m;r.samples=3;r.tracks.resize(n);
            for(unsigned t=0;t<n;++t)for(unsigned b=0;b<m;++b)
                if(mask&(1u<<(t*m+b)))r.tracks[t].candidates.push_back(static_cast<std::uint16_t>(b));
            unsigned solutions=0;
            std::vector<std::uint16_t> path,only;
            auto enumerate=[&](auto&& self,unsigned t,unsigned used)->void{
                if(solutions>=2)return;
                if(t==n){++solutions;only=path;return;}
                for(auto b:r.tracks[t].candidates)if(!(used&(1u<<b))){
                    path.push_back(b);self(self,t+1,used|(1u<<b));path.pop_back();
                }
            };
            enumerate(enumerate,0,0);
            auto result=ResolveMappingAssignment(r);
            const auto expected=solutions==0?S::NoCompleteAssignment:solutions==1?S::Unique:S::Ambiguous;
            if(result.status!=expected||
               (solutions==1?result.candidate!=only:!result.candidate.empty()))return fail(6);
            ++checked;
        }
    // Observed 242/116 cannot be a complete injective mapping, even
    // if every source trajectory matches every target bone.
    ImplicitMappingReport large;large.bones=116;large.samples=13;large.tracks.resize(242);
    for(auto& row:large.tracks)for(unsigned b=0;b<116;++b)
        row.candidates.push_back(static_cast<std::uint16_t>(b));
    auto overfull=ResolveMappingAssignment(large);
    if(overfull.status!=S::NoCompleteAssignment||overfull.matched!=116)return fail(7);
    std::cout<<"PASS mapping assignment; exhaustive graphs="<<checked<<"; no native mapping authorization\n";
    return 0;
}
