#include "platform/versus_net.hpp"
#include <charconv>
#include <iostream>
#include <string_view>

int main(int argc,char** argv) {
    std::string address="0.0.0.0";
    unsigned port=bb::versus::DefaultPort;
    bool once=false;
    for (int i=1;i<argc;++i) {
        std::string_view opt=argv[i];
        if (opt=="--bind" && i+1<argc) address=argv[++i];
        else if (opt=="--once") once=true;
        else if (opt=="--port" && i+1<argc) {
            std::string_view number=argv[++i];
            auto end=number.data()+number.size();
            auto n=std::from_chars(number.data(),end,port);
            if (n.ec!=std::errc{} || n.ptr!=end || port>65535) {
                std::cerr<<"Invalid port\n";
                return 2;
            }
        } else {
            std::cout<<"bb_relay [--bind IPv4] [--port 27886] [--once]\n"
                       "Pairs two players per six-digit room. Default bind is all IPv4 interfaces.\n"
                       "Use --bind 127.0.0.1 for local tests. No game files required.\n";
            return opt=="--help"?0:2;
        }
    }
    return bb::versus::serve(address,port,once);
}
