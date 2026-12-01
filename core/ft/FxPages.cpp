// FX1: reverb and delay sends (C6). FX2: the live filter (C7).
#include "App.h"
#include "Roles.h"
#include "Pen.h"
#include "MiniFmt.h"

namespace ft
{
namespace
{
int clampv(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
} // namespace

void App::fxPush()
{
    SendFxCfg& c = hal.bank().fx.cfg;
    const uint32_t rate = hal.sampleRate() ? hal.sampleRate() : 44100;
    uint32_t beat;
    if (session.loopFrames() > 0 && session.bars() > 0) beat = session.loopFrames() / ((uint32_t)session.bars() * 4);
    else beat = (uint32_t)((uint64_t)rate * 600 / (set.tempoTenths > 0 ? set.tempoTenths : 1200));
    const uint32_t f = (uint32_t)((float)beat * delayDivBeats(c.delayDiv));
    c.delayFrames = f < 1 ? 1 : (f >= (uint32_t)kDelayMax ? (uint32_t)kDelayMax - 1 : f);
}

//--------------------------------------------------------------------------------------------
// C6 Reverb and delay sends

void App::fxKey(int k)
{
    SendFxCfg& c = hal.bank().fx.cfg;
    const int settings = fxBlock == 0 ? 3 : 4;
    switch (k)
    {
        case kB1:
            // a first press picks the effect, a second one switches it on or off
            if (fxBlock != 0) { fxBlock = 0; fxRow = 0; }
            else { c.reverbOn = !c.reverbOn; if (c.reverbOn) hal.bank().fx.init(hal.fxMemory()); }
            break;
        case kB2:
            if (fxBlock != 1) { fxBlock = 1; fxRow = 0; }
            else { c.delayOn = !c.delayOn; if (c.delayOn) hal.bank().fx.init(hal.fxMemory()); }
            break;
        case kB3: open(Screen::Filter); return;
        case kB4: mRow = 0; open(Screen::Master); return;
        case kB7:
        {
            // put the chosen effect's settings and its sends back
            SendFxCfg d;
            if (fxBlock == 0) { c.reverbSize = d.reverbSize; c.reverbDamp = d.reverbDamp; c.reverbReturn = d.reverbReturn; for (int t = 0; t < 4; t++) hal.bank().cfg[t].sendReverb = 0; }
            else { c.delayDiv = d.delayDiv; c.delayFeedback = d.delayFeedback; c.delayTone = d.delayTone; c.delayReturn = d.delayReturn; for (int t = 0; t < 4; t++) hal.bank().cfg[t].sendDelay = 0; }
            break;
        }
        case kLeft: fxBlock = 0; fxRow = clampv(fxRow, 0, 3 + 3); break;
        case kRight: fxBlock = 1; break;
        case kUp: fxRow = clampv(fxRow - 1, 0, settings + 3); break;
        case kDown: fxRow = clampv(fxRow + 1, 0, settings + 3); break;
        case kB8: case kFx1: back(); return;
        default: return;
    }
    unsaved = true;
    fxPush();
    refresh(true);
}

void App::fxJog(int delta)
{
    SendFxCfg& c = hal.bank().fx.cfg;
    const int d = delta > 0 ? 1 : -1;
    const int step = shift ? 1 : 5;
    const int settings = fxBlock == 0 ? 3 : 4;
    if (fxRow >= settings)
    {
        TrackCfg& t = hal.bank().cfg[fxRow - settings];
        uint8_t& v = fxBlock == 0 ? t.sendReverb : t.sendDelay;
        v = (uint8_t)clampv((int)v + d * step, 0, 100);
    }
    else if (fxBlock == 0)
    {
        uint8_t* p = fxRow == 0 ? &c.reverbSize : fxRow == 1 ? &c.reverbDamp : &c.reverbReturn;
        *p = (uint8_t)clampv((int)*p + d * step, 0, 100);
    }
    else if (fxRow == 0) c.delayDiv = (uint8_t)clampv((int)c.delayDiv + d, 0, kDelayDivs - 1);
    else
    {
        uint8_t* p = fxRow == 1 ? &c.delayFeedback : fxRow == 2 ? &c.delayTone : &c.delayReturn;
        *p = (uint8_t)clampv((int)*p + d * step, 0, fxRow == 1 ? 95 : 100);
    }
    unsaved = true;
    fxPush();
    refresh(true);
}

void App::drawFx(Pen& p)
{
    const Palette& pc = pal;
    p.topBar(model, true, "Effects");
    SendFxCfg& c = hal.bank().fx.cfg;
    LiveFilterCfg& lf = liveFilter();
    const LofiCfg& lo = hal.lofi().cfg;
    const uint32_t rate = hal.sampleRate() ? hal.sampleRate() : 44100;
    const int ms = (int)((uint64_t)c.delayFrames * 1000 / rate);
    // the four effects, like pedals on a board
    for (int i = 0; i < 4; i++)
    {
        const int x = 16 + i * 194;
        const bool on = i == 0 ? c.reverbOn : i == 1 ? c.delayOn : i == 2 ? lf.active() : (lo.glueOn || lo.satOn || lo.wowOn || lo.crushOn);
        const bool sel = i == fxBlock;
        p.round(x, 46, 186, 96, sel ? mixColor(pc.bg, pc.text, 14) : pc.panel, 16);
        if (sel) { p.ring(x, 46, 186, 96, pc.text); p.ring(x + 1, 47, 184, 94, pc.text); }
        p.dot(x + 19, 65, 5, on ? pc.meter : mixColor(pc.panel, pc.text, 25));
        p.text(x + 30, 57, on ? "on" : "off", F12, on ? pc.text : pc.dim);
        static const char* const nm[4] = { "Reverb", "Delay", "Filter", "Lo-fi" };
        p.text(x + 14, 80, nm[i], F17B, pc.text);
        char v[40], vf[40];
        if (i == 0) fmt(v, sizeof v, "Size %d%%", (int)c.reverbSize);
        else if (i == 1) fmt(v, sizeof v, "%s - %d ms", delayDivName(c.delayDiv), ms);
        else if (i == 2) fmt(v, sizeof v, "%s", lf.active() ? "sweeping" : "open");
        else fmt(v, sizeof v, "%s", on ? "master on" : "master off");
        int n = 0; while (v[n] && n < 38) { vf[n] = v[n]; n++; } vf[n] = 0;
        while (n > 0 && p.width(vf, F14) > 160) vf[--n] = 0;
        p.text(x + 14, 108, vf, F14, on ? pc.text : pc.dim);
    }
    // the chosen effect
    const int b = fxBlock;
    const bool on = b == 0 ? c.reverbOn : c.delayOn;
    const int settings = b == 0 ? 3 : 4;
    p.text(16, 160, b == 0 ? "Reverb" : "Delay", F17B, pc.text);
    p.text(b == 0 ? 96 : 84, 162, b == 0 ? "A room around the sends. Size and damping shape the tail." : "Echoes that follow the tempo. Feedback sets how long they ring.", F14, pc.dim);
    int y = 194;
    auto bar = [&](int row, const char* label, int frac, const char* val) {
        const bool foc = fxRow == row;
        if (foc) p.round(8, y - 6, 784, 32, mixColor(pc.bg, pc.text, 8), 12);
        p.text(16, y, label, F14B, pc.text);
        p.round(110, y + 6, 360, 6, mixColor(pc.bg, pc.text, 22), 3);
        if (frac > 0) p.round(110, y + 6, 360 * frac / 100 > 6 ? 360 * frac / 100 : 6, 6, on ? pc.text : pc.waveOff, 3);
        p.text(484, y, val, F14B, on ? pc.text : pc.dim);
        y += 34;
    };
    char v[32];
    if (b == 0)
    {
        fmt(v, sizeof v, "%d%%", (int)c.reverbSize); bar(0, "Size", c.reverbSize, v);
        fmt(v, sizeof v, "%d%%", (int)c.reverbDamp); bar(1, "Damp", c.reverbDamp, v);
        fmt(v, sizeof v, "%d%%", (int)c.reverbReturn); bar(2, "Return", c.reverbReturn, v);
    }
    else
    {
        // time: five divisions round the chosen one
        if (fxRow == 0) p.round(8, y - 4, 784, 42, mixColor(pc.bg, pc.text, 8), 12);
        p.text(16, y + 8, "Time", F14B, pc.text);
        int first = c.delayDiv - 2;
        if (first < 0) first = 0;
        if (first > kDelayDivs - 5) first = kDelayDivs - 5;
        for (int i = 0; i < 5; i++)
        {
            const int x = 110 + i * 102, idx = first + i;
            const bool sel = idx == c.delayDiv;
            p.round(x, y, 96, 34, sel ? pc.text : pc.panel, 12);
            p.textMid(x, 96, y + 8, delayDivName(idx), F14B, sel ? pc.bg : pc.text);
        }
        y += 42;
        fmt(v, sizeof v, "%d%%", (int)c.delayFeedback); bar(1, "Feedback", c.delayFeedback * 100 / 95, v);
        fmt(v, sizeof v, "%d%%", (int)c.delayTone); bar(2, "Tone", c.delayTone, v);
        fmt(v, sizeof v, "%d%%", (int)c.delayReturn); bar(3, "Return", c.delayReturn, v);
    }
    // the sends of each track
    const int sy = b == 0 ? 318 : 346;
    p.text(16, sy, "Sends", F14B, pc.text);
    for (int t = 0; t < 4; t++)
    {
        const int x = 110 + t * 170;
        const int val = b == 0 ? hal.bank().cfg[t].sendReverb : hal.bank().cfg[t].sendDelay;
        const bool foc = fxRow == settings + t;
        if (foc) p.round(x - 6, sy - 6, 168, 40, mixColor(pc.bg, pc.text, 8), 12);
        char n[24];
        { char tl2[16]; trackLabel(t, tl2, sizeof tl2); fmt(n, sizeof n, "%d %s", t + 1, tl2); }
        p.text(x, sy - 2, n, F12, pc.dim);
        p.round(x, sy + 20, 120, 6, mixColor(pc.bg, pc.text, 22), 3);
        if (val > 0) p.round(x, sy + 20, 120 * val / 100 > 6 ? 120 * val / 100 : 6, 6, pc.tD[t], 3);
        char vv[8]; fmt(vv, sizeof vv, "%d%%", val);
        p.text(x + 126, sy + 14, vv, F12, pc.text);
    }
    char s1[120], s2[120];
    fmt(s1, sizeof s1, "%s is %s%s. Jog changes the focused row.", b == 0 ? "Reverb" : "Delay", on ? "on" : "off", lf.active() ? ", Filter is sweeping" : "");
    fmt(s2, sizeof s2, "Press an effect key twice to switch it on or off. Filter and Lo-fi open their own pages.");
    p.text(16, 384 + 8, s1, F14, pc.text);
    p.text(16, 406 + 4, s2, F12, pc.dim);
    const char* l[8] = { "Reverb", "Delay", "Filter", "Lo-fi", "", "", "Reset", "Back" };
    p.buttons(l, (uint8_t)((b == 0 ? 1 : 2) | (c.reverbOn && b != 0 ? 0 : 0)));
}

//--------------------------------------------------------------------------------------------
// C7 Live filter

void App::filterKey(int k)
{
    LiveFilterCfg& f = liveFilter();
    switch (k)
    {
        case kB1: f.held = true; break;
        case kB2: f.latched = !f.latched; break;
        case kB3: f.latched = false; f.held = false; f.set = 50; break;
        case kB4: f.mode = 0; break;
        case kB5: f.mode = 1; break;
        case kB6: f.mode = 2; break;
        case kB7: f.mode = 3; break;
        case kB8: case kFx2: f.held = false; back(); return; // a latched filter stays in
        default: return;
    }
    refresh(true);
}

void App::filterJog(int delta)
{
    LiveFilterCfg& f = liveFilter();
    const int step = shift ? 1 : 4;
    f.set = (uint8_t)clampv((int)f.set + (delta > 0 ? step : -step), 0, 100);
    refresh(true);
}

static void hzText(char* out, int size, float hz)
{
    const int h = (int)(hz + 0.5f);
    if (h >= 1000) fmt(out, size, "%d.%d kHz", h / 1000, (h % 1000) / 100);
    else fmt(out, size, "%d Hz", h);
}

void App::drawFilter(Pen& p)
{
    p.topBar(model, true, "Filter");
    LiveFilterCfg& f = liveFilter();
    static const char* const modeName[4] = { "LP-HP", "LP", "HP", "Band" };
    static const char* const modeHelp[4] = { "Left of the middle closes a low-pass, right of it raises a high-pass.", "A low-pass: the highs go as you turn it down.", "A high-pass: the lows go as you turn it up.", "Only a band of the sound passes; it moves with the jog." };
    // the mode pills are a readout of the same B4 to B7 choice, not a second control
    for (int i = 0; i < 4; i++)
    {
        const bool on = i == f.mode;
        p.round(16 + i * 102, 46, 96, 34, on ? pal.text : pal.panel, 15);
        p.textMid(16 + i * 102, 96, 54, modeName[i], F14B, on ? pal.bg : pal.text);
    }
    p.round(624, 46, 160, 34, pal.text, 15);
    p.textMid(624, 160, 54, f.held ? "Holding B1" : (f.latched ? "Latched" : "Open"), F14B, pal.bg);
    bool low = true, open = false;
    const float hz = liveFilterCutoff(f, &low, &open);
    char setText[32], nowText[32], hzs[16];
    hzText(hzs, sizeof hzs, hz);
    if (open) fmt(setText, sizeof setText, "Open");
    else if (f.mode == 3) fmt(setText, sizeof setText, "Band at %s", hzs);
    else fmt(setText, sizeof setText, "%s at %s", low ? "Low-pass" : "High-pass", hzs);
    if (f.active() && !open) fmt(nowText, sizeof nowText, "%s", setText);
    else fmt(nowText, sizeof nowText, "Open");
    // the sweep as 32 pads, lit from the open middle out to the edges as the cut grows (mode 0),
    // or from the open edge in (modes 1 and 2, see liveFilterCutoff: the dsp opens at one end, not the middle)
    const int set = (int)f.set * 31 / 100;
    const int mid = 15;
    const uint32_t lit = f.active() ? pal.marker : pal.waveOff;
    for (int i = 0; i < 32; i++)
    {
        bool on;
        if (open) on = false;
        else if (f.mode == 0) on = low ? (i >= set && i <= mid) : (i >= mid && i <= set);
        else if (f.mode == 1) on = i >= set;
        else if (f.mode == 2) on = i <= set;
        else on = (i - set >= -2 && i - set <= 2);
        p.round(16 + i * 24, 100, 20, 96, on ? lit : pal.panel, 8);
    }
    p.rect(397, 92, 2, 112, pal.dim);
    const int sx = 16 + set * 24 - 10;
    if (sx + 40 <= 368 || sx >= 428) p.textMid(368, 60, 208, "middle", F12, pal.dim);
    p.round(sx, 206, 40, 18, pal.text, 9);
    p.textMid(sx, 40, 207, "set", F12, pal.bg);
    p.text(16, 232, f.mode == 0 ? "low-pass closes" : "low", F12, pal.dim);
    p.textRight(784, 232, f.mode == 0 ? "high-pass rises" : "high", F12, pal.dim);
    // Now, Set, Mode as the shared tile layout
    auto tile = [&](int x, int w, const char* label, const char* val, bool foc) {
        p.round(x, 262, w, 58, foc ? mixColor(pal.bg, pal.text, 14) : pal.panel, 14);
        if (foc) { p.ring(x, 262, w, 58, pal.text); p.ring(x + 1, 263, w - 2, 56, pal.text); }
        p.text(x + 12, 270, label, F12, pal.dim);
        p.text(x + 12, 289, val, F17B, pal.text);
    };
    tile(16, 248, "Now", nowText, false);
    tile(272, 248, "Set", setText, true);
    tile(528, 256, "Mode", modeName[f.mode < 4 ? f.mode : 0], false);
    char s1[120];
    if (f.latched) fmt(s1, sizeof s1, "%s, latched. It stays in on every screen until Latch or Reset.", setText);
    else if (f.held) fmt(s1, sizeof s1, "Holding B1: %s. Let go and it opens again.", setText);
    else fmt(s1, sizeof s1, "Open. Hold B1 to filter, or Latch to keep it in.");
    p.text(16, 396, s1, F14B, pal.text);
    p.text(16, 418, modeHelp[f.mode < 4 ? f.mode : 0], F12, pal.dim);
    const char* l[8] = { "Hold", "Latch", "Reset", modeName[0], modeName[1], modeName[2], modeName[3], "Back" };
    p.buttons(l, (uint8_t)((f.held ? 1 : 0) | (f.latched ? 2 : 0) | (1u << (3 + (f.mode < 4 ? f.mode : 0)))));
}
} // namespace ft

namespace ft
{
// Config, Four-Track, Wait level, B1: the level a waiting take starts at, set against the live input. It is
// a setting for a new device or a new guitar; arming a take never asks for it.
void App::drawArmLevel(Pen& p)
{
    p.topBar(model, true, "Level that starts a take");
    p.text(14, 70, "Play your loudest. Put the orange line above any buzz and below your note.", F14, pal.dim);
    p.text(14, 90, "With Wait for sound on, a take starts when the input passes this line. It is saved.", F14, pal.dim);
    float l = 0, r = 0;
    hal.inputLevels(l, r);
    const float lin = l > r ? l : r;
    const int now = lin > 0.0f ? ampToDb(lin) : -60;
    const uint32_t t = hal.millis();
    if (now >= waitPeakDb || t - waitPeakAt > 3000) { waitPeakDb = now; waitPeakAt = t; }
    const int bx = 40, bw = 720, by = 190, bh = 56;
    auto xOf = [&](int db) { const int v = bx + bw * (db + 48) / 48; return v < bx ? bx : (v > bx + bw ? bx + bw : v); };
    p.card(bx, by, bw, bh, pal.panel);
    const int nx = xOf(now);
    if (nx > bx + 2) p.rect(bx + 2, by + 6, nx - bx - 2, bh - 12, now >= set.waitDb ? pal.warn : pal.meter);
    p.rect(xOf(waitPeakDb), by + 2, 2, bh - 4, pal.text);
    p.rect(xOf(set.waitDb) - 1, by - 14, 3, bh + 28, pal.marker);
    char b[48];
    fmt(b, sizeof b, "START %d dB", (int)set.waitDb);
    const int tw = p.width(b, F17B);
    p.text(xOf(set.waitDb) + tw + 12 > bx + bw ? xOf(set.waitDb) - tw - 8 : xOf(set.waitDb) + 8, by - 40, b, F17B, pal.marker);
    fmt(b, sizeof b, "input %d dB", now);
    p.text(bx, by + bh + 12, b, F14, pal.text);
    fmt(b, sizeof b, "peak %d dB: %s", waitPeakDb, waitPeakDb >= set.waitDb ? "this would start a take" : "stays below the line");
    p.textRight(bx + bw, by + bh + 12, b, F14, waitPeakDb >= set.waitDb ? pal.warn : pal.text);
    p.text(bx, by + bh + 38, "-48 dB", F12, pal.dim);
    p.textRight(bx + bw, by + bh + 38, "0 dB", F12, pal.dim);
    p.text(14, 412, "Jog moves the line (Shift: bigger steps). Back keeps it.", F14, pal.text);
    const char* lb[8] = { "", "", "", "", "", "", "", "Back" };
    p.buttons(lb);
}
} // namespace ft
