#pragma once
#include "RejectionRegistry.h"
#include "ReplacementIdentity.h"
#include <memory>
#include <mutex>
#include <map>
namespace ale {
// Completed invocation snapshots, not live project handles. Readers own
// their snapshot; replacement or retirement cannot invalidate a lease.
class RejectionSnapshots {
public:
    struct Snapshot {
        std::uint64_t generation;
        std::string project, directory;
        RejectionRegistry entries;
        ReplacementIdentities candidates;
    };
    using Lease=std::shared_ptr<const Snapshot>;
    bool publish(Lease value) {
        if(!value||!value->generation||value->project.empty()||
            value->directory.empty()||!value->entries.size())return false;
        std::scoped_lock lock(mutex_);
        auto key=std::make_pair(value->project,value->directory);
        auto it=latest_.find(key);
        if(it!=latest_.end()&&it->second->generation>=value->generation)return false;
        if(it==latest_.end()&&latest_.size()>=64)return false;
        latest_.insert_or_assign(std::move(key),std::move(value));
        return true;
    }
    Lease acquire(const std::string& project,const std::string& directory,
                  std::uint64_t generation) const {
        std::scoped_lock lock(mutex_);
        auto it=latest_.find({project,directory});
        return it!=latest_.end()&&it->second->generation==generation?it->second:Lease{};
    }
    void clear(){std::scoped_lock lock(mutex_);latest_.clear();}
private:
    mutable std::mutex mutex_;
    std::map<std::pair<std::string,std::string>,Lease> latest_;
};
}
