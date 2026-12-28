#include "versus_fight.hpp"
#include <algorithm>
#include <cmath>

namespace bb::versus {
const std::array<Fighter, FighterCount + 1> roster{{
    {"", "", 0, "", "", 0},
    {"ROBIN", "Robin", 1, "DISC THROW", "MOVE_ROBIN_DISC_THROW", 0xffffc344},
    {"RAVEN", "Raven", 2, "TK SPIN", "MOVE_RAVEN_TELEKINETIC_SPIN", 0xff9683ff},
    {"CYBORG", "Cyborg", 3, "SONIC CANNON", "MOVE_CYBORG_SONIC_CANNON", 0xff69e6ff},
    {"STARFIRE", "Starfire", 4, "ENERGY BALL", "MOVE_STARFIRE_ENERGY_BALL", 0xff9afd50},
    {"BEAST BOY", "Beastboy", 5, "RHINO CHARGE", "MOVE_BEASTBOY_RHINO_CHARGE", 0xff62da52},
    {"JINX", "Jinx", 6, "ENERGY SPIN", "MOVE_JINX_ENERGY_SPIN", 0xffff69b5},
    {"GIZMO", "Gizmo", 7, "CANNON", "MOVE_GIZMO_CANNON", 0xffcbe961},
    {"MAMMOTH", "Mammoth", 8, "GROUND PUNCH", "MOVE_MAMMOTH_GROUND_PUNCH", 0xffff944f},
    {"CINDERBLOCK", "Cinderblock", 9, "STOMP", "MOVE_CINDERBLOCK_STOMP", 0xffbad0dd},
    {"PLASMUS", "Plasmus", 10, "SLUDGE THROW", "MOVE_PLASMUS_SLUDGE_THROW", 0xffff759d},
    {"RED X", "Robin", 1, "CROSS STEP", "MOVE_PUNCH", 0xffff4454},
    {"BLACKFIRE", "Starfire", 4, "DARK NOVA", "MOVE_PUNCH", 0xffc37eff},
    {"TERRA", "Jinx", 6, "FAULT LINE", "MOVE_PUNCH", 0xffffd451},
    {"SLADE", "Cyborg", 3, "IRON RUSH", "MOVE_PUNCH", 0xffff8d30},
}};
const std::array<const char*, 5> arenas{{"JINX", "GIZMO", "MAMMOTH", "CINDERBLOCK", "PLASMUS"}};

namespace {
// Mutable cast directories, movie-generated images and script instances must
// be private. The decoded sound banks and undisturbed bitmap payloads can be
// large on mobile, so leave their immutable storage shared.
GameData forkMovie(const GameData& installed) {
    GameData result = installed;
    for (auto& lib : result.castLibs) {
        std::unordered_map<MemberData*, std::shared_ptr<MemberData>> copies;
        auto isolate = [&](std::shared_ptr<MemberData>& member) {
            if (!member) return;
            auto& copy = copies[member.get()];
            if (!copy) {
                copy = std::make_shared<MemberData>(*member);
                copy->borrowedPixels = bool(copy->bitmap);
            }
            member = copy;
        };
        for (auto& [id, member] : lib.members) isolate(member);
        for (auto& [key, member] : lib.byLowerName) isolate(member);
    }
    return result;
}
constexpr int keys[2][6] = {{6, 7, 123, 124, 125, 126}, {180, 181, 182, 183, 184, 185}};
constexpr const char* names[]{"punch", "kick", "left", "right", "down", "up"};
}

Fight::Fight(const GameData& installed, MatchConfig config)
    : config_(config), game_(forkMovie(installed)), vm_(&game_) {
    if (!config_.valid() || !vm_.label("SCREEN_GAME")) {
        error_ = "INVALID MATCH OR MISSING GAME";
        return;
    }
    registerStaticRecompiledScripts(vm_);
    vm_.audio().setVirtualClock(true, 0, true);
    vm_.setRandomSeed(config.seed);
    vm_.startMovie();
    for (int i = 0; i < 3; ++i) step();
    globals_ = vm_.getGlobal("g");
    const auto assets = prop(globals_, "assets");
    const auto classes = prop(globals_, "classes");
    for (const auto& lib : game_.castLibs) {
        if (lib.external)
            vm_.setObjProp(LVal::makeCastLibRef(lib.number), "fileName", LVal::makeString(lib.fileName));
    }
    for (int i = 1; i <= OriginalCount; ++i)
        vm_.callObj("locateMembers", {prop(assets, roster[i].script)}, false);
    vm_.callObj("locateMembers", {prop(assets, "CHAR_SHARED")}, false);

    // The original scoreboard/arena indices must stay in their respective
    // factions even when the two actual combatants are a mirror match.
    const auto& left = roster[config.p1];
    const auto& right = roster[config.p2];
    set(globals_, "titanID", left.base <= 5 ? left.base : 1);
    set(globals_, "villainID", config.arena);
    set(globals_, "playerID", left.base);
    set(globals_, "enemyID", right.base);
    if (!config.cpu) {
        std::string type = std::string("Class_") + right.script;
        vm_.setObjProp(classes, type + "AI", prop(classes, type + "KeyAdapter"));
    }
    vm_.go(LVal::makeString("SCREEN_GAME"));
    step();
    auto main = prop(globals_, "main");
    screen_ = prop(main, "screen");
    bodies_[0] = prop(screen_, "player");
    bodies_[1] = prop(screen_, "enemy");
    if (!bodies_[0].inst || !bodies_[1].inst) {
        error_ = "COULD NOT START FIGHT";
        return;
    }
    auto scene=prop(screen_,"scene");
    left_=prop(scene,"sceneboundsminx").toFloat();
    right_=prop(scene,"sceneboundsmaxx").toFloat();
    panMin_=prop(scene,"viewcenterminx").toFloat();
    panMax_=prop(scene,"viewcentermaxx").toFloat();
    if (!(right_>left_ && panMax_>=panMin_)) {
        error_ = "INVALID ARENA BOUNDS";
        return;
    }
    if (!config.cpu) {
        auto manager = prop(main, "keyMgr");
        auto monitor = prop(manager, "monitorlist");
        auto adapter = prop(screen_, "enemyadapter");
        if (!adapter.inst || !monitor.list) {
            error_ = "MISSING P2 CONTROLS";
            return;
        }
        for (int i = 0; i < 6; ++i) {
            set(adapter, std::string("keycode_") + names[i], keys[1][i]);
            monitor.list->items.push_back(LVal::makeInt(keys[1][i]));
        }
        vm_.callObj("addListener", {manager, adapter}, false);
    }
    if (auto list = prop(screen_, "playercansummon").list)
        for (auto& entry : list->items) entry = LVal::makeInt(0);
    for (auto& f : bodies_) {
        set(f, "health_max", 1000);
        set(f, "health", 1000);
        set(f, "health_enraged_threshold", 200);
    }
    for (int i=0; i<2; ++i) defense_[i]=prop(bodies_[i],"naturalDefense").toInt();
    state_.side[0].id = config.p1;
    state_.side[1].id = config.p2;
    observe();
    vm_.stage().setCostume([this](const SpriteChannel& ch) -> std::shared_ptr<MemberData> {
        for (int i=0; i<2; ++i) {
            auto& c=state_.side[i];
            if (c.channel==ch.spriteNum)
                return wardrobe_.costume(ch,c.id,i && config_.p1==config_.p2);
        }
        // The movie names P2 after the arena and shows a solo score and
        // summons. Replace only those presentation fields. Life bars, clock,
        // round notches and their animations still come from the movie.
        if (ch.member->castLib==3) {
            const auto& key=ch.member->lowerName;
            if (key.starts_with("hud_name_") || key.starts_with("hud_portrait_") ||
                key.starts_with("hud_score_number_") || key.starts_with("hud_summon_portrait_"))
                return wardrobe_.hideSoloLabel();
        }
        // The original victory title is selected by faction and arena.
        // A Versus win belongs to the seat that just earned the point.
        if (roundWinner_>=0 && ch.member->castLib==6 && ch.member->lowerName.starts_with("txt_win_"))
            return wardrobe_.winner(game_,state_.side[roundWinner_].id,roundWinner_,config_.cpu);
        // Shared effects do not carry a reliable owner on mixed-base
        // mirrors. Leave them alone when the other seat uses that rig.
        if (ch.spriteNum>=65 && ch.member->castLib>=14) {
            for (int i=0; i<2; ++i) {
                int id=state_.side[i].id;
                if (id>OriginalCount && roster[id].base!=state_.side[1-i].id)
                    if (auto fx=wardrobe_.effect(ch,id)) return fx;
            }
        }
        return {};
    });
}

void Fight::observe() {
    state_.round = prop(screen_, "roundnum").toInt();
    state_.phase = prop(screen_, "gamestage").toInt();
    state_.seconds = vm_.callObj("getTime", {screen_}, true).toInt();
    for (int i = 0; i < 2; ++i) {
        auto& c = state_.side[i];
        const auto& f = bodies_[i];
        c.hp = prop(f, "health").toInt();
        int wins = prop(screen_, i ? "enemywins" : "playerwins").toInt();
        if (wins>c.wins) roundWinner_=i;
        c.wins=wins;
        c.move = prop(f, "currmove").toInt();
        c.next = prop(f, "nextmove").toInt();
        c.bits = prop(f, "state").toInt();
        c.age = prop(prop(f, "moveref"), "age").toInt();
        c.channel = prop(f, "visSprite").i;
        c.dir = prop(f, "dir").toInt();
        if (auto point = prop(f, "pos").pt) {
            c.x = point->locH;
            c.y = point->locV;
        }
    }
}

void Fight::queue(int seat, const char* move) {
    auto id=prop(globals_,move);
    if (id.toInt()>0) vm_.callObj("queueMove",{bodies_[seat],id},false);
}

void Fight::controls(int seat, uint8_t buttons) {
    auto& c=state_.side[seat];
    const auto& foe=state_.side[1-seat];
    if (seat==1 && config_.cpu) {
        // Gizmo marks himself flying several ticks before lift-off. Ground
        // stun can interrupt that transition and standing between rounds can
        // retain the flag. Only the AI reads it. Clear it on a grounded return
        // to stun or idle so the AI never tries to land from floor level.
        const auto& fighter=bodies_[seat];
        if (c.id==7 && c.y==0 && prop(fighter,"flying").toInt() &&
            (c.move==prop(globals_,"MOVE_STUN").toInt() ||
             c.move==prop(globals_,"MOVE_STAND").toInt()))
            vm_.callObj("setFlying",{fighter,LVal::makeInt(0)},false);
        // The movie runs the original AI. Give it occasional access to the
        // new techniques, using only the same legal inputs as a human.
        buttons=(c.id>OriginalCount && state_.tick%47==26 && std::abs(c.x-foe.x)<420)?Power:0;
    } else {
        for (int i=0; i<6; ++i) vm_.setKeyState(keys[seat][i], (buttons & (1 << i))!=0);
    }
    bool pressed=(buttons & Power) && !(c.held & Power);
    c.held=buttons & AllButtons;
    if (state_.phase!=2) {
        if (c.id==Slade && c.fx) set(bodies_[seat],"naturalDefense",defense_[seat]);
        c.fx=c.recharge=c.impact=0;
        return;
    }
    if (c.impact>0) --c.impact;
    if (c.recharge>0) --c.recharge;
    if (c.fx) ++c.fx;
    // Start only from standing or walking. This button cannot cancel a
    // recovery, guard, jump, stun, knockout or a conventional combo.
    if (!pressed || c.recharge || !c.hp || !foe.hp || c.y!=0 ||
        c.move<1 || c.move>3 || c.next>3 ||
        vm_.callObj("isFrozen",{bodies_[seat]},true).toInt()) return;
    c.duration=c.id==Terra?120:c.id==RedX?105:c.id==Blackfire?110:c.id==Slade?100:90;
    c.recharge=c.duration;
    c.fx=1;
    c.facing=c.x<foe.x?1:-1;
    c.origin=c.x;
    c.target=foe.x;
    c.impact=0;
    if (c.id==RedX) return; // short, visible windup before crossing sides
    if (c.id==Slade) {
        set(bodies_[seat],"naturalDefense",70);
        return;
    }
    if (c.id==Blackfire) c.target=c.x+30*c.facing;
    queue(seat,roster[c.id].move);
}

void Fight::technique(int seat) {
    auto& c=state_.side[seat];
    if (!c.fx) return;
    const auto& foe=state_.side[1-seat];
    const auto& body=bodies_[seat];
    const auto& target=bodies_[1-seat];
    auto relocate=[&](double x) {
        if (c.id==RedX && (x<left_ || x>right_)) x=foe.x-c.facing*56;
        vm_.callObj("setPosX",{body,LVal::makeFloat(std::clamp(x,left_,right_))},false);
        vm_.callObj("updateFacingDir",{body},false);
        vm_.callObj("updateBoundingBoxes",{body},false);
    };
    auto hit=[&](int damage) {
        // The movie owns move-specific defense, block, hit reactions, stun,
        // knockdown and defeat. Never assign a special's damage directly to HP.
        if (!foe.hp || prop(target,"health").toInt()<=0) return;
        vm_.callObj("reactToCollision",{target,LVal::makeInt(damage)},false);
        c.impact=7;
    };
    bool interrupted=c.hp<=0 || c.move==8 || c.move==9 || c.move==10;
    if (c.id==RedX) {
        if (c.fx<=6 && interrupted) { c.fx=0; return; }
        if (c.fx==6) {
            relocate(c.target+c.facing*56);
            queue(seat,roster[c.id].move);
            if (auto pos=prop(body,"pos").pt) c.target=pos->locH;
        }
        if (c.fx>16) c.fx=0;
    } else if (c.id==Blackfire) {
        if (c.fx<6 && interrupted) { c.fx=0; return; }
        if (c.fx>=6) {
            c.target+=c.facing*16;
            const auto rc=vm_.callObj("getDefenseBox",{target},true).rc;
            if (rc && !rc->isZero() && c.target>=rc->left-15 && c.target<=rc->right+15 &&
                rc->top<=-64 && rc->bottom>=-94) {
                hit(135);
                c.fx=0;
            }
        }
        if (c.fx>42) c.fx=0;
    } else if (c.id==Terra) {
        if (c.fx<10 && interrupted) { c.fx=0; return; }
        if (c.fx==16 && std::abs(foe.x-c.target)<60 && foe.y>=-19) hit(165);
        if (c.fx>28) c.fx=0;
    } else if (c.id==Slade) {
        // Brief armored approach ending in the base rig's real attack.
        if (c.fx<=13 && !interrupted) {
            double advance=std::clamp((foe.x-c.x)*c.facing-69.,0.,19.);
            relocate(c.x+advance*c.facing);
            if (c.fx==9) queue(seat,roster[c.id].move);
        }
        if (c.fx>16 || interrupted) {
            set(body,"naturalDefense",defense_[seat]);
            c.fx=0;
        }
    } else if (c.fx>9) c.fx=0;
}

void Fight::frameDuel() {
    // In solo the camera can follow P1 until P2 is offscreen. Keep
    // movement, collision boxes and camera pan in the same world space.
    auto a=prop(bodies_[0],"pos").pt, b=prop(bodies_[1],"pos").pt;
    if (!a || !b) return;
    constexpr double width=600, reach=width/2-60; // leave room for each pose
    const double gap=state_.phase==1 ? 0 : std::abs(a->locH-b->locH);
    const double mid=state_.phase==1 ? 0 : std::round((a->locH+b->locH)*0.5);
    const double center=std::clamp(mid,panMin_,panMax_);
    // Two humans share the center. AI reads both the original arena walls
    // and a 50-pixel screen edge when choosing moves. Let its camera track
    // P1 within a 40-pixel safety margin and narrow the scene only when
    // the fighters span three quarters of the stage.
    const double pan=config_.cpu ? std::max(0.,(width-gap)*0.5-40) : 0;
    const bool limit=!config_.cpu || gap>=width*0.75;
    auto scene=prop(screen_,"scene");
    auto put=[&](const char* key,double x) { vm_.setObjProp(scene,key,LVal::makeFloat(x)); };
    put("viewcenterminx",std::clamp(mid-pan,panMin_,panMax_));
    put("viewcentermaxx",std::clamp(mid+pan,panMin_,panMax_));
    put("sceneboundsminx",limit ? std::max(left_,center-reach) : left_);
    put("sceneboundsmaxx",limit ? std::min(right_,center+reach) : right_);
}

void Fight::advance(uint8_t p1, uint8_t p2) {
    if (!ready() || finished()) return;
    controls(0, p1);
    controls(1, p2);
    technique(0);
    technique(1);
    frameDuel();
    step();
    ++state_.tick;
    observe();
    int a = state_.side[0].wins, b = state_.side[1].wins;
    // Keep the knockout animation but never enter campaign progression.
    if ((a >= 2 || b >= 2) && (++ending_ >= 46 || state_.phase >= 5))
        state_.winner = a == b ? 3 : a > b ? 1 : 2;
}

uint32_t Fight::checksum() const {
    // Hash fields explicitly. Pointer values, struct padding, display settings,
    // HD pixels and device sample positions are all local to a particular peer.
    uint32_t h = 2166136261u;
    auto add = [&](int v) { h = (h ^ uint32_t(v)) * 16777619u; };
    auto coord = [&](double v) { add(lingoInteger(v * 256)); };
    add(config_.arena); add(config_.seed); add(config_.cpu);
    add(state_.tick); add(state_.phase); add(state_.seconds); add(state_.round);
    add(state_.winner); add(ending_); add(vm_.currentFrame()); add(vm_.getRandomSeed());
    for (const auto& c : state_.side) {
        add(c.id); add(c.hp); add(c.wins); add(c.move); add(c.next); add(c.bits);
        add(c.dir); add(c.age); add(c.held); coord(c.x); coord(c.y);
        add(c.recharge); add(c.duration); add(c.fx); add(c.impact); add(c.facing); coord(c.origin); coord(c.target);
    }
    return h;
}

} // namespace bb::versus
