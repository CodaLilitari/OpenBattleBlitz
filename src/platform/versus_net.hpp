#pragma once
#include <cstdint>
#include <memory>
#include <string>

namespace bb::versus {
constexpr unsigned DefaultPort=27886, MaxDelay=6;
enum class Route { Host, Join, RelayHost, RelayJoin };
struct Connection {
    Route route = Route::Host;
    std::string address;
    unsigned port = DefaultPort;
    unsigned room = 0;
    unsigned delay = 3;
};

enum class Event : uint32_t { Pick=1, Loaded, Keys, Finish, Vote };
struct Message {
    Event kind{};
    uint32_t a=0,b=0,c=0,d=0;
};

// Single-owner, nonblocking peer. Resolving a name is the only blocking OS
// operation, so it runs independently and cannot call back into the player.
class Link {
public:
    Link();
    ~Link();
    Link(const Link&) = delete;
    Link& operator=(const Link&) = delete;
    bool open(const Connection& request,const std::string& contentId,uint64_t now);
    void poll(uint64_t now);
    void close();
    bool send(Message message);
    bool pop(Message& message);
    bool ready() const;
    bool failed() const;
    const std::string& status() const;
    int seat() const;
    unsigned delay() const;
    unsigned boundPort() const;
    unsigned pingMs() const;
private:
    struct Impl;
    std::unique_ptr<Impl> p_;
};

#ifdef BB_RELAY
int serve(const std::string& address,unsigned port,bool once);
#endif
} // namespace bb::versus
