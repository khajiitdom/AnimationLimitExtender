#include "RigIdentityEvidence.h"
#include "fixtures/ExtendedSkeletonFixture.h"
#include <iostream>
int main(){
    using namespace ale;using S=RigIdentityStatus;using R=RigSelectionStatus;
    auto fail=[](int n){std::cerr<<"Rig identity regression "<<n<<'\n';return n;};
    auto live=test::ExtendedSkeletonFixture();
    auto rag=live;rag.name="Ragdoll";
    SkeletonCollection c;c.objects=2;c.entries={{128,rag,{}},{4096,live,{}}};
    auto selected=ResolveRigIdentity(c,live);
    if(selected.status!=R::Unique||selected.offset!=4096||
       selected.evidence[0].status!=S::NameMismatch||
       selected.evidence[1].status!=S::Match)return fail(1);
    std::reverse(c.entries.begin(),c.entries.end());
    if(ResolveRigIdentity(c,live).offset!=4096)return fail(2);
    c.entries[1].skeleton=live;
    auto ambiguous=ResolveRigIdentity(c,live);
    if(ambiguous.status!=R::Ambiguous||ambiguous.offset)return fail(3);
    c.entries[1].skeleton.reset();
    if(ResolveRigIdentity(c,live).status!=R::Incomplete)return fail(4);
    c.entries[1].skeleton=rag;c.entries[1].offset=4096;
    if(ResolveRigIdentity(c,live).status!=R::Incomplete)return fail(5);
    auto subset=test::PrefixHypothesis(live);
    if(CompareRigIdentity(subset,live).status!=S::Subset)return fail(6);
    auto altered=live;altered.parents[5]=0;
    if(CompareRigIdentity(altered,live).status!=S::HierarchyMismatch)return fail(7);
    altered=live;std::swap(altered.floatNames[0],altered.floatNames[1]);
    if(CompareRigIdentity(altered,live).status!=S::SlotMismatch)return fail(8);
    altered=live;altered.lockTranslation[0]=true;
    if(CompareRigIdentity(altered,live).status!=S::LockMismatch)return fail(9);
    altered=live;altered.reference[5].translation[0]+=1;
    auto diff=CompareRigIdentity(altered,live);
    if(diff.status!=S::ReferenceMismatch||diff.referenceErrors.translation.value!=1||
       diff.referenceErrors.translation.track!=5)return fail(10);
    altered=live;altered.reference[5].rotation={0,0,0,-1};
    if(CompareRigIdentity(altered,live).status!=S::Match)return fail(11);
    altered=live;altered.boneNames[1]=altered.boneNames[0];
    if(CompareRigIdentity(altered,live).status!=S::Invalid)return fail(12);
    // Two leaf bones with a shared parent: swap them and the corresponding
    // references, preserving hierarchy while changing positional order.
    altered=live;
    std::swap(altered.boneNames[101],altered.boneNames[104]);
    std::swap(altered.reference[101],altered.reference[104]);
    // Also swap the full two independent item chains 99..101 and 102..104.
    std::swap(altered.boneNames[99],altered.boneNames[102]);
    std::swap(altered.boneNames[100],altered.boneNames[103]);
    std::swap(altered.reference[99],altered.reference[102]);
    std::swap(altered.reference[100],altered.reference[103]);
    if(CompareRigIdentity(altered,live).status!=S::Reordered)return fail(13);
    std::cout<<"PASS unique rig snapshot selection, ambiguity, topology, order, locks, floats and reference comparisons\n";
    return 0;
}
