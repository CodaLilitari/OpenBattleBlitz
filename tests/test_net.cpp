#include "platform/versus_net.hpp"
#include <cassert>
#include <chrono>
#include <iostream>
#include <thread>

using namespace bb::versus;

int main(int argc,char** argv) {
    const std::string game(40,'a'), other(40,'b');
    unsigned port=argc==2?std::stoul(argv[1]):0;
    auto hostRoute=port?Route::RelayHost:Route::Host;
    auto joinRoute=port?Route::RelayJoin:Route::Join;
    int checks=0;
    for (int trial=0; trial<3; ++trial) {
        Link host,join;
        uint64_t now=100;
        Connection a{hostRoute,"127.0.0.1",port,431256,3};
        assert(host.open(a,game,now));
        auto endpoint=port?port:host.boundPort();
        assert(endpoint>0);
        for(int i=0;i<20;++i) {
            host.poll(++now); std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        Connection b{joinRoute,"localhost",endpoint,trial==1?121212u:431256u,5};
        assert(join.open(b,trial==2?other:game,now));
        auto step=[&] {
            now+=2;
            host.poll(now); join.poll(now);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        };
        for (int i=0;i<3000 && (!host.ready() || !join.ready()) && !join.failed();++i) step();
        if (trial) {
            assert(!join.ready() && !host.ready());
            assert(join.failed());
            std::cout<<"Rejected "<<(trial==1?"wrong room":"different game")<<" - "<<join.status()<<"\n";
            ++checks;
            continue;
        }
        if (!host.ready() || !join.ready()) {
            std::cerr<<"Failed to pair "<<host.status()<<" / "<<join.status()<<"\n";
            return 3;
        }
        assert(host.delay()==3 && join.delay()==3 && host.seat()==0 && join.seat()==1);
        for (int i=0;i<90;++i) {
            assert(host.send({Event::Keys,1,uint32_t(i),1,425}));
            assert(join.send({Event::Keys,1,uint32_t(i),2,554}));
            step();
        }
        int aRead=0, bRead=0;
        for (int i=0;i<1000 && (aRead<90 || bRead<90);++i) {
            step();
            Message in;
            while (join.pop(in)) {
                assert(in.kind==Event::Keys && in.b==unsigned(aRead) && in.c==1 && in.d==425);
                ++aRead;
            }
            while (host.pop(in)) {
                assert(in.kind==Event::Keys && in.b==unsigned(bRead) && in.c==2 && in.d==554);
                ++bRead;
            }
        }
        assert(aRead==90 && bRead==90);
        host.close();
        for (int i=0;i<200 && !join.failed();++i) step();
        assert(join.failed());
        std::cout<<"Delivered 180 inputs and observed disconnect\n";
        ++checks;
    }
    Link invalid;
    assert(!invalid.open({Route::Join,"",1234,123456,3},game,1));
    assert(!invalid.open({Route::Join,"localhost",1234,12,3},game,1));
    assert(!invalid.open({Route::Host,"127.0.0.1",0,123456,50},game,1));
    std::cout<<checks<<" network trials passed\n";
}
