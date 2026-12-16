// The drum sequencer, second part: the voice page, the human page, MIDI pads, patterns and the chain, undo, and
// printing the drums to a track (design 7.3, 7.5 to 7.8; see SeqPages.cpp for the first part).
#include "App.h"
#include "Pen.h"
#include "dsp/Drums.h"
#include "seq/BeatLibrary.h"

namespace ft
{
namespace
{
using namespace seq;

const char* const kVoiceName[kVoices] = { "Shaker", "Tamb", "Open alt", "Open hat", "Conga", "Rim", "Hat alt", "Closed hat", "Clap", "Bell", "Snare alt", "Snare", "Tom 1", "Tom 2", "Kick alt", "Kick" };
const char* const kNoteName[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
const char* const kPartLong[kParts] = { "Intro", "Main", "Var", "Fill" };

inline int clampv(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

struct F
{
    const char* cap;
    char v[28];
    int w;
    int bar = -1;      // 0..100, or -1
    bool bi = false;   // a bar that starts in the middle (tune, pan)
    bool dim = false;
    bool ch = false;
};

void drawF(Pen& p, const Palette& pal, const F* f, int n, int y, int focus, int x0 = 14, int gap = 4, int h = 48)
{
    int x = x0;
    for (int i = 0; i < n; i++)
    {
        const bool on = i == focus;
        p.card(x, y, f[i].w, h, on ? pal.sel : pal.panel);
        if (on) p.rect(x, y, f[i].w, 2, pal.text);
        p.text(x + 10, y + 7, f[i].cap, F12, pal.dim);
        p.text(x + 10, y + 23, f[i].v, F17B, f[i].dim ? pal.dim : (f[i].ch ? pal.marker : pal.text));
        if (f[i].bar != -1000 && f[i].bar != -1)
        {
            const int w = f[i].w - 20;
            p.rect(x + 10, y + h - 7, w, 3, pal.track);
            if (f[i].bi)
            {
                const int cx = x + f[i].w / 2, o = w / 2 * f[i].bar / 100;
                p.rect(o < 0 ? cx + o : cx, y + h - 7, o < 0 ? -o : (o == 0 ? 2 : o), 3, f[i].ch ? pal.marker : pal.text);
                p.rect(cx, y + h - 10, 1, 9, pal.dim);
            }
            else if (f[i].bar > 0) p.rect(x + 10, y + h - 7, w * f[i].bar / 100, 3, f[i].ch ? pal.marker : pal.text);
        }
        x += f[i].w + gap;
    }
}

const char* fit(Pen& p, const char* s, int font, int maxW, char* out, int cap);

// The closing sentence: a bold line of what is happening, a dim line of what the next press does
void foot(Pen& p, const Palette& pal, const char* line1, const char* line2 = nullptr)
{
    char buf[160];
    p.text(16, 396, fit(p, line1, F14B, 768, buf, sizeof buf), F14B, pal.text);
    if (line2 != nullptr && line2[0] != 0)
    {
        char buf2[160];
        p.text(16, 418, fit(p, line2, F12, 768, buf2, sizeof buf2), F12, pal.dim);
    }
}

const char* fit(Pen& p, const char* s, int font, int maxW, char* out, int cap)
{
    int n = 0;
    while (s[n] && n < cap - 3) { out[n] = s[n]; n++; }
    out[n] = 0;
    if (p.width(out, font) <= maxW) return out;
    while (n > 0 && p.width(out, font) + p.width("..", font) > maxW) out[--n] = 0;
    out[n] = '.'; out[n + 1] = '.'; out[n + 2] = 0;
    return out;
}

void noteText(int note, char* out, int size)
{
    if (note < 0 || note > 127) { fmt(out, size, "-"); return; }
    fmt(out, size, "%d %s%d", note, kNoteName[note % 12], note / 12 - 2);
}
} // namespace

//--------------------------------------------------------------------------------------------
// Undo and the unsaved mark

void App::seqTouch()
{
    seq::Pattern* P = seqPat();
    if (P == nullptr) return;
    sq.dirty |= (uint16_t)(1u << sq.slot);
    const uint32_t now = hal.millis();
    if (now - sq.snapAt > 1200 || sq.snapAt == 0)
    {
        // one undo copy for a burst of changes
        seq::Pattern* u = hal.seqPattern(seq::kUndoSlot);
        if (u != nullptr)
        {
            const uint8_t* a = reinterpret_cast<const uint8_t*>(P);
            uint8_t* b = reinterpret_cast<uint8_t*>(u);
            for (uint32_t i = 0; i < sizeof(seq::Pattern); i++) b[i] = a[i];
        }
    }
    sq.snapAt = now;
}

void App::seqUndo()
{
    seq::Pattern* P = seqPat();
    seq::Pattern* u = hal.seqPattern(seq::kUndoSlot);
    if (P == nullptr || u == nullptr) return;
    // swap the two, so a second undo is a redo
    uint8_t* a = reinterpret_cast<uint8_t*>(P);
    uint8_t* b = reinterpret_cast<uint8_t*>(u);
    hal.seqLock();
    for (uint32_t i = 0; i < sizeof(seq::Pattern); i++) { const uint8_t t = a[i]; a[i] = b[i]; b[i] = t; }
    hal.seqUnlock();
    sq.snapAt = 0;
    seqSetHint("Undone. Shift + B2 again brings it back.");
}

//--------------------------------------------------------------------------------------------
// 7.3 Voice

void App::seqVoiceKey(int k)
{
    seq::Pattern* P = seqPat();
    if (P == nullptr) return;
    int idx = 0;
    const int cur = seqLaneVoice(sq.lane);
    for (int i = 0; i < kVoices; i++) if (kUiOrder[i] == cur) idx = i;
    if (k == kLeft) { sq.voiceCol = clampv(sq.voiceCol - 1, 0, 5); }
    else if (k == kRight) { sq.voiceCol = clampv(sq.voiceCol + 1, 0, 5); }
    else if (k == kUp) { sq.voiceRow = 0; }
    else if (k == kDown) { sq.voiceRow = 1; }
    else if (k == kB1 || k == kB2)
    {
        idx = (idx + (k == kB2 ? 1 : kVoices - 1)) % kVoices;
        seqFocusVoice(kUiOrder[idx]);
    }
    else if (k == kB3) sq.audition = !sq.audition;
    else if (k == kB7)
    {
        // the focused field goes back to the kit's own value
        seq::VoiceCfg& v = P->voice[cur];
        const seq::VoiceCfg d;
        hal.seqLock();
        if (sq.voiceRow == 0) { switch (sq.voiceCol) { case 0: v.kit = d.kit; break; case 1: v.tune = 0; break; case 2: v.decay = 0; break; case 3: v.tone = 0; break; case 4: v.level = 100; break; default: v.pan = 0; break; } }
        else { switch (sq.voiceCol) { case 0: v.length = 0; break; case 1: v.speed = 1; break; case 2: v.swing = 0; break; case 3: v.muted = 0; break; case 4: v.push = 0; break; default: v.loose = 6; break; } }
        hal.seqUnlock();
        seqTouch();
    }
    else if (k == kB8 || k == kPattern) { open(Screen::Seq); return; }
    refresh(true);
}

void App::seqVoiceJog(int delta)
{
    seq::Pattern* P = seqPat();
    if (P == nullptr) return;
    const int d = delta > 0 ? 1 : -1;
    const int cur = seqLaneVoice(sq.lane);
    seq::VoiceCfg& v = P->voice[cur];
    seqTouch();
    hal.seqLock();
    if (sq.voiceRow == 0)
    {
        switch (sq.voiceCol)
        {
            case 0: { int kit = v.kit == 255 ? -1 : v.kit; kit = clampv(kit + d, -1, DrumKit::kKits - 1); v.kit = kit < 0 ? 255 : (uint8_t)kit; break; }
            case 1: v.tune = (int8_t)clampv(v.tune + d, -24, 24); break;
            case 2: v.decay = (int8_t)clampv(v.decay + d * (shift ? 1 : 5), -100, 100); break;
            case 3: v.tone = (int8_t)clampv(v.tone + d * (shift ? 1 : 5), -100, 100); break;
            case 4: v.level = (uint8_t)clampv((int)v.level + d * (shift ? 1 : 5), 0, 200); break;
            default: v.pan = (int8_t)clampv(v.pan + d * (shift ? 1 : 5), -100, 100); break;
        }
    }
    else
    {
        switch (sq.voiceCol)
        {
            case 0: v.length = (uint8_t)clampv((int)v.length + d, 0, 64); break;
            case 1: v.speed = (uint8_t)clampv((int)v.speed + d, 0, 2); break;
            case 2: { int s = v.swing == 0 ? 49 : v.swing; s = clampv(s + d, 49, 75); v.swing = s < 50 ? 0 : (uint8_t)s; break; }
            case 3: v.muted = v.muted ? 0 : 1; break;
            case 4: v.push = (int8_t)clampv((int)v.push + d, -30, 30); break;
            default: v.loose = (uint8_t)clampv((int)v.loose + d, 0, 30); break;
        }
    }
    hal.seqUnlock();
    if (sq.audition) hal.synthDrum(cur, 100);
    refresh(true);
}

void App::drawSeqVoice(Pen& p)
{
    const Palette& c = pal;
    seq::Pattern* P = seqPat();
    if (P == nullptr) return;
    p.topBar(model, true, "Drums");
    const int cur = seqLaneVoice(sq.lane);
    int idx = 0;
    for (int i = 0; i < kVoices; i++) if (kUiOrder[i] == cur) idx = i;
    const seq::VoiceCfg& v = P->voice[cur];
    char t[96];
    fmt(t, sizeof t, "Voice - %s", kVoiceName[cur]);
    p.text(14, 36, t, F17B, c.text);
    fmt(t, sizeof t, "Kit %s - voice %d of 16 - Up/Down move between rows, Left/Right between fields, jog changes", DrumKit::kitName(v.kit == 255 ? P->kit : v.kit), idx + 1);
    char ft2[110];
    p.text(14, 58, fit(p, t, F12, 770, ft2, sizeof ft2), F12, c.dim);
    // the voice's own lane
    const int part = seqv.running ? seqv.part : sq.viewPart;
    const int n = 16, pitch100 = 60800 / n, cw = (pitch100 + 50) / 100 - 2;
    p.card(14, 96, 142, 30, c.sel);
    p.text(26, 102, kVoiceName[cur], F14B, c.text);
    p.card(160, 96, 608, 30, c.waveBg);
    for (int level = 1; level <= 3; level++)
    {
        p.g.alpha(level == 3 ? 255 : (level == 2 ? 153 : 90));
        for (int i = 0; i < n; i++)
        {
            const seq::Step& st = P->part[part].steps[cur][i];
            if ((int)st.strength() != level) continue;
            const int h = level == 1 ? 8 : (level == 2 ? 18 : 26);
            p.card(160 + (i * pitch100 + 50) / 100 + 1, 96 + 28 - h, cw, h, c.text);
        }
        p.g.alpha(255);
    }
    if (v.length > 0 && v.length < 16)
    {
        const int lx = 160 + (v.length * pitch100 + 50) / 100;
        p.g.alpha(140); p.rect(lx, 96, 768 - lx, 30, 0x000000); p.g.alpha(255);
        p.rect(lx, 96, 2, 30, c.marker);
    }
    p.text(14, 140, "SOUND", F12, c.dim);
    F a[6];
    static const char* const speedName[3] = { "1/2x", "1x", "2x" };
    a[0].cap = "Kit"; fmt(a[0].v, 28, "%s", v.kit == 255 ? "Pattern" : DrumKit::kitName(v.kit)); a[0].w = 120; a[0].ch = v.kit != 255;
    a[1].cap = "Tune"; fmt(a[1].v, 28, "%+d st", (int)v.tune); a[1].w = 120; a[1].bar = v.tune * 100 / 24; a[1].bi = true; a[1].ch = v.tune != 0;
    a[2].cap = "Decay"; fmt(a[2].v, 28, "%+d%%", (int)v.decay); a[2].w = 120; a[2].bar = v.decay; a[2].bi = true; a[2].ch = v.decay != 0;
    a[3].cap = "Tone"; fmt(a[3].v, 28, "%+d%%", (int)v.tone); a[3].w = 120; a[3].bar = v.tone; a[3].bi = true; a[3].ch = v.tone != 0;
    a[4].cap = "Level"; fmt(a[4].v, 28, "%d%%", (int)v.level); a[4].w = 126; a[4].bar = v.level / 2; a[4].ch = v.level != 100;
    a[5].cap = "Pan"; if (v.pan == 0) fmt(a[5].v, 28, "Centre"); else fmt(a[5].v, 28, "%s %d", v.pan < 0 ? "L" : "R", v.pan < 0 ? -v.pan : v.pan); a[5].w = 142; a[5].bar = v.pan; a[5].bi = true; a[5].ch = v.pan != 0;
    drawF(p, c, a, 6, 158, sq.voiceRow == 0 ? sq.voiceCol : -1);
    p.text(14, 216, "PATTERN AND TIMING", F12, c.dim);
    F b[6];
    b[0].cap = "Length"; if (v.length == 0) fmt(b[0].v, 28, "Pattern"); else fmt(b[0].v, 28, "%d steps", (int)v.length); b[0].w = 120; b[0].ch = v.length != 0;
    b[1].cap = "Speed"; fmt(b[1].v, 28, "%s", speedName[clampv(v.speed, 0, 2)]); b[1].w = 120; b[1].ch = v.speed != 1;
    b[2].cap = "Swing"; if (v.swing == 0) fmt(b[2].v, 28, "Pattern"); else fmt(b[2].v, 28, "%d%%", (int)v.swing); b[2].w = 120; b[2].dim = v.swing == 0; b[2].ch = v.swing != 0;
    b[3].cap = "Mute"; fmt(b[3].v, 28, "%s", v.muted ? "On" : "Off"); b[3].w = 120; b[3].ch = v.muted != 0; b[3].dim = !v.muted;
    b[4].cap = "Push or drag"; fmt(b[4].v, 28, "%+d ms", (int)v.push); b[4].w = 126; b[4].bar = v.push * 100 / 30; b[4].bi = true; b[4].ch = false;
    b[5].cap = "Looseness"; fmt(b[5].v, 28, "%d ms", (int)v.loose); b[5].w = 142; b[5].bar = v.loose * 100 / 30;
    drawF(p, c, b, 6, 234, sq.voiceRow == 1 ? sq.voiceCol : -1);
    p.text(14, 300, "A hat that is 12 steps long against a 16-step pattern lines up with the kick again every 3 bars.", F14, c.text);
    p.text(14, 322, "Changed from the kit's own value shows orange. Push or drag and Looseness scale with Human.", F14, c.dim);
    foot(p, c, "Jog changes the focused field; Shift + jog is finer.", "B7 puts it back to the kit value. Voice pads switch voice.");
    const char* l[8] = { "Prev voice", "Next voice", "Audition", "", "", "", "Reset", "Done" };
    p.buttons(l, (uint8_t)(sq.audition ? 4 : 0));
}

//--------------------------------------------------------------------------------------------
// 7.5 Human

namespace
{
struct Feel { int8_t push[6]; uint8_t loose[6]; };
// Kick, Snare, Closed hat, Open hat, Clap, Others
const Feel kFeels[4] = {
    { { 0, 6, -3, -2, 4, 0 }, { 2, 3, 4, 5, 3, 6 } },     // laid back
    { { -2, -4, -6, -5, -3, -2 }, { 2, 3, 3, 4, 3, 4 } },  // pushed
    { { 0, 0, 0, 0, 0, 0 }, { 1, 1, 1, 1, 1, 1 } },       // tight
    { { 0, 3, -2, -1, 2, 0 }, { 8, 10, 12, 12, 10, 12 } }  // loose
};
const char* const kFeelName[5] = { "Laid back", "Pushed", "Tight", "Loose", "Custom" };
const char* const kRowName[6] = { "Kick", "Snare", "Closed hat", "Open hat", "Clap", "Others" };
const uint8_t kRowVoice[5] = { Kick, Snare, Hat, Open, Clap };

bool voiceInRow(int voice, int row)
{
    if (row < 5) return voice == kRowVoice[row] || (row == 0 && voice == KickAlt) || (row == 1 && voice == SnareAlt) || (row == 2 && voice == HatAlt) || (row == 3 && voice == OpenAlt);
    for (int i = 0; i < 5; i++) if (voice == kRowVoice[i] || voice == (i == 0 ? KickAlt : i == 1 ? SnareAlt : i == 2 ? HatAlt : i == 3 ? OpenAlt : 255)) return false;
    return true;
}
} // namespace

void App::seqHumanKey(int k)
{
    seq::Pattern* P = seqPat();
    if (P == nullptr) return;
    if (k == kUp) sq.humanRow = clampv(sq.humanRow - 1, 0, 10);
    else if (k == kDown) sq.humanRow = clampv(sq.humanRow + 1, 0, 10);
    else if (k >= kB1 && k <= kB4)
    {
        const Feel& f = kFeels[k - kB1];
        seqTouch();
        hal.seqLock();
        for (int v = 0; v < kVoices; v++)
            for (int r = 0; r < 6; r++)
                if (voiceInRow(v, r)) { P->voice[v].push = f.push[r]; P->voice[v].loose = f.loose[r]; }
        hal.seqUnlock();
    }
    else if (k == kB7)
    {
        seqTouch();
        hal.seqLock();
        seq::Pattern fresh; fresh.clear();
        for (int v = 0; v < kVoices; v++) { P->voice[v].push = fresh.voice[v].push; P->voice[v].loose = fresh.voice[v].loose; }
        P->human = 30; P->velSpread = 12; P->swing = P->beat < kBeatCount ? (kBeats[P->beat].swing < 50 ? 50 : kBeats[P->beat].swing) : 50;
        hal.seqUnlock();
    }
    else if (k == kB8 || k == kPattern) { open(Screen::Seq); return; }
    refresh(true);
}

void App::seqHumanJog(int delta)
{
    seq::Pattern* P = seqPat();
    if (P == nullptr) return;
    const int d = delta > 0 ? 1 : -1;
    seqTouch();
    hal.seqLock();
    const int r = sq.humanRow;
    if (r == 0) P->human = (uint8_t)clampv((int)P->human + d * 5, 0, 100);
    else if (r == 1) P->velSpread = (uint8_t)clampv((int)P->velSpread + d * 2, 0, 40);
    else if (r == 2) P->swing = (uint8_t)clampv((int)P->swing + d, 50, 75);
    else if (r >= 3 && r <= 8)
    {
        const int row = r - 3;
        for (int v = 0; v < kVoices; v++)
            if (voiceInRow(v, row))
            {
                if (shift) P->voice[v].loose = (uint8_t)clampv((int)P->voice[v].loose + d, 0, 30);
                else P->voice[v].push = (int8_t)clampv((int)P->voice[v].push + d, -30, 30);
            }
    }
    else if (r == 9) { static const uint8_t ch[5] = { 0, 2, 4, 8, 16 }; int i = 0; for (int j = 0; j < 5; j++) if (ch[j] == P->fillEvery) i = j; P->fillEvery = ch[clampv(i + d, 0, 4)]; }
    else if (r == 10) { static const uint8_t ch[5] = { 0, 2, 4, 8, 16 }; int i = 0; for (int j = 0; j < 5; j++) if (ch[j] == P->varEvery) i = j; P->varEvery = ch[clampv(i + d, 0, 4)]; }
    hal.seqUnlock();
    refresh(true);
}

void App::drawSeqHuman(Pen& p)
{
    const Palette& c = pal;
    seq::Pattern* P = seqPat();
    if (P == nullptr) return;
    p.topBar(model, true, "Drums - Human");
    // the feel: whichever preset matches every voice
    int feel = 4;
    for (int fi = 0; fi < 4; fi++)
    {
        bool same = true;
        for (int v = 0; v < kVoices && same; v++)
            for (int r = 0; r < 6 && same; r++) if (voiceInRow(v, r) && (P->voice[v].push != kFeels[fi].push[r] || P->voice[v].loose != kFeels[fi].loose[r])) same = false;
        if (same) { feel = fi; break; }
    }
    char t[40], s2[140], f2[140];
    fmt(t, sizeof t, "Human %d", (int)P->human);
    p.text(16, 48, t, F17B, c.text);
    fmt(s2, sizeof s2, "%s feel. Every hit's level wanders by up to %d%%, and the timing moves with the amount.", kFeelName[feel], (int)P->velSpread);
    p.text(16, 70, fit(p, s2, F14, 768, f2, sizeof f2), F14, c.dim);
    // the amount: twenty pads, lit up to the value
    const int lit = ((int)P->human + 2) / 5;
    for (int i = 0; i < 20; i++) p.round(16 + i * 385 / 10, 100, 34, 36, i < lit ? c.text : c.panel, 10);
    if (sq.humanRow == 0) { p.ring(12, 96, 776, 44, c.text); p.ring(13, 97, 774, 42, c.text); }
    p.text(16, 142, "Tight", F12, c.dim);
    p.textRight(784, 142, "Loose", F12, c.dim);
    // each voice's lean
    p.text(140, 160, "Ahead", F12, c.dim);
    p.textMid(140, 380, 160, "On the grid", F12, c.dim);
    p.textRight(520, 160, "Behind", F12, c.dim);
    for (int r = 0; r < 6; r++)
    {
        const int y = 176 + r * 27;
        const bool sel = sq.humanRow == 3 + r;
        const int hue = r < 4 ? r : -1;
        p.card(16, y, 110, 26, hue >= 0 ? c.tL[hue] : c.panel);
        p.text(28, y + 4, kRowName[r], F14B, c.text);
        int off = 0, sp = 0;
        for (int v = 0; v < kVoices; v++) if (voiceInRow(v, r)) { off = P->voice[v].push; sp = P->voice[v].loose; break; }
        p.round(140, y + 10, 380, 6, mixColor(c.bg, c.text, 20), 3);
        p.rect(329, y + 4, 2, 18, c.dim);
        p.g.alpha(70); p.round(330 + (off - sp) * 6, y + 7, sp * 12 + 2, 12, hue >= 0 ? c.t[hue] : c.dim, 6); p.g.alpha(255);
        p.dot(330 + off * 6, y + 13, 8, hue >= 0 ? c.tD[hue] : c.text);
        char b[40];
        if (off == 0) fmt(b, sizeof b, "on the grid"); else fmt(b, sizeof b, "%d ms %s", off < 0 ? -off : off, off > 0 ? "late" : "early");
        p.text(536, y + 5, b, F14, c.text);
        if (sp) { fmt(b, sizeof b, "+-%d", sp); p.textRight(784, y + 6, b, F12, c.dim); }
        if (sel) { p.ring(12, y - 2, 776, 30, c.text); p.ring(13, y - 1, 774, 28, c.text); }
    }
    // level spread and swing
    {
        char b[24];
        const int y = 349;
        p.text(16, y, "Level spread", F14B, c.text);
        p.round(130, y + 6, 150, 6, mixColor(c.bg, c.text, 20), 3);
        p.round(130, y + 6, 150 * P->velSpread / 40 > 6 ? 150 * P->velSpread / 40 : 6, 6, c.text, 3);
        fmt(b, sizeof b, "+-%d%%", (int)P->velSpread);
        p.text(290, y, b, F14, c.text);
        p.text(380, y, "Swing", F14B, c.text);
        p.round(440, y + 6, 150, 6, mixColor(c.bg, c.text, 20), 3);
        p.round(440, y + 6, 150 * (P->swing - 50) / 25 > 6 ? 150 * (P->swing - 50) / 25 : 6, 6, c.text, 3);
        fmt(b, sizeof b, "%d%%", (int)P->swing);
        p.text(600, y, b, F14, c.text);
        if (sq.humanRow == 1) { p.ring(12, y - 4, 366, 28, c.text); p.ring(13, y - 3, 364, 26, c.text); }
        if (sq.humanRow == 2) { p.ring(376, y - 4, 280, 28, c.text); p.ring(377, y - 3, 278, 26, c.text); }
    }
    // fills and variations
    {
        static const uint8_t ch[5] = { 0, 2, 4, 8, 16 };
        static const char* const cn[5] = { "Off", "2", "4", "8", "16" };
        for (int row = 0; row < 2; row++)
        {
            const int y = 364 + row * 0;
            const int x0 = row == 0 ? 16 : 408;
            const uint8_t cur = row == 0 ? P->fillEvery : P->varEvery;
            p.text(x0, y + 3, row == 0 ? "Fill every" : "Var every", F14B, c.text);
            for (int i = 0; i < 5; i++)
            {
                const int x = x0 + 96 + i * 54;
                const bool on = ch[i] == cur;
                p.pill(x, y, 48, 24, on ? c.text : c.panel);
                p.textMid(x, 48, y + 3, cn[i], F14B, on ? c.bg : c.text);
            }
            if (sq.humanRow == 9 + row) { p.ring(x0 - 4, y - 4, 366, 32, c.text); p.ring(x0 - 3, y - 3, 364, 30, c.text); }
        }
    }
    {
        char hb[48];
        fmt(hb, sizeof hb, "Human %d, %s feel.", (int)P->human, kFeelName[feel]);
        foot(p, c, hb, "B1 to B4 are feel presets; B7 resets to the beat's own values.");
    }
    const char* lb[8] = { "Laid back", "Pushed", "Tight", "Loose", "", "", "Reset", "Done" };
    p.buttons(lb, (uint8_t)(feel < 4 ? (1u << feel) : 0));
}

//--------------------------------------------------------------------------------------------
// 7.6 MIDI pads

void App::seqMidiDefault()
{
    for (int i = 0; i < kVoices; i++) sq.midiNote[i] = (uint8_t)(36 + i);
    sq.midiMapEdited = false;
}

void App::midiNote(int pitch, int velocity, bool on)
{
    if (current == Screen::Seq || current == Screen::SeqStep || current == Screen::SeqVoice || current == Screen::SeqMidi || current == Screen::SeqHuman || current == Screen::SeqPat || current == Screen::SeqChain)
    {
        seqMidiNote(pitch, velocity, on);
        return;
    }
    if (pitch >= 36 && pitch < 36 + 48) pad(pitch - 36, on, velocity);
}

// A note from the controller: learn it, or play the voice, and write it when recording
void App::seqMidiNote(int pitch, int velocity, bool on)
{
    sq.midiLast = pitch;
    if (!on) return;
    seq::Pattern* P = seqPat();
    if (sq.midiLearn)
    {
        const int voice = sq.midiRow;
        for (int i = 0; i < kVoices; i++) if (sq.midiNote[i] == pitch) sq.midiNote[i] = 255; // a clash: the other voice loses it
        sq.midiNote[voice] = (uint8_t)pitch;
        sq.midiMapEdited = true;
        sq.midiRow = (voice + 1) % kVoices;
        refresh(true);
        return;
    }
    int idx = -1;
    for (int i = 0; i < kVoices; i++) if (sq.midiNote[i] == pitch) idx = i;
    if (idx < 0) { refresh(true); return; }
    const int voice = kUiOrder[idx];
    hal.synthDrum(voice, velocity > 0 ? velocity : 100);
    if (sq.midiRec && P != nullptr)
        seqv = hal.seqView();      // the position right now, not as of the last screen update
    if (sq.midiRec && P != nullptr && seqv.running)
    {
        // write it where it was played: the step, snapped by the quantise amount; what is left is kept as timing
        const int part = seqv.part;
        seq::PartData& d = P->part[part];
        if (d.bars > 0)
        {
            const float pos = (float)seqv.step + (float)seqv.phase / 256.0f;     // where in the step we are
            const float target = (float)((int)(pos + 0.5f));
            const float q = (float)sq.midiQuant / 100.0f;
            const float placed = pos + (target - pos) * q;
            int step = (int)(placed + 0.5f);
            float off = placed - (float)step;                                    // -0.5 to 0.5 of a step
            int bar = seqv.bar;
            if (step >= 16) { step = 0; bar = (bar + 1) % d.bars; }
            seq::Step& st = d.steps[voice][bar * 16 + step];
            seqTouch();
            hal.seqLock();
            st.setStrength(velocity >= 112 ? seq::Accent : (velocity < 50 ? seq::Ghost : seq::HitStep));
            st.micro = sq.midiKeep ? (int8_t)clampv((int)(off * 100.0f), -50, 50) : (int8_t)0;
            hal.seqUnlock();
        }
    }
    refresh(true);
}

void App::seqMidiKey(int k)
{
    if (k == kUp) sq.midiRow = (sq.midiRow + kVoices - 1) % kVoices;
    else if (k == kDown) sq.midiRow = (sq.midiRow + 1) % kVoices;
    else if (k == kB1) sq.midiLearn = !sq.midiLearn;
    else if (k == kB2) sq.midiRec = !sq.midiRec;
    else if (k == kB3) sq.midiQuant = sq.midiQuant >= 100 ? 0 : sq.midiQuant + 25;
    else if (k == kB4) { int ch = hal.deviceValue(Dev::MidiInChannel); ch = ch >= 16 ? 0 : ch + 1; hal.setDeviceValue(Dev::MidiInChannel, ch); }
    else if (k == kB5) seqMidiDefault();
    else if (k == kB6)
    {
        uint8_t buf[20] = { 'M', 'A', 'P', '1' };
        for (int i = 0; i < kVoices; i++) buf[4 + i] = sq.midiNote[i];
        hal.fileRemove("Drums/c16.map");
        if (hal.fileWrite("Drums/c16.map", buf, 20, false)) { sq.midiMapEdited = false; seqSetHint("Map saved."); } else showPopup(Popup::SdMissing);
    }
    else if (k == kB7)
    {
        uint8_t buf[20] = {};
        if (hal.fileRead("Drums/c16.map", 0, buf, 20) == 20 && buf[0] == 'M' && buf[3] == '1') { for (int i = 0; i < kVoices; i++) sq.midiNote[i] = buf[4 + i]; sq.midiMapEdited = false; seqSetHint("Map loaded."); }
        else seqSetHint("No saved map on the card.");
    }
    else if (k == kB8 || k == kPattern) { sq.midiLearn = false; open(Screen::Seq); return; }
    refresh(true);
}

void App::seqMidiJog(int delta)
{
    sq.midiRow = (sq.midiRow + (delta > 0 ? 1 : kVoices - 1)) % kVoices;
    refresh(true);
}

void App::drawSeqMidi(Pen& p)
{
    const Palette& c = pal;
    p.topBar(model, true, "Drums");
    p.text(14, 36, "MIDI pads", F17B, c.text);
    char t[96], nn[20];
    noteText(sq.midiLast, nn, sizeof nn);
    fmt(t, sizeof t, "Last note %s", sq.midiLast >= 0 ? nn : "-");
    p.text(14, 58, t, F12, c.dim);
    static const char* const inName[4] = { "Off", "USB", "TRS MIDI", "USB and TRS" };
    F f[5];
    f[0].cap = "Input"; fmt(f[0].v, 28, "%s", inName[clampv(hal.deviceValue(Dev::MidiIn), 0, 3)]); f[0].w = 280;
    const int ch = hal.deviceValue(Dev::MidiInChannel);
    f[1].cap = "Channel"; if (ch == 0) fmt(f[1].v, 28, "All"); else fmt(f[1].v, 28, "%d", ch); f[1].w = 280;
    f[2].cap = "Record from pads"; fmt(f[2].v, 28, "%s", sq.midiRec ? "On" : "Off"); f[2].w = 280; f[2].dim = !sq.midiRec;
    f[3].cap = "Quantise"; fmt(f[3].v, 28, "%d%%", sq.midiQuant); f[3].w = 280; f[3].bar = sq.midiQuant;
    f[4].cap = "Keep my timing"; fmt(f[4].v, 28, "%s", sq.midiKeep ? "As micro-timing" : "Off"); f[4].w = 280;
    for (int i = 0; i < 5; i++) drawF(p, c, &f[i], 1, 84 + i * 52, -1, 14);
    char hd[40];
    fmt(hd, sizeof hd, "MAP - %s", sq.midiMapEdited ? "edited" : "C16 default");
    p.text(310, 40, hd, F12, sq.midiMapEdited ? c.marker : c.dim);
    for (int i = 0; i < kVoices; i++)
    {
        const int x = 310 + (i / 8) * 240, y = 60 + (i % 8) * 34;
        const bool sel = i == sq.midiRow;
        if (sel) p.card(x, y, 236, 30, c.sel);
        p.text(x + 10, y + 6, kVoiceName[kUiOrder[i]], sel ? F14B : F14, c.text);
        char s[32];
        if (sel && sq.midiLearn) p.textRight(x + 228, y + 7, "hit a pad", F12, c.marker);
        else if (sq.midiNote[i] == 255) p.textRight(x + 228, y + 7, "no pad", F12, c.dim);
        else { noteText(sq.midiNote[i], nn, sizeof nn); fmt(s, sizeof s, "pad %d - %s", sq.midiNote[i] >= 36 && sq.midiNote[i] < 52 ? sq.midiNote[i] - 35 : 0, nn); p.textRight(x + 228, y + 7, s, F12, c.dim); }
    }
    if (sq.midiLearn)
    {
        p.card(310, 336, 476, 50, c.panel);
        p.dot(329, 360, 5, c.marker);
        char w[60];
        fmt(w, sizeof w, "Waiting for a pad for %s", kVoiceName[kUiOrder[sq.midiRow]]);
        p.text(344, 344, w, F14B, c.text);
        p.text(344, 362, "Any note on the chosen channel. B1 stops learning.", F12, c.dim);
    }
    if (sq.midiLearn) foot(p, c, "Learning: the next pad hit becomes this voice.", "It then moves on to the next voice. B1 stops learning.");
    else foot(p, c, "Choose a voice with Up/Down, then B1 Learn and hit the pad.", "Unmapped voices still play from the device pads.");
    const char* l[8] = { "Learn", "Record", "Quantise", "Channel", "C16 default", "Save map", "Load map", "Done" };
    p.buttons(l, (uint8_t)((sq.midiLearn ? 1 : 0) | (sq.midiRec ? 2 : 0)));
}

//--------------------------------------------------------------------------------------------
// 7.7 Patterns, save, load and chain

void App::seqScanCards()
{
    sq.cardCount = hal.fileList("Drums/Patterns", sq.cards, 16);
    // show the names without the extension
    for (int i = 0; i < sq.cardCount; i++)
    {
        int n = 0; while (sq.cards[i][n]) n++;
        if (n > 4 && sq.cards[i][n - 4] == '.') sq.cards[i][n - 4] = 0;
    }
}

bool App::seqSaveSlot(int slot, const char* name)
{
    seq::Pattern* P = hal.seqPattern(slot);
    if (P == nullptr || !hal.sdPresent()) return false;
    char path[64];
    fmt(path, sizeof path, "Drums/Patterns/%s.pat", name);
    uint8_t head[8] = { 'D', 'P', 'T', '1', 0, 0, 0, 0 };
    const uint32_t size = (uint32_t)sizeof(seq::Pattern);
    head[4] = (uint8_t)size; head[5] = (uint8_t)(size >> 8); head[6] = (uint8_t)(size >> 16); head[7] = (uint8_t)(size >> 24);
    hal.fileRemove(path);
    if (!hal.fileWrite(path, head, 8, false)) return false;
    if (!hal.fileWrite(path, P, size, true)) return false;
    sq.dirty &= (uint16_t)~(1u << slot);
    return true;
}

bool App::seqLoadFile(int slot, const char* name)
{
    seq::Pattern* P = hal.seqPattern(slot);
    seq::Pattern* u = hal.seqPattern(seq::kPreviewSlot);
    if (P == nullptr || u == nullptr) return false;
    char path[64];
    fmt(path, sizeof path, "Drums/Patterns/%s.pat", name);
    uint8_t head[8] = {};
    if (hal.fileRead(path, 0, head, 8) != 8 || head[0] != 'D' || head[1] != 'P' || head[2] != 'T' || head[3] != '1') return false;
    const uint32_t size = head[4] | (head[5] << 8) | (head[6] << 16) | ((uint32_t)head[7] << 24);
    if (size != sizeof(seq::Pattern)) return false;
    // read it in the preview slot, which is not playing, then swap it in under the audio lock
    if (hal.fileRead(path, 8, u, size) != size) return false;
    const uint8_t* a = reinterpret_cast<const uint8_t*>(u);
    uint8_t* b = reinterpret_cast<uint8_t*>(P);
    hal.seqLock();
    for (uint32_t i = 0; i < size; i++) b[i] = a[i];
    hal.seqUnlock();
    sq.dirty &= (uint16_t)~(1u << slot);
    return true;
}

void App::seqPatKey(int k)
{
    if (k == kLeft) { sq.slotFocus = clampv(sq.slotFocus - 1, 0, seq::kUserSlots - 1); sq.cardFocus = -1; }
    else if (k == kRight) { sq.slotFocus = clampv(sq.slotFocus + 1, 0, seq::kUserSlots - 1); sq.cardFocus = -1; }
    else if (k == kDown) { if (sq.cardFocus < 0 && sq.cardCount > 0) sq.cardFocus = 0; else sq.cardFocus = clampv(sq.cardFocus + 1, 0, sq.cardCount - 1); }
    else if (k == kUp) { if (sq.cardFocus > 0) sq.cardFocus--; else sq.cardFocus = -1; }
    else if (k == kJogPress)
    {
        // the slot that plays: the change lands on the next bar
        sq.slot = sq.slotFocus;
        hal.seqSelect(sq.slot);
        seqSyncBar();
    }
    else if (k == kB1)
    {
        seq::Pattern* P = hal.seqPattern(sq.slotFocus);
        if (P != nullptr)
        {
            char nm[24];
            if (P->name[0]) fmt(nm, sizeof nm, "%s", P->name); else fmt(nm, sizeof nm, "Pattern %d", sq.slotFocus + 1);
            if (seqSaveSlot(sq.slotFocus, nm)) { seqSetHint("Saved to the card."); seqScanCards(); } else showPopup(Popup::SdMissing);
        }
    }
    else if (k == kB2)
    {
        seq::Pattern* P = hal.seqPattern(sq.slotFocus);
        if (P != nullptr) { seqNameFor = 2; fmt(nameEdit, sizeof nameEdit, "%s", P->name[0] ? P->name : "PATTERN"); nameCursor = 0; nameChar = 0; open(Screen::NameEntry); return; }
    }
    else if (k == kB3)
    {
        if (sq.cardFocus >= 0 && sq.cardFocus < sq.cardCount)
        {
            if (seqLoadFile(sq.slotFocus, sq.cards[sq.cardFocus])) seqSetHint("Loaded into the slot."); else seqSetHint("That file could not be loaded.");
        }
        else seqSetHint("Press Down to choose a file on the card, then Load.");
    }
    else if (k == kB4)
    {
        // copy the slot into the first empty one
        seq::Pattern* src = hal.seqPattern(sq.slotFocus);
        for (int i = 0; i < seq::kUserSlots && src != nullptr; i++)
        {
            seq::Pattern* dst = hal.seqPattern(i);
            bool empty = dst->name[0] == 0 && dst->part[Main].bars <= 1;
            for (int v = 0; v < kVoices && empty; v++) for (int s = 0; s < 16 && empty; s++) if (dst->part[Main].steps[v][s].strength() != seq::Rest) empty = false;
            if (i != sq.slotFocus && empty)
            {
                const uint8_t* a = reinterpret_cast<const uint8_t*>(src);
                uint8_t* b = reinterpret_cast<uint8_t*>(dst);
                hal.seqLock();
                for (uint32_t j = 0; j < sizeof(seq::Pattern); j++) b[j] = a[j];
                hal.seqUnlock();
                sq.dirty |= (uint16_t)(1u << i);
                sq.slotFocus = i;
                break;
            }
        }
    }
    else if (k == kB5)
    {
        seq::Pattern* P = hal.seqPattern(sq.slotFocus);
        if (P != nullptr) { hal.seqLock(); P->clear(); hal.seqUnlock(); sq.dirty &= (uint16_t)~(1u << sq.slotFocus); }
    }
    else if (k == kB6) { sq.chainFocus = 0; open(Screen::SeqChain); return; }
    else if (k == kB8 || k == kPattern) { open(Screen::Seq); return; }
    refresh(true);
}

void App::seqPatJog(int delta)
{
    if (sq.cardFocus >= 0) sq.cardFocus = clampv(sq.cardFocus + (delta > 0 ? 1 : -1), 0, sq.cardCount > 0 ? sq.cardCount - 1 : 0);
    else sq.slotFocus = clampv(sq.slotFocus + (delta > 0 ? 1 : -1), 0, seq::kUserSlots - 1);
    refresh(true);
}

void App::drawSeqPat(Pen& p)
{
    const Palette& c = pal;
    p.topBar(model, true, "Drums");
    p.text(14, 36, "Patterns", F17B, c.text);
    char t[100];
    const char* const kSlotName[8] = { "A", "B", "C", "D", "E", "F", "G", "H" };
    fmt(t, sizeof t, "IN MEMORY - 8 slots - %s is playing%s", kSlotName[sq.slot & 7], sq.dirty ? " - unsaved edits" : "");
    p.text(14, 58, t, F12, c.dim);
    for (int i = 0; i < seq::kUserSlots; i++)
    {
        const int x = 14 + i * 97;
        seq::Pattern* P = hal.seqPattern(i);
        const bool play = i == sq.slot, foc = i == sq.slotFocus && sq.cardFocus < 0;
        p.card(x, 78, 92, 64, play ? c.sel : c.panel);
        if (play) p.rect(x, 78, 92, 2, c.text);
        if (foc) { p.ring(x, 78, 92, 64, c.text); p.ring(x + 1, 79, 90, 62, c.text); }
        const char* l = kSlotName[i & 7];
        const bool used = P != nullptr && (P->name[0] != 0 || P->part[Main].bars > 1);
        p.text(x + 10, 84, l, F17B, used ? c.text : c.dim);
        if ((sq.dirty >> i) & 1) p.rect(x + 76, 90, 6, 6, c.marker);
        char nm[40];
        p.text(x + 3, 106, used ? fit(p, P->name[0] ? P->name : "Pattern", F12, 86, nm, sizeof nm) : "Empty", F12, used ? c.text : c.dim);
        if (used) { char b[16]; fmt(b, sizeof b, "%d bar%s", P->part[Main].bars, P->part[Main].bars == 1 ? "" : "s"); p.text(x + 10, 122, b, F12, c.dim); }
    }
    p.text(14, 158, "ON SD CARD - Drums/Patterns", F12, c.dim);
    if (sq.cardCount == 0) p.text(24, 184, "No patterns saved yet. B1 saves the focused slot.", F14, c.dim);
    for (int i = 0; i < sq.cardCount && i < 6; i++)
    {
        const int y = 178 + i * 34;
        const bool sel = i == sq.cardFocus;
        if (sel) p.card(14, y, 772, 30, c.sel);
        p.text(24, y + 6, sq.cards[i], sel ? F14B : F14, c.text);
    }
    foot(p, c, "Left/Right and jog choose a slot.", "Jog press plays it from the next bar; Down moves into the card list.");
    const char* l[8] = { "Save", "Save as", "Load", "Copy", "Clear", "Chain", "", "Done" };
    p.buttons(l);
}

// The chain: boxes in a row, one per entry (slot and part)
void App::seqChainKey(int k)
{
    if (k == kLeft) sq.chainFocus = clampv(sq.chainFocus - 1, 0, sq.chainLen > 0 ? sq.chainLen - 1 : 0);
    else if (k == kRight) sq.chainFocus = clampv(sq.chainFocus + 1, 0, sq.chainLen > 0 ? sq.chainLen - 1 : 0);
    else if (k == kB1)
    {
        if (sq.chainLen < 16)
        {
            const int at = sq.chainLen == 0 ? 0 : sq.chainFocus + 1;
            for (int i = sq.chainLen; i > at; i--) { sq.chain[i][0] = sq.chain[i - 1][0]; sq.chain[i][1] = sq.chain[i - 1][1]; }
            sq.chain[at][0] = (uint8_t)sq.slot; sq.chain[at][1] = (uint8_t)Main;
            sq.chainLen++;
            sq.chainFocus = at;
        }
    }
    else if (k == kB2)
    {
        if (sq.chainLen > 0)
        {
            for (int i = sq.chainFocus; i < sq.chainLen - 1; i++) { sq.chain[i][0] = sq.chain[i + 1][0]; sq.chain[i][1] = sq.chain[i + 1][1]; }
            sq.chainLen--;
            sq.chainFocus = clampv(sq.chainFocus, 0, sq.chainLen > 0 ? sq.chainLen - 1 : 0);
        }
    }
    else if (k == kB3) { if (sq.chainLen > 0) sq.chain[sq.chainFocus][1] = (uint8_t)((sq.chain[sq.chainFocus][1] + 1) % seq::kParts); }
    else if (k == kB4) sq.chainRepeat = !sq.chainRepeat;
    else if (k == kB7) { sq.chainLen = 0; sq.chainFocus = 0; }
    else if (k == kB8 || k == kPattern) { open(Screen::SeqPat); return; }
    refresh(true);
}

void App::seqChainJog(int delta)
{
    if (sq.chainLen == 0) return;
    const int d = delta > 0 ? 1 : -1;
    sq.chain[sq.chainFocus][0] = (uint8_t)clampv((int)sq.chain[sq.chainFocus][0] + d, 0, seq::kUserSlots - 1);
    refresh(true);
}

void App::drawSeqChain(Pen& p)
{
    const Palette& c = pal;
    p.topBar(model, true, "Drums");
    p.text(14, 36, "Chain", F17B, c.text);
    char t[100];
    fmt(t, sizeof t, "Plays left to right - %d entr%s%s", sq.chainLen, sq.chainLen == 1 ? "y" : "ies", sq.chainLen ? "" : " - B1 adds the first");
    p.text(14, 58, t, F12, c.dim);
    int x = 14;
    for (int i = 0; i < sq.chainLen; i++)
    {
        seq::Pattern* P = hal.seqPattern(sq.chain[i][0]);
        const int part = sq.chain[i][1];
        const int bars = P != nullptr && P->part[part].bars > 0 ? P->part[part].bars : 1;
        const int w = bars > 1 ? 180 : 88;
        const bool play = seqv.running && sq.chainLen > 0 && sq.chainPos == i;
        p.card(x, 182, w, 72, play ? c.sel : c.panel);
        if (play) p.rect(x, 182, w, 2, c.text);
        if (i == sq.chainFocus) { p.ring(x, 182, w, 72, c.text); p.ring(x + 1, 183, w - 2, 70, c.text); }
        static const char* const kSlotNm[8] = { "A", "B", "C", "D", "E", "F", "G", "H" };
        const char* l = kSlotNm[sq.chain[i][0] & 7];
        p.text(x + 10, 190, l, F17B, c.text);
        char b[32]; fmt(b, sizeof b, "%s%s", kPartLong[part], bars > 1 ? " - 2+ bars" : "");
        p.text(x + 10, 214, b, F12, part == Fill ? c.marker : c.text);
        x += w + 6;
        if (x > 700) break;
    }
    if (sq.chainLen < 16 && x < 700) { p.ring(x, 182, 88, 72, c.frame); p.textMid(x, 88, 207, "+", F17B, c.dim); }
    char ch[24]; fmt(ch, sizeof ch, "%d entries", sq.chainLen);
    F f[2];
    f[0].cap = "Chain length"; fmt(f[0].v, 28, "%s", ch); f[0].w = 150;
    f[1].cap = "At the end"; fmt(f[1].v, 28, "%s", sq.chainRepeat ? "Repeat" : "Stop"); f[1].w = 150;
    drawF(p, c, f, 2, 276, -1);
    p.text(14, 340, "The chain keeps its own count: the drums stay on the bar grid of the loop.", F14, c.text);
    foot(p, c, "Left/Right choose a box; jog changes its slot.", "B3 sets its part (Intro, Main, Var, Fill). B4 sets what happens at the end. Then Print records this to a track.");
    const char* l[8] = { "Insert", "Delete", "Part", "At end", "", "", "Clear", "Done" };
    p.buttons(l);
}

// A bar of the drums has started: if a chain is set, queue what plays in the bar after it
void App::seqChainBar()
{
    if (sq.chainLen == 0 || !seqv.running) return;
    auto bars = [&](int pos) {
        seq::Pattern* P = hal.seqPattern(sq.chain[pos][0]);
        const int b = P != nullptr ? P->part[sq.chain[pos][1]].bars : 0;
        return b > 0 ? b : 1;
    };
    // the bar now playing is (chainPos, chainBarIn); the next one follows it
    int pos = sq.chainPos, in = sq.chainBarIn + 1;
    if (in >= bars(pos)) { in = 0; pos++; if (pos >= sq.chainLen) { if (sq.chainRepeat) pos = 0; else { hal.seqStop(); return; } } }
    sq.chainPos = pos; sq.chainBarIn = in;
    // look one bar ahead: queue the entry that starts after this bar
    int npos = pos, nin = in + 1;
    if (nin >= bars(npos)) { nin = 0; npos++; if (npos >= sq.chainLen) { if (sq.chainRepeat) npos = 0; else return; } }
    if (nin == 0)
    {
        hal.seqSelect(sq.chain[npos][0]);
        hal.seqQueuePart(sq.chain[npos][1]);
    }
}

//--------------------------------------------------------------------------------------------
// 7.8 Print to a track

namespace
{
const int kPrintBars[5] = { 0, 1, 2, 4, 8 }; // 0: as long as the Loop
}

void App::seqPrintKey(int k)
{
    if (k >= kB1 && k <= kB4) sq.printTrack = k - kB1;
    else if (k == kUp) sq.printTrack = clampv(sq.printTrack - 1, 0, 3);
    else if (k == kDown) sq.printTrack = clampv(sq.printTrack + 1, 0, 3);
    else if (k == kB5) sq.printBars = (sq.printBars + 1) % 5;
    else if (k == kB6) sq.printMode = sq.printMode ? 0 : 1;
    else if (k == kB7 || k == kPattern) { open(Screen::Seq); return; }
    else if (k == kB8) { seqPrintGo(); return; }
    refresh(true);
}

void App::seqPrintJog(int delta)
{
    sq.printTrack = clampv(sq.printTrack + (delta > 0 ? 1 : -1), 0, 3);
    refresh(true);
}

void App::drawSeqPrint(Pen& p)
{
    const Palette& c = pal;
    seq::Pattern* P = seqPat();
    p.topBar(model, true, "Drums");
    p.text(14, 36, "Print drums to a track", F17B, c.text);
    char t[140], ft2[140];
    fmt(t, sizeof t, "%s - recorded as audio on the normal Rec path", P != nullptr && P->name[0] ? P->name : "Pattern");
    p.text(14, 58, fit(p, t, F12, 772, ft2, sizeof ft2), F12, c.dim);
    for (int i = 0; i < 4; i++)
    {
        const int y = 84 + i * 54;
        const bool sel = i == sq.printTrack;
        p.card(14, y, 380, 50, sel ? c.sel : c.panel);
        if (sel) p.rect(14, y, 380, 2, c.text);
        char n[4]; fmt(n, sizeof n, "%d", i + 1);
        p.text(26, y + 7, n, F17B, c.t[i]);
        p.text(46, y + 7, model.lane[i].name, F17B, c.text);
        char s[48];
        if (session.hasPart(i)) fmt(s, sizeof s, "Has audio - %d bar%s", session.bars(), session.bars() == 1 ? "" : "s"); else fmt(s, sizeof s, "Empty");
        p.text(46, y + 28, s, F12, c.dim);
    }
    const bool has = session.hasPart(sq.printTrack);
    F f[4];
    if (kPrintBars[sq.printBars] == 0) fmt(f[0].v, 28, "%s", session.loopFrames() > 0 ? "Same as the Loop" : "Pattern length"); else fmt(f[0].v, 28, "%d bar%s", kPrintBars[sq.printBars], kPrintBars[sq.printBars] == 1 ? "" : "s");
    f[0].cap = "Bars"; f[0].w = 376;
    f[1].cap = "Mode"; fmt(f[1].v, 28, "%s", has ? (sq.printMode ? "Layer" : "Replace") : "New take - track is empty"); f[1].w = 376; f[1].dim = !has;
    f[2].cap = "Starts"; fmt(f[2].v, 28, "%s", session.loopFrames() > 0 ? "Next loop start" : "After the count-in"); f[2].w = 376;
    f[3].cap = "After printing"; fmt(f[3].v, 28, "Stop the drums"); f[3].w = 376;
    for (int i = 0; i < 4; i++) drawF(p, c, &f[i], 1, 84 + i * 52, -1, 410);
    if (has) foot(p, c, "The chosen track has audio.", "Mode offers Replace or Layer; Layer mixes the drums into the take.");
    else foot(p, c, "Prints whatever the sequencer is set to play now, from the pad bus.", "Want a variation first? Set Var every (Humanise) or build a Chain. B6 Mode, B7 Cancel, B8 Print.");
    const char* l[8] = { "Track 1", "Track 2", "Track 3", "Track 4", "Bars", "Mode", "Cancel", "Print" };
    p.buttons(l, (uint8_t)(1u << sq.printTrack));
}

bool App::seqPatternUsed()
{
    seq::Pattern* P = seqPat();
    if (P == nullptr) return false;
    if (P->beat != 255) return true;
    for (int v = 0; v < seq::kVoices; v++) for (int k = 0; k < seq::kMaxSteps; k++) if (P->part[Main].steps[v][k].strength() != seq::Rest) return true;
    return false;
}

void App::seqPrintGo()
{
    seq::Pattern* P = seqPat();
    if (P == nullptr) return;
    if (session.mode() != FourTrackSession::Mode::Idle) { showPopup(Popup::Message, 8); return; }
    const int t = sq.printTrack;
    const bool hasLoop = session.loopFrames() > 0;
    if (!hasLoop)
    {
        // a first take: tempo and bars are set from the beat, so it stops by itself after the pattern
        if (set.tempoTenths == 0) set.tempoTenths = (uint16_t)clampv((int)P->bpm * 10, 600, 2400);
        const int want = kPrintBars[sq.printBars] ? kPrintBars[sq.printBars] : (P->part[Main].bars > 0 ? P->part[Main].bars : 1);
        set.bars = (uint8_t)want;
    }
    session.selectTrack(t);
    trackSource[t] = Source::Pads;
    applySource(Source::Pads);
    if (set.roleFlow) { trackRole[t] = TrackRole::Audio; roleChosen[t] = true; }
    sq.printPending = true;
    sq.printStarted = false;
    hal.seqStop();
    open(Screen::Main);
    readyGo = true;   // the print has its own page: no ready screen
    pressRecord();
    readyGo = false;
    if (session.mode() == FourTrackSession::Mode::Idle && !countingIn) sq.printPending = false; // it could not start (a question is open)
}

// While printing: start the drums with the take, and stop them when it ends
void App::seqPrintPoll()
{
    if (!sq.printPending) return;
    const FourTrackSession::Mode m = session.mode();
    const bool rec = m == FourTrackSession::Mode::RecordingFirst || m == FourTrackSession::Mode::RecordingPart;
    if (rec && !sq.printStarted)
    {
        sq.printStarted = true;
        seqSyncBar();
        uint32_t delay = 0;
        if (m == FourTrackSession::Mode::RecordingPart && session.loopFrames() > 0)
        {
            const uint32_t pos = hal.playerPosition(), loop = session.loopFrames();
            delay = pos > loop / 2 ? loop - pos : 0; // a pre-roll starts the take a little before the loop does
        }
        sq.viewPart = Main;
        hal.seqStart(delay, Main);
        seqv = hal.seqView();
    }
    else if (sq.printStarted && !rec && m == FourTrackSession::Mode::Idle)
    {
        sq.printPending = false;
        sq.printStarted = false;
        hal.seqStop();
        seqSetHint("Printed. The drums are stopped; the take is on the track.");
    }
}
} // namespace ft
