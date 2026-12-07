// The drum sequencer's screens and controls (design round 8, section 7; docs/design/round-8-export). The engine is in seq/,
// it runs in the audio; these pages show and edit the pattern and tell the engine what to do.
#include "App.h"
#include "Pen.h"
#include "dsp/Drums.h"
#include "seq/BeatLibrary.h"

namespace ft
{
namespace
{
using namespace seq;

const uint8_t kPinned[4] = { Kick, Snare, Hat, Open };
const char* const kVoiceName[kVoices] = { "Shaker", "Tamb", "Open alt", "Open hat", "Conga", "Rim", "Hat alt", "Closed hat", "Clap", "Bell", "Snare alt", "Snare", "Tom 1", "Tom 2", "Kick alt", "Kick" };
const uint8_t kExtraOrder[12] = { KickAlt, SnareAlt, HatAlt, OpenAlt, Clap, Rim, Tom1, Tom2, Conga, Bell, Shaker, Tamb };
const char* const kPartName[kParts] = { "Intro", "Main", "Var", "Fill" };
const char* const kHeldName[4] = { "Accent", "Ghost", "Ratchet", "Chance" };
const char* const kCondName[kConds] = { "Always", "1:2", "2:2", "1:4", "2:4", "3:4", "4:4", "On fill", "Not on fill", "First", "Not first" };
const char* const kChanceName[kChanceCount] = { "Always", "3 in 4", "1 in 2", "1 in 4", "1 in 8" };
const char* const kLenName[kLenCount] = { "Full", "3/4", "1/2", "1/4", "Choke" };
const int kBarsChoice[3] = { 1, 2, 4 };
const char* const kLevelName[3] = { "Beginner", "Intermediate", "Advanced" };

// Copies `s` into `out`, cut short (with two dots) so it is at most `maxW` pixels wide
const char* fitText(Pen& p, const char* s, int font, int maxW, char* out, int cap)
{
    int n = 0;
    while (s[n] && n < cap - 3) { out[n] = s[n]; n++; }
    out[n] = 0;
    if (p.width(out, font) <= maxW) return out;
    while (n > 0 && p.width(out, font) + p.width("..", font) > maxW) out[--n] = 0;
    out[n] = '.'; out[n + 1] = '.'; out[n + 2] = 0;
    return out;
}

inline int clampv(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

// A see-through fill (the strength of a hit is the opacity of the text colour)
void tint(Pen& p, int x, int y, int w, int h, uint32_t c, int a, bool round = false)
{
    p.g.alpha(a);
    if (round) p.card(x, y, w, h, c); else p.rect(x, y, w, h, c);
    p.g.alpha(255);
}

struct Field
{
    const char* cap;
    const char* v;
    int w;
    int bar = -1;      // 0..100 or -1
    bool dim = false;
    bool changed = false;
};

void drawFields(Pen& p, const Palette& pal, const Field* f, int n, int y, int focus, int x0 = 14, int gap = 4)
{
    int x = x0;
    for (int i = 0; i < n; i++)
    {
        const bool on = i == focus;
        const int h = 48;
        if (on) { p.card(x, y, f[i].w, h, pal.sel); p.rect(x, y, f[i].w, 2, pal.text); }
        else p.card(x, y, f[i].w, h, pal.panel);
        p.text(x + 10, y + 7, f[i].cap, F12, pal.dim);
        p.text(x + 10, y + 23, f[i].v, F17B, f[i].dim ? pal.dim : (f[i].changed ? pal.marker : pal.text));
        if (f[i].bar >= 0)
        {
            p.rect(x + 10, y + h - 7, f[i].w - 20, 3, pal.track);
            p.rect(x + 10, y + h - 7, (f[i].w - 20) * f[i].bar / 100, 3, f[i].changed ? pal.marker : pal.text);
        }
        x += f[i].w + gap;
    }
}

const char* fitText(Pen& p, const char* s, int font, int maxW, char* out, int cap);

// The closing sentence: a bold line of what is happening, a dim line of what the next press does
void drawFooter(Pen& p, const Palette& pal, const char* line1, const char* line2 = nullptr)
{
    char buf[160];
    p.text(16, 396, fitText(p, line1, F14B, 768, buf, sizeof buf), F14B, pal.text);
    if (line2 != nullptr && line2[0] != 0)
    {
        char buf2[160];
        p.text(16, 418, fitText(p, line2, F12, 768, buf2, sizeof buf2), F12, pal.dim);
    }
}

// "1", "the e-of-2", "the and-of-3", "the a-of-4": where a 16th sits in the bar, in words
void stepWords(int i, char* out, int size)
{
    const int beat = i / 4 + 1, sub = i % 4;
    if (sub == 0) fmt(out, size, "%d", beat);
    else fmt(out, size, "the %s-of-%d", sub == 1 ? "e" : (sub == 2 ? "and" : "a"), beat);
}

// "1 and the and-of-3" for the steps of a voice in the first bar that are at least `min` strong; empty when none.
// `st(voice, step)` gives the strength 0..3 of a step.
template <class S>
void listSteps(S st, int voice, int min, char* out, int size)
{
    int idx[16], n = 0;
    for (int i = 0; i < 16; i++) if (st(voice, i) >= min) idx[n++] = i;
    out[0] = 0;
    if (n == 0) return;
    if (n > 3) { fmt(out, size, "%d hits", n); return; }
    char a[24], b[24], c[24];
    stepWords(idx[0], a, sizeof a);
    if (n == 1) { fmt(out, size, "%s", a); return; }
    stepWords(idx[1], b, sizeof b);
    if (n == 2) { fmt(out, size, "%s and %s", a, b); return; }
    stepWords(idx[2], c, sizeof c);
    fmt(out, size, "%s, %s and %s", a, b, c);
}

// One plain sentence about the beat on screen
template <class S>
void describeBeat(S st, char* out, int size)
{
    char k[48], sn[48], line[160];
    line[0] = 0;
    int n = 0;
    auto add = [&](const char* s) { for (int i = 0; s[i] && n < (int)sizeof line - 1; i++) line[n++] = s[i]; line[n] = 0; };
    listSteps(st, Kick, 2, k, sizeof k);
    if (k[0]) { add("Kick on "); add(k); }
    listSteps(st, Snare, 2, sn, sizeof sn);
    if (sn[0])
    {
        if (n) add(", ");
        add("snare on "); add(sn);
        int ghosts = 0;
        for (int i = 0; i < 16; i++) if (st(Snare, i) == 1) ghosts++;
        if (ghosts) add(" with ghosts around it");
    }
    int hats = 0, even = 0;
    for (int i = 0; i < 16; i++) if (st(Hat, i) > 0) { hats++; if (i % 2 == 0) even++; }
    if (hats)
    {
        if (n) add(", ");
        if (hats == 16) add("hats on every 16th");
        else if (hats == 8 && even == 8) add("hats on every 8th");
        else { char t[24]; fmt(t, sizeof t, "hats on %d steps", hats); add(t); }
    }
    if (n) add(".");
    fmt(out, size, "%s", n ? line : "Nothing in the first bar yet.");
}
} // namespace

//--------------------------------------------------------------------------------------------
// Behaviour

int App::seqLaneVoice(int lane) const
{
    if (lane < 4) return kPinned[lane];
    const int i = sq.exTop + (lane - 4);
    return kExtraOrder[clampv(i, 0, 11)];
}

void App::seqSetHint(const char* s) { fmt(sq.hint, sizeof sq.hint, "%s", s); }

void App::seqOpen()
{
    if (hal.seqPattern(0) == nullptr) { showPopup(Popup::Message, 8); return; } // no sequencer on this machine
    sq.step = 0;
    sq.lane = 0;
    sq.ff = -1;
    sq.extras = false;
    seqv = hal.seqView();
    seqSetHint("B7 Record puts this beat on the selected track. Pads 1-4 write steps, jog moves, jog press cycles the strength.");
    open(Screen::Seq);
}

void App::seqSyncBar()
{
    // a bar is as long as the loop's bars when there are loops, else as long as the project tempo or the beat's own tempo says
    const uint32_t rate = hal.sampleRate() ? hal.sampleRate() : 44100;
    uint32_t bar = 0;
    if (session.loopFrames() > 0 && session.bars() > 0) bar = session.loopFrames() / (uint32_t)session.bars();
    else if (set.tempoTenths > 0) bar = (uint32_t)(((uint64_t)rate * 2400u + set.tempoTenths / 2) / set.tempoTenths);
    else
    {
        seq::Pattern* P = seqPat();
        const int bpm = P != nullptr && P->bpm > 0 ? P->bpm : 100;
        bar = (uint32_t)((uint64_t)rate * 240u / (uint32_t)bpm);
    }
    hal.seqBarFrames(bar);
}

void App::seqTransport(bool play)
{
    if (!play) { hal.seqStop(); seqv = hal.seqView(); return; }
    seqSyncBar();
    // with loops playing, start on the next bar line so the drums sit on the loops
    uint32_t delay = 0;
    if (session.loopFrames() > 0 && session.bars() > 0 && hal.playerPlaying())
    {
        const uint32_t bar = session.loopFrames() / (uint32_t)session.bars();
        const uint32_t pos = hal.playerPosition() % (bar ? bar : 1);
        delay = pos == 0 ? 0 : bar - pos;
    }
    int part = sq.viewPart;
    if (sq.chainLen > 0)
    {
        sq.chainPos = 0; sq.chainBarIn = -1; sq.chainSeen = 0;
        sq.slot = sq.chain[0][0];
        part = sq.chain[0][1];
        hal.seqSelect(sq.slot);
    }
    hal.seqStart(delay, part);
    seqv = hal.seqView();
}

// Stop, Play and Rec work on every sequencer page, not only the main one
bool App::seqTransportKey(int k)
{
    if (k != kStop && k != kPlay && k != kRec) return false;
    if (current == Screen::NameEntry) return false;
    if (k == kStop)
    {
        hal.seqStop();
        sq.libHear = false;
        if (sq.libHeard >= 0) { hal.seqSelect(sq.slot); sq.libHeard = -1; }
        seqv = hal.seqView();
        seqSetHint("Stopped.");
        refresh(true);
        return true;
    }
    if (k == kPlay)
    {
        if (seqv.running) { hal.seqStop(); sq.libHear = false; if (sq.libHeard >= 0) { hal.seqSelect(sq.slot); sq.libHeard = -1; } seqv = hal.seqView(); }
        else seqTransport(true);
        refresh(true);
        return true;
    }
    // Rec: records the pattern in the slot, so a beat still being heard in the Library has to be loaded first
    if (current == Screen::Seq) return false; // the main page handles it
    if (current == Screen::SeqLib || current == Screen::SeqInfo)
    {
        seqSetHint("Load the beat first (B8), then press Rec to record it onto the track.");
        refresh(true);
        return true;
    }
    if (!seqPatternUsed()) { seqSetHint("Nothing to record yet. Load a beat or tap in some steps first."); refresh(true); return true; }
    sq.printTrack = session.selected();
    seqPrintGo();
    return true;
}

void App::seqPoll()
{
    const uint32_t now = hal.millis();
    if (now - seqPollAt < 40) return;
    seqPollAt = now;
    seqv = hal.seqView();
    // the count of dropped hits clears 8 bars after the last drop
    if (seqv.running && seqv.barsPlayed != sq.chainSeen) { sq.chainSeen = seqv.barsPlayed; seqChainBar(); }
    if (!seqv.running) sq.chainSeen = 0;
    seqPrintPoll();
    if (seqv.dropped != sq.lastDropped) { sq.lastDropped = seqv.dropped; sq.lastDropBar = seqv.barsPlayed; }
    else if (seqv.dropped > 0 && seqv.shed == 0 && seqv.barsPlayed >= sq.lastDropBar + 8) hal.seqClearDropped();
}

void App::seqFocusVoice(int voice)
{
    for (int i = 0; i < 4; i++) if (kPinned[i] == voice) { sq.lane = i; return; }
    for (int i = 0; i < 12; i++)
        if (kExtraOrder[i] == voice)
        {
            sq.extras = true;
            if (i < sq.exTop) sq.exTop = i;
            if (i > sq.exTop + 2) sq.exTop = i - 2;
            sq.lane = 4 + (i - sq.exTop);
            return;
        }
}

void App::seqCycleStrength()
{
    seq::Pattern* P = seqPat();
    if (P == nullptr) return;
    const int part = seqv.running ? seqv.part : sq.viewPart;
    seq::PartData& d = P->part[part];
    if (d.bars == 0) { hal.seqLock(); d.bars = 1; hal.seqUnlock(); }
    const int voice = seqLaneVoice(sq.lane);
    seq::Step& st = d.steps[voice][clampv(sq.step, 0, seq::kMaxSteps - 1)];
    // hit, accent, ghost, rest
    static const seq::Strength next[4] = { seq::HitStep, seq::Accent, seq::Rest, seq::Ghost };
    seqTouch();
    hal.seqLock();
    st.setStrength(next[st.strength()]);
    hal.seqUnlock();
    sq.lastDropped = seqv.dropped;
    seqSetHint("Jog press cycles hit, accent, ghost, rest.");
}

void App::seqKey(int k)
{
    seq::Pattern* P = seqPat();
    if (P == nullptr) return;
    if (k == kRec)
    {
        // Rec records the beat onto the selected track, as audio (Shift + B1 has the choices)
        if (!seqPatternUsed()) { seqSetHint("Nothing to record yet. Load a beat (B4 Library) or tap in some steps first."); refresh(true); return; }
        sq.printTrack = session.selected();
        seqPrintGo();
        return;
    }
    const int part = seqv.running ? seqv.part : sq.viewPart;
    const int bars = P->part[part].bars > 0 ? P->part[part].bars : 1;
    const int steps = bars * 16;
    if (k == kLeft || k == kRight)
    {
        if (sq.ff >= 0) { sq.ff = clampv(sq.ff + (k == kRight ? 1 : -1), 0, 6); refresh(true); return; }
        const int d = (k == kRight ? 1 : -1) * (shift ? 16 : 1);
        sq.step = ((sq.step + d) % steps + steps) % steps;
        if (!seqv.running && steps > 16) sq.latchedBar = sq.step / 16; // the bar being edited stays on screen
        refresh(true);
        return;
    }
    if (k == kUp || k == kDown)
    {
        if (shift) { sq.ff = (k == kDown) ? (sq.ff < 0 ? 0 : sq.ff) : -1; refresh(true); return; }
        const int dir = k == kDown ? 1 : -1;
        if (!sq.extras)
        {
            if (dir > 0 && sq.lane == 3) { sq.extras = true; sq.exTop = 0; sq.lane = 4; }
            else sq.lane = clampv(sq.lane + dir, 0, 3);
        }
        else
        {
            if (dir < 0 && sq.lane == 0) { sq.extras = false; }
            else if (dir < 0 && sq.lane == 4 && sq.exTop > 0) sq.exTop--;
            else if (dir < 0 && sq.lane == 4) sq.lane = 3;
            else if (dir > 0 && sq.lane == 6 && sq.exTop < 9) sq.exTop++;
            else sq.lane = clampv(sq.lane + dir, 0, 6);
        }
        refresh(true);
        return;
    }
    if (k == kJogPress) { seqCycleStrength(); refresh(true); return; }
    if (shift)
    {
        switch (k)
        {
            case kB1: open(Screen::SeqPrint); return;
            case kB2: seqUndo(); break;
            case kB3: sq.infoBeat = P->beat < kBeatCount ? P->beat : -1; if (sq.infoBeat >= 0) { sq.libBack = 0; open(Screen::SeqInfo); return; } seqSetHint("Your own pattern has no info sheet."); break;
            case kB4: sq.slotFocus = sq.slot; seqScanCards(); open(Screen::SeqPat); return;
            case kB5: if (sq.midiNote[0] == 0 && sq.midiNote[1] == 0) seqMidiDefault(); open(Screen::SeqMidi); return;
            case kB6: sq.copyBar = seqv.running ? seqv.bar : sq.step / 16; seqSetHint("Bar copied."); break;
            case kB7:
                if (sq.copyBar >= 0 && sq.copyBar < bars)
                {
                    const int to = sq.step / 16;
                    seqTouch();
                    hal.seqLock();
                    for (int v = 0; v < seq::kVoices; v++) for (int s = 0; s < 16; s++) P->part[part].steps[v][to * 16 + s] = P->part[part].steps[v][sq.copyBar * 16 + s];
                    hal.seqUnlock();
                    seqSetHint("Bar pasted.");
                }
                else seqSetHint("Copy a bar first (Shift + B6).");
                break;
            case kB8: open(Screen::SeqHuman); return;
            default: break;
        }
        refresh(true);
        return;
    }
    switch (k)
    {
        case kB1: seqTransport(!seqv.running); break;
        case kB2: if (seqv.running) hal.seqFillNext(); else seqSetHint("Press Play, then Fill plays a fill on the next bar."); break;
        case kB3:
            if (P->part[Var].bars == 0) seqSetHint("This pattern has no variation.");
            else
            {
                const int to = (seqv.running ? seqv.part : sq.viewPart) == Var ? Main : Var;
                sq.viewPart = to;
                if (seqv.running) hal.seqQueuePart(to);
            }
            break;
        case kB4: sq.libBack = 0; seqBuildRows(); open(Screen::SeqLib); return;
        case kB5: sq.stepCol = 0; sq.stepLayer = 0; open(Screen::SeqStep); return;
        case kB6: open(Screen::SeqVoice); return;
        case kB7:
            // Record: the beat goes onto the selected track as audio
            if (!seqPatternUsed()) { seqSetHint("Nothing to record yet. Load a beat (B4 Library) or tap in some steps first."); break; }
            sq.printTrack = session.selected();
            seqPrintGo();
            return;
        case kB8: back(); return;
        default: break;
    }
    refresh(true);
}

void App::seqJog(int delta)
{
    seq::Pattern* P = seqPat();
    if (P == nullptr) return;
    const int d = delta > 0 ? 1 : -1;
    if (shift)
    {
        seqTouch();
        hal.seqLock();
        P->human = (uint8_t)clampv((int)P->human + d * 5, 0, 100);
        hal.seqUnlock();
        fmt(sq.hint, sizeof sq.hint, "Human %d", (int)P->human);
        refresh(true);
        return;
    }
    if (sq.ff >= 0)
    {
        seqTouch();
        hal.seqLock();
        switch (sq.ff)
        {
            case 0: { int b = 0; for (int i = 0; i < 3; i++) if (kBarsChoice[i] == P->part[Main].bars) b = i; b = clampv(b + d, 0, 2); P->part[Main].bars = (uint8_t)kBarsChoice[b]; break; }
            case 1: P->swing = (uint8_t)clampv((int)P->swing + d, 50, 75); break;
            case 2: P->human = (uint8_t)clampv((int)P->human + d * 5, 0, 100); break;
            case 3: { static const uint8_t ch[5] = { 0, 2, 4, 8, 16 }; int i = 0; for (int j = 0; j < 5; j++) if (ch[j] == P->fillEvery) i = j; P->fillEvery = ch[clampv(i + d, 0, 4)]; break; }
            case 4: { static const uint8_t ch[5] = { 0, 2, 4, 8, 16 }; int i = 0; for (int j = 0; j < 5; j++) if (ch[j] == P->varEvery) i = j; P->varEvery = ch[clampv(i + d, 0, 4)]; break; }
            case 5: P->kit = (uint8_t)clampv((int)P->kit + d, 0, DrumKit::kKits - 1); break;
            default: break;
        }
        hal.seqUnlock();
        refresh(true);
        return;
    }
    const int part = seqv.running ? seqv.part : sq.viewPart;
    const int steps = (P->part[part].bars > 0 ? P->part[part].bars : 1) * 16;
    sq.step = ((sq.step + d) % steps + steps) % steps;
    refresh(true);
}

// The pads: columns 1-4 the steps of one bar, 5-8 the voices, 9-12 the functions (design 7.1p, 7.1q)
void App::seqPad(int pad, bool down, int velocity)
{
    seq::Pattern* P = seqPat();
    if (P == nullptr) return;
    const int row = pad / 12, col = pad % 12;
    const int part = seqv.running ? seqv.part : sq.viewPart;
    const int bars = P->part[part].bars > 0 ? P->part[part].bars : 1;
    const int barView = sq.latchedBar >= 0 && sq.latchedBar < bars ? sq.latchedBar : (seqv.running && seqv.part == part ? seqv.bar : 0);
    if (col < 4)
    {
        if (!down) return;
        const int s = barView * 16 + row * 4 + col;
        const int voice = seqLaneVoice(sq.lane);
        seq::Step& st = P->part[part].steps[voice][s];
        seqTouch();
        hal.seqLock();
        if (P->part[part].bars == 0) P->part[part].bars = 1;
        if (sq.held[0]) st.setStrength(seq::Accent);
        else if (sq.held[1]) st.setStrength(seq::Ghost);
        else if (sq.held[2]) { st.setRatchet(st.ratchet() >= 4 ? 1 : st.ratchet() + 1); if (st.strength() == seq::Rest) st.setStrength(seq::HitStep); }
        else if (sq.held[3]) { st.setChance(st.chance() >= 4 ? 0 : st.chance() + 1); if (st.strength() == seq::Rest) st.setStrength(seq::HitStep); }
        else if (sq.clearHeld) st = seq::Step();
        else st.setStrength(st.strength() == seq::Rest ? seq::HitStep : seq::Rest);
        hal.seqUnlock();
        sq.step = s;
        refresh(true);
        return;
    }
    if (col < 8)
    {
        if (!down) return;
        const int voice = (row * 4 + (col - 4));
        // the pad order is the design's: Kick, Kick alt, Snare, Snare alt ... mapped onto voice numbers
        static const uint8_t padVoice[16] = { Kick, KickAlt, Snare, SnareAlt, Hat, HatAlt, Open, OpenAlt, Clap, Rim, Tom1, Tom2, Conga, Bell, Shaker, Tamb };
        const int v = padVoice[voice & 15];
        if (shift) { sq.muteMask ^= (uint16_t)(1u << v); hal.seqLock(); P->voice[v].muted = (sq.muteMask >> v) & 1; hal.seqUnlock(); }
        else if (sq.soloHeld) { sq.soloMask ^= (uint16_t)(1u << v); hal.seqSolo(sq.soloMask); }
        else { seqFocusVoice(v); hal.synthDrum(v, velocity > 0 ? velocity : 100); }
        refresh(true);
        return;
    }
    // functions, columns 9-12
    const int fn = row * 4 + (col - 8);
    switch (fn)
    {
        case 0: case 1: case 2: case 3: // Bar 1-4: press latches the bar
            if (down && fn < bars) { sq.latchedBar = sq.latchedBar == fn ? -1 : fn; refresh(true); }
            return;
        case 4: case 5: case 6: case 7: sq.held[fn - 4] = down; refresh(true); return; // Accent, Ghost, Ratchet, Chance
        case 8: // Mute the chosen voice
            if (down) { const int v = seqLaneVoice(sq.lane); sq.muteMask ^= (uint16_t)(1u << v); hal.seqLock(); P->voice[v].muted = (sq.muteMask >> v) & 1; hal.seqUnlock(); refresh(true); }
            return;
        case 9: sq.soloHeld = down; refresh(true); return; // Solo, held with a voice pad
        case 10: sq.clearHeld = down; refresh(true); return; // Clear, held with a step pad
        case 12: if (down && seqv.running) hal.seqFillNext(); return; // Fill
        case 13: if (down && P->part[Var].bars > 0) { const int to = (seqv.running ? seqv.part : sq.viewPart) == Var ? Main : Var; sq.viewPart = to; if (seqv.running) hal.seqQueuePart(to); refresh(true); } return;
        default: return;
    }
}

// The pad lights: steps of the shown bar, the voices, and the functions (design 7.1p)
void App::seqLights()
{
    const uint32_t now = hal.millis();
    if (lightsOn && now - lightTimer < 40) return;
    lightTimer = now;
    lightsOn = true;
    seq::Pattern* P = seqPat();
    if (P == nullptr) return;
    const int part = seqv.running ? seqv.part : sq.viewPart;
    const int bars = P->part[part].bars > 0 ? P->part[part].bars : 1;
    const int barView = sq.latchedBar >= 0 && sq.latchedBar < bars ? sq.latchedBar : (seqv.running && seqv.part == part ? seqv.bar : 0);
    const int voice = seqLaneVoice(sq.lane);
    static const uint8_t padVoice[16] = { Kick, KickAlt, Snare, SnareAlt, Hat, HatAlt, Open, OpenAlt, Clap, Rim, Tom1, Tom2, Conga, Bell, Shaker, Tamb };
    for (int pad = 0; pad < 48; pad++)
    {
        const int row = pad / 12, col = pad % 12;
        int lv = 0;
        if (col < 4)
        {
            const int s = barView * 16 + row * 4 + col;
            const int strength = (int)P->part[part].steps[voice][s].strength();
            lv = strength == 0 ? 3 : (strength == 1 ? 8 : (strength == 2 ? 16 : 31));
            if (seqv.running && seqv.part == part && seqv.bar == barView && seqv.step == row * 4 + col) lv = 31;
        }
        else if (col < 8)
        {
            const int v = padVoice[(row * 4 + (col - 4)) & 15];
            bool used = false;
            for (int s = 0; s < bars * 16 && !used; s++) used = P->part[part].steps[v][s].strength() != seq::Rest;
            lv = v == voice ? 31 : (((sq.muteMask >> v) & 1) ? 0 : (used ? 14 : 5));
        }
        else
        {
            const int fn = row * 4 + (col - 8);
            lv = 6;
            if (fn < 4) lv = fn >= bars ? 0 : (fn == barView ? 31 : 8);
            else if (fn < 8 && sq.held[fn - 4]) lv = 31;
            else if (fn == 9 && sq.soloHeld) lv = 31;
            else if (fn == 10 && sq.clearHeld) lv = 31;
        }
        if (lightSent[pad] != (uint8_t)lv) { lightSent[pad] = (uint8_t)lv; hal.padLight(pad, lv); }
    }
}

//--------------------------------------------------------------------------------------------
// The main screen (7.1)

void App::drawSeq(Pen& p) { drawSeqImpl(p, 0); }
void App::drawSeqStep(Pen& p) { drawSeqImpl(p, 1); }

void App::drawSeqImpl(Pen& p, int mode)
{
    p.topBar(model, true, mode == 1 ? "Drums - step" : "Drums");
    const Palette& c = pal;
    seq::Pattern* P = seqPat();
    if (P == nullptr) return;
    const int part = seqv.running ? seqv.part : sq.viewPart;
    const PartData& pd = P->part[part];
    const bool empty = P->beat == 255 && pd.bars == 0;
    bool blank = P->beat == 255 && !seqv.running;
    for (int v = 0; v < seq::kVoices && blank; v++) for (int k2 = 0; k2 < seq::kMaxSteps && blank; k2++) if (P->part[Main].steps[v][k2].strength() != seq::Rest) blank = false;
    const int bars = pd.bars > 0 ? pd.bars : 1;
    // the beat's name and what it is
    char b[120];
    const bool lib = P->beat < kBeatCount;
    {
        char nm[40];
        p.text(16, 48, fitText(p, empty ? "No beat yet" : (P->name[0] ? P->name : "Pattern"), F17B, 440, nm, sizeof nm), F17B, empty ? c.dim : c.text);
    }
    if (empty) fmt(b, sizeof b, "Pick one of 135 beats, or tap steps on the left pads");
    else if (lib) fmt(b, sizeof b, "%s - %s - swing %d%% - Human %d", kBeats[P->beat].artist, kGenreNames[kBeats[P->beat].genre], (int)P->swing, (int)P->human);
    else fmt(b, sizeof b, "Own pattern - %d bar%s - swing %d%% - Human %d", P->part[Main].bars, P->part[Main].bars == 1 ? "" : "s", (int)P->swing, (int)P->human);
    char fitted[120];
    p.text(16, 70, fitText(p, b, F14, 440, fitted, sizeof fitted), F14, c.dim);
    // the parts, as tabs (rounded tiles, not full pills)
    for (int i = 0; i < kParts; i++)
    {
        const int x = 480 + i * 76;
        const bool on = i == part, none = P->part[i].bars == 0;
        p.card(x, 50, 70, 30, on ? c.text : c.panel);
        if (seqv.queued == i) { p.ring(x, 50, 70, 30, c.marker); p.ring(x + 1, 51, 68, 28, c.marker); }
        p.textMid(x, 70, 55, kPartName[i], F14B, on ? c.bg : none ? c.dim : c.text);
    }
    {
        char nx[90] = "";
        if (seqv.running)
        {
            if (seqv.queued == Fill) fmt(nx, sizeof nx, "Fill next bar");
            else if (seqv.barsToFill >= 0 && seqv.barsToFill < 8) fmt(nx, sizeof nx, "Fill in %d bar%s", seqv.barsToFill + 1, seqv.barsToFill == 0 ? "" : "s");
            else fmt(nx, sizeof nx, "Fill %s", P->fillEvery ? "later" : "off");
            char t[40];
            fmt(t, sizeof t, " - load %d%% - %s", clampv(synthNow, 0, 100), seqv.dropped ? "some hits dropped" : "nothing dropped");
            int n = 0; while (nx[n]) n++;
            fmt(nx + n, (int)sizeof nx - n, "%s", t);
        }
        else fmt(nx, sizeof nx, "Stopped - Play starts on the next bar line of the loop");
        p.textRight(784, 84, nx, F12, seqv.shed ? c.warn : c.dim);
    }

    // the grid: one bar at a time, four beats of four steps
    const int barShown = sq.latchedBar >= 0 && sq.latchedBar < bars ? sq.latchedBar : (seqv.running && seqv.part == part ? seqv.bar : 0);
    const int from = barShown * 16;
    const int n = 16;
    const int ph = (seqv.running && seqv.part == part) ? seqv.bar * 16 + seqv.step : -1;
    const bool phIn = ph >= from && ph < from + n;
    constexpr int GX = 128, GW = 158, GAP = 8;
    auto stepX = [&](int i) { return GX + (i / 4) * (GW + GAP) + (i % 4) * 395 / 10; };
    auto hues = [&](int voice, uint32_t& mid, uint32_t& deep, uint32_t& light) {
        int idx = -1;
        for (int i = 0; i < 4; i++) if (kPinned[i] == voice) idx = i;
        if (idx >= 0) { mid = c.t[idx]; deep = c.tD[idx]; light = c.tL[idx]; }
        else { mid = c.dim; deep = c.text; light = c.panel; }
    };
    auto laneRow = [&](int voice, int y, int lh, bool sel) {
        const bool muted = (sq.muteMask >> voice) & 1, solo = (sq.soloMask >> voice) & 1;
        uint32_t mid, deep, light;
        hues(voice, mid, deep, light);
        p.card(16, y, 100, lh, light);
        const int ty = y + (lh - 18) / 2;
        char nm[16];
        p.text(22, ty, fitText(p, kVoiceName[voice], F14B, muted || solo ? 66 : 80, nm, sizeof nm), F14B, muted ? c.dim : c.text);
        if (muted) p.text(98, ty + 2, "M", F12, c.marker);
        else if (solo) p.text(98, ty + 2, "S", F12, c.text);
        for (int g = 0; g < 4; g++) p.card(GX + g * (GW + GAP), y, GW, lh, c.panel);
        if (phIn) { p.g.alpha(30); p.round(stepX(ph - from) - 2, y, 35, lh, c.text, 10); p.g.alpha(255); }
        const int vlen = P->voice[voice].length;
        const int cy = y + lh / 2;
        const int hitH = lh - 14, accH = lh - 6;
        // three passes (ghost, hit, accent) so each opacity is set once
        for (int level = 1; level <= 3; level++)
        {
            if (level == 1) p.g.alpha(153);
            for (int i = 0; i < n; i++)
            {
                const seq::Step& st = pd.steps[voice][from + i];
                if ((int)st.strength() != level) continue;
                int sx = stepX(i) + 2 + st.micro * 395 / 10000;
                if (sx < GX + 2) sx = GX + 2;
                if (level == 1) p.dot(sx + 15, cy, 8, muted ? c.waveOff : mid);
                else if (level == 2) p.round(sx, cy - hitH / 2, 31, hitH, muted ? c.waveOff : mid, 6);
                else p.round(sx, cy - accH / 2, 31, accH, muted ? c.waveOff : deep, 6);
            }
            if (level == 1) p.g.alpha(255);
        }
        // a small mark on a step that has more than on/off and strength
        for (int i = 0; i < n; i++)
        {
            const seq::Step& st = pd.steps[voice][from + i];
            if (st.strength() != seq::Rest && !st.plain()) p.dot(stepX(i) + 31, y + 6, 2, c.marker);
        }
        if (vlen)
        {
            char lb[8]; fmt(lb, sizeof lb, "%d", vlen);
            p.round(94, y - 6, 22, 14, c.marker, 4);
            p.textMid(94, 22, y - 6, lb, F12, c.bg);
        }
        // the focused step
        if (sel && sq.ff < 0 && sq.step >= from && sq.step < from + n)
        {
            const int x = stepX(sq.step - from) - 1, yy = y - 3;
            p.ring(x, yy, 39, lh + 6, c.text);
            p.ring(x + 1, yy + 1, 37, lh + 4, c.text);
        }
    };
    if (mode == 1)
    {
        // step detail: just the voice being edited, then the panel
        laneRow(seqLaneVoice(sq.lane), 104, 44, true);
        drawSeqStepPanel(p);
        return;
    }
    if (sq.extras)
    {
        // the extra voices stand in for the first-bar words below the grid. Sized (and started) so
        // all 3 rows clear the two-line footer below (was 328 + i * 34 at height 30, which put the
        // third row's name, "Hat alt" or similar, directly on top of the footer's first line).
        for (int lane = 0; lane < 4; lane++) laneRow(kPinned[lane], 102 + lane * 50, 44, sq.lane == lane);
        p.text(16, 298, "More voices", F14B, c.text);
        p.text(110, 300, "Up and Down scroll, Up past the first closes", F12, c.dim);
        for (int i = 0; i < 3; i++)
        {
            const int voice = kExtraOrder[clampv(sq.exTop + i, 0, 11)];
            laneRow(voice, 320 + i * 24, 20, sq.lane == 4 + i);
        }
    }
    else
    {
        for (int lane = 0; lane < 4; lane++) laneRow(kPinned[lane], 102 + lane * 50, 44, sq.lane == lane && sq.ff < 0);
        // counting under the grid: 1 e & a
        for (int i = 0; i < n; i++)
        {
            const bool beat = i % 4 == 0;
            char t[4];
            if (beat) fmt(t, sizeof t, "%d", i / 4 + 1); else { t[0] = "e&a"[i % 4 - 1]; t[1] = 0; }
            const bool now = phIn && i == ph - from;
            p.textMid(stepX(i), 31, 301, t, beat || now ? F14B : F12, beat || now ? c.text : c.dim);
        }
        // where this bar sits in the pattern
        char bl[32];
        fmt(bl, sizeof bl, "Bar %d of %d", barShown + 1, bars);
        p.text(16, 324, bl, F14B, c.text);
        p.round(GX, 329, 512, 8, c.panel, 4);
        const int total = bars * 16;
        const int shownStep = ph >= 0 ? ph : sq.step;
        p.g.alpha(77);
        p.round(GX, 329, 512 * (barShown * 16 + 16) / total > 8 ? 512 * (barShown * 16 + 16) / total : 8, 8, c.text, 4);
        p.g.alpha(255);
        if (ph >= 0) p.rect(GX + 512 * ph / total, 325, 2, 16, c.text);
        char sp[40];
        fmt(sp, sizeof sp, "step %d of %d", shownStep % total + 1, total);
        p.textRight(784, 325, sp, F12, c.dim);
        if (sq.ff >= 0)
        {
            char sw[12], hu[12], fe[16], ve[16], kt[24], ln[16];
            fmt(sw, sizeof sw, "%d%%", (int)P->swing);
            fmt(hu, sizeof hu, "%d", (int)P->human);
            if (P->fillEvery) fmt(fe, sizeof fe, "%d bars", (int)P->fillEvery); else fmt(fe, sizeof fe, "Off");
            if (P->varEvery) fmt(ve, sizeof ve, "%d bars", (int)P->varEvery); else fmt(ve, sizeof ve, "Off");
            fmt(kt, sizeof kt, "%s", DrumKit::kitName(P->kit));
            fmt(ln, sizeof ln, "%d bar%s", P->part[Main].bars > 0 ? P->part[Main].bars : 1, P->part[Main].bars > 1 ? "s" : "");
            Field f[7] = { { "Length", ln, 96 }, { "Swing", sw, 96 }, { "Human", hu, 110, (int)P->human }, { "Fill every", fe, 110, -1, P->fillEvery == 0 }, { "Var every", ve, 110, -1, P->varEvery == 0 }, { "Kit", kt, 120 }, { "Chain", "Off", 106, -1, true } };
            drawFields(p, c, f, 7, 346, sq.ff, 16);
        }
        else if (blank)
        {
            // the first run: nothing in the pattern yet
            static const char* const t1[2] = { "Choose a beat", "Tap your own" };
            static const char* const t2[2] = { "B4 Library - hear before you load", "Pads 1-16 write steps" };
            for (int i = 0; i < 2; i++)
            {
                const int x = 16 + i * 388;
                p.card(x, 350, 380, 34, i == 0 ? c.tL[2] : c.panel);
                p.text(x + 16, 353, t1[i], F14B, c.text);
                p.text(x + 150, 355, t2[i], F12, c.dim);
            }
        }
        else
        {
            // more voices, as one calm row
            p.card(16, 350, 768, 34, c.panel);
            p.text(32, 358, "More voices", F14B, c.text);
            char names[160];
            int nn = 0;
            for (int i = 0; i < 12 && nn < 150; i++)
            {
                const char* v = kVoiceName[kExtraOrder[i]];
                if (i) { names[nn++] = ' '; names[nn++] = '-'; names[nn++] = ' '; }
                for (int q = 0; v[q] && nn < 156; q++) names[nn++] = v[q];
            }
            names[nn] = 0;
            char fit[160];
            p.text(132, 359, fitText(p, names, F12, 540, fit, sizeof fit), F12, c.dim);
            p.textRight(768, 360, "Down opens", F12, c.dim);
        }
    }
    // the beat in words (the sentence's first line), then the held modifiers or the hint (its second)
    char words[160];
    describeBeat([&](int v, int i) { return (int)pd.steps[v][i].strength(); }, words, sizeof words);
    char hint[120];
    int held = 0;
    for (int i = 0; i < 4; i++) held += sq.held[i];
    if (held) fmt(hint, sizeof hint, "%s held: press a step pad to write it.", sq.held[0] ? "Accent" : sq.held[1] ? "Ghost" : sq.held[2] ? "Ratchet" : "Chance");
    else fmt(hint, sizeof hint, "%s", sq.hint);
    drawFooter(p, c, words, hint);
    if (shift)
    {
        const char* l[8] = { "Print", "Undo", "Info", "Patterns", "MIDI", "Copy bar", "Paste bar", "Home" };
        p.buttons(l);
    }
    else
    {
        const char* l[8] = { seqv.running ? "Stop" : "Play", "Fill", "Var", "Library", "Step", "Voice", "Record", "Back" };
        p.buttons(l, (uint8_t)((part == Fill ? 2 : 0) | (part == Var ? 4 : 0) | (seqv.running ? 1 : 0) | (sq.printPending ? 64 : 0)));
    }
}

//--------------------------------------------------------------------------------------------
// Step detail (7.2): layer 1 is strength, timing, chance, ratchet and length; layer 2 the condition and the locks

void App::seqStepKey(int k)
{
    seq::Pattern* P = seqPat();
    if (P == nullptr) return;
    const int part = seqv.running ? seqv.part : sq.viewPart;
    const int cols = sq.stepLayer == 0 ? 5 : 6;
    if (k == kLeft || k == kRight) { sq.stepCol = clampv(sq.stepCol + (k == kRight ? 1 : -1), 0, cols - 1); refresh(true); return; }
    if (k == kUp || k == kDown)
    {
        const int steps = (P->part[part].bars > 0 ? P->part[part].bars : 1) * 16;
        sq.step = ((sq.step + (k == kDown ? 1 : -1)) % steps + steps) % steps;
        refresh(true);
        return;
    }
    if (k >= kB1 && k <= kB5 + (sq.stepLayer ? 1 : 0)) { sq.stepCol = clampv(k - kB1, 0, cols - 1); refresh(true); return; }
    if (k == kB6 && sq.stepLayer == 0) { sq.stepLayer = 1; sq.stepCol = 0; refresh(true); return; }
    if (k == kB7)
    {
        if (sq.stepLayer == 1) { sq.stepLayer = 0; sq.stepCol = 0; }
        else
        {
            seq::Step& st = P->part[part].steps[seqLaneVoice(sq.lane)][sq.step];
            hal.seqLock(); const seq::Strength s = st.strength(); st = seq::Step(); st.setStrength(s == seq::Rest ? seq::HitStep : s); hal.seqUnlock();
        }
        refresh(true);
        return;
    }
    if (k == kB8 || k == kPattern) { open(Screen::Seq); return; }
    refresh(true);
}

void App::seqStepJog(int delta)
{
    seq::Pattern* P = seqPat();
    if (P == nullptr) return;
    const int d = delta > 0 ? 1 : -1;
    const int part = seqv.running ? seqv.part : sq.viewPart;
    const int voice = seqLaneVoice(sq.lane);
    seq::Step& st = P->part[part].steps[voice][clampv(sq.step, 0, seq::kMaxSteps - 1)];
    seqTouch();
    hal.seqLock();
    if (sq.stepLayer == 0)
    {
        switch (sq.stepCol)
        {
            case 0: { const int s = clampv((int)st.strength() + d, 0, 3); st.setStrength((seq::Strength)s); break; }
            case 1: st.micro = (int8_t)clampv((int)st.micro + d * (shift ? 1 : 5), -50, 50); break;
            case 2: st.setChance(clampv(st.chance() + d, 0, kChanceCount - 1)); break;
            case 3: { int r = st.ratchet() + d; if (r < 1) r = 1; if (r > 4) r = 4; st.setRatchet(r); if (r > 1 && d > 0 && st.ramp() == false && r == 2) {} break; }
            case 4: st.setLength(clampv(st.length() + d, 0, kLenCount - 1)); break;
            default: break;
        }
    }
    else
    {
        // layer 2: condition and locks
        auto lockFor = [&]() -> seq::Lock* {
            if (st.hasLock() && st.lock < P->lockCount) return &P->locks[st.lock];
            if (P->lockCount >= seq::kLocks) return nullptr;
            P->locks[P->lockCount] = seq::Lock();
            st.lock = P->lockCount++;
            st.cond |= 0x80;
            return &P->locks[st.lock];
        };
        if (sq.stepCol == 0) st.setCondition((seq::Cond)clampv((int)st.condition() + d, 0, kConds - 1));
        else if (seq::Lock* lk = lockFor())
        {
            switch (sq.stepCol)
            {
                case 1: lk->tune = (int8_t)clampv((int)lk->tune + d, -24, 24); lk->set |= seq::Lock::kTune; break;
                case 2: lk->decay = (int8_t)clampv((int)lk->decay + d * (shift ? 1 : 5), -100, 100); lk->set |= seq::Lock::kDecay; break;
                case 3: lk->tone = (int8_t)clampv((int)lk->tone + d * (shift ? 1 : 5), -100, 100); lk->set |= seq::Lock::kTone; break;
                case 4: lk->level = (int8_t)clampv((int)lk->level + d * (shift ? 1 : 5), -100, 100); lk->set |= seq::Lock::kLevel; break;
                case 5: lk->pan = (int8_t)clampv((int)lk->pan + d * (shift ? 1 : 5), -100, 100); lk->set |= seq::Lock::kPan; break;
                default: break;
            }
        }
    }
    hal.seqUnlock();
    hal.synthDrum(voice, 100); // hear the step as it is shaped
    refresh(true);
}

void App::drawSeqStepPanel(Pen& p)
{
    const Palette& c = pal;
    seq::Pattern* P = seqPat();
    if (P == nullptr) return;
    const int part = seqv.running ? seqv.part : sq.viewPart;
    const int voice = seqLaneVoice(sq.lane);
    uint32_t td = c.text, tl = c.sel;
    for (int q = 0; q < 4; q++) if (kPinned[q] == voice) { td = c.tD[q]; tl = c.tL[q]; }
    const seq::Step& st = P->part[part].steps[voice][clampv(sq.step, 0, seq::kMaxSteps - 1)];
    p.card(8, 196, 784, 196, c.panel);
    {
        // the step in a sentence
        static const char* const sn[4] = { "A rest", "A ghost", "A hit", "An accent" };
        char at[32], tm[32], ch[32], line[140], fitted[140];
        stepWords(sq.step % 16, at, sizeof at);
        if (st.micro == 0) fmt(tm, sizeof tm, "on the grid"); else fmt(tm, sizeof tm, "%d%% %s", st.micro < 0 ? -(int)st.micro : (int)st.micro, st.micro > 0 ? "late" : "early");
        fmt(ch, sizeof ch, "%s", st.chance() == 0 ? "plays every time" : kChanceName[st.chance()]);
        fmt(line, sizeof line, "%s on %s, %s, %s.", sn[st.strength()], at, tm, ch);
        p.text(16, 160, fitText(p, line, F14, 768, fitted, sizeof fitted), F14, c.text);
    }
    char title[60], sub[48];
    fmt(title, sizeof title, "%s - step %d - bar %d", kVoiceName[voice], sq.step % 16 + 1, sq.step / 16 + 1);
    fmt(sub, sizeof sub, "Layer %d of 2 - %s", sq.stepLayer + 1, sq.stepLayer == 0 ? "B6 More" : "B7 back to layer 1");
    p.text(22, 206, title, F14B, c.text);
    p.textRight(778, 207, sub, F12, c.dim);
    struct Col { const char* cap; char v[24]; bool dim; bool ch; const char* sub; int vis; int arg; };
    Col cols[6];
    int n2 = 0;
    const seq::Lock* lk = st.hasLock() && st.lock < P->lockCount ? &P->locks[st.lock] : nullptr;
    auto setc = [&](const char* cap, const char* v, bool dim, bool ch, const char* sb, int vis, int arg) { Col& q = cols[n2++]; q.cap = cap; fmt(q.v, sizeof q.v, "%s", v); q.dim = dim; q.ch = ch; q.sub = sb; q.vis = vis; q.arg = arg; };
    if (sq.stepLayer == 0)
    {
        static const char* const sn[4] = { "Rest", "Ghost", "Hit", "Accent" };
        setc("Strength", sn[st.strength()], false, false, "", 1, st.strength());
        char m[24]; if (st.micro == 0) fmt(m, sizeof m, "On grid"); else fmt(m, sizeof m, "%+d%% %s", (int)st.micro, st.micro > 0 ? "late" : "early");
        setc("Timing", m, st.micro == 0, st.micro != 0, "early - grid - late", 2, st.micro);
        setc("Chance", kChanceName[st.chance()], st.chance() == 0, st.chance() != 0, "", 3, st.chance());
        char r[24]; if (st.ratchet() == 1) fmt(r, sizeof r, "Off"); else fmt(r, sizeof r, "%d", st.ratchet());
        setc("Ratchet", r, st.ratchet() == 1, st.ratchet() != 1, "", 4, st.ratchet());
        setc("Length", kLenName[st.length()], st.length() == 0, st.length() != 0, voice == Open || voice == OpenAlt ? "" : "open hats only", 5, st.length());
    }
    else
    {
        setc("Condition", kCondName[st.condition()], st.condition() == Always, st.condition() != Always, "1:2 - 3:4 - fill - first", 0, 0);
        char v[24];
        auto lock = [&](const char* cap, uint8_t bit, int val, const char* unit, const char* vs) {
            if (lk && (lk->set & bit)) { fmt(v, sizeof v, "%+d%s", val, unit); setc(cap, v, false, true, vs, 0, 0); }
            else setc(cap, "-", true, false, "follows voice", 0, 0);
        };
        char vt[24], vd[24], vl[24];
        fmt(vt, sizeof vt, "voice: %+d st", (int)P->voice[voice].tune);
        fmt(vd, sizeof vd, "voice: %+d%%", (int)P->voice[voice].decay);
        fmt(vl, sizeof vl, "voice: %d%%", (int)P->voice[voice].level);
        lock("Tune", seq::Lock::kTune, lk ? lk->tune : 0, " st", vt);
        lock("Decay", seq::Lock::kDecay, lk ? lk->decay : 0, "%", vd);
        lock("Tone", seq::Lock::kTone, lk ? lk->tone : 0, "%", "voice value + this");
        lock("Level", seq::Lock::kLevel, lk ? lk->level : 0, "%", vl);
        lock("Pan", seq::Lock::kPan, lk ? lk->pan : 0, "", "voice value + this");
    }
    const int w = (756 - 6 * (n2 - 1)) / n2;
    for (int i = 0; i < n2; i++)
    {
        const int x = 22 + i * (w + 6);
        const bool on = i == sq.stepCol;
        if (on) { p.card(x, 228, w, 156, tl); p.ring(x, 228, w, 156, td); p.ring(x + 1, 229, w - 2, 154, td); }
        p.text(x + 12, 237, cols[i].cap, F12, c.dim);
        p.text(x + 12, 253, cols[i].v, F17B, cols[i].dim ? c.dim : (cols[i].ch ? c.marker : c.text));
        if (cols[i].sub[0]) p.text(x + 12, 358, cols[i].sub, F12, c.dim);
        const int vx = x + 12, vw = w - 24, arg = cols[i].arg;
        switch (cols[i].vis)
        {
            case 1: // strength: four bars
                for (int j = 0; j < 4; j++)
                {
                    const int h = j == 0 ? 2 : (j == 1 ? 8 : (j == 2 ? 18 : 26));
                    if (j == arg) p.round(vx + j * 26, 340 - h, 20, h, td, 6); else { p.g.alpha(64); p.round(vx + j * 26, 340 - h, 20, h, td, 6); p.g.alpha(255); }
                }
                break;
            case 2: // timing: a slider round the grid
                p.round(vx, 322, vw, 6, mixColor(c.panel, c.text, 20), 3);
                p.rect(vx + vw / 2, 314, 2, 22, c.dim);
                p.dot(vx + vw / 2 + arg * vw / 100, 325, 8, td);
                break;
            case 3: // chance: four squares
            {
                static const int filled[kChanceCount] = { 4, 3, 2, 1, 1 };
                for (int j = 0; j < 4; j++)
                    if (j < filled[clampv(arg, 0, kChanceCount - 1)]) p.round(vx + j * 26, 306, 20, 20, td, 8); else p.ring(vx + j * 26, 306, 20, 20, c.dim);
                break;
            }
            case 4: // ratchet: repeats climbing or level
                for (int j = 0; j < 4; j++)
                {
                    const int h = j < arg ? (st.ramp() ? 8 + j * 6 : 18) : 2;
                    if (j < arg) p.round(vx + j * 18, 340 - h, 12, h, td, 4); else { p.g.alpha(64); p.round(vx + j * 18, 340 - h, 12, h, td, 4); p.g.alpha(255); }
                }
                break;
            case 5: // length
            {
                static const int num[kLenCount] = { 100, 75, 50, 25, 50 };
                p.round(vx, 320, vw, 8, mixColor(c.panel, c.text, 20), 4);
                p.round(vx, 320, vw * num[clampv(arg, 0, kLenCount - 1)] / 100, 8, arg == 4 ? c.marker : td, 4);
                break;
            }
            default: break;
        }
    }
    drawFooter(p, c, "Jog changes the focused column.", "Shift + jog is finer. Up/Down moves to the next step with the panel open.");
    if (sq.stepLayer == 0)
    {
        const char* l[8] = { "Strength", "Timing", "Chance", "Ratchet", "Length", "More", "Clear", "Done" };
        p.buttons(l, (uint8_t)(1u << sq.stepCol));
    }
    else
    {
        const char* l[8] = { "Condition", "Tune", "Decay", "Tone", "Level", "Pan", "Back", "Done" };
        p.buttons(l, (uint8_t)(1u << sq.stepCol));
    }
}

//--------------------------------------------------------------------------------------------
// The library (7.4) and the beat info sheet

void App::seqBuildRows()
{
    if (sq.orderCount == 0)
    {
        // A to Z once
        for (int i = 0; i < kBeatCount; i++) sq.order[i] = (uint8_t)i;
        auto lower = [](char ch) { return (char)(ch >= 'A' && ch <= 'Z' ? ch + 32 : ch); };
        for (int i = 1; i < kBeatCount; i++)
        {
            const uint8_t cur = sq.order[i];
            int j = i;
            while (j > 0)
            {
                const char* a = kBeats[sq.order[j - 1]].name;
                const char* b = kBeats[cur].name;
                int cmp = 0;
                for (int k = 0; a[k] || b[k]; k++) { if (lower(a[k]) != lower(b[k])) { cmp = lower(a[k]) < lower(b[k]) ? -1 : 1; break; } }
                if (cmp <= 0) break;
                sq.order[j] = sq.order[j - 1];
                j--;
            }
            sq.order[j] = cur;
        }
        sq.orderCount = kBeatCount;
    }
    sq.rowCount = 0;
    for (int i = 0; i < sq.orderCount; i++)
    {
        const BeatInfo& b = kBeats[sq.order[i]];
        if (sq.libGenre >= 0 && b.genre != sq.libGenre) continue;
        if (sq.libLevel >= 0 && b.level != sq.libLevel) continue;
        if (sq.libTempo == 1 && b.bpm >= 90) continue;
        if (sq.libTempo == 2 && (b.bpm < 90 || b.bpm >= 110)) continue;
        if (sq.libTempo == 3 && (b.bpm < 110 || b.bpm >= 130)) continue;
        if (sq.libTempo == 4 && b.bpm < 130) continue;
        if (sq.libFeel == 1 && b.swing >= 54) continue;
        if (sq.libFeel == 2 && b.swing < 54) continue;
        if (sq.search[0])
        {
            auto has = [&](const char* hay) {
                for (int a = 0; hay[a]; a++)
                {
                    int k = 0;
                    for (; sq.search[k]; k++)
                    {
                        char x = hay[a + k], y = sq.search[k];
                        if (!x) break;
                        if (x >= 'A' && x <= 'Z') x += 32;
                        if (y >= 'A' && y <= 'Z') y += 32;
                        if (x != y) break;
                    }
                    if (!sq.search[k]) return true;
                }
                return false;
            };
            if (!has(b.name) && !has(b.artist) && !has(b.gear)) continue;
        }
        sq.rows[sq.rowCount++] = sq.order[i];
    }
    sq.libFocus = clampv(sq.libFocus, 0, sq.rowCount > 0 ? sq.rowCount - 1 : 0);
    if (sq.libFocus < sq.libTop) sq.libTop = sq.libFocus;
    if (sq.libFocus >= sq.libTop + 8) sq.libTop = sq.libFocus - 7;
}

// Plays a beat in the preview slot, at the next bar line if something is already playing
void App::seqHear(int beat)
{
    if (beat < 0 || beat >= kBeatCount) return;
    seq::Pattern* pv = hal.seqPattern(seq::kPreviewSlot);
    if (pv == nullptr) return;
    hal.seqLock();
    seq::loadBeat(beat, *pv);
    hal.seqUnlock();
    sq.libHeard = beat;
    seqSyncBar();
    hal.seqSelect(seq::kPreviewSlot);
    if (!hal.seqView().running) hal.seqStart(0, seq::Main);
}

// Puts a beat into the slot being edited and makes it the one that plays
void App::seqLoadBeat(int beat)
{
    seq::Pattern* P = seqPat();
    if (P == nullptr || beat < 0 || beat >= kBeatCount) return;
    seqTouch();
    hal.seqLock();
    seq::loadBeat(beat, *P);
    P->human = 35;
    P->fillEvery = kBeats[beat].bars[Fill] > 0 ? 4 : 0;
    hal.seqUnlock();
    sq.viewPart = Main;
    sq.step = 0;
    sq.libHeard = -1;
    seqSyncBar();
    hal.seqSelect(sq.slot);
    if (!hal.seqView().running) seqTransport(true);
    char h[100];
    fmt(h, sizeof h, "%s is playing. B7 Record puts it on the selected track; B1 stops it.", P->name);
    seqSetHint(h);
}

void App::seqLibJog(int delta)
{
    if (sq.genrePanel)
    {
        sq.libGenre = clampv(sq.libGenre + (delta > 0 ? 1 : -1), -1, kGenres - 1);
        seqBuildRows();
        refresh(true);
        return;
    }
    sq.libFocus = clampv(sq.libFocus + (delta > 0 ? 1 : -1), 0, sq.rowCount > 0 ? sq.rowCount - 1 : 0);
    if (sq.libFocus < sq.libTop) sq.libTop = sq.libFocus;
    if (sq.libFocus >= sq.libTop + 8) sq.libTop = sq.libFocus - 7;
    if (sq.libHear && sq.rowCount > 0) seqHear(sq.rows[sq.libFocus]);
    refresh(true);
}

void App::seqLibKey(int k)
{
    auto leave = [&]() {
        // back to the pattern being edited: the preview slot stops being the one that plays
        if (sq.libHeard >= 0) { hal.seqSelect(sq.slot); sq.libHeard = -1; }
        open(Screen::Seq);
    };
    if (k == kUp || k == kDown || k == kLeft || k == kRight)
    {
        if (k == kLeft || k == kRight) { sq.libGenre = clampv(sq.libGenre + (k == kRight ? 1 : -1), -1, kGenres - 1); seqBuildRows(); refresh(true); return; }
        seqLibJog(k == kDown ? 1 : -1);
        return;
    }
    switch (k)
    {
        case kB1: sq.libHear = !sq.libHear; if (sq.libHear && sq.rowCount > 0) seqHear(sq.rows[sq.libFocus]); else if (sq.libHeard >= 0) { hal.seqSelect(sq.slot); sq.libHeard = -1; } break;
        case kB2: sq.genrePanel = !sq.genrePanel; break;
        case kB3: sq.libTempo = (sq.libTempo + 1) % 5; seqBuildRows(); break;
        case kB4: sq.libFeel = (sq.libFeel + 1) % 3; seqBuildRows(); break;
        case kB5: sq.libLevel = sq.libLevel >= 2 ? -1 : sq.libLevel + 1; seqBuildRows(); break;
        case kB6: seqNameFor = 1; fmt(nameEdit, sizeof nameEdit, "%s", sq.search); nameCursor = 0; nameChar = 0; open(Screen::NameEntry); return;
        case kB7: if (sq.rowCount > 0) { sq.infoBeat = sq.rows[sq.libFocus]; sq.libBack = 1; open(Screen::SeqInfo); return; } break;
        case kB8:
            if (sq.genrePanel) { sq.genrePanel = false; break; }
            if (sq.rowCount > 0) { seqLoadBeat(sq.rows[sq.libFocus]); open(Screen::Seq); return; }
            break;
        case kPattern: leave(); return;
        default: break;
    }
    refresh(true);
}

namespace
{
void miniLanes(Pen& p, const Palette& c, int beat, int bar, int y, const char* cap)
{
    p.text(14, y - 18, cap, F12, c.dim);
    static const int lanes[4] = { 0, 1, 2, 3 }; // kick, snare, hat, open hat
    static const char* const names[4] = { "Kick", "Snare", "Closed hat", "Open hat" };
    const int pitch100 = 60800 / 16;
    const int cw = (pitch100 + 50) / 100 - 2;
    for (int i = 0; i < 4; i++)
    {
        const int ly = y + i * 15;
        p.text(22, ly - 2, names[i], F12, c.dim);
        p.rect(160, ly, 608, 13, c.waveBg);
        for (int level = 1; level <= 3; level++)
        {
            p.g.alpha(level == 3 ? 255 : (level == 2 ? 153 : 90));
            for (int s = 0; s < 16; s++)
                if ((int)beatStep(beat, Main, bar, lanes[i], s) == level)
                {
                    const int h = level == 1 ? 4 : (level == 2 ? 9 : 13);
                    p.round(160 + (s * pitch100 + 50) / 100 + 1, ly + 13 - h, cw, h, c.text, 6);
                }
            p.g.alpha(255);
        }
    }
}
} // namespace

void App::drawSeqLib(Pen& p)
{
    const Palette& c = pal;
    char cnt[24];
    fmt(cnt, sizeof cnt, "%d beats", sq.rowCount);
    p.topBar(model, true, "Library");
    // genres: a column of pills, the chosen one filled
    {
        const int total = kGenres + 1; // "All" and each genre
        int start = sq.libGenre + 1 - 3;
        if (start > total - 8) start = total - 8;
        if (start < 0) start = 0;
        for (int i = 0; i < 8 && start + i < total; i++)
        {
            const int idx = start + i - 1;
            const bool on = idx == sq.libGenre;
            const int y = 44 + i * 37;
            p.pill(16, y, 148, 30, on ? c.text : c.panel);
            p.text(30, y + 6, idx < 0 ? "All beats" : kGenreNames[idx], F14B, on ? c.bg : c.text);
        }
    }
    // the list: text only, the chosen beat on a wash of the drums colour
    for (int i = 0; i < 8; i++)
    {
        const int r = sq.libTop + i;
        if (r >= sq.rowCount) break;
        const BeatInfo& b = kBeats[sq.rows[r]];
        const int y = 44 + i * 37;
        const bool sel = r == sq.libFocus;
        if (sel) p.card(176, y - 2, 344, 35, c.tL[2]);
        char fa[64], fb[64];
        p.text(188, y + 1, fitText(p, b.name, F14B, 230, fa, sizeof fa), F14B, c.text);
        p.text(188, y + 17, fitText(p, b.artist, F12, 230, fb, sizeof fb), F12, c.dim);
        char bp[8]; fmt(bp, sizeof bp, "%d", (int)b.bpm);
        p.textRight(454, y + 1, bp, F14B, c.text);
        for (int d = 0; d < 3; d++) p.dot(472 + d * 12, y + 11, 3, d <= b.level ? c.tD[2] : mixColor(c.bg, c.text, 20));
    }
    // the chosen beat, drawn small and described
    p.card(536, 44, 248, 290, c.panel);
    if (sq.rowCount > 0)
    {
        const int beat = sq.rows[sq.libFocus];
        const BeatInfo& b = kBeats[beat];
        const bool hearing = sq.libHeard == beat;
        p.pill(552, 58, hearing ? 96 : 110, 24, hearing ? c.tD[2] : c.sel);
        if (hearing) { p.dot(564, 70, 4, c.bg); p.text(576, 61, "Hearing", F14B, c.bg); }
        else p.text(568, 61, "Not playing", F14B, c.dim);
        char fa[64];
        p.text(552, 92, fitText(p, b.name, F17B, 220, fa, sizeof fa), F17B, c.text);
        char sub[80];
        fmt(sub, sizeof sub, "%s - %s", b.artist, kGenreNames[b.genre]);
        p.text(552, 114, fitText(p, sub, F14, 220, fa, sizeof fa), F14, c.dim);
        static const int lanes[4] = { 0, 1, 2, 3 };
        for (int li = 0; li < 4; li++)
        {
            const int y = 146 + li * 18;
            p.g.alpha(18);
            p.pill(552, y, 216, 14, c.text);
            p.g.alpha(255);
            for (int level = 1; level <= 3; level++)
            {
                if (level == 1) p.g.alpha(153);
                for (int st = 0; st < 16; st++)
                    if ((int)beatStep(beat, Main, 0, lanes[li], st) == level)
                    {
                        const int x = 552 + st * 135 / 10 + 2;
                        if (level == 1) p.dot(x + 5, y + 7, 4, c.t[li]);
                        else p.round(x, y + 1, 10, 12, level == 3 ? c.tD[li] : c.t[li], 4);
                    }
                if (level == 1) p.g.alpha(255);
            }
        }
        char words[160], wl[160], w1[96], w2[96];
        describeBeat([&](int v, int i) { const int lane = v == Kick ? 0 : v == Snare ? 1 : v == Hat ? 2 : v == Open ? 3 : -1; return lane < 0 ? 0 : (int)beatStep(beat, Main, 0, lane, i); }, words, sizeof words);
        // two lines of the sentence
        {
            const int cut = 24;
            int len = 0; while (words[len]) len++;
            int split = len;
            if (len > cut) { split = cut; while (split > 0 && words[split] != ' ') split--; if (split == 0) split = cut; }
            int q = 0;
            for (; q < split && q < 95; q++) w1[q] = words[q];
            w1[q] = 0;
            int r = split; while (words[r] == ' ') r++;
            q = 0;
            for (; words[r] && q < 95; r++) w2[q++] = words[r];
            w2[q] = 0;
            (void)wl;
            p.text(552, 226, fitText(p, w1, F14, 220, fa, sizeof fa), F14, c.text);
            p.text(552, 244, fitText(p, w2, F14, 220, fa, sizeof fa), F14, c.text);
        }
        char fl[48];
        fmt(fl, sizeof fl, "%s %d%% - %s", b.swing >= 54 ? "Swung" : "Straight", (int)b.swing, kLevelName[b.level]);
        p.text(552, 270, fl, F14B, c.tD[2]);
        char gear[80];
        fmt(gear, sizeof gear, "%s - %d bar%s", b.gear, b.bars[Main], b.bars[Main] == 1 ? "" : "s");
        p.text(552, 292, fitText(p, gear, F12, 220, fa, sizeof fa), F12, c.dim);
    }
    // the filters, as pills, and the search field
    {
        char tp[32], fl[24], lv[24];
        static const char* const tempoName[5] = { "Any tempo", "Under 90", "90 to 110", "110 to 130", "130 and up" };
        static const char* const feelName[3] = { "Any feel", "Straight", "Swung" };
        fmt(tp, sizeof tp, "%s", tempoName[sq.libTempo]);
        fmt(fl, sizeof fl, "%s", feelName[sq.libFeel]);
        fmt(lv, sizeof lv, "%s", sq.libLevel < 0 ? "Any level" : kLevelName[sq.libLevel]);
        const char* f[3] = { tp, fl, lv };
        const bool on[3] = { sq.libTempo != 0, sq.libFeel != 0, sq.libLevel >= 0 };
        int fx = 16;
        for (int i = 0; i < 3; i++)
        {
            const int w = p.width(f[i], F14B) + 26;
            p.pill(fx, 350, w, 26, on[i] ? c.text : c.panel);
            p.textMid(fx, w, 354, f[i], F14B, on[i] ? c.bg : c.text);
            fx += w + 8;
        }
        p.text(fx + 6, 356, cnt, F12, c.dim);
        p.pill(536, 350, 248, 26, c.panel);
        char sr[40], sf[48];
        if (sq.search[0]) fmt(sr, sizeof sr, "%s", sq.search); else fmt(sr, sizeof sr, "Search name or artist");
        p.text(552, 354, fitText(p, sr, F14, 216, sf, sizeof sf), F14, sq.search[0] ? c.text : c.dim);
    }
    if (sq.genrePanel)
    {
        p.card(104, 60, 592, 196, c.panel);
        p.ring(104, 60, 592, 196, c.frame);
        p.text(118, 68, "Genre", F14B, c.text);
        p.textRight(682, 69, "jog chooses, B8 applies", F12, c.dim);
        const int page = sq.libGenre >= 15 ? 1 : 0; // 23 genres: the first 15 and "All", then the other 8
        for (int i = 0; i < 16; i++)
        {
            int idx;
            if (page == 0) idx = i == 0 ? -1 : i - 1;
            else idx = i < 8 ? 15 + i : (i == 15 ? -1 : -2);
            if (idx == -2) continue;
            const int gx = 118 + (i % 4) * 142, gy = 94 + (i / 4) * 38;
            const bool on = idx == sq.libGenre;
            p.card(gx, gy, 136, 32, on ? c.text : c.cell);
            p.textMid(gx, 136, gy + 7, idx < 0 ? "All" : kGenreNames[idx], F14B, on ? c.bg : c.text);
        }
    }
    if (sq.genrePanel) drawFooter(p, c, "Jog moves the genre.", "B8 applies it; the list keeps your other filters.");
    else if (sq.libHear) drawFooter(p, c, "Jog scrolls and hears each beat.", "B8 loads the one in focus.");
    else drawFooter(p, c, "Hear is off.", "Jog scrolls; B8 loads the focused beat.");
    const char* l[8] = { "Hear", "Genre", "Tempo", "Feel", "Level", "Search", "Info", sq.genrePanel ? "Apply" : "Load" };
    p.buttons(l, (uint8_t)((sq.libHear && !sq.genrePanel ? 1 : 0) | (sq.genrePanel ? 2 : 0)));
}

void App::seqInfoKey(int k)
{
    if (k == kB1 && sq.infoBeat >= 0) { seqHear(sq.infoBeat); refresh(true); return; }
    if (k == kB7 || k == kPattern) { open(sq.libBack == 1 ? Screen::SeqLib : Screen::Seq); return; }
    if (k == kB8)
    {
        if (sq.libBack == 1 && sq.infoBeat >= 0) { seqLoadBeat(sq.infoBeat); }
        open(Screen::Seq);
        return;
    }
    refresh(true);
}

void App::drawSeqInfo(Pen& p)
{
    const Palette& c = pal;
    p.topBar(model, true, "Drums");
    if (sq.infoBeat < 0 || sq.infoBeat >= kBeatCount) return;
    const BeatInfo& b = kBeats[sq.infoBeat];
    p.text(14, 36, b.name, F17B, c.text);
    char t[120];
    fmt(t, sizeof t, "%s - %s - %s", b.artist, kGenreNames[b.genre], kLevelName[b.level]);
    p.text(14, 58, t, F12, c.dim);
    char bpm[40], sw[16], bars[48];
    fmt(bpm, sizeof bpm, "%d BPM, plays at the project tempo", (int)b.bpm);
    fmt(sw, sizeof sw, "%d%%", (int)b.swing);
    fmt(bars, sizeof bars, "%d - Main%s%s%s", b.bars[Main], b.bars[Intro] ? ", Intro" : "", b.bars[Var] ? ", Var" : "", ", Fill");
    const char* ks[4] = { "Drummer or machine", "Original tempo", "Swing", "Bars" };
    const char* vs[4] = { b.gear, bpm, sw, bars };
    for (int i = 0; i < 4; i++)
    {
        const int x = 14 + (i % 2) * 390, y = 84 + (i / 2) * 50;
        p.text(x, y, ks[i], F12, c.dim);
        p.text(x, y + 16, vs[i], F17B, c.text);
    }
    p.card(14, 188, 772, 70, c.panel);
    p.text(26, 194, "TIP", F12, c.dim);
    // the tip wraps onto two lines when it is long
    const char* tip = b.tip;
    char l1[170] = "", l2[170] = "";
    int n1 = 0;
    while (tip[n1] && n1 < 169) { l1[n1] = tip[n1]; l1[n1 + 1] = 0; if (p.width(l1, F14) > 740) { l1[n1] = 0; while (n1 > 0 && l1[n1 - 1] != ' ') n1--; if (n1 == 0) n1 = (int)__builtin_strlen(l1); l1[n1] = 0; break; } n1++; }
    fmt(l2, sizeof l2, "%s", tip + n1 + (tip[n1] == ' ' ? 1 : 0));
    p.text(26, 214, l1, F14, c.text);
    if (l2[0]) p.text(26, 236, l2, F14, c.text);
    miniLanes(p, c, sq.infoBeat, 0, 316, "The pattern - bar 1");
    drawFooter(p, c, "The tip and drummer come from the library.", "Your own patterns show Own pattern instead.");
    const char* l[8] = { "Hear", "", "", "", "", "", "Back", sq.libBack == 1 ? "Load" : "Done" };
    p.buttons(l);
}
} // namespace ft
