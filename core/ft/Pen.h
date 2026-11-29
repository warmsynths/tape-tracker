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
    // A card, field, cell or tag: rounded (radius 6) when it is at least 18 x 18, square otherwise. Full-width
    // bands and list rows stay square (use rect).
    void card(int x, int y, int w, int h, uint32_t c)
    {
        if (w <= 0 || h <= 0) return;
        g.color(c);
        if (w >= 18 && h >= 18) g.roundRect(x, y, w, h, 6);
        else g.rect(x, y, w, h);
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

    // The top bar every page shares (design 4.1)
    void topBar(const View& v)
    {
        rect(0, 0, 800, 32, p.top);
        rect(0, 31, 800, 1, p.frame);
        int x = text(12, 7, v.project, F17B, p.topText);
        if (v.unsaved) rect(x + 7, 13, 6, 6, p.warn);
        static const int seps[4] = { 140, 240, 322, 446 };
        for (int i = 0; i < 4; i++) rect(seps[i], 8, 1, 16, p.frame);
        text(150, 10, "BPM", F12, p.dim);
        text(180, 7, v.tempo, F17B, p.topText);
        text(250, 10, "BARS", F12, p.dim);
        text(286, 7, v.bars, F17B, p.topText);
        text(332, 10, "POS", F12, p.dim);
        text(362, 7, v.pos, F17B, p.topText);
        text(456, 10, "IN", F12, p.dim);
        text(474, 8, v.input, F14, p.topText);
        if (v.monitor)
        {
            rect(540, 7, width("MON", F12) + 5, 18, p.topText);
            text(542, 9, "MON", F12, p.top);
        }
        else
        {
            frame(540, 7, width("MON OFF", F12) + 5, 18, p.dim);
            text(542, 9, "MON OFF", F12, p.dim);
        }
        int cx = 610;
        if (v.filter)
        {
            card(cx, 7, width("FILTER", F12) + 11, 18, p.marker);
            text(cx + 5, 9, "FILTER", F12, p.bg);
            cx += width("FILTER", F12) + 17;
        }
        if (v.click)
        {
            rect(cx, 7, width("CLICK", F12) + 11, 18, p.meter);
            text(cx + 5, 9, "CLICK", F12, p.bg);
        }
        if (v.wait)
        {
            const int wx = v.click ? cx + width("CLICK", F12) + 17 : cx;
            rect(wx, 7, width("WAIT", F12) + 11, 18, p.marker);
            text(wx + 5, 9, "WAIT", F12, p.bg);
        }
        if (v.fb[0] != 0)
        {
            rect(716, 7, width(v.fb, F12) + 12, 18, p.warn);
            text(722, 9, v.fb, F12, p.bg);
        }
    }
    // The row of eight buttons under the screen; `on` has a bit for each button shown as chosen
    void buttons(const char* const* labels, uint8_t on = 0, int accentButton = -1, uint8_t dimMask = 0)
    {
        rect(0, 440, 800, 40, p.frame);
        for (int b = 0; b < 8; b++)
        {
            cell(b * 100 + 1, 441, 97, 39, (on >> b) & 1, p.cell);
            if (labels[b] != nullptr && labels[b][0] != 0)
                textMid(b * 100 + 1, 97, 451, labels[b], F14, b == accentButton ? p.rec : ((dimMask >> b) & 1) ? p.dim : p.text);
        }
    }
    // The line above the buttons, with its text
    void hint(const char* s)
    {
        rect(0, 400, 800, 1, p.frame);
        text(14, 412, s, F14, p.text);
    }

    Gfx& g;
    const Palette& p;
};
} // namespace ft

#endif /* FT_PEN_H_ */
