#include "View.h"
#include "Pen.h"

#include "MiniFmt.h"

namespace ft
{
namespace
{
// Screen geometry (Bloom, round 7: docs/design/round-7-export/SCREENS.md, H1-H2, the `homeRows`
// frame in Four-Track Recorder Bloom.dc.html). The four tracks are always full-height rows on one
// shared timeline; there is no more a single lane opened to focus on this screen.
constexpr int kTX = 148, kTW = 636, kX0 = kTX + 10, kXW = kTW - 20;
constexpr int kRulerY = 44, kRulerH = 22;
constexpr int kRowsY = 74, kRowPitch = 64, kRowH = 58;
constexpr int kStripY = 336, kStripH = 30;
constexpr int kSentence1Y = 378, kSentence2Y = 400;
// The waveform bitmap is a fixed 600 px picture (Mask.h); the row's content area is a little wider
// (616 px), so it is centred in it rather than stretched - the display chip blits it 1:1.
constexpr int kMaskDrawW = 600;

// Legacy geometry, kept only for when Settings: Ready screen is off and a lane still opens to focus
// on this screen (docs/design/screen-requirements.md section 4.1, the pre-Bloom main screen).
constexpr int kOldLanesY = 56;
constexpr int kOldLaneH = 86;
constexpr int kOldWaveX = 170;
constexpr int kOldWaveW = 600;
constexpr int kHintY = 400;
constexpr int kButtonsY = 440;

// Font slots, as in the design: 14 Regular, 17 Regular, 14 Bold, 17 Bold, 12 Regular
constexpr int kF14 = 0;
constexpr int kF17 = 1;
constexpr int kF14Bold = 2;
constexpr int kF17Bold = 3;
constexpr int kF12 = 4;

// A step (0 to bars*16) as an x position across a ruler of width w starting at x0
int stepX(int x0, int w, int step, int bars) { return x0 + (bars > 0 ? (step * w) / (bars * 16) : 0); }
} // namespace

namespace
{
class Painter
{
  public:
    Painter(const View& view, const Palette& palette, Gfx& gfx)
      : v(view)
      , pal(palette)
      , g(gfx)
    {
    }

    void rect(int x, int y, int w, int h, uint32_t color)
    {
        if (w <= 0 || h <= 0) return;
        g.color(color);
        g.rect(x, y, w, h);
    }
    void frame(int x, int y, int w, int h, uint32_t color)
    {
        g.color(color);
        g.line(x, y, x + w - 1, y);
        g.line(x, y + h - 1, x + w - 1, y + h - 1);
        g.line(x, y, x, y + h - 1);
        g.line(x + w - 1, y, x + w - 1, y + h - 1);
    }
    void dot(int x, int y, int radius, uint32_t color)
    {
        g.color(color);
        g.dot(x, y, radius);
    }
    int textWidth(const char* s, int font) { return g.textWidth(s, font); }
    int T(int x, int y, const char* s, int font, uint32_t color);
    int drawText(int x, int y, const char* s, int font, uint32_t color)
    {
        if (s == nullptr || s[0] == 0) return x;
        g.color(color);
        g.text(x, y, s, font);
        return x + g.textWidth(s, font);
    }

    void tint(int x, int y, int w, int h, uint32_t color, int a)
    {
        g.color(color);
        g.alpha(a);
        g.rect(x, y, w, h);
        g.alpha(255);
    }
    // rounded (radius 6) when at least 18 x 18, as the design asks for cards, fields and the M box
    void card(int x, int y, int w, int h, uint32_t color, int a = 255)
    {
        g.color(color);
        if (a != 255) g.alpha(a);
        const int r = cornerFor(w, h);
        if (r > 0) g.roundRect(x, y, w, h, r);
        else g.rect(x, y, w, h);
        if (a != 255) g.alpha(255);
    }
    // a rounded rectangle at any explicit radius, the Bloom card primitive Pen::round also offers
    void round(int x, int y, int w, int h, uint32_t color, int r)
    {
        if (w <= 0 || h <= 0) return;
        g.color(color);
        const int half = (w < h ? w : h) / 2;
        if (r > half) r = half;
        if (r >= 2) g.roundRect(x, y, w, h, r);
        else g.rect(x, y, w, h);
    }
    void textMid(int x, int w, int y, const char* s, int font, uint32_t color) { drawText(x + (w - textWidth(s, font)) / 2, y, s, font, color); }
    void textRight(int xRight, int y, const char* s, int font, uint32_t color) { drawText(xRight - textWidth(s, font), y, s, font, color); }
    void laneGeom(int i, int& y, int& h) const; // legacy (focus/strip) geometry
    void columns(const Lane& L, int x, int y, int h, int cols, uint32_t color);
    void drawTop();
    void drawTopOverlay(); // Bloom: the grid lines, loop bounds and start/end tabs that sit over the lanes
    void drawRuler(int x0, int w, int y, int h, int bars);
    void drawLane(int index);
    void drawLaneRow(int index);    // Bloom: the shared-timeline row
    void drawLaneLegacy(int index); // the pre-Bloom focus/strip lane
    void drawHint();
    void drawButtons();
    void drawDynamic();
    void drawDynamicRows();  // Bloom: playhead, position strip
    void drawDynamicLegacy(); // the pre-Bloom per-lane meters and grid
    void drawPrompt();
    void drawPromptChoices();

    const View& v;
    const Palette& pal;
    Gfx& g;
};

// Text placed by the design's line-box top (see textDy in Gfx.h)
int Painter::T(int x, int y, const char* s, int font, uint32_t color)
{
    if (s == nullptr || s[0] == 0) return x;
    g.color(color);
    g.text(x, y + textDy(font), s, font);
    return x + g.textWidth(s, font);
}

void Painter::drawTop()
{
    // ---- Top bar (shared, Bloom): the project name, then position, bars and tempo as pills ----
    { Pen pen(g, pal); pen.topBar(v, false); }

    if (v.focusLane >= 0)
    {
        // Legacy: the status row and a simple loop ruler (pre-Bloom, see drawDynamicLegacy)
        const uint32_t dim = pal.dim;
        switch (v.statusKind)
        {
            case 1: for (int d = -5; d <= 5; d++) rect(14, 43 + d, 12 - (d < 0 ? -d : d) * 2, 1, pal.text); break;
            case 2: dot(19, 43, 5, pal.rec); break;
            case 3: dot(19, 43, 5, pal.sel); break;
            default: rect(14, 38, 10, 10, pal.text); break;
        }
        T(32, 36, v.status, kF14, v.statusKind == 2 ? pal.rec : pal.text);
        if (v.statusNote[0] != 0) T(174, 36, v.statusNote, kF12, dim);
        if (v.loopFrames > 0)
        {
            if (v.regionB > v.regionA)
            {
                rect(kOldWaveX, 50, kOldWaveW, 3, mixColor(pal.bg, pal.marker, 30));
                const int ra = kOldWaveX + kOldWaveW * v.regionA / 1000, rb = kOldWaveX + kOldWaveW * v.regionB / 1000;
                rect(ra, 50, rb - ra, 3, pal.marker);
                rect(ra - 1, 36, 3, 18, pal.text);
                rect(rb - 1, 36, 3, 18, pal.text);
            }
            else rect(kOldWaveX, 50, kOldWaveW, 3, pal.marker);
            const int step = (v.barCount <= 8) ? 1 : 4;
            for (int b = 0; v.barCount > 0 && b < v.barCount; b += step)
            {
                const int bx = kOldWaveX + (b * kOldWaveW) / v.barCount;
                rect(bx, 34, 1, 14, dim);
                char n[4];
                n[0] = (char)('0' + ((b + 1) / 10));
                n[1] = (char)('0' + ((b + 1) % 10));
                n[2] = 0;
                T(bx + 4, 34, (b + 1) >= 10 ? n : n + 1, kF12, dim);
            }
        }
        if (v.punchB > v.punchA) rect(kOldWaveX + kOldWaveW * v.punchA / 1000, 52, kOldWaveW * (v.punchB - v.punchA) / 1000, 4, pal.warn);
        rect(784, 56, 6, 342, pal.track);
        return;
    }

    // ---- Bloom: the ruler card, drawn once (the grid lines, loop bounds and start/end tabs
    // that sit OVER the lane area are drawn after the lanes themselves, in drawTopOverlay) ----
    card(kTX, 42, kTW, 26, pal.panel);
    drawRuler(kX0, kXW, kRulerY, kRulerH, v.barCount > 0 ? v.barCount : 4);
}

// Bloom: the bar/beat grid over the lanes, the loop-bounds lines and the start/end tabs. These
// sit visually on top of the four lane rows (the frames draw them last, after the tracks), so
// this runs as layer 0's last stage, after drawLane has drawn all four rows - drawing them from
// drawTop instead (stage 0, before the lanes) left every one of them painted over by each lane's
// opaque fill: pixel-sampling a lane's background showed the grid's alpha-blended tick lines
// missing entirely, and the "start"/"end" tabs cut off a few pixels in, under track 1's row.
void Painter::drawTopOverlay()
{
    if (v.focusLane >= 0) return; // the legacy layout has no shared-timeline grid or loop tabs

    const int bars = v.barCount > 0 ? v.barCount : 4;
    for (int st = 4; st < bars * 16; st += 4)
    {
        const int bx = stepX(kX0, kXW, st, bars);
        const bool barLine = (st % 16) == 0;
        g.color(pal.text);
        g.alpha(barLine ? 77 : 31); // a path per colour in the design; one alpha-tinted rect each here
        g.rect(bx, kRowsY, 1, 4 * kRowPitch - 6);
        g.alpha(255);
    }

    // the loop's start and end, drawn once across the whole lane area (not per track)
    rect(kX0 - 1, 66, 3, 260, pal.text);
    rect(kX0 + kXW - 2, 66, 3, 260, pal.text);
    {
        Pen pen(g, pal);
        pen.pill(kX0 - 1, 68, 30, 16, pal.text);
        pen.textMid(kX0 - 1, 30, 69, "start", F12, pal.bg);
        pen.pill(kX0 + kXW - 28, 68, 30, 16, pal.text);
        pen.textMid(kX0 + kXW - 28, 30, 69, "end", F12, pal.bg);
    }
}

// The bar, beat and 16th ruler: beats are tall ticks, 16ths short, bar lines full height with a number
void Painter::drawRuler(int x0, int w, int y, int h, int bars)
{
    for (int st = 1; st < bars * 16; st++)
    {
        if (st % 16 == 0) continue;
        const int bx = stepX(x0, w, st, bars);
        const bool beat = (st % 4) == 0;
        rect(bx, y + h - (beat ? 10 : 5), 1, beat ? 10 : 5, beat ? pal.text : mixColor(pal.panel, pal.text, 40));
    }
    for (int i = 0; i <= bars; i++)
    {
        const int bx = stepX(x0, w, i * 16, bars);
        rect(bx, y, 1, h, pal.text);
        if (i < bars)
        {
            char n[4];
            n[0] = (char)('0' + ((i + 1) / 10 % 10));
            n[1] = (char)('0' + ((i + 1) % 10));
            n[2] = 0;
            T(bx + 4, y + 2, (i + 1) >= 10 ? n : n + 1, kF14Bold, pal.text);
        }
    }
}

void Painter::drawHint()
{
    // The sentence: what is happening, then what the next press does (Bloom and legacy alike)
    T(16, kSentence1Y, v.hint, kF14Bold, pal.text);
    T(16, kSentence2Y, v.hint2, kF12, pal.dim);
}

// Where a lane sits in the legacy (focus/strip) layout: the overview has four 84 px lanes; in focus
// one lane opens to 250 px and the others become 28 px strips, always in track order
void Painter::laneGeom(int i, int& y, int& h) const
{
    if (v.focusLane < 0) { y = kOldLanesY + i * kOldLaneH; h = 84; return; }
    int yy = kOldLanesY;
    for (int k = 0; k < i; k++) yy += (k == v.focusLane) ? 252 : 30;
    y = yy;
    h = (i == v.focusLane) ? 250 : 28;
}

// The Part's waveform as columns: a fallback for when bitmaps are off (set.waveBitmap)
void Painter::columns(const Lane& L, int x, int y, int h, int cols, uint32_t color)
{
    uint8_t heights[120];
    const int group = 120 / cols;
    for (int c = 0; c < cols; c++)
    {
        int peak = 0;
        for (int k = 0; k < group; k++) { const int idx = c * group + k; if (idx < L.waveCount && L.wave[idx] > peak) peak = L.wave[idx]; }
        heights[c] = (uint8_t)(2 + (peak * (h - 4)) / 255);
    }
    const int step = 600 / cols;
    g.color(color);
    g.bars(x, y + h / 2, step, step * 4 / 5, heights, cols);
}

void Painter::drawLane(int i)
{
    if (v.focusLane < 0) drawLaneRow(i); else drawLaneLegacy(i);
}

void Painter::drawLaneRow(int i)
{
    const Lane& L = v.lane[i];
    Pen pen(g, pal);
    const uint32_t td = pal.tD[i], tl = pal.tL[i];
    const int y = kRowsY + i * kRowPitch;

    // the header: track number, name, and either the status text or the Armed pill
    pen.round(16, y, 124, kRowH, tl, 16);
    pen.dot(40, y + 20, 12, td);
    { char n[2] = { (char)('1' + i), 0 }; pen.textMid(28, 24, y + 11, n, F14B, pal.bg); }
    pen.text(60, y + 10, L.name, F14B, pal.text);
    if (L.selected)
    {
        pen.pill(28, y + 34, 70, 20, mixColor(tl, pal.text, 10));
        pen.dot(40, y + 44, 4, pal.rec);
        pen.text(48, y + 35, "Armed", F14B, pal.text);
    }
    else
    {
        char st[16];
        if (!L.hasPart) { st[0] = 'E'; st[1] = 'm'; st[2] = 'p'; st[3] = 't'; st[4] = 'y'; st[5] = 0; }
        else { int n = 0; for (const char* q = L.tag; *q && n < 15; q++) st[n++] = *q; st[n] = 0; }
        pen.text(28, y + 36, st, F12, pal.text);
    }

    // the lane: the shared timeline, in the track's light tint; armed gets a deep outline
    pen.round(kTX, y, kTW, kRowH, tl, 16);
    if (L.selected) { pen.ring(kTX, y, kTW, kRowH, td); pen.ring(kTX + 1, y + 1, kTW - 2, kRowH - 2, td); }

    if (!L.hasPart)
    {
        char msg[64];
        fmt(msg, sizeof msg, "Nothing here yet - hold pad row %d, then Rec", i + 1);
        pen.textMid(kTX, kTW, y + 20, msg, F14, pal.text);
        return;
    }
    const int wx = kX0 + (kXW - kMaskDrawW) / 2;
    if (L.bitmap)
    {
        g.color(td);
        g.mask(i * 3, wx, y, kMaskDrawW, kRowH);
    }
    else columns(L, wx, y, kRowH, 60, td);
}

// The pre-Bloom focus/strip lane (kept while Settings: Ready screen is off)
void Painter::drawLaneLegacy(int i)
{
    const Lane& L = v.lane[i];
    const uint32_t dim = pal.dim;
    int y, h;
    laneGeom(i, y, h);
    const bool focus = v.focusLane == i;
    const bool strip = v.focusLane >= 0 && !focus;

    const uint32_t td = pal.tD[i], tl = pal.tL[i];
    card(0, y, 164, h, L.selected ? mixColor(tl, td, 12) : tl);
    card(168, y, 604, h, tl);
    if (L.selected)
    {
        Pen pen(g, pal);
        pen.ring(0, y, 164, h, td); pen.ring(1, y + 1, 162, h - 2, td);
    }
    if (L.active && v.statusKind == 3) rect(168, y + 8, 3, h - 16, pal.rec);

    char num[2] = { (char)('1' + i), 0 };
    const int by = strip ? y + 4 : y + 9;
    if (strip)
    {
        T(14, y + 5, num, kF17Bold, td);
        T(32, y + 7, L.name, kF14, pal.text);
    }
    else
    {
        dot(26, y + 22, 11, td);
        T(26 - textWidth(num, kF14Bold) / 2, y + 15, num, kF14Bold, pal.bg);
        T(46, y + 10, L.name, kF17Bold, pal.text);
    }
    if (L.muted)
    {
        card(134, by, 20, 20, pal.marker);
        T(138, by + 2, "M", kF14, pal.bg);
    }
    else
    {
        frame(134, by, 20, 20, dim);
        T(138, by + 2, "M", kF14, dim);
    }

    if (!strip)
    {
        int tx = 14;
        if (L.tag[0] != 0)
        {
            const int tagW = textWidth(L.tag, kF12) + 13;
            g.color(mixColor(pal.bg, pal.text, 10));
            g.roundRect(tx, y + 36, tagW, 18, 9);
            T(tx + 7, y + 38, L.tag, kF12, pal.text);
            tx += tagW + 4;
        }
        if (L.glitch)
        {
            rect(tx, y + 36, textWidth("GLT", kF12) + 11, 18, pal.meter);
            T(tx + 5, y + 38, "GLT", kF12, pal.bg);
        }
        if (L.info[0] != 0) T(14, y + 59, L.info, kF12, dim);
        rect(14, y + h - 8, 140, 3, pal.track);
    }

    if (L.hasPart && !L.active && L.waveCount > 0)
    {
        if (L.bitmap)
        {
            g.color(td);
            g.mask(i * 3 + (strip ? 2 : (focus ? 1 : 0)), kOldWaveX, y, 600, h);
        }
        else columns(L, kOldWaveX, y, h, strip ? 30 : (focus ? 120 : 60), td);
        if (L.muted) tint(168, y, 604, h, 0x000000, 153);
    }
    else if (focus && L.active)
    {
        if (v.statusKind == 3)
        {
            T(190, y + 41, L.msg1, kF17Bold, pal.text);
            char b[24];
            fmt(b, sizeof b, "Input - %s", v.inputName);
            T(190, y + 119, b, kF12, dim);
            rect(190, y + 136, 560, 10, pal.track);
            rect(190, y + 150, 560, 10, pal.track);
            rect(680, y + 130, 1, 34, dim);
            T(686, y + 169, "-6", kF12, dim);
        }
        else if (v.loopFrames == 0)
        {
            T(184, y + 11, "First take", kF12, dim);
            if (L.side1[0] != 0) T(290, y + 30, L.side1, kF12, L.warn ? pal.warn : dim);
            rect(170, y + 236, 600, 4, pal.track);
        }
    }
    else if (L.active || L.msg1[0] != 0)
    {
        if (L.msg1[0] != 0 && L.msg2[0] != 0)
        {
            T(184, y + 22, L.msg1, kF14, pal.text);
            T(184, y + 46, L.msg2, kF14, dim);
        }
        else if (L.msg1[0] != 0) T(184, y + 33, L.msg1, kF14, pal.text);
    }
    else if (L.msg2[0] != 0)
    {
        T(184, y + (strip ? 8 : 33), L.msg2, strip ? kF12 : kF14, dim);
    }
}

void Painter::drawButtons()
{
    const char* labels[8];
    uint8_t on = v.btnMask;
    for (int b = 0; b < 8; b++)
    {
        labels[b] = v.btn[b];
        if (v.btnSelected == b) on |= (uint8_t)(1u << b);
    }
    Pen pen(g, pal);
    pen.buttons(labels, on);
}

namespace
{
int levelX(int db, int width)
{
    const int v = (db + 48) * width / 48;
    return v < 0 ? 0 : (v > width ? width : v);
}
} // namespace

void Painter::drawDynamic()
{
    if (v.focusLane < 0) drawDynamicRows(); else drawDynamicLegacy();
}

void Painter::drawDynamicRows()
{
    // the position readout hidden behind the top bar's blank pos pill
    T(720 + (64 - textWidth(v.pos, kF14Bold)) / 2, 11, v.pos, kF14Bold, pal.text);

    // the position strip
    Pen pen(g, pal);
    pen.pill(16, kStripY, 768, kStripH, pal.panel);
    pen.text(28, kStripY + 5, v.pos, F17B, pal.text);
    const int bars = v.barCount > 0 ? v.barCount : 4;
    if (v.barCount > 0)
    {
        char loopStr[48];
        fmt(loopStr, sizeof loopStr, "Loop 1.1.1 to %d.1.1 - %d bars", bars + 1, bars);
        pen.text(100, kStripY + 6, loopStr, F14, pal.text);
    }
    for (int i = 0; i < 4; i++)
    {
        if (v.lane[i].selected && v.lane[i].info[0] != 0) { pen.text(322, kStripY + 6, v.lane[i].info, F14, pal.text); break; }
    }
    if (v.gridLabel[0] != 0) pen.textRight(560 + 212, kStripY + 6, v.gridLabel, F14, pal.dim);

    if (v.loopFrames == 0) return;
    const uint32_t pos = v.posFrames % v.loopFrames;
    const int px = stepX(kX0, kXW, (int)(((uint64_t)pos * (uint64_t)(bars * 16)) / v.loopFrames), bars);

    if (v.statusKind == 1) // playing: the playhead sweeps the ruler and all four lanes
    {
        rect(px, 40, 2, 288, pal.text);
        rect(px - 3, 40, 8, 4, pal.text);
    }
}

void Painter::drawDynamicLegacy()
{
    T(720 + (64 - textWidth(v.pos, kF14Bold)) / 2, 11, v.pos, kF14Bold, pal.text);

    for (int i = 0; i < 4; i++)
    {
        const Lane& L = v.lane[i];
        int y, h;
        laneGeom(i, y, h);
        const bool focus = v.focusLane == i;
        if (focus && L.active)
        {
            if (v.statusKind == 3)
            {
                if (L.msg2[0] != 0) T(190, y + 67, L.msg2, kF14, pal.text);
                rect(190, y + 136, levelX(v.inL, 560), 10, pal.meter);
                rect(190, y + 150, levelX(v.inR, 560), 10, pal.meter);
                if (v.waitDb != 0)
                {
                    const int bx = 190 + 560 * (v.waitDb + 48) / 48;
                    rect(bx - 1, y + 110, 3, 58, pal.marker);
                    char lv[24];
                    fmt(lv, sizeof lv, "START %d dB", (int)v.waitDb);
                    const int tw = textWidth(lv, kF14);
                    T(bx + tw + 14 > 750 ? bx - tw - 8 : bx + 8, y + 108, lv, kF14, pal.marker);
                    char now[24];
                    fmt(now, sizeof now, "input %d dB", (int)v.waitNow);
                    T(750 - textWidth(now, kF14), y + 108, now, kF14, pal.text);
                    if (v.levelTest)
                    {
                        const int px = 190 + 560 * (v.waitPeak + 48) / 48;
                        rect(px < 190 ? 190 : (px > 750 ? 750 : px), y + 130, 2, 34, pal.text);
                        char pk[40];
                        fmt(pk, sizeof pk, "peak %d dB: %s", (int)v.waitPeak, v.waitPeak >= v.waitDb ? "would start" : "stays below");
                        T(190, y + 176, pk, kF14, v.waitPeak >= v.waitDb ? pal.warn : pal.text);
                    }
                }
            }
            else if (v.loopFrames == 0)
            {
                T(184, y + 27, L.msg2, kF17Bold, pal.text);
                if (L.side2[0] != 0) T(766 - textWidth(L.side2, kF14), y + 27, L.side2, kF14, L.warn ? pal.warn : pal.dim);
                if (L.progress != 255) rect(170, y + 236, 600 * L.progress / 100, 4, pal.text);
            }
            else
            {
                char b[48];
                fmt(b, sizeof b, "Recording one Loop - %s", L.msg2);
                T(184, y + 11, b, kF14, pal.text);
            }
            if (v.statusKind == 2 && L.liveBitmap)
            {
                g.color(pal.rec);
                g.mask(i * 3 + 1, kOldWaveX, y, 600, h);
            }
            else if (v.statusKind == 2 && L.liveCount > 0)
            {
                uint8_t heights[120];
                for (int c = 0; c < L.liveCount; c++) heights[c] = (uint8_t)(2 + (L.live[c] * 118) / 255);
                g.color(pal.rec);
                g.bars(kOldWaveX, y + 134, 5, 4, heights, L.liveCount);
            }
            const int tw = L.tag[0] != 0 ? textWidth(L.tag, kF12) + 13 + 4 : 0;
            dot(14 + tw + 5, y + 45, 5, (v.statusKind == 2 || v.blink) ? pal.rec : pal.track);
        }
        else if (L.active && L.msg2[0] != 0) T(184, y + 30, L.msg2, kF17Bold, pal.text);
    }

    for (int i = 0; i < 4; i++)
    {
        int y, h;
        laneGeom(i, y, h);
        if (v.focusLane >= 0 && v.focusLane != i) continue;
        const int w = (v.lane[i].meter * 140) / 100;
        if (w <= 0) continue;
        g.color(v.lane[i].active && v.statusKind == 2 ? pal.rec : pal.t[i]);
        g.rect(14, y + h - 8, w, 3);
    }

    if (v.master > 0)
    {
        const int h = 342 * (v.master > 100 ? 100 : v.master) / 100;
        rect(784, 398 - h, 6, h, pal.meter);
    }

    if (v.loopFrames == 0) return;
    const uint32_t pos = v.posFrames % v.loopFrames;
    const int px = kOldWaveX + (int)(((uint64_t)pos * kOldWaveW) / v.loopFrames);

    g.color(0x000000);
    g.alpha(148);
    for (int i = 0; i < 4; i++)
    {
        if (!v.lane[i].hasPart || v.lane[i].active) continue;
        int y, h;
        laneGeom(i, y, h);
        if (px < 770) g.rect(px, y, 770 - px, h);
    }
    g.alpha(255);

    const int bars = v.barCount;
    if (v.gridMode > 0 && bars > 0)
    {
        const int beats = bars * 4;
        g.color(pal.text);
        g.alpha(56);
        for (int b = 1; b < bars; b++) g.rect(kOldWaveX + (1200 * b + bars) / (2 * bars), kOldLanesY, 1, 342);
        if (v.gridMode >= 2 && beats <= 48)
        {
            g.alpha(20);
            for (int b = 1; b < beats; b++) if (b % 4 != 0) g.rect(kOldWaveX + (1200 * b + beats) / (2 * beats), kOldLanesY, 1, 342);
            if (v.gridMode >= 3 && bars * 16 <= 32)
            {
                const int steps = bars * 16;
                g.alpha(12);
                for (int b = 1; b < steps; b++) if (b % 4 != 0) g.rect(kOldWaveX + (1200 * b + steps) / (2 * steps), kOldLanesY, 1, 342);
            }
        }
        g.alpha(255);
    }

    if (bars > 0)
    {
        const int step = (bars <= 8) ? 1 : 4;
        const int cur = (int)(((uint64_t)pos * bars) / v.loopFrames);
        const int shown = cur - (cur % step);
        const int bx = kOldWaveX + (shown * kOldWaveW) / bars;
        char n[4];
        n[0] = (char)('0' + ((shown + 1) / 10));
        n[1] = (char)('0' + ((shown + 1) % 10));
        n[2] = 0;
        T(bx + 4, 34, (shown + 1) >= 10 ? n : n + 1, kF12, pal.text);
    }

    rect(px, 32, 1, 368, pal.text);
    rect(px - 3, 32, 7, 4, pal.text);
}

//--------------------------------------------------------------------------------------------
// "How many bars?" (design 4.3): a panel over the lower part of the screen. Up to five choices
// get big cells; more get compact cells in up to two rows and the panel moves up.
namespace
{
constexpr int kCellsPerRow = 6;
} // namespace

void Painter::drawPrompt()
{
    const Prompt& P = v.prompt;
    const bool big = P.count <= 5;
    const int top = big ? 160 : 120;

    rect(0, top, 800, 280, pal.panel);
    rect(0, top, 800, 2, pal.text);

    int x = T(14, top + 14, "How many bars?", kF17Bold, pal.text);
    if (P.memoryFull)
    {
        const int w = textWidth("MEMORY FULL", kF12) + 16;
        round(x + 16, top + 13, w, 20, pal.warn, 10);
        textMid(x + 16, w, top + 17, "MEMORY FULL", kF12, pal.bg);
        T(x + 16 + w + 10, top + 15, P.note, kF14, pal.warn);
    }
    T(14, top + 42, P.played, kF14, pal.dim);

    const int ry = top + 76;
    round(600, ry - 12, 184, 132, pal.sel, 14);
    const uint32_t bpm = P.bpm10[P.selected];
    char big_[16];
    fmt(big_, sizeof(big_), "%u.%u BPM", (unsigned)(bpm / 10), (unsigned)(bpm % 10));
    T(616, ry, "Result", kF12, pal.dim);
    T(616, ry + 18, big_, kF17Bold, pal.text);
    char line[32];
    fmt(line, sizeof(line), "%u bars of 4/4", (unsigned)P.bars[P.selected]);
    T(616, ry + 44, line, kF12, pal.dim);
    char lm[24];
    fmt(lm, sizeof(lm), "Loop Mode: %s", v.loopMode);
    T(616, ry + 62, lm, kF12, pal.dim);
    T(616, ry + 80, P.suggestion, kF12, pal.dim);

    T(14, top + 232, "Jog or Left and Right picks another.", kF14Bold, pal.text);
    T(14, top + 254, "B8 OK sets the loop and tempo; B7 Cancel discards the take.", kF12, pal.dim);

    for (int b = 0; b < 8; b++)
    {
        const bool ok = b == 7;
        const bool cancel = b == 6;
        round(b * 100 + 4, 442, 92, 34, ok ? pal.text : pal.panel, 12);
        if (ok) textMid(b * 100 + 4, 92, 453, "OK", kF14Bold, pal.bg);
        else if (cancel) textMid(b * 100 + 4, 92, 453, "Cancel", kF14Bold, pal.text);
    }
}

void Painter::drawPromptChoices()
{
    const Prompt& P = v.prompt;
    const bool big = P.count <= 5;
    const int top = big ? 160 : 120;
    const int cellH = big ? 100 : 70;

    for (int i = 0; i < P.count; i++)
    {
        const int x0 = 4 + (i % kCellsPerRow) * 100;
        const int y0 = top + 72 + (i / kCellsPerRow) * (big ? 100 : 76);
        const bool selected = (i == P.selected);
        const uint32_t fg = selected ? pal.bg : pal.text;
        // Unselected cells need a fill that actually shows against the panel backdrop behind them
        // (both are pal.panel otherwise, so the "pad" disappears - only the text would be visible).
        round(x0, y0, 92, cellH, selected ? pal.text : mixColor(pal.panel, pal.text, 10), 14);
        char n[8];
        fmt(n, sizeof(n), "%u", (unsigned)P.bars[i]);
        const int x = T(x0 + 12, y0 + 10, n, kF17Bold, fg);
        T(x + 8, y0 + 13, "bars", kF12, selected ? fg : pal.dim);
        char t[12];
        fmt(t, sizeof(t), "%u.%u", (unsigned)(P.bpm10[i] / 10), (unsigned)(P.bpm10[i] % 10));
        T(x0 + 12, y0 + (big ? 50 : 38), t, kF17, fg);
        if (big) T(x0 + 12, y0 + 74, "BPM", kF12, selected ? fg : pal.dim);
    }
}

} // namespace

int layerStages(int layer)
{
    switch (layer)
    {
        case 0: return 6;
        case 2:
        case 3: return 2;
        default: return 1;
    }
}

void drawLayer(int layer, int stage, const View& view, const Palette& palette, Gfx& gfx)
{
    Painter p(view, palette, gfx);
    switch (layer)
    {
        case 0:
            if (stage == 0) p.drawTop();
            else if (stage >= 1 && stage <= 4) p.drawLane(stage - 1);
            else p.drawTopOverlay(); // stage 5: drawn last, so it sits on top of all four lanes
            break;
        case 1:
            p.drawDynamic();
            break;
        case 2:
            if (stage == 0) p.drawHint();
            else p.drawButtons();
            break;
        case 3:
            if (stage == 0) p.drawPrompt();
            else p.drawPromptChoices();
            break;
        default: break;
    }
}
} // namespace ft
