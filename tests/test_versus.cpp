// Exercises the live movie and independent controls. Supply your installation or ZIP.
#include "platform/versus_fight.hpp"
#include "platform/pixel_font.hpp"
#include "test_versus_art.hpp"
#include "extract/zip_reader.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <string_view>
#include <cassert>
#include <cmath>
#include <iostream>
#include <set>
using namespace bb;
using namespace bb::versus;

// Both seats repeat the same opening as --matrix, then use different cadences.
// Two deterministic input streams exercise the human controls.
static uint8_t matchButtons(const FightState& s, int seat) {
    if (s.tick < 139) return s.tick == 125 ? Power : 0;
    if (s.phase != 2) return 0;
    const double distance = s.side[1-seat].x - s.side[seat].x;
    const int t = s.tick + (seat ? 23 : 0);
    const int period = seat ? 17 : 13;
    const uint8_t forward = std::abs(distance) < 1 ? (seat ? Left : Right)
                                                  : (distance > 0 ? Right : Left);
    if (t % (seat ? 143 : 127) == 0) return Power;
    if (t % 221 == 54) return Up | forward;
    if (t % (seat ? 121 : 151) < 7) return Down;
    uint8_t buttons = std::abs(distance) > 43 ? forward : 0;
    if (t % period < 4) buttons |= (t / period + seat) % 3 == 0 ? Kick : Punch;
    return buttons;
}

static bool wholeMatch(const GameData& game, int i, int j, bool trace) {
    const int arena = 6 + (i + 2*j) % 5;
    Fight f(game, {i,j,arena});
    const auto& s = f.state();
    auto fail = [&](const char* problem) {
        std::cerr << "P1 " << i << " P2 " << j << " arena " << arena << " tick " << s.tick
                  << " | " << problem << "\n";
        return false;
    };
    if (!f.ready()) return fail(f.error().c_str());
    uint32_t opening = 0, chain = 2166136261u;
    int left = 600, right = 0, rounds = 0, active = 0, contact = 0;
    const auto& a = s.side[0];
    const auto& b = s.side[1];
    for (int n = 0; n < 12500 && !f.finished(); ++n) {
        const auto first = matchButtons(s,0), second = matchButtons(s,1);
        f.advance(first,second);
        if (s.tick != n+1 || a.id != i || b.id != j) return fail("Lost tick or wrong fighter");
        const auto hash = f.checksum();
        if (s.tick == 139) opening = hash;
        chain = (chain ^ hash) * 16777619u;
        if (trace)
            std::cout << "tick " << s.tick << ' ' << int(first) << ' ' << int(second)
                      << ' ' << s.round << ' ' << s.phase << ' ' << a.hp << ' ' << b.hp
                      << ' ' << hash << '\n';
        if (s.phase != 2) continue;
        if (a.channel == b.channel) return fail("Shared sprite channel");
        ++active;
        rounds = std::max(rounds,s.round);
        if (!contact && (a.hp < 1000 || b.hp < 1000)) contact = s.tick;
        for (const auto& body : s.side) {
            const auto& sp = f.stage().sprite(body.channel);
            if (!sp.member) return fail("No visible member");
            if (sp.locH < 0 || sp.locH >= 600) return fail("Sprite anchor out of view");
            if (!std::isfinite(body.x) || !std::isfinite(body.y) || body.y > 400)
                return fail("Invalid position");
            left = std::min(left,int(sp.locH));
            right = std::max(right,int(sp.locH));
        }
    }
    if (!f.finished()) return fail("Match timed out");
    if (rounds < 2 || !contact || std::max(a.wins,b.wins) != 2 ||
        s.winner != (a.wins == b.wins ? 3 : a.wins > b.wins ? 1 : 2))
        return fail("Incomplete fight or wrong winner");
    std::cout << i << ' ' << j << ' ' << arena << ' ' << opening << ' ' << s.tick
              << ' ' << rounds << ' ' << active << ' ' << contact << ' ' << s.winner
              << ' ' << a.wins << ' ' << b.wins << ' ' << f.checksum() << ' ' << chain
              << ' ' << left << ' ' << right << std::endl;
    return true;
}

static int fighterNumber(std::string_view value) {
    int n = 0;
    auto end = value.data()+value.size();
    auto result = std::from_chars(value.data(),end,n);
    return result.ec == std::errc{} && result.ptr == end && n >= 1 && n <= FighterCount ? n : 0;
}

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    ZipArchive zip;
    GameData game;
    std::string error;
    if (!loadGamePackage(argv[1], zip, error) || !loadGameData(zip, game, error)) {
        std::cerr << error << "\n";
        return 1;
    }
    const bool requireStatic=argc>2 && std::string_view(argv[argc-1])=="--require-static";
    if (requireStatic) {
        Fight probe(game,{11,14,9});
        if (!probe.ready() || !probe.isStatic()) {
            std::cerr<<"Versus has no complete matching static table\n";
            return 7;
        }
        --argc;
    }
    if (argc==3 && std::string_view(argv[2])=="--art")
        return art_test::check(game) ? 0 : 9;
    if (argc >= 3 && std::string_view(argv[2])=="--matches") {
        if (argc > 4) return 2;
        int first = argc == 4 ? fighterNumber(argv[3]) : 1;
        if (!first) return 2;
        int last = argc == 4 ? first : FighterCount;
        for (int i = first; i <= last; ++i)
            for (int j = 1; j <= FighterCount; ++j)
                if (!wholeMatch(game,i,j,false)) return 9;
        return 0;
    }
    if (argc == 5 && std::string_view(argv[2])=="--trace-pair") {
        int i = fighterNumber(argv[3]), j = fighterNumber(argv[4]);
        if (!i || !j) return 2;
        return wholeMatch(game,i,j,true) ? 0 : 9;
    }
    if (argc==3 && std::string_view(argv[2])=="--matrix") {
        // A coverage sweep of all human pairings, including all mirrors and
        // villain-first fights. Script names prove the selected rig loaded.
        for (int i=1; i<=FighterCount; ++i) for (int j=1;j<=FighterCount;++j) {
            int area=6+(i+2*j)%5;
            Fight f(game, {i,j,area});
            assert(f.ready());
            for (int n=0; n<139; ++n)
                f.advance(n==125?Power:0, n==125?Power:0);
            const auto& a=f.state().side[0]; const auto& b=f.state().side[1];
            if (a.id!=i || b.id!=j || f.state().phase!=2 || a.channel==b.channel ||
                a.recharge<=0 || b.recharge<=0 || !f.stage().sprite(a.channel).member ||
                !f.stage().sprite(b.channel).member) {
                std::cerr << "Failed pair " << i << " " << j << " " << area << " "
                          << a.recharge << " " << b.recharge << "\n";
                return 8;
            }
            std::cout << i << " " << j << " " << area << " " << f.checksum() << std::endl;
        }
        return 0;
    }
    if (argc==3 && std::string_view(argv[2])=="--powers") {
        for (int id=1; id<=FighterCount; ++id) {
            Fight f(game, {id,2,6});
            assert(f.ready());
            bool moved=false;
            for (int t=0;t<285;++t) {
                f.advance(t>=127 ? Power : 0, 0);
                moved |= f.state().side[0].move!=1;
            }
            const auto& a=f.state().side[0]; const auto& b=f.state().side[1];
            assert(moved && !a.recharge && !a.fx);
            if (id>OriginalCount) assert(b.hp<1000);
            if (id==RedX) assert(a.x>b.x);
            if (id==Slade) assert(a.x>0);
            std::cout << id << " " << a.x << " " << b.hp << " " << f.checksum() << "\n";
        }
        for (auto [id,defend] : std::array<std::pair<int,int>,4>{{
                {Terra,Up},{Terra,Right},{Terra,Down},{Blackfire,Down}}}) {
            Fight f(game, {id,1,6});
            for (int t=0;t<175;++t)
                f.advance(t==127?Power:0, t>=124 && t<158?defend:0);
            auto hp=f.state().side[1].hp;
            std::cout<<"Defense "<<id<<" "<<defend<<" "<<hp<<"\n";
            if (defend==Down) assert(hp>(id==Terra?835:865));
            else assert(hp==1000);
        }
        Fight stunned(game,{RedX,1,9});
        for (int n=0;n<134;++n) stunned.advance(n==125?Power:0, n==133?Power:0);
        const auto& robin=stunned.state().side[1];
        assert(robin.hp<1000 && robin.move==8 && !robin.recharge);
        Fight cpu(game,{1,Terra,8,true});
        assert(cpu.ready());
        for (int t=0;t<355;++t) cpu.advance(0,0);
        assert(cpu.state().side[0].hp<1000 || cpu.state().side[1].x!=150);
        return 0;
    }
    if (argc != 2) return 2;
    if (!art_test::check(game)) return 9;
    // At long range the solo camera follows P1. Two humans must be able to
    // see both fighters, including after knockback or retreat on either side.
    {
        Fight f(game,{Blackfire,Terra,9,false,12345});
        if (!f.ready()) return 9;
        for (int t=1; t<=495; ++t) {
            f.advance(t>=110 && (t-110)%120==0 ? Power : 0, t==110 ? Power : 0);
            if (f.state().phase!=2) continue;
            for (const auto& side : f.state().side) {
                const auto& ch=f.stage().sprite(side.channel);
                if (!ch.isPresent() || !ch.visible || ch.locH<0 || ch.locH>=600) {
                    std::cerr<<"Offscreen after hit at tick "<<t<<" x="<<ch.locH<<"\n";
                    return 9;
                }
            }
        }
        if (f.state().side[0].hp>=1000 || f.state().side[1].hp>600) return 9;
    }
    for (int arena=6; arena<=10; ++arena) {
        Fight f(game,{1,6,arena});
        if (!f.ready()) return 9;
        for (int t=1; t<=210; ++t) {
            f.advance(Left,Right);
            if (f.state().phase!=2) continue;
            for (const auto& side : f.state().side) {
                int x=f.stage().sprite(side.channel).locH;
                if (x<48 || x>552) {
                    std::cerr<<"Retreat left the shared view in arena "<<arena
                             <<" at tick "<<t<<" x="<<x<<"\n";
                    return 9;
                }
            }
        }
        if (f.state().side[0].x>-200 || f.state().side[1].x<200) return 9;
    }
    // CPU pursuit and recoil can open the gap faster than ordinary walking.
    // A player retreating from Cyborg lost sight of him for a frame.
    {
        Fight f(game,{5,3,9,true,12349});
        if (!f.ready()) return 9;
        bool wide=false;
        for (int t=0; t<245; ++t) {
            const auto& side=f.state().side;
            f.advance(side[0].x<side[1].x ? Left : Right,0);
            if (f.state().phase!=2) continue;
            if (std::abs(side[0].x-side[1].x)>425) wide=true;
            for (const auto& actor : side) {
                int x=f.stage().sprite(actor.channel).locH;
                if (x<0 || x>=600) {
                    std::cerr<<"Offscreen in VS CPU at tick "<<f.state().tick<<" x="<<x<<"\n";
                    return 9;
                }
            }
        }
        if (!wide) return 9;
    }
    // A weak hit interrupts Gizmo's takeoff before his feet leave the floor.
    // Follow the failed attempt through the next AI decision. An air landing
    // from ground level used to put him 40 pixels below the stage by tick 351.
    {
        Fight f(game,{5,7,7,true,12349});
        assert(f.ready());
        bool takeoff=false, stunned=false;
        for (int t=0; t<500; ++t) {
            const auto& a=f.state().side[0];
            const auto& b=f.state().side[1];
            int walk=std::abs(b.x-a.x)>75 ? (b.x>a.x ? Right : Left) : 0;
            int input=t<299 ? walk | (t%10<4 ? Punch : 0) : Left;
            f.advance(input,0);
            if (b.move==22 && b.y==0) takeoff=true;
            if (takeoff && b.move==8 && b.y==0) stunned=true;
            if ((b.move==23 && b.age==1 && b.y>=0) || b.y>=40) {
                std::cerr<<"Invalid Gizmo landing at tick "<<f.state().tick<<" y="<<b.y<<"\n";
                return 8;
            }
        }
        assert(takeoff && stunned && f.state().phase==2);
    }
    // Uninterrupted takeoff, hover, then an intentional landing from the air.
    {
        Fight f(game,{5,7,7});
        bool hovered=false, landed=false;
        for (int t=0; t<200; ++t) {
            f.advance(0,(t==125 || t==160) ? Kick : 0);
            const auto& b=f.state().side[1];
            if (b.move==21 && b.y==-40) hovered=true;
            if (hovered && b.move==23 && b.age==1 && b.y==-40) landed=true;
        }
        assert(hovered && landed && f.state().side[1].y==0 && f.state().side[1].move==1);
    }
    assert(!MatchConfig{ }.cpu);
    for (MatchConfig bad : { MatchConfig{0, 1, 6}, {1, 15, 6}, {1, 4, 5}, {14, 3, 11} })
        assert(!bad.valid());
    DirectorEngine solo(&game);
    solo.audio().setVirtualClock(true);
    solo.startMovie();
    for (int i = 1; i <= 3; ++i) solo.runTick(DirectorEngine::frameTimeMs(i));
    const auto still = solo.stage().framebuffer();
    const auto seed = solo.getRandomSeed();
    std::array<int16_t, 2940> audio{};
    bool audible = false;
    // These two use the same movement rig. Their rendered outfits must
    // differ while the original, script-visible pose remains intact.
    {
        Fight normal(game, {1, 6, 6}), red(game, {RedX, 6, 6});
        assert(normal.ready() && red.ready());
        bool captured = false;
        for (int t=0; t<155; ++t) {
            auto action = uint8_t(t>=108 && t<113 ? Punch : 0);
            normal.advance(action,0);
            red.advance(action,0);
            const auto& s=red.state().side[0];
            auto base=normal.stage().sprite(s.channel).member;
            auto suit=red.stage().sprite(s.channel).member;
            assert(base && suit && base->name==suit->name);
            assert(s.x==normal.state().side[0].x && s.y==normal.state().side[0].y);
            if (suit->lowerName=="robin_punch_03") {
                assert(normal.stage().framebuffer()!=red.stage().framebuffer());
                captured=true;
            }
        }
        assert(captured);
    }
    // Symmetric Raven match on a third character's stage. Only P2 acts.
    Fight f(game, {2, 2, 8});
    if (!f.ready()) { std::cerr << f.error() << "\n"; return 3; }
    assert(f.state().side[0].hp == 1000 && f.state().side[1].hp == 1000);
    for (int t = 0; t < 260; ++t) {
        f.advance(0, t < 92 ? 0 : t < 150 ? Left : (t % 10 < 4 ? Punch : 0));
        f.audio().mixStereoS16(audio.data(), int(audio.size()/2));
        for (auto sample : audio) audible |= sample != 0;
        if (t == 115) { // Before body collision pushes the idle opponent.
            assert(f.state().side[1].x < 100 && f.state().side[1].move == 2);
            assert(f.state().side[0].x == -150);
        }
    }
    assert(audible);
    assert(f.state().side[0].hp < 1000 && f.state().side[1].hp == 1000);
    bool sawBanner=false;
    for (int n = 0; n < 2100 && !f.finished(); ++n) {
        f.advance(0, (n % 90 < 26 ? Left : 0) | (n % 10 < 4 ? Punch : 0));
        const auto& name=f.stage().sprite(8);
        if (!sawBanner && f.state().side[1].wins==1 && name.visible &&
            name.isPresent() && name.member->lowerName=="txt_win_mammoth" &&
            name.locH==300 && name.locV==200) {
            // Original script uses the arena's faction label. Verify that
            // the actual rendered banner instead identifies the winner.
            auto title=game.findMemberByName("txt_win_raven",6);
            assert(title && title->bitmap && title->height==20);
            const auto& gold=*title->bitmap;
            int left=300-(44+gold.width)/2;
            const auto& image=f.stage().framebuffer();
            int ink=0;
            for(int y=0;y<gold.height;++y) for(int x=0;x<gold.width;++x) {
                uint32_t want=gold.pixels[y*gold.width+x]&0xffffffu;
                if(want==gold.keyColorRGB) continue;
                ++ink;
                if((image[(172+y)*600+left+44+x]&0xffffffu)!=want) {
                    std::cerr<<"Wrong victory name at tick "<<f.state().tick<<"\n";
                    return 9;
                }
            }
            assert(ink>400);
            // Check the P2 stamp independently. The edges of letters
            // are sampled against the red backing, not a transparent page.
            std::vector<uint32_t> tag(44*28,0xfffd465au);
            bb::ui::Canvas stamp{tag,44,28,1};
            stamp.text(11,7,"P2",bb::ui::navy);
            int strokes=0;
            for(int y=4;y<24;++y) for(int x=11;x<32;++x) {
                strokes+=tag[y*44+x]==bb::ui::navy;
                if(image[(168+y)*600+left+x]!=tag[y*44+x]) {
                    std::cerr<<"Wrong winner seat at tick "<<f.state().tick<<"\n";
                    return 9;
                }
            }
            assert(strokes>75);
            sawBanner=true;
        }
    }
    assert(sawBanner);
    assert(f.finished() && f.state().winner == 2 && f.state().side[1].wins == 2);
    auto frozen = f.checksum();
    f.advance(Kick, Right);
    assert(frozen == f.checksum());
    assert(still == solo.stage().framebuffer() && seed == solo.getRandomSeed());
    std::cout << "P2 won the mirror, " << f.state().tick << " ticks, " << frozen << "\n";

    // Same inputs, same fight, despite different audio device state and display frequency.
    Fight a(game, {6, 1, 10}), b(game, {6, 1, 10});
    assert(a.ready() && b.ready());
    for (int t = 0; t < 265; ++t) {
        int buttons = t < 92 ? 0 : t < 146 ? Right : (t%10 < 4 ? Kick : 0);
        a.advance(buttons, 0);
        b.advance(buttons, 0);
        a.audio().mixStereoS16(audio.data(), int(audio.size()/2));
        (void)a.stage().displayBuffer(true);
        if (a.checksum() != b.checksum()) {
            std::cerr << "Different peer state at tick " << t + 1 << "\n";
            return 4;
        }
    }
    assert(a.state().side[0].hp == 1000 && a.state().side[1].hp < 1000);
    std::cout << "Independent peer checksums agree, " << a.checksum() << "\n";
}
