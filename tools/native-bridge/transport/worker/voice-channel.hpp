#pragma once
#include "../../session-limits.hpp"
#include <array>
#include <chrono>
#include <cstdint>
#include <deque>
#include <mutex>
#include <optional>

namespace stonks::voice {
using Id=std::uint64_t;
using Clock=std::chrono::steady_clock;
using Frame=std::array<unsigned char,160>; // 20 ms of 8 kHz mono G.711 mu-law

// These are connection generations assigned by this worker. They are never
// read from the wire. A reconnect always creates a new generation.
struct Route { Id first=0,second=0,call=0; };
using Routes=std::array<Route,stonks::PlayerCapacity/2>;

// One guest's ephemeral media. Game actions and saves never contain samples.
class Channel {
    struct Packet { Frame frame; Clock::time_point at; };
    std::deque<Packet> incoming,outgoing;
    std::mutex mutex;
    Id current=0;
    Clock::time_point lastArrival{};
    bool priming=true;
    static void Push(std::deque<Packet>& queue,const Frame& frame){
        if(queue.size()>=4)queue.pop_front();
        queue.push_back({frame,Clock::now()});
    }
    static std::optional<Frame> Pop(std::deque<Packet>& queue){
        while(!queue.empty()){
            auto p=queue.front();queue.pop_front();
            if(Clock::now()-p.at<std::chrono::milliseconds(100))return p.frame;
        }
        return {};
    }
    bool Active(Id id)const{return id&&current==id;}
public:
    void Grant(Id id){
        std::lock_guard lock(mutex);
        incoming.clear();outgoing.clear();
        current=id;priming=true;
    }
    bool Live(Id id){
        std::lock_guard lock(mutex);return Active(id);
    }
    void Record(Id id,const Frame& frame){
        std::lock_guard lock(mutex);if(Active(id))Push(outgoing,frame);
    }
    void Receive(Id id,const Frame& frame){
        std::lock_guard lock(mutex);
        if(!Active(id))return;
        const auto now=Clock::now();
        if(now-lastArrival>=std::chrono::milliseconds(100))priming=true;
        lastArrival=now;
        Push(incoming,frame);
    }
    std::optional<Frame> Send(Id id){
        std::lock_guard lock(mutex);return Active(id)?Pop(outgoing):std::nullopt;
    }
    std::optional<Frame> Play(Id id){
        std::lock_guard lock(mutex);
        if(!Active(id)||incoming.empty())return {};
        // Start each talk burst with a frame of headroom for packet jitter.
        if(priming&&incoming.size()==1&&Clock::now()-incoming.front().at<std::chrono::milliseconds(30))return {};
        priming=false;
        return Pop(incoming);
    }
};
}
