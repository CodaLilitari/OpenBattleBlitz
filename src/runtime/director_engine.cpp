#include "director_engine.hpp"
#include "../extract/rifx.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>

namespace bb {

namespace {

inline int32_t directorTicksFromMs(double ms) {
    float f = static_cast<float>(static_cast<float>(ms) * 0.06f);
    return static_cast<int32_t>(std::nearbyint(f));
}

uint32_t colorFromVal(const LVal& v) {
    if (v.kind == LVal::Kind::Color) return 0xFF000000u | uint32_t(v.i & 0xFFFFFF);
    if (v.isNumber()) {
        int idx = v.toInt();
        if (idx == 0) return 0xFFFFFFFFu;
        if (idx == 255) return 0xFF000000u;
        uint32_t g = uint32_t(255 - (idx & 255));
        return 0xFF000000u | (g << 16) | (g << 8) | g;
    }
    return 0xFF000000u;
}

} // namespace

DirectorEngine::DirectorEngine(GameData* game) : stage_(game) {
    reset(game);
}

DirectorEngine::~DirectorEngine() {
    clearAllInstances();
}

void DirectorEngine::clearAllInstances() {
    globals_.clear();
    tellStack_.clear();
    activeSpans_.clear();
    activeFrameScriptInstances_.clear();
    for (int ch = 1; ch <= kChannelCount; ++ch) {
        stage_.sprite(ch).scriptInstanceList.reset();
    }
    for (auto& wp : liveInstances_) {
        if (auto sp = wp.lock()) {
            sp->props.clear();
        }
    }
    liveInstances_.clear();
}

void DirectorEngine::reset(GameData* game) {
    clearAllInstances();
    if (game_ != game) staticHandlers_.clear();
    staticCalls_ = bytecodeCalls_ = 0;
    game_ = game;
    castLinks_.assign(game ? game->castLibs.size() + 1 : 1, {});
    if (game) {
        for (const auto& lib : game->castLibs)
            linkCast(lib.number, lib.external ? lib.initialFileName : lib.fileName);
    }
    stage_.reset(game);
    audio_.reset();
    activeFrameScriptIndex_ = -1;
    currentFrame_ = 0;
    pendingFrame_ = 1;
    hasPendingFrame_ = true;
    tickCount_ = 0;
    clockMs_ = 0.0;
    prevFrameEndMs_ = 0.0;
    frameEndClockMs_ = 0.0;
    pendingKeyTransitions_.clear();
    nextKeyTransitionIdx_ = 0;
    busyWaitFadeSpins_ = 0;
    inPrepareFrame_ = false;
    callDepth_ = 0;
    timerOriginTicks_ = 0;
    nextNetId_ = 1;
    exitLock_ = false;
    std::fill(std::begin(keyDown_), std::end(keyDown_), false);
    mouseX_ = -1;
    mouseY_ = -1;
    mouseDown_ = false;
    hoveredSprite_ = 0;
    pressedSprite_ = 0;
    mouseQueue_.clear();
    cursorId_ = -1;

    spansByFrame_.clear();
    frameScriptByFrame_.clear();
    sortedLabels_.clear();

    if (game_) {
        int fc = game_->score.frameCount;
        spansByFrame_.assign(size_t(fc) + 1, {});
        frameScriptByFrame_.assign(size_t(fc) + 1, -1);
        for (size_t i = 0; i < game_->score.sprites.size(); ++i) {
            const auto& sp = game_->score.sprites[i];
            int e = std::min(sp.endFrame, fc);
            for (int f = std::max(1, sp.startFrame); f <= e; ++f) {
                spansByFrame_[size_t(f)].push_back(static_cast<int>(i));
            }
        }
        for (size_t i = 0; i < game_->score.frameScripts.size(); ++i) {
            const auto& fs = game_->score.frameScripts[i];
            int e = std::min(fs.endFrame, fc);
            for (int f = std::max(1, fs.startFrame); f <= e; ++f) {
                frameScriptByFrame_[size_t(f)] = static_cast<int>(i);
            }
        }
        sortedLabels_ = game_->score.labelList;
        std::sort(sortedLabels_.begin(), sortedLabels_.end(),
                  [](const auto& a, const auto& b) { return a.first < b.first; });
    }

    // Default random seed like Director startup (time(NULL) + ticks)
    if (rng_.state == 0) {
        rng_.setSeed(static_cast<int32_t>(std::time(nullptr)));
    }
}

void DirectorEngine::registerStaticHandler(int scriptId, int handlerIdx, StaticHandlerFn fn) {
    uint64_t key = (uint64_t(uint32_t(scriptId)) << 32) | uint32_t(handlerIdx);
    if (fn) staticHandlers_[key] = fn;
    else staticHandlers_.erase(key);
}

DirectorEngine::HandlerCoverage DirectorEngine::handlerCoverage() const {
    HandlerCoverage result;
    result.registered = staticHandlers_.size();
    if (game_) {
        for (size_t s = 0; s < game_->scripts.size(); ++s) {
            size_t count = game_->scripts[s].handlers.size();
            result.expected += count;
            for (size_t h = 0; h < count; ++h)
                result.matched += staticHandlers_.contains((uint64_t(s) << 32) | h);
        }
    }
    return result;
}

void DirectorEngine::setClockMs(double ms) {
    clockMs_ = ms;
    audio_.updateVirtualClock(ms);
}

int32_t DirectorEngine::theMilliseconds() {
    // Emulate Class_Main.update's busy-wait loop (callDepth_ == 2 inside prepareFrame):
    //   repeat while 1
    //     audioMgr.update(); keyMgr.update()
    //     if (the milliSeconds - g.frameTimestamp) >= g.FRAME_DURATION_MIN then exit repeat
    //   end repeat
    // Deeper calls (depth >= 3, e.g. KeyManager sendKeyDownEvent/sendKeyUpEvent) simply read
    // the exact active transition/frame clock without disturbing the busy-wait state machine.
    if (inPrepareFrame_ && callDepth_ == 2) {
        if (nextKeyTransitionIdx_ < pendingKeyTransitions_.size()) {
            const auto& tr = pendingKeyTransitions_[nextKeyTransitionIdx_++];
            if (tr.macCode >= 0 && tr.macCode < 256) keyDown_[tr.macCode] = tr.down;
            setClockMs(tr.timeMs);
            return static_cast<int32_t>(std::floor(prevFrameEndMs_));
        }
        if (busyWaitFadeSpins_ > 0) {
            --busyWaitFadeSpins_;
            setClockMs(frameEndClockMs_);
            return static_cast<int32_t>(std::floor(prevFrameEndMs_));
        }
        setClockMs(frameEndClockMs_);
    }
    return static_cast<int32_t>(std::floor(clockMs_));
}

int32_t DirectorEngine::theTicks() const {
    return directorTicksFromMs(std::floor(clockMs_));
}

int32_t DirectorEngine::theTimer() const {
    return theTicks() - timerOriginTicks_;
}

void DirectorEngine::setKeyState(int macCode, bool down) {
    if (macCode >= 0 && macCode < 256) keyDown_[macCode] = down;
}

bool DirectorEngine::isKeyPressed(int macCode) const {
    return (macCode >= 0 && macCode < 256) ? keyDown_[macCode] : false;
}

void DirectorEngine::queueMouseEvent(MouseEvent::Type type, int x, int y) {
    if (type == MouseEvent::Type::Up && !mouseDown_) return;
    mouseX_ = x;
    mouseY_ = y;
    if (type == MouseEvent::Type::Down) mouseDown_ = true;
    else if (type == MouseEvent::Type::Up) mouseDown_ = false;
    mouseQueue_.push_back({type, x, y});
}

void DirectorEngine::setMousePos(int x, int y) {
    mouseX_ = x;
    mouseY_ = y;
    mouseQueue_.push_back({MouseEvent::Type::Move, x, y});
}

// =========================================================================
// Score Playhead & Lifecycle
// =========================================================================
void DirectorEngine::startMovie() {
    if (!game_) return;
    setClockMs(0.0);
    frameEndClockMs_ = 0.0;
    timerOriginTicks_ = 0;

    // Run prepareMovie on movie scripts (Global_Main)
    for (int sid : game_->movieScriptIndices) {
        const auto& sc = game_->scripts[size_t(sid)];
        auto it = sc.handlerByLowerName.find("preparemovie");
        if (it != sc.handlerByLowerName.end()) {
            callHandler(sid, it->second, nullptr, {});
        }
    }
}

void DirectorEngine::setFrameInput(const std::vector<KeyTransition>& transitions, double clockAtFrameEnd) {
    prevFrameEndMs_ = frameEndClockMs_;
    pendingKeyTransitions_ = transitions;
    nextKeyTransitionIdx_ = 0;
    frameEndClockMs_ = clockAtFrameEnd;
    // Allow 64 busy-wait iterations per frame so audioMgr fadeouts (max ~22 steps) finish within the frame.
    busyWaitFadeSpins_ = 64;
}

void DirectorEngine::runTick(double clockAtFrameEnd, const std::vector<KeyTransition>& transitions) {
    setFrameInput(transitions, clockAtFrameEnd);
    setClockMs(clockAtFrameEnd);
    beginFrame();
    renderFrame();
    endFrame();
    ++tickCount_;
}

void DirectorEngine::go(const LVal& target) {
    if (!game_) return;
    int f = 0;
    if (target.isNumber()) f = target.toInt();
    else if (target.kind == LVal::Kind::Symbol) {
        if (target.sLower == "next") f = marker(1);
        else if (target.sLower == "previous") f = marker(-1);
        else if (target.sLower == "loop") f = marker(0);
        else f = label(target.s);
    } else if (target.kind == LVal::Kind::String) {
        f = label(target.s);
    }
    if (f >= 1) {
        pendingFrame_ = std::min(f, game_->score.frameCount);
        hasPendingFrame_ = true;
    }
}

int DirectorEngine::label(const std::string& name) const {
    if (!game_) return 0;
    auto it = game_->score.labelByLowerName.find(asciiLower(name));
    return it != game_->score.labelByLowerName.end() ? it->second : 0;
}

int DirectorEngine::marker(int offset) const {
    if (!game_) return 0;
    int at = -1;
    for (size_t i = 0; i < sortedLabels_.size(); ++i) {
        if (sortedLabels_[i].first <= currentFrame_) at = static_cast<int>(i);
    }
    int idx = at + offset;
    if (offset > 0 && idx >= static_cast<int>(sortedLabels_.size())) {
        return game_->score.frameCount + 1;
    }
    if (idx < 0) return 0;
    return sortedLabels_[size_t(std::min(idx, static_cast<int>(sortedLabels_.size()) - 1))].first;
}

std::string DirectorEngine::effectivePalette(int f) const {
    if (!game_) return "-1.-102";
    const PaletteRun* best = nullptr;
    for (const auto& p : game_->score.palettes) {
        if (p.startFrame > f) continue;
        if (best && p.startFrame < best->startFrame) continue;
        if (p.castLib >= 0) {
            auto m = game_->findMember(p.member, p.castLib);
            if (!m || m->type != MemberType::Palette) continue;
        }
        best = &p;
    }
    if (!best) return "-1.-102";
    return std::to_string(best->castLib) + "." + std::to_string(best->member);
}

LVal DirectorEngine::instantiateBehavior(const BehaviorRef& br, int spriteNum) {
    if (!game_) return LVal::makeVoid();
    int sid = game_->findScriptByCastMember(br.castLib, br.member);
    if (sid < 0 && !br.name.empty()) sid = game_->findScriptByName(br.name);
    if (sid < 0) return LVal::makeVoid();

    auto inst = instantiateScript(sid);
    inst->setPropOwn("spritenum", LVal::makeInt(spriteNum));
    if (br.hasParams && br.params.kind == InitVal::Kind::PropList) {
        for (const auto& [k, v] : br.params.propList) {
            inst->setPropOwn(asciiLower(k), initValToLVal(v));
        }
    }
    return LVal::makeInstance(inst);
}

void DirectorEngine::enterScoreFrame(int f, bool jumped) {
    if (!game_) return;
    int prev = currentFrame_;
    currentFrame_ = f;

    std::unordered_map<int, int> nowSpans; // channel -> spanIndex
    if (f >= 1 && f < static_cast<int>(spansByFrame_.size())) {
        for (int idx : spansByFrame_[size_t(f)]) {
            nowSpans[game_->score.sprites[size_t(idx)].channel] = idx;
        }
    }
    int fsIndex = (f >= 1 && f < static_cast<int>(frameScriptByFrame_.size()))
                      ? frameScriptByFrame_[size_t(f)]
                      : -1;

    // endSprite for spans not continuing
    std::vector<int> endingCh;
    for (const auto& [ch, act] : activeSpans_) {
        auto nit = nowSpans.find(ch);
        if (nit == nowSpans.end() || nit->second != act.spanIndex || prev == 0) {
            endingCh.push_back(ch);
        }
    }
    std::sort(endingCh.begin(), endingCh.end());
    for (int ch : endingCh) {
        auto act = activeSpans_[ch];
        for (const auto& iv : act.instances) {
            if (iv.kind == LVal::Kind::Instance && iv.inst) {
                bool found = false;
                callInstanceMethod(iv.inst, "endsprite", {iv}, found);
            }
        }
        activeSpans_.erase(ch);
        auto& spr = stage_.sprite(ch);
        spr.scriptInstanceList = std::make_shared<LList>();
        if (!spr.puppet) stage_.clearScore(ch);
    }

    if (activeFrameScriptIndex_ != fsIndex) {
        auto prevFs = activeFrameScriptInstances_;
        for (const auto& iv : prevFs) {
            if (iv.kind == LVal::Kind::Instance && iv.inst) {
                bool found = false;
                callInstanceMethod(iv.inst, "endsprite", {iv}, found);
            }
        }
        activeFrameScriptInstances_.clear();
    }

    auto stateAt = [](const SpriteSpan& sp, int fr) -> const SpriteState* {
        for (const auto& s : sp.states) {
            if (fr >= s.from && fr <= s.to) return &s;
        }
        return sp.states.empty() ? nullptr : &sp.states.back();
    };

    // Apply score data in ascending channel order
    std::vector<std::pair<int, int>> sortedNow(nowSpans.begin(), nowSpans.end());
    std::sort(sortedNow.begin(), sortedNow.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });

    std::vector<ActiveSpan*> beginning;
    for (const auto& [ch, spanIdx] : sortedNow) {
        const auto& span = game_->score.sprites[size_t(spanIdx)];
        const SpriteState* st = stateAt(span, f);
        auto& spr = stage_.sprite(ch);
        auto ait = activeSpans_.find(ch);
        if (ait != activeSpans_.end()) {
            if (st && !spr.puppet) {
                if (spr.released && !jumped) {
                    const SpriteState* prevSt = stateAt(span, prev);
                    if (prevSt && prevSt != st) {
                        stage_.applyScoreDelta(ch, *prevSt, *st);
                    }
                } else {
                    stage_.applyScore(ch, *st, false);
                }
            }
        } else {
            if (st && !spr.puppet) stage_.applyScore(ch, *st, true);
            ActiveSpan act;
            act.spanIndex = spanIdx;
            for (const auto& br : span.behaviors) {
                LVal bi = instantiateBehavior(br, ch);
                if (bi.kind == LVal::Kind::Instance) act.instances.push_back(bi);
            }
            spr.scriptInstanceList = std::make_shared<LList>(LList{act.instances});
            auto [insIt, _] = activeSpans_.emplace(ch, std::move(act));
            beginning.push_back(&insIt->second);
        }
    }

    stage_.refreshAllRects();
    stage_.setStagePalette(effectivePalette(f));
    stage_.syncAllChannels();

    stage_.beginImmediateUpdates();
    for (ActiveSpan* act : beginning) {
        for (const auto& iv : act->instances) {
            if (iv.kind == LVal::Kind::Instance && iv.inst) {
                bool found = false;
                callInstanceMethod(iv.inst, "beginsprite", {iv}, found);
            }
        }
    }
    if (activeFrameScriptIndex_ != fsIndex) {
        activeFrameScriptIndex_ = fsIndex;
        activeFrameScriptInstances_.clear();
        if (fsIndex >= 0) {
            const auto& fs = game_->score.frameScripts[size_t(fsIndex)];
            if (!fs.behaviors.empty()) {
                for (const auto& br : fs.behaviors) {
                    LVal bi = instantiateBehavior(br, 0);
                    if (bi.kind == LVal::Kind::Instance) activeFrameScriptInstances_.push_back(bi);
                }
            } else {
                BehaviorRef br;
                br.castLib = fs.castLib;
                br.member = fs.member;
                br.name = fs.name;
                LVal bi = instantiateBehavior(br, 0);
                if (bi.kind == LVal::Kind::Instance) activeFrameScriptInstances_.push_back(bi);
            }
            for (const auto& iv : activeFrameScriptInstances_) {
                if (iv.kind == LVal::Kind::Instance && iv.inst) {
                    bool found = false;
                    callInstanceMethod(iv.inst, "beginsprite", {iv}, found);
                }
            }
        }
    }
    stage_.endImmediateUpdates();
}

void DirectorEngine::sendToSprite(int ch, const std::string& lowerEvent) {
    if (ch <= 0 || ch > kChannelCount) return;
    // A handler may remove itself or replace the list during dispatch.
    auto listCopy = stage_.sprite(ch).scriptInstanceList->items;
    for (const auto& iv : listCopy) {
        if (iv.kind == LVal::Kind::Instance && iv.inst) {
            iv.inst->setPropOwn("spritenum", LVal::makeInt(ch));
            bool found = false;
            callInstanceMethod(iv.inst, lowerEvent, {iv}, found);
        }
    }
}

void DirectorEngine::dispatchFrameEvent(const std::string& lowerEvent, bool callMovie) {
    for (int ch = 1; ch <= kChannelCount; ++ch) {
        if (!stage_.sprite(ch).scriptInstanceList->items.empty()) {
            sendToSprite(ch, lowerEvent);
        }
    }
    bool handled = false;
    auto fsCopy = activeFrameScriptInstances_;
    for (const auto& iv : fsCopy) {
        if (iv.kind == LVal::Kind::Instance && iv.inst) {
            bool found = false;
            LVal res = callInstanceMethod(iv.inst, lowerEvent, {iv}, found);
            if (found && res.kind != LVal::Kind::PassSentinel) handled = true;
        }
    }
    if (!handled && callMovie && game_) {
        for (int sid : game_->movieScriptIndices) {
            const auto& sc = game_->scripts[size_t(sid)];
            auto it = sc.handlerByLowerName.find(lowerEvent);
            if (it != sc.handlerByLowerName.end()) {
                callHandler(sid, it->second, nullptr, {LVal::makeVoid()});
                break;
            }
        }
    }
}

void DirectorEngine::beginFrame() {
    if (!game_) return;
    if (!hasPendingFrame_ && currentFrame_ > 0) {
        processMouseEvents(true);
    }
    int target = hasPendingFrame_
                     ? pendingFrame_
                     : (currentFrame_ >= game_->score.frameCount ? 1 : currentFrame_ + 1);
    bool jumped = hasPendingFrame_;
    hasPendingFrame_ = false;

    enterScoreFrame(target, jumped);
    stage_.advanceFilmLoops();
    stage_.syncFilmLoops();

    inPrepareFrame_ = true;
    // Apply the first queued sub-frame key transition before iteration 0 of Class_Main.update()
    if (nextKeyTransitionIdx_ < pendingKeyTransitions_.size()) {
        const auto& tr = pendingKeyTransitions_[nextKeyTransitionIdx_++];
        if (tr.macCode >= 0 && tr.macCode < 256) keyDown_[tr.macCode] = tr.down;
        setClockMs(tr.timeMs);
    }
    stage_.beginImmediateUpdates();
    dispatchFrameEvent("prepareframe", true);
    stage_.endImmediateUpdates();
    inPrepareFrame_ = false;
    // A screen without a polling loop still advances to the final key state.
    while (nextKeyTransitionIdx_ < pendingKeyTransitions_.size()) {
        const auto& tr = pendingKeyTransitions_[nextKeyTransitionIdx_++];
        setKeyState(tr.macCode, tr.down);
    }
    setClockMs(frameEndClockMs_);
}

void DirectorEngine::renderFrame() {
    stage_.render();
}

void DirectorEngine::endFrame() {
    if (!game_) return;
    dispatchFrameEvent("enterframe", false);
    processMouse();
    dispatchMouseWithin();
    dispatchFrameEvent("exitframe", true);
}

int DirectorEngine::processMouseEvents(bool buttonsOnly) {
    auto q = std::move(mouseQueue_);
    mouseQueue_.clear();
    int handled = 0;
    for (const auto& e : q) {
        if (buttonsOnly && e.type == MouseEvent::Type::Move) continue;
        int s = (e.x < 0) ? 0 : stage_.spriteAt(e.x, e.y);
        if (!buttonsOnly && (e.type == MouseEvent::Type::Move || s != hoveredSprite_)) {
            if (s != hoveredSprite_) {
                if (hoveredSprite_ > 0) sendToSprite(hoveredSprite_, "mouseleave");
                hoveredSprite_ = s;
                if (hoveredSprite_ > 0) sendToSprite(hoveredSprite_, "mouseenter");
            }
        }
        if (e.type == MouseEvent::Type::Down) {
            pressedSprite_ = s;
            if (s > 0) sendToSprite(s, "mousedown");
        } else if (e.type == MouseEvent::Type::Up) {
            if (s > 0 && s == pressedSprite_) sendToSprite(s, "mouseup");
            pressedSprite_ = 0;
        }
        ++handled;
    }
    return buttonsOnly ? 0 : handled;
}

void DirectorEngine::processMouse() {
    int handled = processMouseEvents(false);
    if (handled == 0 && mouseX_ >= 0) {
        int s = stage_.spriteAt(mouseX_, mouseY_);
        if (s != hoveredSprite_) {
            if (hoveredSprite_ > 0) sendToSprite(hoveredSprite_, "mouseleave");
            hoveredSprite_ = s;
            if (hoveredSprite_ > 0) sendToSprite(hoveredSprite_, "mouseenter");
        }
    }
}

void DirectorEngine::dispatchMouseWithin() {
    if (hoveredSprite_ > 0) sendToSprite(hoveredSprite_, "mousewithin");
}

// =========================================================================
// Lingo Runtime Helpers (Globals, Properties, Object Dispatch, Builtins)
// =========================================================================
LVal DirectorEngine::getGlobal(const std::string& lowerName) const {
    auto it = globals_.find(lowerName);
    return it != globals_.end() ? it->second : LVal::makeVoid();
}

void DirectorEngine::setGlobal(const std::string& lowerName, const LVal& val) {
    globals_[lowerName] = val;
}

std::shared_ptr<ScriptInstance> DirectorEngine::instantiateScript(int scriptId) {
    auto inst = std::make_shared<ScriptInstance>();
    inst->scriptId = scriptId;
    if (game_ && scriptId >= 0 && scriptId < int(game_->scripts.size())) {
        for (const auto& p : game_->scripts[size_t(scriptId)].properties) {
            inst->props[asciiLower(p)] = LVal::makeVoid();
        }
    }
    liveInstances_.push_back(inst);
    return inst;
}

LVal DirectorEngine::getSelfProp(const std::shared_ptr<ScriptInstance>& self, const std::string& lowerName) const {
    if (!self) return LVal::makeVoid();
    if (const LVal* p = self->findPropPtr(lowerName)) return *p;
    return LVal::makeVoid();
}

void DirectorEngine::setSelfProp(const std::shared_ptr<ScriptInstance>& self, const std::string& lowerName, const LVal& val) {
    if (!self) return;
    if (lowerName == "ancestor") {
        self->setPropOwn("ancestor", val);
        return;
    }
    if (LVal* p = self->findPropPtr(lowerName)) {
        *p = val;
        return;
    }
    self->setPropOwn(lowerName, val);
}

LVal DirectorEngine::getObjProp(const LVal& obj, const std::string& propName) {
    std::string lp = asciiLower(propName);
    switch (obj.kind) {
        case LVal::Kind::Instance:
            return getSelfProp(obj.inst, lp);
        case LVal::Kind::PropList:
            return obj.plist ? obj.plist->getByName(lp) : LVal::makeVoid();
        case LVal::Kind::List:
            if (!obj.list) return LVal::makeInt(0);
            if (lp == "count") return LVal::makeInt(static_cast<int32_t>(obj.list->items.size()));
            return LVal::makeVoid();
        case LVal::Kind::Point:
            if (!obj.pt) return LVal::makeInt(0);
            if (lp == "loch") return obj.pt->hIsFloat ? LVal::makeFloat(obj.pt->locH) : LVal::makeInt(lingoInteger(obj.pt->locH));
            if (lp == "locv") return obj.pt->vIsFloat ? LVal::makeFloat(obj.pt->locV) : LVal::makeInt(lingoInteger(obj.pt->locV));
            return LVal::makeVoid();
        case LVal::Kind::Rect:
            if (!obj.rc) return LVal::makeInt(0);
            if (lp == "left") return LVal::makeInt(obj.rc->left);
            if (lp == "top") return LVal::makeInt(obj.rc->top);
            if (lp == "right") return LVal::makeInt(obj.rc->right);
            if (lp == "bottom") return LVal::makeInt(obj.rc->bottom);
            if (lp == "width") return LVal::makeInt(obj.rc->width());
            if (lp == "height") return LVal::makeInt(obj.rc->height());
            return LVal::makeVoid();
        case LVal::Kind::String:
            if (lp == "length") return LVal::makeInt(static_cast<int32_t>(obj.s.size()));
            return LVal::makeVoid();
        case LVal::Kind::SpriteRef: {
            const auto& s = stage_.sprite(obj.i);
            if (lp == "spritenum") return LVal::makeInt(s.spriteNum);
            if (lp == "member") return LVal::makeMemberRef(s.member);
            if (lp == "membernum") return LVal::makeInt(s.member ? s.member->number : 0);
            if (lp == "castlibnum") return LVal::makeInt(s.member ? s.member->castLib : 0);
            if (lp == "loc") return LVal::makePoint(double(s.locH), double(s.locV), false, false);
            if (lp == "loch") return LVal::makeInt(s.locH);
            if (lp == "locv") return LVal::makeInt(s.locV);
            if (lp == "width") return LVal::makeInt(s.width);
            if (lp == "height") return LVal::makeInt(s.height);
            if (lp == "rect") {
                LRect r = s.getRect();
                return LVal::makeRect(r.left, r.top, r.right, r.bottom);
            }
            if (lp == "left") return LVal::makeInt(s.getRect().left);
            if (lp == "top") return LVal::makeInt(s.getRect().top);
            if (lp == "right") return LVal::makeInt(s.getRect().right);
            if (lp == "bottom") return LVal::makeInt(s.getRect().bottom);
            if (lp == "ink") return LVal::makeInt(s.ink);
            if (lp == "blend") return LVal::makeInt(s.blend);
            if (lp == "visible") return LVal::makeBool(s.visible);
            if (lp == "fliph") return LVal::makeBool(s.flipH);
            if (lp == "flipv") return LVal::makeBool(s.flipV);
            if (lp == "locz") return LVal::makeInt(s.locZ);
            if (lp == "rotation") return LVal::makeFloat(s.rotation);
            if (lp == "puppet") return LVal::makeBool(s.puppet);
            if (lp == "scriptinstancelist") return LVal::makeList(s.scriptInstanceList);
            if (lp == "forecolor") return LVal::makeColor(s.foreColor & 0xFFFFFFu);
            if (lp == "backcolor") return LVal::makeColor(s.backColor & 0xFFFFFFu);
            return LVal::makeVoid();
        }
        case LVal::Kind::MemberRef: {
            if (!obj.mem) {
                if (lp == "number") return LVal::makeInt(0);
                if (lp == "name") return LVal::makeString("");
                if (lp == "type") return LVal::makeSymbol("empty");
                return LVal::makeVoid();
            }
            const auto& m = *obj.mem;
            if (lp == "number") return LVal::makeInt(m.number);
            if (lp == "castlibnum" || lp == "castlib") return LVal::makeInt(m.castLib);
            if (lp == "name") return LVal::makeString(m.name);
            if (lp == "width") return LVal::makeInt(m.width);
            if (lp == "height") return LVal::makeInt(m.height);
            if (lp == "rect") return LVal::makeRect(0, 0, m.width, m.height);
            if (lp == "regpoint") return LVal::makePoint(double(m.regX), double(m.regY), false, false);
            if (lp == "depth") return LVal::makeInt(m.bitmap ? m.bitmap->bitDepth : 0);
            if (lp == "text") return LVal::makeString(m.textData.text);
            if (lp == "loop") return LVal::makeBool(m.sound ? m.sound->loop : false);
            if (lp == "image") {
                if (!m.bitmap) {
                    auto im = std::make_shared<LImage>(std::max(1, m.width), std::max(1, m.height));
                    return LVal::makeImageRef(im);
                }
                obj.mem->detachBitmap();
                auto im = std::make_shared<LImage>(m.bitmap);
                return LVal::makeImageRef(im);
            }
            if (lp == "type") {
                switch (m.type) {
                    case MemberType::Bitmap: return LVal::makeSymbol("bitmap");
                    case MemberType::Sound: return LVal::makeSymbol("sound");
                    case MemberType::Script: return LVal::makeSymbol("script");
                    case MemberType::FilmLoop: return LVal::makeSymbol("filmLoop");
                    case MemberType::Field: return LVal::makeSymbol("field");
                    case MemberType::Button: return LVal::makeSymbol("button");
                    case MemberType::Shape: return LVal::makeSymbol("shape");
                    case MemberType::Palette: return LVal::makeSymbol("palette");
                    case MemberType::Text: return LVal::makeSymbol("text");
                    default: return LVal::makeSymbol("empty");
                }
            }
            if (lp == "scripttype" && m.scriptIndex >= 0 && game_) {
                auto st = game_->scripts[size_t(m.scriptIndex)].scriptType;
                if (st == ScriptType::Parent) return LVal::makeSymbol("parent");
                if (st == ScriptType::Movie) return LVal::makeSymbol("movie");
                if (st == ScriptType::Score) return LVal::makeSymbol("score");
            }
            return LVal::makeVoid();
        }
        case LVal::Kind::CastLibRef: {
            if (!game_ || obj.i < 1 || obj.i > int(game_->castLibs.size())) {
                if (lp == "number") return LVal::makeInt(0);
                if (lp == "name") return LVal::makeString("");
                return LVal::makeVoid();
            }
            const auto& cl = game_->castLibs[size_t(obj.i - 1)];
            if (lp == "number") return LVal::makeInt(cl.number);
            if (lp == "name") return LVal::makeString(cl.name);
            if (lp == "filename") return LVal::makeString(castLinks_[obj.i].path);
            return LVal::makeVoid();
        }
        case LVal::Kind::SoundRef:
            if (lp == "volume") return LVal::makeInt(audio_.getVolume(obj.i));
            if (lp == "member") return LVal::makeMemberRef(audio_.getMember(obj.i));
            return LVal::makeVoid();
        case LVal::Kind::ImageRef:
            if (!obj.img) return LVal::makeVoid();
            if (lp == "width") return LVal::makeInt(obj.img->width);
            if (lp == "height") return LVal::makeInt(obj.img->height);
            if (lp == "rect") return LVal::makeRect(0, 0, obj.img->width, obj.img->height);
            return LVal::makeVoid();
        case LVal::Kind::StageRef:
            if (lp == "rect") return LVal::makeRect(0, 0, stage_.width(), stage_.height());
            if (lp == "bgcolor") return LVal::makeColor(stage_.bgColor() & 0xFFFFFFu);
            return LVal::makeVoid();
        default:
            return LVal::makeVoid();
    }
}

void DirectorEngine::setObjProp(const LVal& obj, const std::string& propName, const LVal& val) {
    std::string lp = asciiLower(propName);
    switch (obj.kind) {
        case LVal::Kind::Instance:
            setSelfProp(obj.inst, lp, val);
            break;
        case LVal::Kind::PropList:
            if (obj.plist) obj.plist->setByName(propName, true, val);
            break;
        case LVal::Kind::Point:
            if (!obj.pt) break;
            if (lp == "loch") { obj.pt->locH = val.toFloat(); obj.pt->hIsFloat = val.isFloat(); }
            else if (lp == "locv") { obj.pt->locV = val.toFloat(); obj.pt->vIsFloat = val.isFloat(); }
            break;
        case LVal::Kind::Rect:
            if (!obj.rc) break;
            if (lp == "left") obj.rc->left = val.toInt();
            else if (lp == "top") obj.rc->top = val.toInt();
            else if (lp == "right") obj.rc->right = val.toInt();
            else if (lp == "bottom") obj.rc->bottom = val.toInt();
            break;
        case LVal::Kind::SpriteRef: {
            int ch = obj.i;
            if (lp == "member") {
                if (val.kind == LVal::Kind::MemberRef) stage_.setMember(ch, val.mem);
                else if (val.isNumber() && val.toInt() <= 0) stage_.setMember(ch, nullptr);
                else if (val.kind == LVal::Kind::String && game_) stage_.setMember(ch, lookupMember(val, 0));
            } else if (lp == "loc" && val.kind == LVal::Kind::Point && val.pt) {
                stage_.setLoc(ch, val.pt->locH, val.pt->locV);
            } else if (lp == "loch") stage_.setLocH(ch, val.toFloat());
            else if (lp == "locv") stage_.setLocV(ch, val.toFloat());
            else if (lp == "width") stage_.setWidth(ch, val.toFloat());
            else if (lp == "height") stage_.setHeight(ch, val.toFloat());
            else if (lp == "rect" && val.kind == LVal::Kind::Rect && val.rc) stage_.setRect(ch, *val.rc);
            else if (lp == "ink") stage_.setInk(ch, val.toInt());
            else if (lp == "blend") stage_.setBlend(ch, val.toInt());
            else if (lp == "visible") stage_.setVisible(ch, val.toBool());
            else if (lp == "fliph") stage_.setFlipH(ch, val.toBool());
            else if (lp == "flipv") stage_.setFlipV(ch, val.toBool());
            else if (lp == "locz") stage_.setLocZ(ch, val.toInt());
            else if (lp == "rotation") stage_.setRotation(ch, val.toFloat());
            else if (lp == "puppet") stage_.setPuppet(ch, val.toBool());
            else if (lp == "forecolor") stage_.setForeColor(ch, colorFromVal(val));
            else if (lp == "backcolor") stage_.setBackColor(ch, colorFromVal(val));
            else if (lp == "scriptinstancelist" && val.kind == LVal::Kind::List && val.list) {
                stage_.sprite(ch).scriptInstanceList = val.list;
            }
            break;
        }
        case LVal::Kind::MemberRef:
            if (!obj.mem) break;
            if (lp == "regpoint" && val.kind == LVal::Kind::Point && val.pt) {
                obj.mem->regX = lingoInteger(val.pt->locH);
                obj.mem->regY = lingoInteger(val.pt->locV);
                if (obj.mem->bitmap) {
                    obj.mem->detachBitmap();
                    obj.mem->bitmap->regX = obj.mem->regX;
                    obj.mem->bitmap->regY = obj.mem->regY;
                }
            } else if (lp == "image" && val.kind == LVal::Kind::ImageRef && val.img) {
                auto bmp = std::make_shared<BitmapData>();
                bmp->width = val.img->width;
                bmp->height = val.img->height;
                bmp->regX = obj.mem->regX;
                bmp->regY = obj.mem->regY;
                bmp->bitDepth = 32;
                const uint32_t* srcPx = val.img->pixelData();
                if (srcPx) bmp->pixels.assign(srcPx, srcPx + size_t(bmp->width) * bmp->height);
                bmp->version = ++obj.mem->version;
                obj.mem->bitmap = bmp;
                obj.mem->borrowedPixels = false;
                obj.mem->width = bmp->width;
                obj.mem->height = bmp->height;
                obj.mem->type = MemberType::Bitmap;
            } else if (lp == "text") {
                obj.mem->textData.text = val.toString();
                ++obj.mem->version;
            } else if (lp == "name") {
                obj.mem->name = val.toString();
                obj.mem->lowerName = asciiLower(obj.mem->name);
            }
            break;
        case LVal::Kind::CastLibRef:
            if (lp == "filename") linkCast(obj.i, val.toString());
            break;
        case LVal::Kind::SoundRef:
            if (lp == "volume") audio_.setVolume(obj.i, val.toInt());
            break;
        case LVal::Kind::StageRef:
            if (lp == "bgcolor") stage_.setBgColor(colorFromVal(val));
            break;
        default:
            break;
    }
}

LVal DirectorEngine::getTopLevelProp(const std::string& lowerName) {
    if (lowerName == "stage") return LVal::makeStageRef();
    if (lowerName == "milliseconds") return LVal::makeInt(theMilliseconds());
    if (lowerName == "moviepath") return LVal::makeString("");
    if (lowerName == "moviename") return LVal::makeString("game.dcr");
    if (lowerName == "runmode") return LVal::makeString("Plugin");
    if (lowerName == "mouseloc") return LVal::makePoint(double(std::max(0, mouseX_)), double(std::max(0, mouseY_)), false, false);
    if (lowerName == "randomseed") return LVal::makeInt(rng_.getSeed());
    if (lowerName == "frame") return LVal::makeInt(currentFrame_);
    if (lowerName == "ticks") return LVal::makeInt(theTicks());
    if (lowerName == "timer") return LVal::makeInt(theTimer());
    return LVal::makeVoid();
}

LVal DirectorEngine::getTheBuiltin(const std::string& lowerName) {
    if (lowerName == "frame") return LVal::makeInt(currentFrame_);
    if (lowerName == "ticks") return LVal::makeInt(theTicks());
    if (lowerName == "stageleft") return LVal::makeInt(0);
    if (lowerName == "stagetop") return LVal::makeInt(0);
    if (lowerName == "stageright") return LVal::makeInt(stage_.width());
    if (lowerName == "stagebottom") return LVal::makeInt(stage_.height());
    return getTopLevelProp(lowerName);
}

LVal DirectorEngine::getTheEntity(int entityType, int entityField, const LVal& param) {
    if (entityType == 7) {
        if (entityField == 34) return LVal::makeInt(theTimer());
        if (entityField == 8) return LVal::makeBool(exitLock_);
    } else if (entityType == 8) {
        if (entityField == 4 && game_) return LVal::makeInt(static_cast<int32_t>(game_->castLibs.size()));
        if (entityField == 2 && game_) {
            int cl = param.kind == LVal::Kind::CastLibRef ? param.i :
                     param.isNumber() ? param.toInt() : game_->findCastLibByName(param.toString());
            if (cl >= 1 && cl <= int(game_->castLibs.size()) && castLinks_[cl].linked) {
                const auto& lib = game_->castLibs[size_t(cl - 1)];
                int maxN = lib.members.empty() ? 0 : lib.members.rbegin()->first;
                return LVal::makeInt(maxN);
            }
        }
    }
    return LVal::makeInt(0);
}

void DirectorEngine::setTheEntity(int entityType, int entityField, const LVal& /*param*/, const LVal& val) {
    if (entityType == 7 && entityField == 8) {
        exitLock_ = val.toBool();
    }
}

LVal DirectorEngine::tellCall(const std::string& methodName, const std::vector<LVal>& args) {
    if (tellStack_.empty()) return LVal::makeVoid();
    const LVal& target = tellStack_.back();
    std::string lm = asciiLower(methodName);
    if (target.kind == LVal::Kind::SpriteRef && lm == "go" && !args.empty()) {
        stage_.tellGo(target.i, args[0].toInt());
    }
    return LVal::makeVoid();
}

void DirectorEngine::applyPutChunk(uint8_t flags, int targetIdx, int firstChar, int lastChar,
                                   const LVal& val, std::shared_ptr<ScriptInstance> self,
                                   std::vector<LVal>& params, std::vector<LVal>& locals) {
    int putType = (flags >> 4) & 0x0F; // 1=into, 2=after, 3=before
    int varType = flags & 0x0F;        // 4=param, 5=local, 6=prop, 1=global
    LVal* target = nullptr;
    if (varType == 4) {
        size_t idx = size_t(targetIdx / 8);
        if (idx < params.size()) target = &params[idx];
    } else if (varType == 5) {
        size_t idx = size_t(targetIdx / 8);
        if (idx < locals.size()) target = &locals[idx];
    }
    (void)self;
    if (!target) return;

    std::string s = target->toString();
    std::string rep = val.toString();
    if (firstChar > 0) {
        int fc = firstChar - 1;
        int lc = (lastChar > 0 ? lastChar : firstChar) - 1;
        if (fc >= 0 && fc <= int(s.size())) {
            int end = std::min<int>(int(s.size()), std::max(fc, lc + 1));
            if (putType == 1) s.replace(size_t(fc), size_t(end - fc), rep);
            else if (putType == 2) s.insert(size_t(end), rep);
            else if (putType == 3) s.insert(size_t(fc), rep);
        }
    } else {
        if (putType == 1) s = rep;
        else if (putType == 2) s += rep;
        else if (putType == 3) s = rep + s;
    }
    *target = LVal::makeString(std::move(s));
}

// The movie initially points to empty casts. Assigning castLib.fileName
// activates a decoded cast in this engine. Never open a script-supplied path.
void DirectorEngine::linkCast(int number, const std::string& path) {
    if (!game_ || number < 1 || number >= int(castLinks_.size())) return;
    const auto& lib = game_->castLibs[number - 1];
    const std::string base = path.substr(path.find_last_of("/\\:") + 1);
    castLinks_[number] = {path, !lib.external || asciiLower(base) == asciiLower(lib.fileName)};
}

std::shared_ptr<MemberData> DirectorEngine::lookupMember(const LVal& key, int cast) const {
    if (!game_ || cast < 0 || cast >= int(castLinks_.size())) return nullptr;
    const auto name = key.isNumber() ? std::string{} : asciiLower(key.toString());
    if (!key.isNumber() && name.empty()) return nullptr;
    const int last = cast ? cast : int(game_->castLibs.size());
    for (int i = cast ? cast : 1; i <= last; ++i) {
        if (!castLinks_[i].linked) continue;
        const auto& lib = game_->castLibs[i - 1];
        if (key.isNumber()) {
            auto it = lib.members.find(key.toInt());
            if (it != lib.members.end()) return it->second;
        } else {
            auto it = lib.byLowerName.find(name);
            if (it != lib.byLowerName.end()) return it->second;
        }
    }
    return nullptr;
}

// =========================================================================
// External / Built-in Calls (all 56 extCalls in game.dcr)
// =========================================================================
LVal DirectorEngine::callExt(const std::string& name, const std::vector<LVal>& args, bool /*expectRet*/) {
    std::string ln = asciiLower(name);

    if (ln == "sprite") {
        int ch = args.empty() ? 0 : args[0].toInt();
        return LVal::makeSpriteRef(ch);
    }
    if (ln == "member") {
        if (!game_ || args.empty()) return LVal::makeMemberRef(nullptr);
        int cl = 0;
        if (args.size() >= 2 && !args[1].isVoid()) {
            if (args[1].kind == LVal::Kind::CastLibRef) cl = args[1].i;
            else if (args[1].isNumber()) cl = args[1].toInt();
            else cl = game_->findCastLibByName(args[1].toString());
            if (cl < 1) return LVal::makeMemberRef(nullptr);
        }
        return LVal::makeMemberRef(lookupMember(args[0], cl));
    }
    if (ln == "castlib") {
        if (!game_ || args.empty()) return LVal::makeCastLibRef(0);
        if (args[0].isNumber()) return LVal::makeCastLibRef(args[0].toInt());
        return LVal::makeCastLibRef(game_->findCastLibByName(args[0].toString()));
    }
    if (ln == "script") {
        if (!game_ || args.empty()) return LVal::makeScriptRef(-1);
        int sid = -1;
        if (args[0].isNumber()) {
            int cl = (args.size() >= 2) ? args[1].toInt() : 1;
            sid = game_->findScriptByCastMember(cl, args[0].toInt());
        } else {
            sid = game_->findScriptByName(args[0].toString());
        }
        return LVal::makeScriptRef(sid);
    }
    if (ln == "new") {
        if (args.empty() || !game_) return LVal::makeVoid();
        if (args[0].kind == LVal::Kind::Symbol && args[0].sLower == "bitmap") {
            int cl = 1;
            if (args.size() >= 2) {
                if (args[1].kind == LVal::Kind::CastLibRef) cl = args[1].i;
                else if (args[1].isNumber()) cl = args[1].toInt();
                else cl = game_->findCastLibByName(args[1].toString());
            }
            if (cl >= 1 && cl <= int(game_->castLibs.size())) {
                auto& lib = game_->castLibs[size_t(cl - 1)];
                int n = 1;
                while (true) {
                    auto mit = lib.members.find(n);
                    if (mit == lib.members.end() || !mit->second || mit->second->type == MemberType::Empty) break;
                    ++n;
                }
                auto m = std::make_shared<MemberData>();
                m->number = n;
                m->castLib = cl;
                m->type = MemberType::Bitmap;
                lib.members[n] = m;
                return LVal::makeMemberRef(m);
            }
            return LVal::makeMemberRef(nullptr);
        }
        int sid = -1;
        if (args[0].kind == LVal::Kind::ScriptRef) sid = args[0].i;
        else if (args[0].kind == LVal::Kind::String) sid = game_->findScriptByName(args[0].s);
        if (sid < 0 || sid >= int(game_->scripts.size())) return LVal::makeVoid();
        auto inst = instantiateScript(sid);
        LVal instVal = LVal::makeInstance(inst);
        const auto& sc = game_->scripts[size_t(sid)];
        auto it = sc.handlerByLowerName.find("new");
        if (it != sc.handlerByLowerName.end()) {
            std::vector<LVal> p;
            p.reserve(args.size());
            p.push_back(instVal);
            for (size_t i = 1; i < args.size(); ++i) p.push_back(args[i]);
            LVal r = callHandler(sid, it->second, inst, p);
            return r.isVoid() ? instVal : r;
        }
        return instVal;
    }
    if (ln == "sound") {
        int ch = args.empty() ? 1 : args[0].toInt();
        return LVal::makeSoundRef(ch);
    }
    if (ln == "point") {
        double h = args.size() > 0 ? args[0].toFloat() : 0.0;
        double v = args.size() > 1 ? args[1].toFloat() : 0.0;
        bool hf = args.size() > 0 && args[0].isFloat();
        bool vf = args.size() > 1 && args[1].isFloat();
        return LVal::makePoint(h, v, hf, vf);
    }
    if (ln == "rect") {
        if (args.size() == 2 && args[0].kind == LVal::Kind::Point && args[1].kind == LVal::Kind::Point &&
            args[0].pt && args[1].pt) {
            return LVal::makeRect(args[0].pt->locH, args[0].pt->locV, args[1].pt->locH, args[1].pt->locV);
        }
        double l = args.size() > 0 ? args[0].toFloat() : 0.0;
        double t = args.size() > 1 ? args[1].toFloat() : 0.0;
        double r = args.size() > 2 ? args[2].toFloat() : 0.0;
        double b = args.size() > 3 ? args[3].toFloat() : 0.0;
        return LVal::makeRect(l, t, r, b);
    }
    if (ln == "rgb") {
        if (args.size() >= 3) {
            uint32_t r = uint32_t(std::clamp(args[0].toInt(), 0, 255));
            uint32_t g = uint32_t(std::clamp(args[1].toInt(), 0, 255));
            uint32_t b = uint32_t(std::clamp(args[2].toInt(), 0, 255));
            return LVal::makeColor((r << 16) | (g << 8) | b);
        }
        if (args.size() == 1 && args[0].kind == LVal::Kind::String) {
            std::string hex = args[0].s;
            if (!hex.empty() && hex[0] == '#') hex = hex.substr(1);
            uint32_t v = static_cast<uint32_t>(std::strtoul(hex.c_str(), nullptr, 16));
            return LVal::makeColor(v & 0xFFFFFFu);
        }
        return LVal::makeColor(0);
    }
    if (ln == "random") {
        if (args.size() >= 2) return LVal::makeInt(rng_.random2(args[0].toInt(), args[1].toInt()));
        if (args.size() == 1) return LVal::makeInt(rng_.random1(args[0].toInt()));
        return LVal::makeInt(1);
    }
    if (ln == "keypressed") {
        if (args.empty()) return LVal::makeInt(0);
        return LVal::makeBool(isKeyPressed(args[0].toInt()));
    }
    if (ln == "go") {
        if (!args.empty()) go(args[0]);
        return LVal::makeVoid();
    }
    if (ln == "label") {
        return LVal::makeInt(args.empty() ? 0 : label(args[0].toString()));
    }
    if (ln == "marker") {
        return LVal::makeInt(marker(args.empty() ? 0 : args[0].toInt()));
    }
    if (ln == "puppetsprite") {
        if (args.size() >= 2) stage_.setPuppet(args[0].toInt(), args[1].toBool());
        return LVal::makeVoid();
    }
    if (ln == "puppettempo" || ln == "preloadmember" || ln == "updatestage" ||
        ln == "gotonetpage" || ln == "importfileinto" || ln == "netabort" || ln == "nothing" || ln == "put") {
        return LVal::makeVoid();
    }
    if (ln == "cursor") {
        if (!args.empty()) {
            cursorId_ = args[0].toInt();
            if (cursorCb_) cursorCb_(cursorId_);
        }
        return LVal::makeVoid();
    }
    if (ln == "clearglobals") {
        globals_.clear();
        return LVal::makeVoid();
    }
    if (ln == "starttimer") {
        timerOriginTicks_ = theTicks();
        return LVal::makeVoid();
    }
    if (ln == "void") return LVal::makeVoid();
    if (ln == "voidp") return LVal::makeBool(args.empty() || args[0].isVoid());
    if (ln == "objectp") {
        if (args.empty()) return LVal::makeBool(false);
        auto k = args[0].kind;
        bool isObj = (k == LVal::Kind::Instance || k == LVal::Kind::List || k == LVal::Kind::PropList ||
                      k == LVal::Kind::Point || k == LVal::Kind::Rect || k == LVal::Kind::ImageRef ||
                      k == LVal::Kind::MemberRef || k == LVal::Kind::ScriptRef || k == LVal::Kind::SpriteRef ||
                      k == LVal::Kind::SoundRef || k == LVal::Kind::CastLibRef || k == LVal::Kind::Color);
        return LVal::makeBool(isObj);
    }
    if (ln == "integerp") return LVal::makeBool(!args.empty() && args[0].kind == LVal::Kind::Int);
    if (ln == "listp") {
        return LVal::makeBool(!args.empty() &&
                              (args[0].kind == LVal::Kind::List || args[0].kind == LVal::Kind::PropList));
    }
    if (ln == "ilk") {
        if (args.empty()) return LVal::makeSymbol("void");
        std::string sym;
        switch (args[0].kind) {
            case LVal::Kind::Void: sym = "void"; break;
            case LVal::Kind::Int: sym = "integer"; break;
            case LVal::Kind::Float: sym = "float"; break;
            case LVal::Kind::String: sym = "string"; break;
            case LVal::Kind::Symbol: sym = "symbol"; break;
            case LVal::Kind::Point: sym = "point"; break;
            case LVal::Kind::Rect: sym = "rect"; break;
            case LVal::Kind::List: sym = "list"; break;
            case LVal::Kind::PropList: sym = "propList"; break;
            case LVal::Kind::Instance: sym = "instance"; break;
            case LVal::Kind::ScriptRef: sym = "script"; break;
            case LVal::Kind::MemberRef: sym = "member"; break;
            case LVal::Kind::SpriteRef: sym = "sprite"; break;
            case LVal::Kind::ImageRef: sym = "image"; break;
            case LVal::Kind::Color: sym = "color"; break;
            default: sym = "object"; break;
        }
        if (args.size() >= 2) {
            std::string want = args[1].kind == LVal::Kind::Symbol ? args[1].sLower : asciiLower(args[1].toString());
            if (want == "linearlist") return LVal::makeBool(args[0].kind == LVal::Kind::List);
            if (want == "list") return LVal::makeBool(args[0].kind == LVal::Kind::List || args[0].kind == LVal::Kind::PropList);
            return LVal::makeBool(asciiLower(sym) == want);
        }
        return LVal::makeSymbol(sym);
    }
    if (ln == "integer") {
        if (args.empty() || args[0].isVoid()) return LVal::makeVoid();
        if (args[0].kind == LVal::Kind::String) {
            char* endp = nullptr;
            double v = std::strtod(args[0].s.c_str(), &endp);
            if (endp == args[0].s.c_str()) return LVal::makeVoid();
            return LVal::makeInt(lingoInteger(v));
        }
        return LVal::makeInt(args[0].toInt());
    }
    if (ln == "float") {
        return LVal::makeFloat(args.empty() ? 0.0 : args[0].toFloat());
    }
    if (ln == "abs") {
        if (args.empty()) return LVal::makeInt(0);
        if (args[0].isFloat()) return LVal::makeFloat(std::fabs(args[0].f));
        return LVal::makeInt(std::abs(args[0].toInt()));
    }
    if (ln == "power") {
        double b = args.size() > 0 ? args[0].toFloat() : 0.0;
        double e = args.size() > 1 ? args[1].toFloat() : 0.0;
        return LVal::makeFloat(std::pow(b, e));
    }
    if (ln == "bitand") return LVal::makeInt((args.size() > 0 ? args[0].toInt() : 0) & (args.size() > 1 ? args[1].toInt() : 0));
    if (ln == "bitor") return LVal::makeInt((args.size() > 0 ? args[0].toInt() : 0) | (args.size() > 1 ? args[1].toInt() : 0));
    if (ln == "bitxor") return LVal::makeInt((args.size() > 0 ? args[0].toInt() : 0) ^ (args.size() > 1 ? args[1].toInt() : 0));
    if (ln == "bitnot") return LVal::makeInt(~(args.size() > 0 ? args[0].toInt() : 0));
    if (ln == "string") return LVal::makeString(args.empty() ? "" : args[0].toString());
    if (ln == "chartonum") {
        if (args.empty()) return LVal::makeInt(0);
        std::string s = args[0].toString();
        return LVal::makeInt(s.empty() ? 0 : static_cast<unsigned char>(s[0]));
    }
    if (ln == "numtochar") {
        int c = args.empty() ? 0 : args[0].toInt();
        return LVal::makeString(std::string(1, static_cast<char>(c & 0xFF)));
    }
    if (ln == "chars") {
        if (args.size() < 3) return LVal::makeString("");
        std::string s = args[0].toString();
        int first = std::max(1, args[1].toInt());
        int last = std::min<int>(int(s.size()), args[2].toInt());
        if (first > last || first > int(s.size())) return LVal::makeString("");
        return LVal::makeString(s.substr(size_t(first - 1), size_t(last - first + 1)));
    }
    if (ln == "offset") {
        if (args.size() < 2) return LVal::makeInt(0);
        std::string sub = asciiLower(args[0].toString());
        std::string str = asciiLower(args[1].toString());
        size_t pos = str.find(sub);
        return LVal::makeInt(pos == std::string::npos ? 0 : static_cast<int32_t>(pos + 1));
    }
    if (ln == "count") {
        if (args.empty()) return LVal::makeInt(0);
        if (args[0].kind == LVal::Kind::List && args[0].list) return LVal::makeInt(int32_t(args[0].list->items.size()));
        if (args[0].kind == LVal::Kind::PropList && args[0].plist) return LVal::makeInt(int32_t(args[0].plist->entries.size()));
        return LVal::makeInt(0);
    }
    if (ln == "getat") {
        if (args.size() < 2) return LVal::makeVoid();
        int idx = args[1].toInt();
        if (args[0].kind == LVal::Kind::List && args[0].list) {
            if (idx >= 1 && idx <= int(args[0].list->items.size())) return args[0].list->items[size_t(idx - 1)];
        } else if (args[0].kind == LVal::Kind::PropList && args[0].plist) {
            if (idx >= 1 && idx <= int(args[0].plist->entries.size())) return args[0].plist->entries[size_t(idx - 1)].value;
        }
        return LVal::makeVoid();
    }
    if (ln == "erase") {
        if (!args.empty() && args[0].kind == LVal::Kind::MemberRef && args[0].mem) {
            args[0].mem->bitmap.reset();
            args[0].mem->width = 0;
            args[0].mem->height = 0;
            args[0].mem->type = MemberType::Empty;
            ++args[0].mem->version;
        }
        return LVal::makeVoid();
    }
    if (ln == "value") {
        if (args.empty()) return LVal::makeVoid();
        std::string s = args[0].toString();
        InitVal iv;
        if (parseLingoLiteral(s, iv)) return initValToLVal(iv);
        return LVal::makeVoid();
    }
    if (ln == "externalparamvalue") return LVal::makeVoid();
    if (ln == "preloadnetthing") return LVal::makeInt(nextNetId_++);
    if (ln == "netdone") return LVal::makeInt(1);
    if (ln == "neterror") {
        if (!args.empty() && args[0].toInt() < 0) return LVal::makeString("");
        return LVal::makeString("OK");
    }
    if (ln == "getstreamstatus") {
        LVal pl = LVal::makePropList();
        std::string url = args.empty() ? "" : args[0].toString();
        pl.plist->setByName("URL", true, LVal::makeString(url));
        pl.plist->setByName("state", true, LVal::makeString("Complete"));
        pl.plist->setByName("bytesSoFar", true, LVal::makeInt(1));
        pl.plist->setByName("bytesTotal", true, LVal::makeInt(1));
        pl.plist->setByName("error", true, LVal::makeString("OK"));
        return pl;
    }

    // Movie script handler fallback
    if (game_) {
        for (int sid : game_->movieScriptIndices) {
            const auto& sc = game_->scripts[size_t(sid)];
            auto it = sc.handlerByLowerName.find(ln);
            if (it != sc.handlerByLowerName.end()) {
                return callHandler(sid, it->second, nullptr, args);
            }
        }
    }
    return LVal::makeVoid();
}

// =========================================================================
// Object Method Dispatch (`0x67` objCall)
// =========================================================================
LVal DirectorEngine::callInstanceMethod(const std::shared_ptr<ScriptInstance>& inst,
                                        const std::string& lowerMethod,
                                        const std::vector<LVal>& args,
                                        bool& found) {
    found = false;
    if (!inst || !game_) return LVal::makeVoid();
    auto cur = inst;
    int depth = 0;
    while (cur && depth++ < 32) {
        if (cur->scriptId >= 0 && cur->scriptId < int(game_->scripts.size())) {
            const auto& sc = game_->scripts[size_t(cur->scriptId)];
            auto it = sc.handlerByLowerName.find(lowerMethod);
            if (it != sc.handlerByLowerName.end()) {
                found = true;
                // Director 8 ancestor dispatch:
                // - `me` (args[0] / params[0]) stays the original receiver `inst` (so `me.bar()`
                //   dispatches virtually on child, while explicit `ancestor.foo()` passes `ancestor`).
                // - Bare property slots (`0x4A getProp` / `0x50 setProp`, including `ancestor`) bind
                //   to `cur`, the script instance in the chain that owns this handler.
                return callHandler(cur->scriptId, it->second, cur, args);
            }
        }
        cur = cur->getAncestor();
    }
    return LVal::makeVoid();
}

LVal DirectorEngine::callObj(const std::string& methodName, const std::vector<LVal>& args, bool expectRet) {
    if (args.empty()) return LVal::makeVoid();
    const LVal& obj = args[0];
    std::string lm = asciiLower(methodName);

    auto indexGet = [&](const LVal& container, const LVal& key) -> LVal {
        if (container.kind == LVal::Kind::List && container.list) {
            int i = key.toInt();
            if (i >= 1 && i <= int(container.list->items.size())) return container.list->items[size_t(i - 1)];
            return LVal::makeVoid();
        }
        if (container.kind == LVal::Kind::PropList && container.plist) {
            return container.plist->get(key);
        }
        if (container.kind == LVal::Kind::Instance) {
            return getObjProp(container, key.toString());
        }
        if (container.kind == LVal::Kind::String) {
            int i = key.toInt();
            if (i >= 1 && i <= int(container.s.size())) return LVal::makeString(std::string(1, container.s[size_t(i - 1)]));
            return LVal::makeString("");
        }
        return LVal::makeVoid();
    };

    auto indexSet = [&](const LVal& container, const LVal& key, const LVal& val) {
        if (container.kind == LVal::Kind::List && container.list) {
            int i = key.toInt();
            if (i >= 1) {
                auto& items = container.list->items;
                while (int(items.size()) < i - 1) items.push_back(LVal::makeInt(0));
                if (int(items.size()) == i - 1) items.push_back(val);
                else items[size_t(i - 1)] = val;
            }
        } else if (container.kind == LVal::Kind::PropList && container.plist) {
            container.plist->set(key, val);
        } else if (container.kind == LVal::Kind::Instance) {
            setObjProp(container, key.toString(), val);
        }
    };

    // Director indexed-property syntax: obj.prop[idx] / obj.prop[idx] = val
    if (lm == "getprop" || lm == "getpropref") {
        if (args.size() == 2) return indexGet(obj, args[1]);
        if (args.size() == 3) {
            if (obj.kind == LVal::Kind::String && asciiLower(args[1].toString()) == "char") {
                return indexGet(obj, args[2]);
            }
            return indexGet(getObjProp(obj, args[1].toString()), args[2]);
        }
        if (args.size() == 4) {
            if (obj.kind == LVal::Kind::String && asciiLower(args[1].toString()) == "char") {
                int a = std::max(1, args[2].toInt());
                int b = std::min<int>(int(obj.s.size()), args[3].toInt());
                if (a > b || a > int(obj.s.size())) return LVal::makeString("");
                return LVal::makeString(obj.s.substr(size_t(a - 1), size_t(b - a + 1)));
            }
            LVal sub = indexGet(getObjProp(obj, args[1].toString()), args[2]);
            return indexGet(sub, args[3]);
        }
    }
    if (lm == "setprop") {
        if (args.size() == 3) {
            indexSet(obj, args[1], args[2]);
            return LVal::makeVoid();
        }
        if (args.size() == 4) {
            LVal sub = getObjProp(obj, args[1].toString());
            indexSet(sub, args[2], args[3]);
            return LVal::makeVoid();
        }
    }

    // Director dot-count syntax: obj.prop.count compiles to objCall count(obj, #prop)
    if (lm == "count" && args.size() == 2) {
        LVal target = getObjProp(obj, args[1].toString());
        if (target.kind == LVal::Kind::List && target.list) return LVal::makeInt(int32_t(target.list->items.size()));
        if (target.kind == LVal::Kind::PropList && target.plist) return LVal::makeInt(int32_t(target.plist->entries.size()));
        if (target.kind == LVal::Kind::String) return LVal::makeInt(int32_t(target.s.size()));
        return LVal::makeInt(0);
    }

    // 1. ScriptInstance (game classes & behaviors)
    if (obj.kind == LVal::Kind::Instance && obj.inst) {
        if (lm == "handler" && args.size() >= 2) {
            std::string want = args[1].kind == LVal::Kind::Symbol ? args[1].sLower : asciiLower(args[1].toString());
            auto cur = obj.inst;
            int depth = 0;
            while (cur && depth++ < 32 && game_) {
                if (cur->scriptId >= 0 && cur->scriptId < int(game_->scripts.size())) {
                    if (game_->scripts[size_t(cur->scriptId)].handlerByLowerName.count(want)) {
                        return LVal::makeBool(true);
                    }
                }
                cur = cur->getAncestor();
            }
            return LVal::makeBool(false);
        }
        if ((lm == "getaprop" || lm == "getat") && args.size() >= 2) {
            std::string want = args[1].kind == LVal::Kind::Symbol ? args[1].sLower : asciiLower(args[1].toString());
            return getSelfProp(obj.inst, want);
        }
        if ((lm == "setaprop" || lm == "setat") && args.size() >= 3) {
            std::string want = args[1].kind == LVal::Kind::Symbol ? args[1].sLower : asciiLower(args[1].toString());
            setSelfProp(obj.inst, want, args[2]);
            return LVal::makeVoid();
        }
        bool found = false;
        LVal res = callInstanceMethod(obj.inst, lm, args, found);
        return res;
    }

    // 2. ScriptRef: script("X").new(...)
    if (obj.kind == LVal::Kind::ScriptRef && lm == "new") {
        return callExt("new", args, expectRet);
    }

    // 3. Linear List
    if (obj.kind == LVal::Kind::List && obj.list) {
        auto& items = obj.list->items;
        if (lm == "count") return LVal::makeInt(int32_t(items.size()));
        if (lm == "append" || lm == "add") {
            if (args.size() >= 2) items.push_back(args[1]);
            return LVal::makeVoid();
        }
        if (lm == "getat") {
            int i = args.size() >= 2 ? args[1].toInt() : 0;
            if (i >= 1 && i <= int(items.size())) return items[size_t(i - 1)];
            return LVal::makeVoid();
        }
        if (lm == "setat") {
            if (args.size() >= 3) {
                int i = args[1].toInt();
                if (i >= 1) {
                    while (int(items.size()) < i - 1) items.push_back(LVal::makeInt(0));
                    if (int(items.size()) == i - 1) items.push_back(args[2]);
                    else items[size_t(i - 1)] = args[2];
                }
            }
            return LVal::makeVoid();
        }
        if (lm == "deleteat") {
            int i = args.size() >= 2 ? args[1].toInt() : 0;
            if (i >= 1 && i <= int(items.size())) items.erase(items.begin() + (i - 1));
            return LVal::makeVoid();
        }
        if (lm == "deleteone") {
            if (args.size() >= 2) {
                for (size_t i = 0; i < items.size(); ++i) {
                    if (lingoEquals(items[i], args[1])) {
                        items.erase(items.begin() + ptrdiff_t(i));
                        break;
                    }
                }
            }
            return LVal::makeVoid();
        }
        if (lm == "getpos" || lm == "getone") {
            if (args.size() >= 2) {
                for (size_t i = 0; i < items.size(); ++i) {
                    if (lingoEquals(items[i], args[1])) return LVal::makeInt(int32_t(i + 1));
                }
            }
            return LVal::makeInt(0);
        }
        if (lm == "getlast") {
            return items.empty() ? LVal::makeVoid() : items.back();
        }
        if (lm == "addat") {
            if (args.size() >= 3) {
                int i = std::clamp(args[1].toInt() - 1, 0, int(items.size()));
                items.insert(items.begin() + i, args[2]);
            }
            return LVal::makeVoid();
        }
        if (lm == "duplicate") {
            auto copy = std::make_shared<LList>();
            copy->items = items;
            return LVal::makeList(copy);
        }
        if (lm == "sort") {
            std::sort(items.begin(), items.end(), [](const LVal& a, const LVal& b) {
                return lingoCompare(a, b) < 0;
            });
            return LVal::makeVoid();
        }
        if (lm == "getprop" || lm == "getaprop" || lm == "getpropref") {
            int i = args.size() >= 2 ? args[1].toInt() : 0;
            if (i >= 1 && i <= int(items.size())) return items[size_t(i - 1)];
            return LVal::makeVoid();
        }
        if (lm == "setprop") {
            if (args.size() >= 3) {
                int i = args[1].toInt();
                if (i >= 1) {
                    while (int(items.size()) < i - 1) items.push_back(LVal::makeInt(0));
                    if (int(items.size()) == i - 1) items.push_back(args[2]);
                    else items[size_t(i - 1)] = args[2];
                }
            }
            return LVal::makeVoid();
        }
        return LVal::makeVoid();
    }

    // 4. Property List
    if (obj.kind == LVal::Kind::PropList && obj.plist) {
        auto& pl = *obj.plist;
        if (lm == "count") return LVal::makeInt(int32_t(pl.entries.size()));
        if (lm == "addprop" && args.size() >= 3) {
            pl.addProp(args[1], args[2]);
            return LVal::makeVoid();
        }
        if ((lm == "setprop" || lm == "setaprop") && args.size() >= 3) {
            pl.set(args[1], args[2]);
            return LVal::makeVoid();
        }
        if ((lm == "getaprop" || lm == "getprop" || lm == "getpropref") && args.size() >= 2) {
            return pl.get(args[1]);
        }
        if (lm == "findpos" && args.size() >= 2) {
            int idx = pl.findIndex(args[1]);
            return idx >= 0 ? LVal::makeInt(int32_t(idx + 1)) : LVal::makeVoid();
        }
        if (lm == "getpropat" && args.size() >= 2) {
            int i = args[1].toInt();
            if (i >= 1 && i <= int(pl.entries.size())) return pl.entries[size_t(i - 1)].key;
            return LVal::makeVoid();
        }
        if (lm == "getat" && args.size() >= 2) {
            if (args[1].isNumber()) {
                int i = args[1].toInt();
                if (i >= 1 && i <= int(pl.entries.size())) return pl.entries[size_t(i - 1)].value;
            }
            return pl.get(args[1]);
        }
        if (lm == "setat" && args.size() >= 3) {
            if (args[1].isNumber()) {
                int i = args[1].toInt();
                if (i >= 1 && i <= int(pl.entries.size())) {
                    pl.entries[size_t(i - 1)].value = args[2];
                    return LVal::makeVoid();
                }
            }
            pl.set(args[1], args[2]);
            return LVal::makeVoid();
        }
        if (lm == "getone" && args.size() >= 2) {
            for (const auto& e : pl.entries) {
                if (lingoEquals(e.value, args[1])) return e.key;
            }
            return LVal::makeInt(0);
        }
        if (lm == "getpos" && args.size() >= 2) {
            for (size_t i = 0; i < pl.entries.size(); ++i) {
                if (lingoEquals(pl.entries[i].value, args[1])) return LVal::makeInt(int32_t(i + 1));
            }
            return LVal::makeInt(0);
        }
        if (lm == "deleteat" && args.size() >= 2) {
            int i = args[1].toInt();
            if (i >= 1 && i <= int(pl.entries.size())) pl.entries.erase(pl.entries.begin() + (i - 1));
            return LVal::makeVoid();
        }
        if (lm == "deleteprop" && args.size() >= 2) {
            int idx = pl.findIndex(args[1]);
            if (idx >= 0) pl.entries.erase(pl.entries.begin() + idx);
            return LVal::makeVoid();
        }
        if (lm == "duplicate") {
            auto copy = std::make_shared<LPropList>();
            copy->entries = pl.entries;
            return LVal::makePropList(copy);
        }
        if (lm == "sort") {
            std::sort(pl.entries.begin(), pl.entries.end(),
                      [](const auto& a, const auto& b) { return lingoCompare(a.key, b.key) < 0; });
            return LVal::makeVoid();
        }
        return LVal::makeVoid();
    }

    // 5. Point
    if (obj.kind == LVal::Kind::Point && obj.pt) {
        if (lm == "duplicate") return LVal::makePoint(obj.pt->locH, obj.pt->locV, obj.pt->hIsFloat, obj.pt->vIsFloat);
        if (lm == "inside" && args.size() >= 2 && args[1].kind == LVal::Kind::Rect && args[1].rc) {
            const auto& r = *args[1].rc;
            bool in = (obj.pt->locH >= r.left && obj.pt->locH < r.right &&
                       obj.pt->locV >= r.top && obj.pt->locV < r.bottom);
            return LVal::makeBool(in);
        }
        return LVal::makeVoid();
    }

    // 6. Rect
    if (obj.kind == LVal::Kind::Rect && obj.rc) {
        const auto& r = *obj.rc;
        if (lm == "duplicate") return LVal::makeRect(r.left, r.top, r.right, r.bottom);
        if (lm == "offset" && args.size() >= 3) {
            int32_t dh = args[1].toInt();
            int32_t dv = args[2].toInt();
            return LVal::makeRect(r.left + dh, r.top + dv, r.right + dh, r.bottom + dv);
        }
        if (lm == "inflate" && args.size() >= 3) {
            int32_t dh = args[1].toInt();
            int32_t dv = args[2].toInt();
            return LVal::makeRect(r.left - dh, r.top - dv, r.right + dh, r.bottom + dv);
        }
        if (lm == "intersect" && args.size() >= 2 && args[1].kind == LVal::Kind::Rect && args[1].rc) {
            const auto& o = *args[1].rc;
            int32_t l = std::max(r.left, o.left);
            int32_t t = std::max(r.top, o.top);
            int32_t rr = std::min(r.right, o.right);
            int32_t b = std::min(r.bottom, o.bottom);
            if (rr <= l || b <= t) return LVal::makeRect(0, 0, 0, 0);
            return LVal::makeRect(l, t, rr, b);
        }
        if (lm == "inside" && args.size() >= 2 && args[1].kind == LVal::Kind::Rect && args[1].rc) {
            const auto& o = *args[1].rc;
            return LVal::makeBool(r.left >= o.left && r.top >= o.top && r.right <= o.right && r.bottom <= o.bottom);
        }
        return LVal::makeVoid();
    }

    // 7. String chunk getProp (`s.char[i]` compiles to `objCall getProp` with args `[s, #char, i]`)
    if (obj.kind == LVal::Kind::String) {
        if ((lm == "getprop" || lm == "getpropref") && args.size() >= 3) {
            std::string chunkKind = args[1].kind == LVal::Kind::Symbol ? args[1].sLower : asciiLower(args[1].toString());
            int idx = args[2].toInt();
            if (chunkKind == "char") {
                if (idx >= 1 && idx <= int(obj.s.size())) {
                    return LVal::makeString(std::string(1, obj.s[size_t(idx - 1)]));
                }
                return LVal::makeString("");
            }
        }
        return LVal::makeVoid();
    }

    // 8. Image
    if (obj.kind == LVal::Kind::ImageRef && obj.img) {
        if (lm == "duplicate") return LVal::makeImageRef(obj.img->duplicate());
        if (lm == "copypixels" && args.size() >= 4 &&
            args[1].kind == LVal::Kind::ImageRef && args[1].img &&
            args[2].kind == LVal::Kind::Rect && args[2].rc &&
            args[3].kind == LVal::Kind::Rect && args[3].rc) {
            obj.img->copyPixels(*args[1].img, *args[2].rc, *args[3].rc);
            return LVal::makeVoid();
        }
        return LVal::makeVoid();
    }

    // 9. Member
    if (obj.kind == LVal::Kind::MemberRef && obj.mem) {
        if (lm == "erase") {
            obj.mem->bitmap.reset();
            obj.mem->width = 0;
            obj.mem->height = 0;
            obj.mem->type = MemberType::Empty;
            ++obj.mem->version;
        }
        return LVal::makeVoid();
    }

    // 10. SoundChannel
    if (obj.kind == LVal::Kind::SoundRef) {
        int ch = obj.i;
        if (lm == "play") {
            if (args.size() >= 2 && args[1].kind == LVal::Kind::MemberRef) {
                audio_.play(ch, args[1].mem);
            }
            return LVal::makeVoid();
        }
        if (lm == "stop") {
            audio_.stop(ch);
            return LVal::makeVoid();
        }
        if (lm == "isbusy") {
            return LVal::makeBool(audio_.isBusy(ch));
        }
        return LVal::makeVoid();
    }

    // 11. SpriteRef
    if (obj.kind == LVal::Kind::SpriteRef) {
        int ch = obj.i;
        if (lm == "go" && args.size() >= 2) {
            stage_.tellGo(ch, args[1].toInt());
            return LVal::makeVoid();
        }
        // Forward to sprite's scriptInstanceList if a behavior implements it
        auto listCopy = stage_.sprite(ch).scriptInstanceList->items;
        for (const auto& iv : listCopy) {
            if (iv.kind == LVal::Kind::Instance && iv.inst) {
                std::vector<LVal> fargs = args;
                fargs[0] = iv;
                bool found = false;
                LVal res = callInstanceMethod(iv.inst, lm, fargs, found);
                if (found) return res;
            }
        }
        return LVal::makeVoid();
    }

    return LVal::makeVoid();
}

// =========================================================================
// Handler Invocation (Static Recompiled C++ Dispatch OR Bytecode VM)
// =========================================================================
LVal DirectorEngine::callLocal(int scriptId, int handlerIdx,
                               const std::shared_ptr<ScriptInstance>& self,
                               const std::vector<LVal>& args) {
    if (!game_ || scriptId < 0 || scriptId >= int(game_->scripts.size())) return LVal::makeVoid();
    const auto& sc = game_->scripts[size_t(scriptId)];
    if (handlerIdx < 0 || handlerIdx >= int(sc.handlers.size())) return LVal::makeVoid();
    const auto& h = sc.handlers[size_t(handlerIdx)];
    bool wantsMe = !h.argNames.empty() && asciiLower(h.argNames[0]) == "me";
    if (wantsMe && self) {
        std::vector<LVal> p;
        p.reserve(args.size() + 1);
        p.push_back(LVal::makeInstance(self));
        for (const auto& a : args) p.push_back(a);
        return callHandler(scriptId, handlerIdx, self, p);
    }
    return callHandler(scriptId, handlerIdx, self, args);
}

LVal DirectorEngine::callHandler(int scriptId, int handlerIdx,
                                 const std::shared_ptr<ScriptInstance>& self,
                                 const std::vector<LVal>& params) {
    struct DepthGuard {
        int& d;
        explicit DepthGuard(int& v) : d(v) { ++d; }
        ~DepthGuard() { --d; }
    } guard(callDepth_);

    // Fast path: statically recompiled C++ handler!
    if (!staticHandlers_.empty()) {
        uint64_t key = (uint64_t(uint32_t(scriptId)) << 32) | uint32_t(handlerIdx);
        auto it = staticHandlers_.find(key);
        if (it != staticHandlers_.end()) {
            ++staticCalls_;
            return it->second(*this, self, params);
        }
    }
    if (!game_ || scriptId < 0 || scriptId >= int(game_->scripts.size())) return LVal::makeVoid();
    const auto& sc = game_->scripts[size_t(scriptId)];
    if (handlerIdx < 0 || handlerIdx >= int(sc.handlers.size())) return LVal::makeVoid();
    ++bytecodeCalls_;
    return execBytecode(sc, sc.handlers[size_t(handlerIdx)], self, params);
}

// =========================================================================
// Director 8 Lingo Bytecode VM (all 55 opcodes used by Battle Blitz)
// =========================================================================
LVal DirectorEngine::execBytecode(const LingoScript& script, const LingoHandler& h,
                                  std::shared_ptr<ScriptInstance> self,
                                  std::vector<LVal> params) {
    const auto& bc = h.bytecode;
    const size_t len = bc.size();
    if (params.size() < h.argNames.size()) params.resize(h.argNames.size());
    std::vector<LVal> locals(h.localNames.size());
    std::vector<LVal> st;
    st.reserve(32);

    LVal retVal = LVal::makeVoid();
    size_t ip = 0;

    auto pop = [&]() -> LVal {
        if (st.empty()) return LVal::makeVoid();
        LVal v = std::move(st.back());
        st.pop_back();
        return v;
    };

    auto getName = [&](int32_t idx) -> const std::string& {
        static const std::string kEmpty;
        return (idx >= 0 && size_t(idx) < script.names.size()) ? script.names[size_t(idx)] : kEmpty;
    };

    while (ip < len) {
        size_t opStart = ip;
        uint8_t op = bc[ip++];
        uint8_t bop = op;
        int32_t arg = 0;
        if (op >= 0xC0) {
            if (ip + 4 > len) break;
            arg = beI32(bc.data(), ip);
            ip += 4;
            bop = static_cast<uint8_t>(op - 0x80);
        } else if (op >= 0x80) {
            if (ip + 2 > len) break;
            uint16_t u = beU16(bc.data(), ip);
            ip += 2;
            bop = static_cast<uint8_t>(op - 0x40);
            arg = (bop == 0x41) ? static_cast<int16_t>(u) : static_cast<int32_t>(u);
        } else if (op >= 0x40) {
            if (ip + 1 > len) break;
            uint8_t u = bc[ip++];
            arg = (bop == 0x41) ? static_cast<int8_t>(u) : static_cast<int32_t>(u);
        }

        switch (bop) {
            case 0x01: // ret
                return retVal;
            case 0x03: // pushZero
                st.push_back(LVal::makeInt(0));
                break;
            case 0x04: { LVal b = pop(), a = pop(); st.push_back(lingoMul(a, b)); break; }
            case 0x05: { LVal b = pop(), a = pop(); st.push_back(lingoAdd(a, b)); break; }
            case 0x06: { LVal b = pop(), a = pop(); st.push_back(lingoSub(a, b)); break; }
            case 0x07: { LVal b = pop(), a = pop(); st.push_back(lingoDiv(a, b)); break; }
            case 0x08: { LVal b = pop(), a = pop(); st.push_back(lingoMod(a, b)); break; }
            case 0x09: { LVal a = pop(); st.push_back(lingoNeg(a)); break; }
            case 0x0A: { LVal b = pop(), a = pop(); st.push_back(lingoJoinStr(a, b)); break; }
            case 0x0B: { LVal b = pop(), a = pop(); st.push_back(lingoJoinPadStr(a, b)); break; }
            case 0x0C: { LVal b = pop(), a = pop(); st.push_back(LVal::makeBool(lingoLess(a, b))); break; }
            case 0x0D: { LVal b = pop(), a = pop(); st.push_back(LVal::makeBool(lingoLessEqual(a, b))); break; }
            case 0x0E: { LVal b = pop(), a = pop(); st.push_back(LVal::makeBool(!lingoEquals(a, b))); break; }
            case 0x0F: { LVal b = pop(), a = pop(); st.push_back(LVal::makeBool(lingoEquals(a, b))); break; }
            case 0x10: { LVal b = pop(), a = pop(); st.push_back(LVal::makeBool(lingoLess(b, a))); break; }
            case 0x11: { LVal b = pop(), a = pop(); st.push_back(LVal::makeBool(lingoLessEqual(b, a))); break; }
            case 0x12: { LVal b = pop(), a = pop(); st.push_back(LVal::makeBool(a.toBool() && b.toBool())); break; }
            case 0x13: { LVal b = pop(), a = pop(); st.push_back(LVal::makeBool(a.toBool() || b.toBool())); break; }
            case 0x14: { LVal a = pop(); st.push_back(LVal::makeBool(!a.toBool())); break; }
            case 0x15: { LVal b = pop(), a = pop(); st.push_back(LVal::makeBool(lingoContainsStr(a, b))); break; }
            case 0x16: { LVal b = pop(), a = pop(); st.push_back(LVal::makeBool(lingoStartsStr(a, b))); break; }
            case 0x1C: { pushTellTarget(pop()); break; }
            case 0x1D: { popTellTarget(); break; }
            case 0x1E: { // newList
                LVal al = pop();
                auto l = std::make_shared<LList>();
                if (al.kind == LVal::Kind::ArgList) l->items = std::move(al.argList);
                st.push_back(LVal::makeList(l));
                break;
            }
            case 0x1F: { // newPropList
                LVal al = pop();
                auto pl = std::make_shared<LPropList>();
                if (al.kind == LVal::Kind::ArgList) {
                    for (size_t i = 0; i + 1 < al.argList.size(); i += 2) {
                        pl->addProp(al.argList[i], al.argList[i + 1]);
                    }
                }
                st.push_back(LVal::makePropList(pl));
                break;
            }
            case 0x41: // pushInt
                st.push_back(LVal::makeInt(arg));
                break;
            case 0x42: // pushArgListNoRet
            case 0x43: { // pushArgList
                int n = std::max(0, arg);
                LVal al;
                al.kind = LVal::Kind::ArgList;
                al.i = (bop == 0x43) ? 1 : 0;
                al.argList.resize(size_t(n));
                for (int i = n - 1; i >= 0; --i) al.argList[size_t(i)] = pop();
                st.push_back(std::move(al));
                break;
            }
            case 0x44: { // pushConst
                size_t li = size_t(arg / 8);
                if (li < script.literals.size()) {
                    const auto& lit = script.literals[li];
                    if (lit.kind == LingoLiteral::Kind::String) st.push_back(LVal::makeString(lit.s));
                    else if (lit.kind == LingoLiteral::Kind::Int) st.push_back(LVal::makeInt(lit.i));
                    else if (lit.kind == LingoLiteral::Kind::Float) st.push_back(LVal::makeFloat(lit.f));
                    else st.push_back(LVal::makeVoid());
                } else {
                    st.push_back(LVal::makeVoid());
                }
                break;
            }
            case 0x45: // pushSymb
                st.push_back(LVal::makeSymbol(getName(arg)));
                break;
            case 0x49: // getGlobal
                st.push_back(getGlobal(asciiLower(getName(arg))));
                break;
            case 0x4A: // getProp
                st.push_back(getSelfProp(self, asciiLower(getName(arg))));
                break;
            case 0x4B: { // getParam
                size_t idx = size_t(arg / 8);
                st.push_back(idx < params.size() ? params[idx] : LVal::makeVoid());
                break;
            }
            case 0x4C: { // getLocal
                size_t idx = size_t(arg / 8);
                st.push_back(idx < locals.size() ? locals[idx] : LVal::makeVoid());
                break;
            }
            case 0x4F: // setGlobal
                setGlobal(asciiLower(getName(arg)), pop());
                break;
            case 0x50: // setProp
                setSelfProp(self, asciiLower(getName(arg)), pop());
                break;
            case 0x51: { // setParam
                size_t idx = size_t(arg / 8);
                LVal v = pop();
                if (idx >= params.size()) params.resize(idx + 1);
                params[idx] = std::move(v);
                break;
            }
            case 0x52: { // setLocal
                size_t idx = size_t(arg / 8);
                LVal v = pop();
                if (idx >= locals.size()) locals.resize(idx + 1);
                locals[idx] = std::move(v);
                break;
            }
            case 0x53: // jmp
                ip = opStart + size_t(arg);
                break;
            case 0x54: // endRepeat
                ip = opStart - size_t(arg);
                break;
            case 0x55: { // jmpIfZ
                LVal cond = pop();
                if (!cond.toBool()) ip = opStart + size_t(arg);
                break;
            }
            case 0x56: { // localCall
                LVal al = pop();
                bool expectRet = (al.kind == LVal::Kind::ArgList && al.i != 0);
                LVal res = callLocal(script.id, arg, self, al.argList);
                if (expectRet) st.push_back(std::move(res));
                break;
            }
            case 0x57: { // extCall
                LVal al = pop();
                bool expectRet = (al.kind == LVal::Kind::ArgList && al.i != 0);
                const std::string& nm = getName(arg);
                std::string ln = asciiLower(nm);
                if (ln == "return") {
                    retVal = al.argList.empty() ? LVal::makeVoid() : al.argList[0];
                    return retVal;
                }
                if (ln == "pass") {
                    return LVal::makePass();
                }
                LVal res = callExt(nm, al.argList, expectRet);
                if (expectRet) st.push_back(std::move(res));
                break;
            }
            case 0x59: // put (debug/dev script)
                (void)pop();
                break;
            case 0x5A: { // putChunk
                int targetIdx = pop().toInt();
                (void)pop(); // lastLine
                (void)pop(); // firstLine
                (void)pop(); // lastItem
                (void)pop(); // firstItem
                (void)pop(); // lastWord
                (void)pop(); // firstWord
                int lastChar = pop().toInt();
                int firstChar = pop().toInt();
                LVal val = pop();
                applyPutChunk(static_cast<uint8_t>(arg), targetIdx, firstChar, lastChar, val, self, params, locals);
                break;
            }
            case 0x5C: { // getTheEntity
                int field = pop().toInt();
                LVal param = (arg == 8 && field == 2) ? pop() : LVal::makeVoid();
                st.push_back(getTheEntity(arg, field, param));
                break;
            }
            case 0x5D: { // setTheEntity
                int field = pop().toInt();
                LVal val = pop();
                setTheEntity(arg, field, LVal::makeVoid(), val);
                break;
            }
            case 0x5F: // getTopLevelProp
                st.push_back(getTopLevelProp(asciiLower(getName(arg))));
                break;
            case 0x61: { // getObjProp
                LVal obj = pop();
                st.push_back(getObjProp(obj, getName(arg)));
                break;
            }
            case 0x62: { // setObjProp
                LVal val = pop();
                LVal obj = pop();
                setObjProp(obj, getName(arg), val);
                break;
            }
            case 0x63: { // tellCall
                LVal al = pop();
                bool expectRet = (al.kind == LVal::Kind::ArgList && al.i != 0);
                LVal res = tellCall(getName(arg), al.argList);
                if (expectRet) st.push_back(std::move(res));
                break;
            }
            case 0x64: { // pushDup (peek at depth `arg` from top of stack)
                size_t depth = size_t(std::max(0, arg));
                if (depth < st.size()) st.push_back(st[st.size() - 1 - depth]);
                else st.push_back(LVal::makeVoid());
                break;
            }
            case 0x65: { // pop N
                int n = std::max(0, arg);
                for (int i = 0; i < n && !st.empty(); ++i) st.pop_back();
                break;
            }
            case 0x66: { // theBuiltin
                (void)pop(); // empty ArgList
                st.push_back(getTheBuiltin(asciiLower(getName(arg))));
                break;
            }
            case 0x67: { // objCall
                LVal al = pop();
                bool expectRet = (al.kind == LVal::Kind::ArgList && al.i != 0);
                LVal res = callObj(getName(arg), al.argList, expectRet);
                if (expectRet) st.push_back(std::move(res));
                break;
            }
            default:
                break;
        }
    }
    return retVal;
}

#ifndef BB_STATIC_RECOMP
void registerStaticRecompiledScripts(DirectorEngine& /*engine*/) {}
#endif

} // namespace bb
