#pragma once
#include "player_ui.hpp"
#include <atomic>
#include <thread>

namespace bb::updates {
// The command line and original executable remain available for rollback.
// Custom builds, explicitly offline launches and static recompilations opt out.
bool handoff(char** argv=nullptr);

class Client {
public:
    void start(PlayerUi& ui,bool allow);
    void request(PlayerUi& ui);
    void poll(PlayerUi& ui);
    void change(PlayerUi& ui,DirectorEngine& engine,PlayerUi::Action option);
private:
    enum class Status { Idle, Checking, Current, Available, Ready, Failed };
    std::atomic<Status> status_{Status::Idle};
    std::string available_;
    std::jthread thread_;
};
}
