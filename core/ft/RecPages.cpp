// Recording pages (Bloom): the ready screen before a take, the same screen while recording and after, what you hear
// while recording, and the loop region page.
#include "App.h"
#include "Pen.h"
#include "MiniFmt.h"
#include "Roles.h"

namespace ft
{
namespace
{
inline int clampr(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

const char* fitr(Pen& p, const char* s, int font, int maxW, char* out, int cap)
{
    int n = 0;
    while (s[n] && n < cap - 3) { out[n] = s[n]; n++; }
    out[n] = 0;
    if (p.width(out, font) <= maxW) return out;
    while (n > 0 && p.width(out, font) + p.width("..", font) > maxW) out[--n] = 0;
    out[n] = '.'; out[n + 1] = '.'; out[n + 2] = 0;
    return out;
}

constexpr uint8_t kHearSeq = 1u << 4;
constexpr uint8_t kHearClick = 1u << 5;
} // namespace

//--------------------------------------------------------------------------------------------
// The ready screen

// What is heard starts as: every track that has a Part, and the beat when there is one (not when the ready screen is skipped)
void App::readyReset(int t, bool withSeq)
{
    rd.phase = 0;
    rd.hearFocus = false;
    rd.hearIdx = 0;
    rd.track = (uint8_t)t;
    uint8_t m = 0;
    for (int i = 0; i < 4; i++) if (i != t && session.hasPart(i)) m |= (uint8_t)(1u << i);
    if (withSeq && hal.seqPattern(0) != nullptr && seqPatternUsed() && trackRole[t] != TrackRole::Drums) m |= kHearSeq;
    rd.hear = m;
}

void App::trackLabel(int t, char* out, int size) const
{
    if (set.roleFlow && roleChosen[t & 3]) fmt(out, size, "%s", roleName((int)trackRole[t & 3])); else fmt(out, size, "Track %d", (t & 3) + 1);
}

void App::readyOpen()
{
    readyReset(session.selected(), true);
    open(Screen::RecReady);
}

bool App::readyHearAvailable(int idx) const
{
    // idx 0..3 a track, 4 the sequencer, 5 the click
    if (idx < 4) return idx != rd.track && session.hasPart(idx);
    if (idx == 4) return hal.seqPattern(0) != nullptr && const_cast<App*>(this)->seqPatternUsed() && trackRole[rd.track] != TrackRole::Drums;
    return true;
}

void App::readyToggleHear(int idx)
{
    if (!readyHearAvailable(idx)) return;
    if (idx == 5) { set.click = !set.click; unsaved = true; }
    else rd.hear ^= (uint8_t)(1u << idx);
    // changing it while recording takes effect at once
    const FourTrackSession::Mode m = session.mode();
    if (idx < 4 && (m == FourTrackSession::Mode::RecordingFirst || m == FourTrackSession::Mode::RecordingPart))
    {
        const bool on = (rd.hear >> idx) & 1;
        if (!on && !hal.bank().cfg[idx].mute) { hal.bank().cfg[idx].mute = true; hearMuted |= (uint8_t)(1u << idx); }
        else if (on && ((hearMuted >> idx) & 1)) { hal.bank().cfg[idx].mute = false; hearMuted &= (uint8_t)~(1u << idx); }
        pushBank();
    }
    refresh(true);
}

// At the start of a take: the tracks that are not wanted in the ears are muted until it ends
void App::readyApplyHear()
{
    const int rec = session.recordingTrack() >= 0 ? session.recordingTrack() : session.selected();
    hearMuted = 0;
    for (int t = 0; t < 4; t++)
    {
        if (t == rec || !session.hasPart(t)) continue;
        if (((rd.hear >> t) & 1) == 0 && !hal.bank().cfg[t].mute) { hal.bank().cfg[t].mute = true; hearMuted |= (uint8_t)(1u << t); }
    }
    hearSeqWait = ((rd.hear & kHearSeq) != 0) && hal.seqPattern(0) != nullptr && seqPatternUsed() && trackRole[rec] != TrackRole::Drums;
    hearSeqOn = false;
    pushBank();
}

void App::readyEndHear()
{
    if (hearMuted != 0)
    {
        for (int t = 0; t < 4; t++) if ((hearMuted >> t) & 1) hal.bank().cfg[t].mute = false;
        hearMuted = 0;
        pushBank();
    }
}

// The beat plays along with a take (it is not recorded) and stops with it
void App::seqHearPoll()
{
    if (!hearSeqWait && !hearSeqOn) return;
    const FourTrackSession::Mode m = session.mode();
    const bool rec = m == FourTrackSession::Mode::RecordingFirst || m == FourTrackSession::Mode::RecordingPart;
    if (rec && !hearSeqOn && hearSeqWait)
    {
        hearSeqOn = true;
        seqSyncBar();
        sq.viewPart = seq::Main;
        hal.seqStart(0, seq::Main);
        seqv = hal.seqView();
    }
    else if (hearSeqOn && !rec && !countingIn && m != FourTrackSession::Mode::Armed)
    {
        hal.seqStop();
        hearSeqOn = false;
        hearSeqWait = false;
    }
    else if (!hearSeqOn && !rec && !countingIn && m == FourTrackSession::Mode::Idle) hearSeqWait = false; // it never started
}

void App::readyPoll()
{
    const FourTrackSession::Mode m = session.mode();
    const bool busy = countingIn || m == FourTrackSession::Mode::RecordingFirst || m == FourTrackSession::Mode::RecordingPart || m == FourTrackSession::Mode::Armed;
    if (current == Screen::RecReady)
    {
        if (busy && rd.phase != 1) { rd.phase = 1; refresh(true); }
        else if (!busy && rd.phase == 1)
        {
            // the take ended
            if (m == FourTrackSession::Mode::ChoosingBars || !session.hasPart(rd.track)) { back(); return; } // the first take asks its bars at home; a silent one says so there
            rd.phase = 2;
            refresh(true);
        }
    }
}

void App::readyKey(int k)
{
    const FourTrackSession::Mode m = session.mode();
    const bool busy = countingIn || m == FourTrackSession::Mode::RecordingFirst || m == FourTrackSession::Mode::RecordingPart || m == FourTrackSession::Mode::Armed;
    const bool hasLoop = session.loopFrames() > 0;
    const int t = rd.track;
    if (busy)
    {
        // while it records: stop, undo, hear
        if (k == kB1 || k == kRec || k == kStop) { if (k == kRec) pressRecord(); else pressStop(); refresh(true); return; }
        if (k == kB2) { cancelRecording(); countingIn = false; syncPlayer(); if (hasUndoTake[t]) undoTake(); refresh(true); return; }
        if (k == kB5) { rd.hearFocus = !rd.hearFocus; refresh(true); return; }
        if (rd.hearFocus && (k == kLeft || k == kRight))
        {
            int i = rd.hearIdx;
            for (int s = 0; s < 6; s++) { i = (i + (k == kRight ? 1 : 5)) % 6; if (readyHearAvailable(i)) break; }
            rd.hearIdx = (int8_t)i;
            refresh(true);
            return;
        }
        if (rd.hearFocus && k == kJogPress) { readyToggleHear(rd.hearIdx); return; }
        return;
    }
    if (rd.phase == 2)
    {
        // after a take: Rec records again, Undo brings the old one back, Done goes home
        if (k == kB1 || k == kRec) { rd.phase = 0; pressRecordFromReady(); return; }
        if (k == kB2) { undoTake(); refresh(true); return; }
        if (k == kB8 || k == kPattern) { back(); return; }
        if (k == kPlay || k == kB3) { togglePlay(); refresh(true); return; }
        return;
    }
    switch (k)
    {
        case kB1: case kRec: pressRecordFromReady(); return;
        case kB2:
            if (hasLoop && session.hasPart(t)) { set.layer = !set.layer; unsaved = true; }
            break;
        case kB3: set.countIdx = (uint8_t)((set.countIdx + 1) % 5); unsaved = true; break;
        case kB4: readyCyclePunch(); break;
        case kB5: rd.hearFocus = !rd.hearFocus; break;
        case kB7: open(Screen::Input); return;
        case kB8: case kPattern: back(); return;
        case kLeft: case kRight:
            if (rd.hearFocus)
            {
                int i = rd.hearIdx;
                for (int s = 0; s < 6; s++) { i = (i + (k == kRight ? 1 : 5)) % 6; if (readyHearAvailable(i)) break; }
                rd.hearIdx = (int8_t)i;
            }
            break;
        case kJogPress: if (rd.hearFocus) { readyToggleHear(rd.hearIdx); return; } break;
        case kPlay: togglePlay(); break;
        case kStop: pressStop(); break;
        default: break;
    }
    refresh(true);
}

void App::readyJog(int delta)
{
    if (rd.hearFocus)
    {
        int i = rd.hearIdx;
        for (int s = 0; s < 6; s++) { i = (i + (delta > 0 ? 1 : 5)) % 6; if (readyHearAvailable(i)) break; }
        rd.hearIdx = (int8_t)i;
        refresh(true);
    }
    else if (!countingIn && session.mode() == FourTrackSession::Mode::Idle) { set.countIdx = (uint8_t)clampr((int)set.countIdx + (delta > 0 ? 1 : -1), 0, 4); unsaved = true; refresh(true); }
}

// Punch from the ready screen: off, the last bar, the last two bars, the first half, off
void App::readyCyclePunch()
{
    const uint32_t L = session.loopFrames();
    const int bars = session.bars();
    if (L == 0 || bars <= 0 || !session.hasPart(rd.track)) return;
    const uint32_t bar = L / (uint32_t)bars;
    uint32_t a = punchIn, b = punchOut;
    const bool on = punchOn();
    if (!on) { a = bar * (uint32_t)(bars - 1); b = L; }
    else if (a == bar * (uint32_t)(bars - 1) && b == L && bars >= 4) { a = bar * (uint32_t)(bars - 2); b = L; }
    else if (a == bar * (uint32_t)(bars - 1) || a == bar * (uint32_t)(bars - 2)) { a = 0; b = bar * (uint32_t)(bars / 2); }
    else { a = 0; b = 0; }
    punchIn = a; punchOut = b;
}

void App::pressRecordFromReady()
{
    readyGo = true;
    // choosing Replace here is the answer to the question the Replace popup asks
    if (!set.layer && session.hasPart(rd.track)) replaceConfirmed = true;
    pressRecord();
    readyGo = false;
    refresh(true);
}

//--------------------------------------------------------------------------------------------
// Drawing: ready, recording, kept

void App::drawReady(Pen& p)
{
    const Palette& c = pal;
    const int t = rd.track;
    const FourTrackSession::Mode m = session.mode();
    const bool busy = countingIn || m == FourTrackSession::Mode::RecordingFirst || m == FourTrackSession::Mode::RecordingPart || m == FourTrackSession::Mode::Armed;
    const bool kept = rd.phase == 2 && !busy;
    const bool hasLoop = session.loopFrames() > 0;
    const bool hasPart = session.hasPart(t);
    const int bars = session.bars() > 0 ? session.bars() : 0;
    const uint32_t td = c.tD[t], tm = c.t[t], tl = c.tL[t];
    // where the take is: bar.beat.16th on a loop, elapsed time on the first take
    char elapsed[24];
    if (hasLoop) fmt(elapsed, sizeof elapsed, "%s", model.pos);
    else
    {
        const uint32_t rate = hal.sampleRate() ? hal.sampleRate() : 44100;
        const uint32_t fr = hal.recordLength() > takeOffset ? hal.recordLength() - takeOffset : 0;
        const uint32_t tenths = (uint32_t)((uint64_t)fr * 10 / rate);
        fmt(elapsed, sizeof elapsed, "%u:%02u.%u", (unsigned)(tenths / 600), (unsigned)((tenths / 10) % 60), (unsigned)(tenths % 10));
    }
    p.topBar(model, true, "Record");
    // the track
    const int x = 16, y = 44;
    const Lane& preL = model.lane[t];
    // A count-in beat flashes the card toward the track colour and fades, matching the pad
    // lights' own flash-and-fade, so the beat is as visible here as it is on the pads.
    p.card(x, y, 372, 352, preL.countInPulse > 0 ? mixColor(tl, td, preL.countInPulse * 2 / 5) : tl);
    if (busy)
    {
        const uint32_t ringColor = preL.countInPulse > 0 ? mixColor(td, c.text, preL.countInPulse) : td;
        p.ring(x, y, 372, 352, ringColor);
        p.ring(x + 1, y + 1, 370, 350, ringColor);
    }
    p.dot(x + 30, y + 30, 14, td);
    { char n[2] = { (char)('1' + t), 0 }; p.textMid(x + 16, 28, y + 21, n, F14B, c.bg); }
    char name[24];
    trackLabel(t, name, sizeof name);
    p.text(x + 54, y + 20, name, F17B, c.text);
    {
        const char* chip = kept ? "Take kept" : (busy ? (countingIn ? "Count-in" : "Recording") : "Ready");
        const int w = p.width(chip, F14B) + (kept ? 24 : 42);
        const uint32_t fill = kept ? td : mixColor(tl, c.text, 12);
        p.pill(x + 356 - w, y + 18, w, 24, fill);
        if (kept) p.text(x + 356 - w + 12, y + 21, chip, F14B, c.bg);
        else { p.dot(x + 356 - w + 14, y + 30, 4, c.rec); p.text(x + 356 - w + 26, y + 21, chip, F14B, c.text); }
    }
    // the input and its level
    {
        char in[40];
        fmt(in, sizeof in, "Input - %s", trackSource[t] == Source::Pads ? "Pads" : model.inputName);
        p.text(x + 16, y + 66, in, F12, c.dim);
        float l = 0, r = 0;
        hal.inputLevels(l, r);
        const float peak = l > r ? l : r;
        const int db = trackSource[t] == Source::Pads ? -60 : (peak > 0.0001f ? ampToDb(peak) : -60);
        const int lit = kept ? 0 : clampr((db + 60) * 20 / 60, 0, 20);
        for (int i = 0; i < 20; i++)
            p.round(x + 16 + i * 14, y + 86, 11, 26, i < lit ? (i >= 16 ? c.t[0] : td) : mixColor(tl, c.text, 10), 5);
        char d[16];
        if (kept || trackSource[t] == Source::Pads) fmt(d, sizeof d, "-"); else fmt(d, sizeof d, "%d dB", db);
        p.textRight(x + 356, y + 90, d, F14B, c.text);
        p.rect(x + 16, y + 134, 340, 1, mixColor(tl, c.text, 15));
    }
    // the wave: the take that is there, or what is being recorded
    {
        (void)0;
        const Lane& L = model.lane[t];
        const int wy = y + 196;
        uint8_t h[120];
        int cnt = 0;
        if (busy && L.liveCount > 0) { cnt = L.liveCount; for (int i = 0; i < cnt; i++) h[i] = L.live[i]; }
        else if ((hasPart || kept) && L.waveCount > 0) { cnt = L.waveCount; for (int i = 0; i < cnt; i++) h[i] = L.wave[i]; }
        if (cnt > 0)
        {
            uint8_t hh[120];
            for (int i = 0; i < cnt; i++) hh[i] = (uint8_t)(2 + (h[i] * 76) / 255);
            const int step = 340 / 120 > 0 ? 340 / 120 : 1;
            if (!busy && !kept) p.g.alpha(80);
            p.g.color(td);
            // 120 columns over 340 px: three pixels each, two drawn
            p.g.bars(x + 16, wy, 340 / 120 + (340 % 120 ? 1 : 0), 2, hh, cnt);
            (void)step;
            if (!busy && !kept) p.g.alpha(255);
        }
        // the 16th ruler
        p.round(x + 16, y + 252, 340, 22, mixColor(tl, c.text, 8), 8);
        if (bars > 0)
        {
            for (int b = 0; b < bars; b++)
            {
                const int bx = x + 20 + (332 * b) / bars;
                p.rect(bx, y + 253, 1, 20, c.text);
                char n[4]; fmt(n, sizeof n, "%d", b + 1);
                p.text(bx + 4, y + 254, n, F12, c.text);
            }
            if (busy && hasLoop && model.loopFrames > 0)
            {
                const int px = x + 20 + (int)((uint64_t)332 * (model.posFrames % model.loopFrames) / model.loopFrames);
                p.rect(px, y + 150, 2, 100, c.text);
            }
        }
        char line[64];
        if (kept) fmt(line, sizeof line, "%d bar%s kept on %s.", bars, bars == 1 ? "" : "s", name);
        else if (busy) fmt(line, sizeof line, "%s", elapsed);
        else if (hasPart) fmt(line, sizeof line, "The take on %s is here now. %s", name, set.layer ? "Layer adds to it." : "Replace records over it.");
        else fmt(line, sizeof line, "%s is empty.", name);
        char f2[80];
        p.text(x + 16, y + 312, fitr(p, line, busy ? F17B : F14, 340, f2, sizeof f2), busy ? F17B : F14, c.text);
    }

    // the right side
    const int rx = 404;
    char s1[72], s2[96], f3[100];
    if (kept)
    {
        fmt(s1, sizeof s1, "Take kept on %s.", name);
        fmt(s2, sizeof s2, "Rec records it again. Undo brings the earlier take back.");
    }
    else if (busy)
    {
        if (countingIn) { fmt(s1, sizeof s1, "Count-in."); fmt(s2, sizeof s2, "The take starts after the clicks."); }
        else if (hasLoop && bars > 0 && model.loopFrames > 0)
        {
            const int cur = (int)((uint64_t)(model.posFrames % model.loopFrames) * (uint64_t)bars / model.loopFrames) + 1;
            fmt(s1, sizeof s1, "Recording bar %d of %d.", cur, bars);
            fmt(s2, sizeof s2, "It stops by itself at the end of the loop.");
        }
        else { fmt(s1, sizeof s1, "Recording the first take."); fmt(s2, sizeof s2, "Stop ends it, and its length becomes the loop."); }
    }
    else if (hasLoop)
    {
        fmt(s1, sizeof s1, "Recording starts on the next bar 1.");
        fmt(s2, sizeof s2, "%d bar%s, then the loop comes round and the take is kept.", bars, bars == 1 ? "" : "s");
    }
    else
    {
        fmt(s1, sizeof s1, "Recording starts when you press Rec.");
        fmt(s2, sizeof s2, "The first take sets the loop. Press Rec or Stop to end it.");
    }
    p.text(rx, 52, s1, F17B, c.text);
    p.text(rx, 78, fitr(p, s2, F14, 380, f3, sizeof f3), F14, c.dim);

    auto pad = [&](int px, int py, int w, int h, const char* label, const char* sub, bool on, bool dim) {
        p.card(px, py, w, h, on ? tm : c.panel);
        p.text(px + 14, py + 14, label, F14B, on ? c.bg : (dim ? c.dim : c.text));
        if (sub[0]) p.text(px + 14, py + 34, sub, F12, on ? c.bg : c.dim);
    };
    int hearY = 290;
    if (kept)
    {
        const int hy = 120;
        p.card(rx, hy, 380, 56, c.panel);
        p.text(rx + 14, hy + 8, model.pos, F17B, c.text);
        p.text(rx + 14, hy + 32, "Done goes home with the take playing.", F14, c.dim);
        hearY = 0;
    }
    else if (busy)
    {
        p.card(rx, 112, 380, 56, c.panel);
        p.text(rx + 14, 120, elapsed, F17B, c.text);
        char of[48];
        if (hasLoop && bars > 0) fmt(of, sizeof of, "of %d bars", bars); else fmt(of, sizeof of, "first take");
        p.text(rx + 120, 122, of, F14, c.text);
        p.text(rx + 14, 144, "Stop ends the take. Undo throws it away.", F14, c.dim);
        hearY = 186;
    }
    else
    {
        char l1[32], l2[40], l3[32], l4[40], sub1[40], sub2[40], sub3[40], sub4[40];
        const bool both = hasLoop && hasPart;
        fmt(l1, sizeof l1, "%s", both ? "Replace" : "New take");
        fmt(sub1, sizeof sub1, "%s", both ? "records over the take" : (hasLoop ? "fills the empty track" : "sets the loop"));
        fmt(l2, sizeof l2, "Layer");
        fmt(sub2, sizeof sub2, "%s", both ? "adds on top of the take" : "needs a take first");
        const int cb = set.countBeats();
        if (cb == 0) fmt(l3, sizeof l3, "Count-in - off"); else if (cb % 4 == 0) fmt(l3, sizeof l3, "Count-in - %d bar%s", cb / 4, cb == 4 ? "" : "s"); else fmt(l3, sizeof l3, "Count-in - %d beat%s", cb, cb == 1 ? "" : "s");
        fmt(sub3, sizeof sub3, "%s", cb ? "clicks before it starts" : "starts straight away");
        const bool pun = punchOn() && hasLoop && bars > 0;
        if (pun)
        {
            const uint32_t bar = session.loopFrames() / (uint32_t)bars;
            fmt(l4, sizeof l4, "Punch - bar %d to %d", (int)(punchIn / bar) + 1, (int)((punchOut + bar - 1) / bar));
            fmt(sub4, sizeof sub4, "only this part changes");
        }
        else { fmt(l4, sizeof l4, "Punch - off"); fmt(sub4, sizeof sub4, "%s", hasLoop && bars > 0 ? "record all of it" : "needs a loop and a take"); }
        pad(rx, 120, 184, 70, l1, sub1, !(both && set.layer), false);
        pad(rx + 196, 120, 184, 70, l2, sub2, both && set.layer, !both);
        pad(rx, 202, 184, 70, l3, sub3, cb > 0, false);
        pad(rx + 196, 202, 184, 70, l4, sub4, pun, !(hasLoop && hasPart));
    }
    // what you hear
    if (hearY > 0)
    {
        p.text(rx, hearY, "Hear while recording", F14B, c.text);
        p.textRight(rx + 380, hearY + 1, "Shift + a pad row toggles a track", F12, c.dim);
        int slot = 0;
        for (int i = 0; i < 6; i++)
        {
            if (!readyHearAvailable(i)) continue;
            const int bx = rx + (slot % 4) * 96, by = hearY + 24 + (slot / 4) * 34;
            const bool on = i == 5 ? set.click : ((rd.hear >> i) & 1);
            uint32_t fill = c.text;
            if (i < 4) fill = c.tD[i]; else if (i == 4) fill = c.tD[2];
            p.pill(bx, by, 88, 28, on ? fill : c.panel);
            char lb[16], fb[16];
            if (i < 4) { char tl2[16]; trackLabel(i, tl2, sizeof tl2); fmt(lb, sizeof lb, "%d %s", i + 1, tl2); } else if (i == 4) fmt(lb, sizeof lb, "Sequencer"); else fmt(lb, sizeof lb, "Click");
            p.textMid(bx, 88, by + 5, fitr(p, lb, F14B, 80, fb, sizeof fb), F14B, on ? c.bg : c.dim);
            if (rd.hearFocus && rd.hearIdx == i) { p.ring(bx - 2, by - 2, 92, 32, c.text); p.ring(bx - 1, by - 1, 90, 30, c.text); }
            slot++;
        }
        if (slot == 0) p.text(rx, hearY + 28, "Nothing else is playing yet.", F14, c.dim);
    }
    // the last lines
    char tail[100], tf[100];
    if (kept) fmt(tail, sizeof tail, "Done goes home.");
    else if (busy) fmt(tail, sizeof tail, "Hear: B5, then Left and Right and press the jog.");
    else fmt(tail, sizeof tail, "Press Rec to start. Back cancels and keeps %s armed.", name);
    p.text(rx, hearY ? (busy ? 262 : 362) : 362, fitr(p, tail, F14, 380, tf, sizeof tf), F14, c.text);

    if (kept)
    {
        const char* l[8] = { "Rec", "Undo", "Play", "", "", "", "", "Done" };
        p.buttons(l, 0);
    }
    else if (busy)
    {
        const char* l[8] = { "Stop", "Undo", "", "", "Hear", "", "", "Back" };
        p.buttons(l, (uint8_t)(1u | (rd.hearFocus ? 16u : 0)), -1, 128);
    }
    else
    {
        const char* l[8] = { "Rec", (hasLoop && hasPart) ? (set.layer ? "Layer" : "Replace") : "", "Count-in", "Punch", "Hear", "", "Input", "Back" };
        p.buttons(l, (uint8_t)(rd.hearFocus ? 16u : 0));
    }
}

//--------------------------------------------------------------------------------------------
// The loop region: where the loop starts and ends while playing and practising

void App::applyRegion()
{
    const uint32_t L = session.loopFrames();
    if (loopB > L || loopB <= loopA + 256) { loopA = loopB = 0; }
    if (session.mode() == FourTrackSession::Mode::Idle && loopB > loopA) hal.playerRegion(loopA, loopB); else hal.playerRegion(0, 0);
}

void App::loopEditOpen()
{
    if (session.loopFrames() == 0) { showPopup(Popup::Message, 2); return; }
    if (loopB <= loopA) { loopA = 0; loopB = session.loopFrames(); loopHandle = 0; }
    loopHandle = 0;
    open(Screen::LoopEdit);
}

void App::loopMove(int handle, int dir)
{
    const uint32_t L = session.loopFrames();
    const uint32_t step = sixteenth() > 0 ? sixteenth() : 2000;
    if (handle == 0)
    {
        const int64_t v = (int64_t)loopA + (int64_t)dir * step;
        loopA = (uint32_t)clampr((int)(v < 0 ? 0 : (v > (int64_t)L ? L : v)), 0, (int)L);
        if (loopA + 256 >= loopB) loopA = loopB > 256 ? loopB - 256 : 0;
    }
    else
    {
        const int64_t v = (int64_t)loopB + (int64_t)dir * step;
        loopB = (uint32_t)(v < 0 ? 0 : (v > (int64_t)L ? L : v));
        if (loopB < loopA + 256) loopB = loopA + 256 < L ? loopA + 256 : L;
    }
    applyRegion();
}

void App::loopEditKey(int k)
{
    const uint32_t L = session.loopFrames();
    switch (k)
    {
        case kB1: loopHandle = 0; loopMove(0, -1); break;
        case kB2: loopHandle = 0; loopMove(0, 1); break;
        case kB3: loopHandle = 1; loopMove(1, -1); break;
        case kB4: loopHandle = 1; loopMove(1, 1); break;
        case kB5: if (L > 0) { loopA = hal.playerPosition() % L; if (loopA + 256 >= loopB) loopB = L; applyRegion(); } break;   // start here
        case kB6: if (L > 0) { const uint32_t pos = hal.playerPosition() % L; if (pos > loopA + 256) loopB = pos; applyRegion(); } break;  // end here
        case kB7: loopA = 0; loopB = L; applyRegion(); break; // the whole loop
        case kB8: case kPattern: back(); return;
        case kLeft: loopMove(loopHandle, -1); break;
        case kRight: loopMove(loopHandle, 1); break;
        case kUp: loopHandle = 0; break;
        case kDown: loopHandle = 1; break;
        case kPlay: togglePlay(); break;
        case kStop: pressStop(); break;
        default: break;
    }
    refresh(true);
}

void App::loopEditJog(int delta) { loopMove(loopHandle, delta > 0 ? 1 : -1); refresh(true); }

void App::drawLoopEdit(Pen& p)
{
    const Palette& c = pal;
    const uint32_t L = session.loopFrames();
    const int bars = session.bars() > 0 ? session.bars() : 1;
    p.topBar(model, true, "Loop");
    const uint32_t sx = sixteenth() > 0 ? sixteenth() : 1;
    auto where = [&](uint32_t f, char* out, int size) { const uint32_t s = f / sx; fmt(out, size, "%u.%u.%u", (unsigned)(s / 16 + 1), (unsigned)((s % 16) / 4 + 1), (unsigned)(s % 4 + 1)); };
    char a[16], b[16], t[80], tf[80];
    where(loopA, a, sizeof a); where(loopB, b, sizeof b);
    const bool whole = loopA == 0 && loopB >= L;
    p.text(16, 48, "Loop region", F17B, c.text);
    if (whole) fmt(t, sizeof t, "The whole loop plays. Move a handle to practise a part of it.");
    else { const uint32_t span = (loopB - loopA) / sx; fmt(t, sizeof t, "%s to %s - %u steps of a 16th. Recording uses the whole loop.", a, b, (unsigned)span); }
    p.text(16, 72, fitr(p, t, F14, 768, tf, sizeof tf), F14, c.dim);
    // the timeline
    const int X0 = 26, W = 748, Y = 120;
    p.card(16, Y - 12, 768, 190, c.panel);
    p.round(X0, Y + 8, W, 26, mixColor(c.panel, c.text, 8), 10);
    for (int i = 0; i <= bars; i++)
    {
        const int bx = X0 + W * i / bars;
        p.rect(bx, Y + 8, 1, 26, c.text);
        if (i < bars) { char n[4]; fmt(n, sizeof n, "%d", i + 1); p.text(bx + 5, Y + 12, n, F14B, c.text); }
    }
    const int ax = L ? X0 + (int)((uint64_t)W * loopA / L) : X0, bx2 = L ? X0 + (int)((uint64_t)W * loopB / L) : X0 + W;
    const uint32_t tint = c.tD[session.selected()];
    p.g.alpha(60); p.round(ax, Y + 44, bx2 - ax, 90, tint, 12); p.g.alpha(255);
    {
        const Lane& wl = model.lane[session.selected()];
        if (wl.waveCount > 0)
        {
            uint8_t hh[120];
            for (int i = 0; i < wl.waveCount; i++) hh[i] = (uint8_t)(2 + (wl.wave[i] * 80) / 255);
            p.g.color(tint);
            p.g.bars(X0, Y + 89, W / wl.waveCount, W / wl.waveCount - 1 > 1 ? W / wl.waveCount - 1 : 1, hh, wl.waveCount);
        }
    }
    // the dimmed parts outside
    p.g.alpha(110); if (ax > X0) p.round(X0, Y + 44, ax - X0, 90, c.bg, 12); if (bx2 < X0 + W) p.round(bx2, Y + 44, X0 + W - bx2, 90, c.bg, 12); p.g.alpha(255);
    // handles
    for (int h = 0; h < 2; h++)
    {
        const int hx = h == 0 ? ax : bx2;
        p.rect(hx - 1, Y + 4, 3, 134, c.text);
        const int tw = 36;
        p.pill(h == 0 ? hx - 1 : hx - tw + 1, Y + 42 + 100, tw, 18, loopHandle == h ? c.text : c.sel);
        p.textMid(h == 0 ? hx - 1 : hx - tw + 1, tw, Y + 144, h == 0 ? "start" : "end", F12, loopHandle == h ? c.bg : c.text);
    }
    if (hal.playerPlaying() && L > 0)
    {
        const int px = X0 + (int)((uint64_t)W * (hal.playerPosition() % L) / L);
        p.rect(px, Y - 4, 2, 140, c.text);
    }
    char sa[40], sb[40];
    fmt(sa, sizeof sa, "Start %s", a); fmt(sb, sizeof sb, "End %s", b);
    p.text(26, Y + 170, sa, F14B, loopHandle == 0 ? c.text : c.dim);
    p.text(200, Y + 170, sb, F14B, loopHandle == 1 ? c.text : c.dim);
    char len[40];
    fmt(len, sizeof len, "%u steps", (unsigned)((loopB - loopA) / sx));
    p.textRight(774, Y + 171, len, F14, c.dim);
    p.text(16, 330, "Left and Right or the jog move the chosen handle by a 16th. Up picks the start, Down the end.", F14, c.dim);
    p.text(16, 352, "Start here and End here take the playhead's place. Recording always uses the whole loop.", F14, c.dim);
    const char* l[8] = { "Start <", "Start >", "End <", "End >", "Start here", "End here", "Whole loop", "Done" };
    p.buttons(l, (uint8_t)(1u << (loopHandle == 0 ? 0 : 2)));
}
} // namespace ft
