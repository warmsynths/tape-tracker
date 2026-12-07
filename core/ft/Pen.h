#ifndef FT_PEN_H_
#define FT_PEN_H_

#include "Gfx.h"
#include "MiniFmt.h"
#include "View.h"

namespace ft
{
// Drawing helpers for the pages (everything except the main screen). Fonts are the five slots:
// 0 14 Regular, 1 17 Regular, 2 14 Bold, 3 17 Bold, 4 12 Regular. All coordinates are the
// design's (docs/design): text is placed by the top of its line box.
enum Font { F14 = 0, F17 = 1, F14B = 2, F17B = 3, F12 = 4 };

class Pen
{
  public:
    Pen(Gfx& gfx, const Palette& palette)
      : g(gfx)
      , p(palette)
    {
    }

    void rect(int x, int y, int w, int h, uint32_t c)
    {
        if (w <= 0 || h <= 0) return;
        g.color(c);
        g.rect(x, y, w, h);
    }
    // A card, field, cell or tag: rounded by its size (cornerFor: 14 for big pads, 10, 6, square when tiny).
    void card(int x, int y, int w, int h, uint32_t c)
    {
        if (w <= 0 || h <= 0) return;
        g.color(c);
        const int r = cornerFor(w, h);
        if (r > 0) g.roundRect(x, y, w, h, r);
        else g.rect(x, y, w, h);
    }
    // A pill: fully rounded ends (the style guide's "half their height, at most 15")
    void pill(int x, int y, int w, int h, uint32_t c)
    {
        if (w <= 0 || h <= 0) return;
        g.color(c);
        const int r = h / 2 > 15 ? 15 : h / 2;
        g.roundRect(x, y, w, h, r);
    }
    // A rounded rectangle of any size: the radius is limited to half the shorter side (the design's min(6, ...)).
    void round(int x, int y, int w, int h, uint32_t c, int r = 6)
    {
        if (w <= 0 || h <= 0) return;
        g.color(c);
        const int half = (w < h ? w : h) / 2;
        if (r > half) r = half;
        if (r >= 2) g.roundRect(x, y, w, h, r);
        else g.rect(x, y, w, h);
    }
    // A one pixel outline with rounded corners (a short diagonal in each corner). Call it twice, one pixel apart, for a thick one.
    void ring(int x, int y, int w, int h, uint32_t c)
    {
        g.color(c);
        const int r = (w < 14 || h < 14) ? 2 : 4;
        g.line(x + r, y, x + w - 1 - r, y);
        g.line(x + r, y + h - 1, x + w - 1 - r, y + h - 1);
        g.line(x, y + r, x, y + h - 1 - r);
        g.line(x + w - 1, y + r, x + w - 1, y + h - 1 - r);
        g.line(x + r, y, x + 1, y + 1);        g.line(x + 1, y + 1, x, y + r);
        g.line(x + w - 1 - r, y, x + w - 2, y + 1); g.line(x + w - 2, y + 1, x + w - 1, y + r);
        g.line(x + r, y + h - 1, x + 1, y + h - 2); g.line(x + 1, y + h - 2, x, y + h - 1 - r);
        g.line(x + w - 1 - r, y + h - 1, x + w - 2, y + h - 2); g.line(x + w - 2, y + h - 2, x + w - 1, y + h - 1 - r);
    }
    void frame(int x, int y, int w, int h, uint32_t c)
    {
        g.color(c);
        g.line(x, y, x + w - 1, y);
        g.line(x, y + h - 1, x + w - 1, y + h - 1);
        g.line(x, y, x, y + h - 1);
        g.line(x + w - 1, y, x + w - 1, y + h - 1);
    }
    void dot(int x, int y, int r, uint32_t c)
    {
        g.color(c);
        g.dot(x, y, r);
    }
    int width(const char* s, int font) { return g.textWidth(s, font); }
    int text(int x, int y, const char* s, int font, uint32_t c)
    {
        if (s == nullptr || s[0] == 0) return x;
        g.color(c);
        g.text(x, y + textDy(font), s, font);
        return x + g.textWidth(s, font);
    }
    void textRight(int xRight, int y, const char* s, int font, uint32_t c) { text(xRight - width(s, font), y, s, font, c); }
    void textMid(int x, int w, int y, const char* s, int font, uint32_t c) { text(x + (w - width(s, font)) / 2, y, s, font, c); }

    // A track bar: the background, then the filled part
    void bar(int x, int y, int w, int h, int percent, uint32_t fill, uint32_t back)
    {
        rect(x, y, w, h, back);
        if (percent < 0) percent = 0;
        if (percent > 100) percent = 100;
        rect(x, y, w * percent / 100, h, fill);
    }
    // A small tag: outlined (off) or filled (on). Returns its width.
    int tag(int x, int y, const char* s, bool filled, uint32_t fillColor, uint32_t textOn)
    {
        const int w = width(s, F12) + (filled ? 11 : 13);
        if (filled)
        {
            card(x, y, w, 18, fillColor);
            text(x + 5, y + 2, s, F12, textOn);
        }
        else
        {
            frame(x, y, w, 18, p.dim);
            text(x + 7, y + 2, s, F12, p.text);
        }
        return w;
    }
    // A cell with the focus look: lighter fill and a bar along its top edge
    void cell(int x, int y, int w, int h, bool focus, uint32_t normal)
    {
        card(x, y, w, h, focus ? p.sel : normal);
        if (focus) rect(x + 8, y, w - 16 > 0 ? w - 16 : w, 2, p.text); // the focus line, inset from the rounded corners
    }
    // A tile: a setting with an exact value (label 12 dim at top, value 17 Bold). Unfocused is a
    // plain panel fill; focused is a 14% ink wash and a 2px ink outline.
    void tile(int x, int y, int w, const char* label, const char* value, bool focus = false, int h = 58)
    {
        if (focus)
        {
            round(x, y, w, h, p.text, cornerFor(w, h));
            round(x + 2, y + 2, w - 4 > 0 ? w - 4 : w, h - 4 > 0 ? h - 4 : h, mixColor(p.bg, p.text, 14), cornerFor(w, h));
        }
        else round(x, y, w, h, p.panel, cornerFor(w, h));
        text(x + 12, y + 8, label, F12, p.dim);
        text(x + 12, y + 27, value, F17B, p.text);
    }

    // The top bar every page shares (Bloom): the name, then position, bars and tempo as pills, at
    // most one ink-filled state chip (the caller's, unless the guard or a latched filter pre-empts
    // it, since those two apply on every screen), then the drum chip.
    void topBar(const View& v, bool drawPos = true, const char* title = nullptr, const char* chip = nullptr)
    {
        text(16, 9, title != nullptr ? title : v.project, F17B, p.text);
        int xr = 784;
        auto plain = [&](const char* s, int w) { pill(xr - w, 8, w, 24, p.panel); textMid(xr - w, w, 11, s, F14B, p.text); xr -= w + 8; };
        auto ink = [&](const char* s, int w) { pill(xr - w, 8, w, 24, p.text); textMid(xr - w, w, 11, s, F14B, p.bg); xr -= w + 8; };
        if (drawPos) plain(v.pos, 64); else { pill(xr - 64, 8, 64, 24, p.panel); xr -= 72; }
        plain(v.bars, 70);
        char bpm[16];
        { int i = 0; for (const char* q = v.tempo; *q && i < 8; q++) bpm[i++] = *q; const char* s = " BPM"; for (; *s; s++) bpm[i++] = *s; bpm[i] = 0; }
        plain(bpm, 84);
        const char* s = v.fb[0] != 0 ? v.fb : (v.filter ? "Filter latched" : chip);
        if (s != nullptr && s[0] != 0) ink(s, width(s, F14B) + 22);
        if (v.drums[0] != 0)
        {
            const int w = width(v.drums, F14B) + 36;
            pill(xr - w, 8, w, 24, p.tL[2]);
            dot(xr - w + 15, 20, 4, p.tD[2]);
            text(xr - w + 26, 11, v.drums, F14B, p.tD[2]);
            xr -= w + 8;
        }
    }
    // A play triangle, a record dot or a stop square for the key row
    void glyph(int kind, int x, int y, uint32_t c)
    {
        if (kind == 1) { dot(x + 6, y + 6, 6, c); return; }
        if (kind == 2) { round(x, y, 12, 12, c, 3); return; }
        for (int r = 0; r < 14; r++)   // a triangle pointing right, one row at a time
        {
            const int d = r < 7 ? r : 13 - r;
            rect(x, y + r, 2 + d * 3 / 2 + 1, 1, c);
        }
    }
    // The row of eight keys under the screen: pads with a small light on top. `on` has a bit for each key shown
    // as chosen. Play, Rec and Stop carry a glyph.
    void buttons(const char* const* labels, uint8_t on = 0, int accentButton = -1, uint8_t dimMask = 0)
    {
        for (int b = 0; b < 8; b++)
        {
            const int x = b * 100 + 4;
            const char* s = labels[b];
            if (s == nullptr || s[0] == 0) { g.color(mixColor(p.bg, p.text, 4)); g.roundRect(x, 442, 92, 34, 12); continue; }
            const bool isOn = (on >> b) & 1;
            uint32_t led = p.text;
            int glyphKind = 0;
            if (s[0] == 'P' && s[1] == 'l' && s[2] == 'a' && s[3] == 'y' && s[4] == 0) { glyphKind = 3; led = p.tD[2]; }
            else if (s[0] == 'R' && s[1] == 'e' && s[2] == 'c' && s[3] == 0) { glyphKind = 1; led = p.rec; }
            else if (s[0] == 'S' && s[1] == 't' && s[2] == 'o' && s[3] == 'p' && s[4] == 0) { glyphKind = 2; led = p.rec; }
            if (b == accentButton) led = p.rec;
            const bool dimmed = (dimMask >> b) & 1;
            card(x, 442, 92, 34, isOn ? mixColor(p.panel, led, 28) : p.panel);
            rect(x + 30, 445, 32, 3, isOn ? led : mixColor(p.panel, led, glyphKind ? 55 : 22));
            const uint32_t fg = dimmed ? p.dim : p.text;
            if (glyphKind)
            {
                glyph(glyphKind == 3 ? 3 : glyphKind, x + 12, 455, led);
                text(x + 31, 453, s, F14B, fg);
            }
            else textMid(x, 92, 453, s, F14B, b == accentButton ? p.rec : fg);
        }
    }
    // The line above the buttons, with its text
    void hint(const char* s)
    {
        text(16, 412, s, F14, p.text);
    }
    // A row of equal-width segmented choice pills (Off/On, Line/Mic/Pads, and the like); `on` is the
    // chosen index. `offFill` overrides the unselected fill (default p.panel) for a caller whose own
    // backdrop is p.panel itself, where a plain p.panel pill would be invisible against it.
    void pills(int x, int y, const char* const* labels, int count, int on, int w, int h = 30, uint32_t offFill = 0)
    {
        const uint32_t off = offFill ? offFill : p.panel;
        for (int i = 0; i < count; i++)
        {
            const int px = x + i * (w + 6);
            const bool sel = i == on;
            round(px, y, w, h, sel ? p.text : off, h / 2 < 15 ? h / 2 : 15);
            textMid(px, w, y + (h - 17) / 2, labels[i], F14B, sel ? p.bg : p.text);
        }
    }

    Gfx& g;
    const Palette& p;
};
} // namespace ft

#endif /* FT_PEN_H_ */
