#pragma once
#include "IndependentPlaybackSession.h"
#include <compare>
#include <limits>
#include <map>

namespace ale {
// Main-thread, portable session ownership. Actor/graph IDs are caller-issued
// logical lifetime identities, not native pointers. The future adapter must
// explicitly invalidate on graph teardown and use fresh graph generations.
// No dispatch, hooks, native graph writes or slot allocation.
class PlaybackSessionTable {
public:
    struct Key {
        std::uint64_t actor=0,graphGeneration=0,clipInstance=0;
        auto operator<=>(const Key&) const = default;
    };
    struct Ticket {
        Key key;
        std::uint64_t serial=0;
        bool operator==(const Ticket&)const=default;
    };
private:
    struct Entry {
        std::uint64_t serial;
        IndependentPlaybackSession session;
    };
    std::map<Key,Entry> entries_;
    std::uint64_t next_=1;
public:
    PlaybackSessionTable()=default;
    PlaybackSessionTable(const PlaybackSessionTable&)=delete;
    PlaybackSessionTable& operator=(const PlaybackSessionTable&)=delete;
    std::size_t size()const noexcept{return entries_.size();}
    std::optional<Ticket> attach(Key key,IndependentPlaybackSession session){
        if(!key.actor||!key.graphGeneration||!key.clipInstance||
           next_==(std::numeric_limits<std::uint64_t>::max)()||
           entries_.contains(key))return {};
        const auto serial=next_++;
        entries_.emplace(key,Entry{serial,std::move(session)});
        return Ticket{key,serial};
    }
    std::optional<SplinePlaybackStep> tick(Ticket ticket,double elapsed){
        auto it=entries_.find(ticket.key);
        if(it==entries_.end()||it->second.serial!=ticket.serial)return {};
        return it->second.session.tick(elapsed);
    }
    bool detach(Ticket ticket){
        auto it=entries_.find(ticket.key);
        if(it==entries_.end()||it->second.serial!=ticket.serial)return false;
        entries_.erase(it);return true;
    }
    std::size_t invalidateGraph(std::uint64_t actor,std::uint64_t generation){
        const auto old=entries_.size();
        for(auto it=entries_.lower_bound(Key{actor,generation,0});
            it!=entries_.end()&&it->first.actor==actor&&it->first.graphGeneration==generation;)
            it=entries_.erase(it);
        return old-entries_.size();
    }
    // Loading a save invalidates every graph session. Serial numbers are
    // never reset, so previously queued tickets cannot address new sessions.
    void clear() noexcept {entries_.clear();}
};
}
