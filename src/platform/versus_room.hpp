#pragma once
#include "versus_fight.hpp"
#include "versus_net.hpp"
#include <deque>

namespace bb::versus {

enum class Phase { Closed, Connect, Select, Loading, Playing, Result, Error };
enum class Vote : uint32_t { Pending, Again, Select };

class Room {
public:
    explicit Room(const GameData& game) : game_(game) {}
    void local(bool cpu);
    void connect(const Connection& spec,uint64_t now);
    void leave();
    // The first input is always the local controller in online play.
    void tick(uint8_t first,uint8_t second,uint64_t now);
    bool choose(int side,int id,bool ready);
    bool arena(int id);
    bool vote(int side,Vote choice);

    Phase phase() const { return phase_; }
    bool peerLeft() const { return phase_==Phase::Result && online_ && link_.failed(); }
    bool online() const { return online_; }
    int seat() const { return online_?link_.seat():0; }
    unsigned port() const { return link_.boundPort(); }
    unsigned delay() const { return online_?link_.delay():0; }
    unsigned ping() const { return link_.pingMs(); }
    bool sampling() const { return !online_ || sent_==unsigned(frames()); }
    bool waiting() const { return stalled_>=5; }
    uint32_t series() const { return serial_; }
    int frames() const { return fight_?fight_->state().tick:0; }
    const std::string& status() const { return error_.empty()?link_.status():error_; }
    const MatchConfig& config() const { return config_; }
    bool locked(int side) const { return locked_[side]; }
    Vote choice(int side) const { return votes_[side]; }
    const std::shared_ptr<Fight>& fight() const { return fight_; }
private:
    const GameData& game_;
    MatchConfig config_;
    std::shared_ptr<Fight> fight_;
    Link link_;
    Phase phase_=Phase::Closed;
    std::string error_;
    bool online_=false;
    bool locked_[2]{};
    Vote votes_[2]{};
    uint32_t serial_=0,sent_=0,received_=0;
    int stalled_=0;
    uint64_t idleSince_=0;
    Message theirEnd_{};
    std::deque<uint8_t> inputs_[2];
    std::deque<uint32_t> hashes_[2];

    void fail(const std::string& why);
    void select();
    void start();
    void finish();
    void receive(Message m);
    void applyVotes();
    void advance(uint8_t buttons);
    void compare();
    void difference(uint32_t frame);
    bool send(Event type,uint32_t b,uint32_t c=0,uint32_t d=0);
};

} // namespace bb::versus
