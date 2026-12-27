#include "versus_net.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstring>
#include <deque>
#include <iostream>
#include <thread>
#include <vector>
#include <utility>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace bb::versus {
namespace {
#ifdef _WIN32
using Handle=SOCKET;
using Len=int;
constexpr Handle Invalid=INVALID_SOCKET;
bool initialize() {
    static const bool ok=[] { WSADATA w{}; return WSAStartup(MAKEWORD(2,2),&w)==0; }();
    return ok;
}
void release(Handle s) { closesocket(s); }
bool waiting() {
    int n=WSAGetLastError();
    return n==WSAEINPROGRESS || n==WSAEWOULDBLOCK || n==WSAEINTR;
}
bool nonblocking(Handle s) { u_long on=1; return !ioctlsocket(s,FIONBIO,&on); }
bool writable(Handle s) {
    fd_set wr,bad;
    FD_ZERO(&wr); FD_ZERO(&bad); FD_SET(s,&wr); FD_SET(s,&bad);
    timeval tv{};
    return select(0,nullptr,&wr,&bad,&tv)>0;
}
constexpr int SendFlags=0;
#else
using Handle=int;
using Len=socklen_t;
constexpr Handle Invalid=-1;
bool initialize() { return true; }
void release(Handle s) { ::close(s); }
bool waiting() { return errno==EINPROGRESS || errno==EAGAIN || errno==EWOULDBLOCK || errno==EINTR; }
bool nonblocking(Handle s) {
    int flags=fcntl(s,F_GETFL);
    if (flags<0 || fcntl(s,F_SETFL,flags|O_NONBLOCK)) return false;
    return fcntl(s,F_SETFD,FD_CLOEXEC)==0;
}
bool writable(Handle s) {
    pollfd fd{s,POLLOUT,0};
    return ::poll(&fd,1,0)>0;
}
constexpr int SendFlags=MSG_NOSIGNAL;
#endif

// Fixed length, explicit byte order. No packed structs, unbounded payloads,
// filenames, controller state outside the match or game bytes on the wire.
enum Control : uint32_t { OpenRoom=16, EnterRoom, Paired, Hello, Welcome, Reject, Ping, Pong };
enum Refusal : uint32_t { Code=1, Content, Taken, Full, Version, Protocol };
constexpr uint32_t Magic=0x4f424201; // OBB, wire revision 1
constexpr uint32_t Rules=0x00030002; // Shared movement limits affect simulation.
constexpr size_t MaxPackets=128;
using Packet=std::array<char,64>;
uint32_t word(const Packet& p,int n) {
    uint32_t value=0;
    std::memcpy(&value,p.data()+4*n,4);
    return ntohl(value);
}
Packet frame(uint32_t kind,uint32_t a=0,uint32_t b=0,uint32_t c=0,uint32_t d=0) {
    Packet p{};
    int i=0;
    for (auto x : {Magic,kind,a,b,c,d}) {
        uint32_t v=htonl(x);
        std::memcpy(p.data()+i,&v,4);
        i+=4;
    }
    return p;
}
bool event(uint32_t k) { return k>=uint32_t(Event::Pick) && k<=uint32_t(Event::Vote); }
bool validCode(unsigned pin) { return pin>=100000 && pin<=999999; }

class Stream {
    Packet next_{};
    size_t used_=0,sent_=0;
    std::deque<Packet> out_;
public:
    Handle sock=Invalid;
    bool connecting=false;
    unsigned port=0;
    ~Stream() { close(); }
    Stream()=default;
    Stream(const Stream&)=delete;
    Stream& operator=(const Stream&)=delete;
    bool active() const { return sock!=Invalid; }
    void close() {
        if (active()) release(std::exchange(sock,Invalid));
        connecting=false;
        used_=sent_=0;
        out_.clear();
    }
    bool attach(Handle h) {
        close();
        if (h==Invalid) return false;
        if (!nonblocking(h)) { release(h); return false; }
        sock=h;
        int yes=1;
        setsockopt(sock,IPPROTO_TCP,TCP_NODELAY,reinterpret_cast<const char*>(&yes),sizeof(yes));
        return true;
    }
    bool listenOn(const std::string& ip,unsigned number) {
        if (number>65535 || !attach(::socket(AF_INET,SOCK_STREAM,IPPROTO_TCP))) return false;
        sockaddr_in addr{};
        addr.sin_family=AF_INET;
        addr.sin_port=htons(uint16_t(number));
        if (inet_pton(AF_INET,ip.c_str(),&addr.sin_addr)!=1) return false;
        int on=1;
#ifdef _WIN32
        int opt=SO_EXCLUSIVEADDRUSE;
#else
        int opt=SO_REUSEADDR;
#endif
        setsockopt(sock,SOL_SOCKET,opt,reinterpret_cast<const char*>(&on),sizeof(on));
        Len n=sizeof(addr);
        if (::bind(sock,reinterpret_cast<sockaddr*>(&addr),n) || ::listen(sock,8) ||
            getsockname(sock,reinterpret_cast<sockaddr*>(&addr),&n)) return false;
        port=ntohs(addr.sin_port);
        return true;
    }
    bool acceptInto(Stream& dest) {
        Handle h=::accept(sock,nullptr,nullptr);
        return h!=Invalid && dest.attach(h);
    }
    bool dial(in_addr ip,unsigned number) {
        if (number>65535 || !number || !attach(::socket(AF_INET,SOCK_STREAM,IPPROTO_TCP))) return false;
        sockaddr_in addr{};
        addr.sin_family=AF_INET; addr.sin_addr=ip; addr.sin_port=htons(uint16_t(number));
        if (::connect(sock,reinterpret_cast<sockaddr*>(&addr),sizeof(addr))==0) return true;
        return connecting=waiting();
    }
    bool complete() {
        if (!connecting || !writable(sock)) return true;
        int err=0;
        Len n=sizeof(err);
        connecting=false;
        return getsockopt(sock,SOL_SOCKET,SO_ERROR,reinterpret_cast<char*>(&err),&n)==0 && err==0;
    }
    bool flush() {
        if (!active() || connecting) return false;
        while (!out_.empty()) {
            auto& p=out_.front();
            int count=int(::send(sock,p.data()+sent_,int(p.size()-sent_),SendFlags));
            if (count<0) return waiting();
            if (!count) return false;
            sent_+=size_t(count);
            if (sent_==p.size()) { out_.pop_front(); sent_=0; }
        }
        return true;
    }
    bool write(const Packet& p) {
        if (!active() || connecting || out_.size()>=MaxPackets) return false;
        out_.push_back(p);
        return flush();
    }
    // -1 lost/invalid peer, 0 incomplete, 1 complete.
    int read(Packet& p) {
        while (used_<next_.size()) {
            int n=int(::recv(sock,next_.data()+used_,int(next_.size()-used_),0));
            if (n<0) return waiting()?0:-1;
            if (!n) return -1;
            used_+=size_t(n);
        }
        p=next_;
        used_=0;
        return 1;
    }
};
struct Resolution {
    std::atomic<int> state{0};
    in_addr ip{};
};
void resolve(std::shared_ptr<Resolution> result,std::string name) {
    addrinfo hints{}, *answer=nullptr;
    hints.ai_family=AF_INET;
    hints.ai_socktype=SOCK_STREAM;
    bool ok=getaddrinfo(name.c_str(),nullptr,&hints,&answer)==0 && answer;
    if (ok) result->ip=reinterpret_cast<sockaddr_in*>(answer->ai_addr)->sin_addr;
    if (answer) freeaddrinfo(answer);
    result->state.store(ok?1:-1);
}
} // namespace

struct Link::Impl {
    enum Phase { Off, Listening, Lookup, Dialing, Room, Negotiating, Play, Lost };
    Phase phase=Off;
    Connection spec;
    std::string fingerprint, label;
    std::shared_ptr<Resolution> dns;
    Stream listener, peer;
    int local=0;
    unsigned ping=0;
    uint64_t since=0, last=0, echo=0;
    std::deque<Message> queue;

    void enter(Phase value,const char* text,uint64_t now) {
        phase=value;
        label=text;
        since=now;
    }
    bool fail(const char* why) {
        peer.close();
        listener.close();
        enter(Lost,why,0);
        return false;
    }
    bool transmit(const Packet& p) {
        return peer.write(p) || fail("PEER DISCONNECTED");
    }
    bool game(uint32_t kind) {
        Packet p=frame(kind,spec.room,Rules,spec.delay);
        std::copy(fingerprint.begin(),fingerprint.end(),p.begin()+24);
        return transmit(p);
    }
    void handshake(uint64_t now) {
        enter(Negotiating,"CHECKING GAME AND ROOM",now);
        if (local==1) game(Hello);
    }
    void connected(uint64_t now) {
        if (spec.route==Route::RelayHost || spec.route==Route::RelayJoin) {
            enter(Room,local?"JOINING RELAY ROOM":"WAITING AT RELAY",now);
            transmit(frame(local?EnterRoom:OpenRoom,spec.room));
        } else handshake(now);
    }
    void disconnect(const char* why,uint64_t now) {
        if (phase==Negotiating && listener.active()) {
            peer.close();
            enter(Listening,"WAITING FOR PLAYER 2",now);
        } else fail(why);
    }
    void refuse(uint32_t reason,uint64_t now) {
        const char* text=reason==Code?"CHECK THE ROOM CODE":reason==Content?"GAME FILES DO NOT MATCH":
             reason==Taken?"ROOM CODE IN USE":reason==Full?"RELAY BUSY":
             reason==Version?"PLAYER VERSIONS DO NOT MATCH":"INCOMPATIBLE PEER";
        disconnect(text,now);
    }
    bool begin(const Connection& info,const std::string& id,uint64_t now) {
        spec=info;
        local=info.route==Route::Join || info.route==Route::RelayJoin;
        if (!initialize()) return fail("NETWORK UNAVAILABLE");
        if (!validCode(info.room)) return fail("ENTER A SIX DIGIT ROOM CODE");
        if (info.delay<1 || info.delay>MaxDelay) return fail("INVALID INPUT DELAY");
        if (id.size()!=40) return fail("MISSING GAME FILE ID");
        fingerprint=id;
        if (info.route==Route::Host) {
            if (!listener.listenOn(info.address.empty()?"0.0.0.0":info.address,info.port))
                return fail("CANNOT LISTEN ON THIS PORT");
            enter(Listening,"WAITING FOR PLAYER 2",now);
            return true;
        }
        if (info.address.empty() || info.address.size()>253 || !info.port || info.port>65535 ||
            info.address.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-")
                !=std::string::npos) return fail("CHECK ADDRESS AND PORT");
        dns=std::make_shared<Resolution>();
        enter(Lookup,"RESOLVING HOST",now);
        if (inet_pton(AF_INET,info.address.c_str(),&dns->ip)==1) dns->state=1;
        else {
            try { std::thread(resolve,dns,info.address).detach(); }
            catch (...) { return fail("NAME LOOKUP UNAVAILABLE"); }
        }
        return true;
    }

    void receive(const Packet& p,uint64_t now) {
        uint32_t kind=word(p,1), a=word(p,2), b=word(p,3), c=word(p,4), d=word(p,5);
        if (word(p,0)!=Magic) { disconnect("INCOMPATIBLE PLAYER",now); return; }
        if (kind==Reject) { refuse(a,now); return; }
        if (phase==Room && kind==Paired) { handshake(now); return; }
        if (phase==Negotiating && kind==(local?Welcome:Hello)) {
            uint32_t reason=0;
            if (a!=spec.room) reason=Code;
            else if (b!=Rules) reason=Version;
            else if (c<1 || c>MaxDelay) reason=Protocol;
            else if (!std::equal(fingerprint.begin(),fingerprint.end(),p.begin()+24)) reason=Content;
            if (reason) {
                peer.write(frame(Reject,reason));
                refuse(reason,now);
                return;
            }
            if (local==1) spec.delay=c;
            else if (!game(Welcome)) return;
            listener.close();
            enter(Play,"CONNECTED",now);
            last=now;
            return;
        }
        if (phase!=Play) { disconnect("UNEXPECTED HANDSHAKE",now); return; }
        last=now;
        if (kind==Ping) transmit(frame(Pong,a));
        else if (kind==Pong) ping=std::min(9999u,uint32_t(now)-a);
        else if (event(kind) && queue.size()<MaxPackets) queue.push_back({Event(kind),a,b,c,d});
        else fail("INVALID MATCH DATA");
    }
    void poll(uint64_t now) {
        if (phase==Lost || phase==Off) return;
        if (phase==Listening) {
            if (listener.acceptInto(peer)) handshake(now);
            return;
        }
        if (phase!=Play && now-since>(phase==Room && local==0?600000u:15000u)) {
            disconnect("CONNECTION TIMED OUT",now);
            return;
        }
        if (phase==Lookup) {
            int result=dns->state.load();
            if (!result) return;
            if (result<0) { fail("HOST NAME NOT FOUND"); return; }
            if (!peer.dial(dns->ip,spec.port)) { fail("CANNOT CONNECT TO HOST"); return; }
            enter(Dialing,"CONNECTING",now);
        }
        if (phase==Dialing) {
            if (!peer.complete()) { fail("CANNOT CONNECT TO HOST"); return; }
            if (peer.connecting) return;
            connected(now);
        }
        if (phase==Play) {
            if (now-last>15000) { fail("PEER TIMED OUT"); return; }
            if (!echo || now-echo>=1500) {
                echo=now;
                if (!transmit(frame(Ping,uint32_t(now)))) return;
            }
        }
        if (!peer.flush()) { disconnect("PEER DISCONNECTED",now); return; }
        for (size_t i=0; i<MaxPackets && peer.active(); ++i) {
            Packet p;
            int result=peer.read(p);
            if (!result) break;
            if (result<0) { disconnect("PEER DISCONNECTED",now); return; }
            receive(p,now);
        }
    }
};

Link::Link() : p_(std::make_unique<Impl>()) {}
Link::~Link()=default;
bool Link::open(const Connection& spec,const std::string& id,uint64_t now) {
    close();
    return p_->begin(spec,id,now);
}
void Link::poll(uint64_t now) { p_->poll(now); }
void Link::close() { p_=std::make_unique<Impl>(); }
bool Link::send(Message m) {
    return ready() && event(uint32_t(m.kind)) && p_->transmit(frame(uint32_t(m.kind),m.a,m.b,m.c,m.d));
}
bool Link::pop(Message& m) {
    // An orderly close can follow the last match packet immediately.
    // Deliver complete events before the owner handles a lost connection.
    if (p_->queue.empty()) return false;
    m=p_->queue.front();
    p_->queue.pop_front();
    return true;
}
bool Link::ready() const { return p_->phase==Impl::Play; }
bool Link::failed() const { return p_->phase==Impl::Lost; }
const std::string& Link::status() const { return p_->label; }
int Link::seat() const { return p_->local; }
unsigned Link::delay() const { return p_->spec.delay; }
unsigned Link::boundPort() const { return p_->listener.port; }
unsigned Link::pingMs() const { return p_->ping; }

#ifdef BB_RELAY
// The optional relay only pairs outbound connections. No file access, public
// room list, accounts, chat, persistent storage or general-purpose forwarding.
int serve(const std::string& address,unsigned port,bool once) {
    constexpr int Capacity=24;
    struct Client {
        Stream io;
        uint64_t last=0;
        int partner=-1;
        unsigned room=0;
    };
    std::array<Client,Capacity> clients;
    Stream listener;
    if (!initialize() || !listener.listenOn(address,port)) {
        std::cerr<<"Could not listen on the requested IPv4 address and TCP port.\n";
        return 2;
    }
    std::cout<<"OpenBattleBlitz relay listening on "<<address<<":"<<listener.port<<std::endl;
    bool paired=false;
    auto drop=[&](int i) {
        auto clear=[&](int n) {
            auto& c=clients[n];
            c.io.close();
            c.partner=-1;
            c.room=0;
        };
        int j=clients[i].partner;
        clear(i);
        if (j>=0) clear(j);
    };
    auto reject=[&](int i,unsigned reason) {
        clients[i].io.write(frame(Reject,reason));
        drop(i);
    };
    for (;;) {
        using namespace std::chrono;
        auto now=uint64_t(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
        if (!once || !paired) {
            auto free=std::find_if(clients.begin(),clients.end(),[](auto& c){ return !c.io.active(); });
            if (free!=clients.end()) {
                if (listener.acceptInto(free->io)) free->last=now;
            } else {
                Stream extra;
                if (listener.acceptInto(extra)) extra.write(frame(Reject,Full));
            }
        }
        bool live=false;
        for (int i=0;i<Capacity;++i) {
            auto& c=clients[i];
            if (!c.io.active()) continue;
            if (!c.io.flush() || now-c.last>(c.partner>=0?24000u:c.room?605000u:12000u)) {
                drop(i);
                continue;
            }
            for (int n=0;n<32 && c.io.active();++n) {
                Packet p;
                int result=c.io.read(p);
                if (!result) break;
                if (result<0 || word(p,0)!=Magic) { drop(i); break; }
                uint32_t k=word(p,1), room=word(p,2);
                if (c.partner>=0) {
                    if ((!event(k) && (k<Hello || k>Pong)) || !clients[c.partner].io.write(p)) {
                        drop(i);
                        break;
                    }
                    c.last=now;
                    continue;
                }
                if (c.room || !validCode(room) || (k!=OpenRoom && k!=EnterRoom)) {
                    reject(i,Protocol);
                    break;
                }
                int host=-1;
                for (int j=0;j<Capacity;++j)
                    if (clients[j].room==room) { host=j; break; }
                if (k==OpenRoom) {
                    if (host>=0) reject(i,Taken);
                    else c.room=room;
                } else if (host<0 || clients[host].partner>=0) {
                    reject(i,Code);
                } else {
                    auto& other=clients[host];
                    c.partner=host;
                    other.partner=i;
                    other.last=c.last=now;
                    if (!other.io.write(frame(Paired)) || !c.io.write(frame(Paired))) drop(i);
                    else paired=true;
                }
            }
            if (c.partner>=0) live=true;
        }
        if (once && paired && !live) return 0;
        std::this_thread::sleep_for(milliseconds(2));
    }
}
#endif

} // namespace bb::versus
