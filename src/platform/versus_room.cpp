#include "versus_room.hpp"
#include <algorithm>

namespace bb::versus {

void Room::leave() {
    link_.close();
    fight_.reset();
    phase_=Phase::Closed;
    config_={};
    online_=false;
    serial_=0;
    error_.clear();
    stalled_=0;
    idleSince_=0;
}

void Room::local(bool cpu) {
    leave();
    config_.cpu=cpu;
    select();
}

void Room::connect(const Connection& spec,uint64_t now) {
    leave();
    online_=true;
    phase_=Phase::Connect;
    if (!link_.open(spec,game_.contentSha1,now)) fail(link_.status());
}

void Room::fail(const std::string& why) {
    error_=why;
    phase_=Phase::Error;
    link_.close();
    fight_.reset();
}

void Room::difference(uint32_t frame) {
    fail("MATCH DIFFERED AT TICK "+std::to_string(frame));
}

bool Room::send(Event type,uint32_t b,uint32_t c,uint32_t d) {
    if (!online_ || link_.send({type,serial_,b,c,d})) return true;
    if (phase_!=Phase::Result) fail("CONNECTION LOST");
    return false;
}

void Room::select() {
    phase_=Phase::Select;
    locked_[0]=locked_[1]=false;
    votes_[0]=votes_[1]=Vote::Pending;
    fight_.reset();
}

bool Room::choose(int side,int id,bool ready) {
    if (phase_!=Phase::Select || (side!=0 && side!=1) || locked_[side] ||
        (online_ && side!=seat()) || id<1 || id>FighterCount) return false;
    (side?config_.p2:config_.p1)=id;
    locked_[side]=ready;
    if (!send(Event::Pick,id,ready,side?0:config_.arena)) return false;
    if (locked_[0] && locked_[1]) start();
    return true;
}

bool Room::arena(int id) {
    if (phase_!=Phase::Select || locked_[0] || seat()!=0 || id<6 || id>10) return false;
    config_.arena=id;
    return send(Event::Pick,config_.p1,0,id);
}

void Room::start() {
    phase_=Phase::Loading;
    ++serial_;
    sent_=received_=0;
    idleSince_=0;
    theirEnd_={};
    stalled_=0;
    for (int i=0; i<2; ++i) {
        // One neutral prefix on both machines. Ticks are numbered from the
        // same zero on each rematch, with a new series ID and RNG seed.
        inputs_[i].assign(delay(),0);
        hashes_[i].clear();
        votes_[i]=Vote::Pending;
    }
    config_.seed=12345+int(serial_%1000000u);
    fight_.reset();
    fight_=std::make_shared<Fight>(game_,config_);
    if (!fight_->ready()) { fail(fight_->error()); return; }
    if (!online_) phase_=Phase::Playing;
    else send(Event::Loaded,fight_->checksum(),delay());
}

bool Room::vote(int side,Vote choice) {
    if (phase_!=Phase::Result || peerLeft() || (side!=0 && side!=1) || (online_ && side!=seat()) ||
        votes_[side]!=Vote::Pending || (choice!=Vote::Again && choice!=Vote::Select)) return false;
    votes_[side]=choice;
    if (config_.cpu) votes_[1]=choice;
    if (!send(Event::Vote,uint32_t(choice))) return false;
    applyVotes();
    return true;
}

void Room::applyVotes() {
    if (votes_[0]==Vote::Pending || votes_[1]==Vote::Pending) return;
    if (votes_[0]==Vote::Again && votes_[1]==Vote::Again) start();
    else select();
}

void Room::compare() {
    while (!hashes_[0].empty() && !hashes_[1].empty()) {
        if (hashes_[0].front()!=hashes_[1].front()) {
            difference(sent_-uint32_t(hashes_[seat()].size()));
            return;
        }
        for (auto& h:hashes_) h.pop_front();
    }
}

void Room::finish() {
    if (theirEnd_.kind!=Event::Finish) return;
    auto tick=uint32_t(frames());
    if (!fight_->finished() && tick<theirEnd_.b) return;
    if (!fight_->finished() || tick!=theirEnd_.b || theirEnd_.c!=unsigned(fight_->state().winner) ||
        theirEnd_.d!=fight_->checksum()) {
        difference(std::min(tick,theirEnd_.b));
        return;
    }
    phase_=Phase::Result;
}

void Room::receive(Message m) {
    const int other=1-seat();
    if (m.a!=serial_) { fail("OUT OF ORDER MATCH"); return; }
    switch (m.kind) {
        case Event::Pick:
            if (phase_!=Phase::Select || locked_[other] || m.b<1 || m.b>FighterCount ||
                m.c>1 || (other?m.d!=0:(m.d<6 || m.d>10))) break;
            if (!other) config_.arena=int(m.d);
            (other?config_.p2:config_.p1)=int(m.b);
            locked_[other]=bool(m.c);
            if (locked_[0] && locked_[1]) start();
            return;
        case Event::Loaded:
            if (phase_!=Phase::Loading || m.c!=delay()) break;
            if (m.b!=fight_->checksum()) { difference(0); return; }
            phase_=Phase::Playing;
            idleSince_=0;
            return;
        case Event::Keys:
            if (phase_!=Phase::Playing || theirEnd_.kind==Event::Finish ||
                m.b!=received_ || m.c>AllButtons || inputs_[other].size()>delay()*2+2) break;
            ++received_;
            inputs_[other].push_back(uint8_t(m.c));
            hashes_[other].push_back(m.d);
            compare();
            return;
        case Event::Finish:
            if (phase_!=Phase::Playing || theirEnd_.kind==Event::Finish ||
                m.b!=received_ || m.c<1 || m.c>3) break;
            theirEnd_=m;
            finish();
            return;
        case Event::Vote:
            if (phase_!=Phase::Result || votes_[other]!=Vote::Pending ||
                (m.b!=uint32_t(Vote::Again) && m.b!=uint32_t(Vote::Select))) break;
            votes_[other]=Vote(m.b);
            applyVotes();
            return;
    }
    fail("INVALID MATCH EVENT");
}

void Room::advance(uint8_t buttons) {
    // Each side contributes one sample per simulation tick, also carrying
    // the logical state immediately before that tick. Never predict a lost
    // input. A delayed peer can neither re-sample nor advance its own clock.
    auto tick=uint32_t(frames());
    if (fight_->finished()) { ++stalled_; return; }
    if (sent_==tick) {
        auto hash=fight_->checksum();
        if (!send(Event::Keys,tick,buttons & AllButtons,hash)) return;
        inputs_[seat()].push_back(buttons & AllButtons);
        hashes_[seat()].push_back(hash);
        ++sent_;
        compare();
        if (phase_==Phase::Error) return;
    }
    if (inputs_[0].empty() || inputs_[1].empty()) { ++stalled_; return; }
    stalled_=0;
    idleSince_=0;
    fight_->advance(inputs_[0].front(),inputs_[1].front());
    for (auto& queue:inputs_) queue.pop_front();
    if (fight_->finished() && !send(Event::Finish,frames(),fight_->state().winner,fight_->checksum())) return;
    finish();
}

void Room::tick(uint8_t first,uint8_t second,uint64_t now) {
    if (phase_==Phase::Closed || phase_==Phase::Error) return;
    if (!online_) {
        if (phase_==Phase::Playing) {
            fight_->advance(first,second);
            if (fight_->finished()) phase_=Phase::Result;
        }
        return;
    }
    if (peerLeft()) return;
    link_.poll(now);
    if (link_.ready() && phase_==Phase::Connect) select();
    // A complete final packet and EOF can arrive in the same OS poll.
    // Validate the ordered events first. Keep only a mutually verified
    // result on disconnect. Losing a peer mid-round still ends the room.
    Message m;
    while (phase_!=Phase::Error && link_.pop(m)) receive(m);
    if (link_.failed()) {
        if (phase_!=Phase::Result) fail(link_.status());
        return;
    }
    if (!link_.ready()) return;
    if (phase_==Phase::Playing) advance(first);
    if (phase_==Phase::Loading || (phase_==Phase::Playing && stalled_)) {
        if (!idleSince_) idleSince_=now;
        else if (now-idleSince_>15000) fail("MATCH TIMED OUT");
    }
}

} // namespace bb::versus
