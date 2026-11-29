#include "Sequencer.h"

namespace ft
{
namespace seq
{
namespace
{
const uint8_t kChance[kChanceCount] = { 100, 75, 50, 25, 12 };
const float kLenFrac[kLenCount] = { 1.0f, 0.75f, 0.5f, 0.25f, 1.0f };
inline int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
} // namespace

void Engine::init(uint32_t sampleRate)
{
    rate = sampleRate ? sampleRate : 44100;
    on = false;
    now = 0;
    evCount = 0;
}

uint32_t Engine::rand32()
{
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return rng;
}

float Engine::randf() { return (float)(int32_t)rand32() * (1.0f / 2147483648.0f); }

void Engine::start(uint32_t delayFrames, PartId part)
{
    if (pat == nullptr) return;
    on = true;
    evCount = 0;
    hasQueued = fillQueued = false;
    markerAt = 0;
    logicalPart = playable(part) ? part : (playable(Main) ? Main : Intro);
    playPart = logicalPart;
    logicalBar = playBar = 0;
    planPass = 0;
    planBarIdx = 0;
    gcount = 0;
    firstBar = true;
    planBarFrames = barFrames;
    planBarStart = now + delayFrames;
    planStepIdx = 15;
    curPart = logicalPart;
    partBar = 0;
    stepInBar = 0;
    barCount = 0;
}

void Engine::stop()
{
    on = false;
    evCount = 0;
    hasQueued = fillQueued = false;
}

int Engine::phase() const
{
    if (!on || now < markerAt) return 0;
    const uint64_t d = (now - markerAt) * 256u / markerLen;
    return d > 255 ? 255 : (int)d;
}

int Engine::barsToFill() const
{
    if (pat == nullptr || !on || pat->fillEvery == 0 || !playable(Fill)) return -1;
    const int idx = barCount > 0 ? (int)barCount - 1 : 0;
    return pat->fillEvery - 1 - (idx % pat->fillEvery);
}

int Engine::barsToVar() const
{
    if (pat == nullptr || !on || pat->varEvery == 0 || !playable(Var)) return -1;
    const int idx = barCount > 0 ? (int)barCount - 1 : 0;
    return pat->varEvery - 1 - (idx % pat->varEvery);
}

void Engine::push(const Event& e)
{
    if (evCount < kMaxEvents) { ev[evCount++] = e; return; }
    // full: make room by dropping a ghost or a ratchet repeat, else this one is lost
    for (int i = 0; i < evCount; i++)
        if (ev[i].kind == 0 && (ev[i].info.ghost || ev[i].info.repeat)) { ev[i] = e; return; }
}

bool Engine::conditionHolds(Cond c) const
{
    switch (c)
    {
        case Half1: return (planPass & 1) == 0;
        case Half2: return (planPass & 1) == 1;
        case Quarter1: return (planPass & 3) == 0;
        case Quarter2: return (planPass & 3) == 1;
        case Quarter3: return (planPass & 3) == 2;
        case Quarter4: return (planPass & 3) == 3;
        case OnFill: return playPart == Fill;
        case NotFill: return playPart != Fill;
        case First: return planPass == 0 && planBarIdx < 16;
        case NotFirst: return planPass > 0 || planBarIdx >= 16;
        default: return true;
    }
}

void Engine::planBar()
{
    if (firstBar)
    {
        firstBar = false;
        planBarFrames = barFrames;
    }
    else
    {
        planBarStart += planBarFrames;
        planBarFrames = barFrames;
        planBarIdx++;
        if (nextPat != nullptr)
        {
            // another pattern: it starts from its own first bar
            pat = nextPat;
            nextPat = nullptr;
            logicalPart = pat->part[Main].bars > 0 ? Main : (pat->part[Intro].bars > 0 ? Intro : Main);
            logicalBar = -1; // the bar counter below makes it 0
            planPass = 0;
            planBarIdx = 0;
            gcount = 0;
        }
        logicalBar++;
        if (logicalBar >= pat->part[logicalPart].bars && logicalBar > 0)
        {
            logicalBar = 0;
            planPass++;
            if (logicalPart == Intro && playable(Main)) { logicalPart = Main; planPass = 0; }
        }
    }
    if (hasQueued)
    {
        hasQueued = false;
        if (playable(queued) && queued != logicalPart) { logicalPart = queued; logicalBar = 0; planPass = 0; }
    }
    playPart = logicalPart;
    playBar = logicalBar;
    bool fill = false;
    if (fillQueued)
    {
        fillQueued = false;
        fill = playable(Fill);
    }
    else if (pat->fillEvery > 0 && playable(Fill) && logicalPart != Intro && ((planBarIdx + 1) % pat->fillEvery) == 0) fill = true;
    if (fill) { playPart = Fill; playBar = 0; }
    else if (pat->varEvery > 0 && playable(Var) && logicalPart == Main && ((planBarIdx + 1) % pat->varEvery) == 0) { playPart = Var; playBar = 0; }
}

void Engine::planVoice(int v, int tick, int sub, uint64_t stepStart, uint32_t stepLen, int stepIdx)
{
    const PartData& pd = pat->part[playPart];
    const Step& st = pd.steps[v][tick];
    const Strength s = st.strength();
    if (s == Rest) return;
    const VoiceCfg& vc = pat->voice[v];
    // chance and condition
    if (st.chance() > 0 && (int)(rand32() % 100u) >= kChance[clampi(st.chance(), 0, kChanceCount - 1)]) return;
    if (!conditionHolds(st.condition())) return;

    const float h = (float)pat->human / 100.0f;
    // when
    int64_t at = (int64_t)stepStart;
    if (sub) at += stepLen / 2;
    const int sw = vc.swing ? vc.swing : pat->swing;
    if ((stepIdx & 1) && !sub && sw > 50) at += (int64_t)((float)stepLen * ((float)sw / 50.0f - 1.0f));
    at += (int64_t)((float)stepLen * (float)st.micro / 100.0f);
    const float ms = ((float)vc.push + randf() * (float)vc.loose) * h;
    at += (int64_t)(ms * (float)rate / 1000.0f);
    if (at < (int64_t)now) at = (int64_t)now;

    // how hard
    float vel = s == Accent ? 118.0f : (s == HitStep ? 92.0f : 38.0f);
    HitInfo info;
    info.ghost = s == Ghost;
    info.kit = vc.kit == 255 ? pat->kit : vc.kit;
    float level = (float)vc.level / 100.0f;
    int tune = vc.tune, decay = vc.decay, tone = vc.tone, pan = vc.pan;
    if (st.hasLock() && st.lock < pat->lockCount)
    {
        const Lock& lk = pat->locks[st.lock];
        if (lk.set & Lock::kTune) tune += lk.tune;
        if (lk.set & Lock::kDecay) decay += lk.decay;
        if (lk.set & Lock::kTone) tone += lk.tone;
        if (lk.set & Lock::kLevel) level *= (100.0f + (float)lk.level) / 100.0f;
        if (lk.set & Lock::kPan) pan += lk.pan;
    }
    vel += randf() * h * (float)pat->velSpread * (s == Ghost ? 0.5f : 0.92f);
    info.tune = (int8_t)clampi(tune, -48, 48);
    info.decay = (int8_t)clampi(decay, -100, 100);
    info.tone = (int8_t)clampi(tone, -100, 100);
    info.level = level < 0.0f ? 0.0f : level;
    info.pan = (float)clampi(pan, -100, 100) / 100.0f;

    // ratchets: the step repeats inside itself
    const int n = st.ratchet();
    for (int k = 0; k < n; k++)
    {
        Event e;
        e.at = (uint64_t)(at + (int64_t)((uint64_t)stepLen * (uint64_t)k / (uint64_t)n));
        e.voice = (int8_t)v;
        e.kind = 0;
        float vv = vel;
        if (n > 1 && st.ramp()) vv *= 0.55f + 0.45f * (float)k / (float)(n - 1);
        e.velocity = (uint8_t)clampi((int)(vv + 0.5f), 1, 127);
        e.part = 0;
        e.count = 0;
        e.info = info;
        e.info.repeat = k > 0;
        push(e);
    }
    // a shortened open hat: cut it early
    const int len = st.length();
    if ((v == Open || v == OpenAlt) && len >= 1 && len <= 3)
    {
        Event c;
        c.at = (uint64_t)(at + (int64_t)((float)stepLen * kLenFrac[len]));
        c.voice = (int8_t)v;
        c.kind = 1;
        c.velocity = 0;
        c.part = 0;
        c.count = 0;
        push(c);
    }
}

void Engine::planNext()
{
    int idx = planStepIdx + 1;
    if (idx >= 16)
    {
        idx = 0;
        planBar();
    }
    planStepIdx = idx;
    const uint32_t stepLen = planBarFrames / 16;
    const uint64_t stepStart = planBarStart + (uint64_t)idx * planBarFrames / 16;

    // a fill held down takes the rest of the bar from this step on
    if (fillHeld && playPart != Fill && playable(Fill)) { playPart = Fill; playBar = 0; }

    Event m;
    m.at = stepStart;
    m.voice = (int8_t)idx;
    m.kind = 2;
    m.velocity = (uint8_t)playBar;
    m.part = (uint8_t)playPart;
    m.count = planBarIdx + 1;
    push(m);

    const PartData& pd = pat->part[playPart];
    const int partSteps = pd.bars * 16;
    for (int v = 0; v < kVoices; v++)
    {
        const VoiceCfg& vc = pat->voice[v];
        if (vc.muted || (solo != 0 && ((solo >> v) & 1) == 0)) continue;
        if (vc.length == 0 && vc.speed == 1)
        {
            planVoice(v, playBar * 16 + idx, 0, stepStart, stepLen, idx);
            continue;
        }
        int L = vc.length ? vc.length : partSteps;
        L = clampi(L, 1, kMaxSteps);
        if (vc.speed == 1) planVoice(v, (int)(gcount % (uint32_t)L), 0, stepStart, stepLen, idx);
        else if (vc.speed == 0) { if ((gcount & 1) == 0) planVoice(v, (int)((gcount / 2) % (uint32_t)L), 0, stepStart, stepLen, idx); }
        else
        {
            planVoice(v, (int)((2u * gcount) % (uint32_t)L), 0, stepStart, stepLen, idx);
            planVoice(v, (int)((2u * gcount + 1u) % (uint32_t)L), 1, stepStart, stepLen, idx);
        }
    }
    gcount++;
}

void Engine::render(uint32_t frames, Sink& sink)
{
    const uint64_t end = now + frames;
    while (on && pat != nullptr)
    {
        const uint32_t len = planBarFrames / 16;
        uint64_t nextStart;
        if (firstBar) nextStart = planBarStart;
        else if (planStepIdx == 15) nextStart = planBarStart + planBarFrames;
        else nextStart = planBarStart + (uint64_t)(planStepIdx + 1) * planBarFrames / 16;
        if (nextStart > end + len) break; // plan one step ahead of the clock, so an early hit is not late
        planNext();
    }
    // say what falls in this block
    int i = 0;
    while (i < evCount)
    {
        if (ev[i].at >= end) { i++; continue; }
        const Event e = ev[i];
        ev[i] = ev[--evCount];
        if (e.kind == 0) sink.hit(e.voice, e.velocity, e.info);
        else if (e.kind == 1) sink.cut(e.voice);
        else if (e.at >= markerAt)
        {
            markerAt = e.at;
            markerLen = barFrames / 16 > 0 ? barFrames / 16 : 1;
            curPart = (PartId)e.part;
            partBar = e.velocity;
            stepInBar = e.voice;
            barCount = e.count;
        }
    }
    now = end;
}
} // namespace seq
} // namespace ft
