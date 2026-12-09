#include "RejectionSnapshots.h"
int main(){
    using namespace ale;
    ReplacementIdentities ids;
    ReplacementIdentity a{1,"idle.hkx","group","asset.hkx",true};
    auto b=a;b.originalIndex=2;
    auto c=a;c.groupPath="other";
    ids.insert(a);ids.insert(a);ids.insert(b);ids.insert(c);
    RejectionRegistry registry;
    auto id=registry.record(a.assetPath);
    if(!id||ids.size()!=3||registry.record(b.assetPath)!=id)return 1;
    RejectionSnapshots store;
    auto snap=std::make_shared<RejectionSnapshots::Snapshot>(
        RejectionSnapshots::Snapshot{1,"Female","Actors",std::move(registry),std::move(ids)});
    if(!store.publish(snap))return 2;
    auto lease=store.acquire("Female","Actors",1);
    if(!lease||lease->candidates.size()!=3||!lease->entries.resolve(*id))return 3;
    store.clear();
    return lease->candidates.size()==3?0:4;
}
