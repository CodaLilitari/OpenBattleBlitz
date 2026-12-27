#include "platform/versus_room.hpp"
#include "extract/zip_reader.hpp"
#include <cassert>
#include <chrono>
#include <iostream>
#include <thread>
using namespace bb;
using namespace bb::versus;

static uint64_t now() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

static uint8_t attacks(int tick) {
    int n=tick%90;
    return uint8_t((n<30?Left:0) | (tick%10<4?Punch:0) | (n==45?Power:0));
}

// Run one endpoint per process to exercise different operating systems,
// optional presentation settings and the actual Android player. Loopback only.
static int endpoint(GameData& data,std::string action,unsigned port) {
    const bool mobile=action=="--mobile-host", join=action=="--join";
    if (!mobile && !join && action!="--host") return 2;
    if (join && (port==0 || port>65535)) return 2;
    Room room(data);
    room.connect({join?Route::Join:Route::Host,"127.0.0.1",port,424256,3},now());
    if (!join) std::cout<<"PORT "<<room.port()<<std::endl;
    auto timeout=now()+(mobile?1400000:160000);
    int completed=0,last=0;
    bool sawPower=false;
    Phase prior=Phase::Closed;
    while (now()<timeout) {
        auto phase=room.phase();
        if (phase!=prior) {
            std::cout<<"phase "<<int(phase)<<" "<<room.status()<<" t="<<room.frames()<<std::endl;
            prior=phase;
        }
        if (phase==Phase::Select && !room.locked(room.seat())) {
            if (!join) assert(room.arena(9));
            assert(room.choose(room.seat(),join?Blackfire:Terra,true));
        }
        if (phase==Phase::Playing && last!=room.frames()) {
            auto& s=room.fight()->state();
            if (s.side[1].fx==1 && (s.side[1].held&Power)) {
                sawPower=true;
                std::cout<<"P2 power "<<room.frames()<<std::endl;
            }
            if (room.frames()%120==0)
                std::cout<<"tick "<<s.tick<<" hp "<<s.side[0].hp<<" "<<s.side[1].hp
                         <<" hash "<<room.fight()->checksum()<<std::endl;
            if (mobile && (s.side[0].hp<1000 || sawPower)) completed=room.frames();
            last=room.frames();
        }
        if (phase==Phase::Result) {
            assert(!mobile && sawPower);
            if (!join) {
                auto end=now()+8000;
                // The guest closes as soon as both finishes have arrived.
                // The host must still be able to display the verified score.
                while (!room.peerLeft() && now()<end) {
                    room.tick(0,0,now());
                    assert(room.phase()==Phase::Result);
                    std::this_thread::sleep_for(std::chrono::milliseconds(2));
                }
                assert(room.peerLeft() && !room.vote(0,Vote::Again));
            }
            std::cout<<"final "<<room.frames()<<" "<<room.fight()->state().winner<<" "
                     <<room.fight()->checksum()<<std::endl;
            return 0;
        }
        if (phase==Phase::Error) {
            if (mobile && completed>=110 && sawPower && room.status()=="PEER DISCONNECTED") {
                std::cout<<"Mobile input verified through tick "<<completed<<std::endl;
                return 0;
            }
            return 1;
        }
        auto before=room.frames();
        room.tick(mobile?0:join?attacks(before):before%148==120?Power:0,0,now());
        if (mobile || before==room.frames()) std::this_thread::sleep_for(std::chrono::milliseconds(mobile?14:1));
    }
    return 3;
}

// A mismatched pre-tick checksum must identify the first bad tick even
// when remote inputs are several frames behind the local sampler.
static void divergence(const GameData& data) {
    Room a(data);
    Link b;
    a.connect({Route::Host,"127.0.0.1",0,424256,3},now());
    assert(b.open({Route::Join,"127.0.0.1",a.port(),424256,3},data.contentSha1,now()));
    uint64_t limit=now()+30000;
    bool locked=false,bad=false;
    Message msg;
    while (a.phase()!=Phase::Error && now()<limit) {
        a.tick(0,0,now());
        b.poll(now());
        if (a.phase()==Phase::Select && b.ready() && !locked) {
            assert(a.choose(0,1,true));
            assert(b.send({Event::Pick,0,6,1,0}));
            locked=true;
        }
        while (b.pop(msg)) {
            if (msg.kind==Event::Keys && msg.b==13) { msg.d^=1; bad=true; }
            if (msg.kind==Event::Loaded || msg.kind==Event::Keys) assert(b.send(msg));
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    assert(bad && a.phase()==Phase::Error && a.status()=="MATCH DIFFERED AT TICK 13");
    std::cout<<"Injected mismatch detected at tick 13\n";
}

int main(int argc,char** argv) {
    if (argc<2) return 2;
    GameData data;
    ZipArchive zip;
    std::string error;
    if (!loadGamePackage(argv[1],zip,error) || !loadGameData(zip,data,error)) {
        std::cerr<<error<<"\n"; return 1;
    }
    if (argc>=3 && argv[2][0]=='-') return endpoint(data,argv[2],argc>=4?std::stoul(argv[3]):0);
    unsigned relay=argc==3?std::stoul(argv[2]):0;
    Room a(data), b(data);
    a.connect({relay?Route::RelayHost:Route::Host,"127.0.0.1",relay,424256,3},now());
    auto timeout=now()+160000;
    for(int i=0;i<20;++i) {
        a.tick(0,0,now()); std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    b.connect({relay?Route::RelayJoin:Route::Join,"127.0.0.1",
               relay?relay:a.port(),424256,2},now());
    auto until=[&](Phase result) {
        int steps=0;
        while (a.phase()!=result || b.phase()!=result) {
            if (now()>timeout || a.phase()==Phase::Error || b.phase()==Phase::Error) {
                std::cerr<<a.status()<<" / "<<b.status()<<" step="<<steps<<"\n"; std::exit(4);
            }
            int old=a.frames()+b.frames();
            // First peer runs ahead and waits. Never invent missing input.
            a.tick(0,0,now());
            if (!(a.frames()>=180 && steps%13<4))
                b.tick(attacks(b.frames()),0,now());
            if (a.frames()+b.frames()==old)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            if (a.frames()>3900 || b.frames()>3900) { std::cerr<<"No KO\n";std::exit(5); }
            ++steps;
        }
    };
    until(Phase::Select);
    assert(a.seat()==0 && b.seat()==1 && a.delay()==3 && b.delay()==3);
    assert(!a.choose(1,12,false) && !b.arena(6) && !b.choose(1,0,true));
    assert(a.arena(8) && a.choose(0,2,true));
    assert(b.choose(1,2,true));
    until(Phase::Result);
    assert(a.fight()->state().winner==2 && b.fight()->state().winner==2);
    assert(a.fight()->checksum()==b.fight()->checksum() && a.frames()==b.frames());
    std::cout<<"P2 won on "<<arenas[b.config().arena-6]<<" in "<<b.frames()
             <<" ticks, both peers "<<a.fight()->checksum()<<std::endl;
    assert(a.vote(0,Vote::Again) && b.vote(1,Vote::Again));
    until(Phase::Playing);
    assert(a.series()==2 && b.series()==2);
    until(Phase::Result);
    assert(a.fight()->checksum()==b.fight()->checksum());
    std::cout<<"Rematch "<<a.frames()<<" ticks, both peers "<<a.fight()->checksum()<<std::endl;
    assert(a.vote(0,Vote::Again) && b.vote(1,Vote::Select));
    until(Phase::Select);
    assert(a.choose(0,RedX,true) && b.choose(1,Slade,true));
    until(Phase::Playing);
    assert(a.config()==b.config() && a.config().p2==Slade);
    b.leave();
    for(int i=0;i<200 && a.phase()!=Phase::Error;++i) {
        a.tick(0,0,now());
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    assert(a.phase()==Phase::Error);
    std::cout<<"Reselect and disconnect passed\n";
    if (!relay) divergence(data);
}
