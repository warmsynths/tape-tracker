#ifndef FT_GFX_H_
#define FT_GFX_H_

#include <stdint.h>

namespace ft
{
// What the screens draw with. The firmware implements it on the display chip, the web emulator
// on a canvas. Coordinates are pixels on the 800 x 480 screen. Colours are 0xRRGGBB.
class Gfx
{
  public:
    virtual ~Gfx() {}
    virtual void color(uint32_t rgb) = 0;
    virtual void rect(int x, int y, int w, int h) = 0;           // filled, in the current colour
    // A filled rectangle with rounded corners of radius r (r >= 1) covering the same area as rect(x, y, w, h).
    virtual void roundRect(int x, int y, int w, int h, int /*r*/) { rect(x, y, w, h); }
    virtual void line(int x0, int y0, int x1, int y1) = 0;       // one pixel wide
    virtual void dot(int x, int y, int radius) = 0;              // filled circle
    // Draws text with its top left at (x, y). `font` is 0 to 4, the five font slots.
    virtual void text(int x, int y, const char* s, int font) = 0;
    // Width in pixels the text will take (the sum of the glyph advances).
    virtual int textWidth(const char* s, int font) = 0;
    // Draws many equal-width vertical bars with the current colour (a waveform). `heights` are
    // pixel heights, centred on `cy`, bar `i` is at x0 + i * step, `barWidth` wide.
    virtual void bars(int x0, int cy, int step, int barWidth, const uint8_t* heights, int count) = 0;
    // How see-through the next fills are, 0 to 255. Always put it back to 255 straight after use.
    virtual void alpha(int /*a*/) {}
    // Draws a waveform bitmap (see Mask.h) with its top left at (x, y) in the current colour.
    virtual void mask(int /*slot*/, int /*x*/, int /*y*/, int /*w*/, int /*h*/) {}
};

// Colour roles used by the screens: the design's 17 roles (docs/design). Filled from the
// Tracker's theme on the device, so a custom theme recolours everything.
struct Palette
{
    uint32_t bg;       // screen ground
    uint32_t top;      // top bar
    uint32_t topText;  // top-bar text
    uint32_t frame;    // hairlines, button strip, panel edge
    uint32_t text;     // primary text, playhead, focus line
    uint32_t dim;      // captions, outlined tags, off states
    uint32_t cell;     // button cells
    uint32_t sel;      // selected track, field, row, slot
    uint32_t panel;    // track headers, fields, panels
    uint32_t rec;      // record only
    uint32_t meter;    // level meters, GLT and ON tags, activity
    uint32_t track;    // meter and bar backgrounds
    uint32_t wave;     // waveform
    uint32_t waveBg;   // lane audio area
    uint32_t waveOff;  // muted or trimmed audio
    uint32_t marker;   // loop region and markers, mute on
    uint32_t warn;     // memory and feedback warnings, unsaved mark, bypass
    uint32_t t[4];     // the four track colours (the mid tint: normal hits, meters)
    uint32_t tD[4];    // the same hues, deep (accents, waveforms, the number disc)
    uint32_t tL[4];    // the same hues, light (a track's pad: a faint wash of the hue over the ground)
    uint32_t ih[8];    // the Instrument Sequencer's 8 instrument colours (the design's HK order); ih[0..3] are the same hues as t[0..3]
    uint32_t ihD[8];   // the same hues, deep
    uint32_t ihL[8];   // the same hues, light
};

// The design places text by the top of its line box; the Tracker's font bitmaps have their own
// space above the capitals. Add this to the design's y to draw a font so the letters land on the
// same rows as in the design (fonts: 14 Regular, 17 Regular, 14 Bold, 17 Bold, 12 Regular).
inline int textDy(int font)
{
    static const int dy[5] = { -3, -4, -3, -4, -1 };
    return dy[font < 0 || font > 4 ? 0 : font];
}

// The corner radius of a card or pad by its size: big pads are well rounded, small cells less, tiny things square
inline int cornerFor(int w, int h)
{
    const int m = w < h ? w : h;
    if (m >= 48) return 14;
    if (m >= 28) return 10;
    if (m >= 18) return 6;
    return 0;
}

// ---- Themes (the Bloom direction, docs/design/Four-Track Recorder Design Bloom.zip)
// Each theme is a ground, a pad colour, an ink, a dimmer ink, a record red and four track hues. Every hue has
// three tints: light for its pad, mid for normal hits and meters, deep for accents and waveforms.
constexpr int kThemeCount = 6;
inline const char* themeName(int id)
{
    static const char* const n[kThemeCount] = { "Dusk", "Midnight", "Ember", "Moss", "Neon", "Tracker" };
    return n[id < 0 || id >= kThemeCount ? 0 : id];
}
inline uint32_t mixColor(uint32_t a, uint32_t b, int percent) // percent of b
{
    uint32_t out = 0;
    for (int sh = 0; sh <= 16; sh += 8)
    {
        const int x = (int)((a >> sh) & 255u), y = (int)((b >> sh) & 255u);
        out |= (uint32_t)((x * (100 - percent) + y * percent + 50) / 100) << sh;
    }
    return out;
}
inline Palette themePalette(int id)
{
    // h[0..3] are the four track colours; h[4..7] are the Instrument Sequencer's remaining four
    // instrument colours (design: or, li, mi, sk, ro, gr, cy, sa).
    struct Def { uint32_t bg, panel, ink, dim, rec, h[8]; };
    static const Def defs[kThemeCount] = {
        { 0x1d1a22, 0x2c2833, 0xf1ebe0, 0xa39bab, 0xe8505b, { 0xf29e6b, 0xe8b04a, 0x4fb3a6, 0x8f9cf0, 0xec7fa6, 0x96cf6a, 0x5bb4ec, 0xd9c48f } },
        { 0x12161f, 0x1f2533, 0xeef1f6, 0x98a1b3, 0xf0506e, { 0xffb05c, 0xb5d64a, 0x4cc3d9, 0xa78bfa, 0xff7eb6, 0x6fdc8c, 0x5aa9ff, 0xe6cf8b } },
        { 0x1a1514, 0x2a2220, 0xf3e9df, 0xa8978b, 0xe5484d, { 0xf2a541, 0x9fb35a, 0x5fa8a0, 0xc48bc4, 0xe07a8a, 0x7fbf6a, 0x6c9fd6, 0xcdb889 } },
        { 0x141a17, 0x222b26, 0xeef2ea, 0x99a69c, 0xe25d4e, { 0xf2b880, 0xe9d26a, 0x6cc4b0, 0xb2a4f0, 0xef8fb0, 0xa6d977, 0x72b6e8, 0xd8c79a } },
        { 0x17121f, 0x271f32, 0xf4eefb, 0xa69bb5, 0xff4a3d, { 0xf78bff, 0xffd23f, 0x3fd6e8, 0xb38cff, 0xff6f91, 0x7dff8a, 0x4d9dff, 0xffe9a8 } },
        // the Tracker's own colours (the flat original look)
        { 0x15130f, 0x221f19, 0xe6dcc3, 0x91876f, 0xd9503f, { 0xd0a35a, 0x7fa996, 0x8e9fc6, 0xb394c2, 0xc98a8a, 0x9db36e, 0x79a7b8, 0xbfae84 } },
    };
    const Def& d = defs[id < 0 || id >= kThemeCount ? 0 : id];
    Palette p{};
    p.bg = d.bg; p.top = d.bg; p.topText = d.ink; p.text = d.ink; p.dim = d.dim; p.panel = d.panel; p.cell = d.panel; p.rec = d.rec;
    p.frame = mixColor(d.bg, d.ink, 16);
    p.sel = mixColor(d.panel, d.ink, 12);
    p.track = mixColor(d.bg, d.ink, 10);
    p.waveBg = mixColor(d.bg, d.panel, 55);
    p.waveOff = mixColor(d.bg, d.ink, 22);
    p.wave = mixColor(d.panel, d.ink, 55);
    p.meter = d.h[2];
    p.marker = d.h[0];
    p.warn = d.h[1];
    for (int i = 0; i < 4; i++)
    {
        p.t[i] = d.h[i];
        p.tD[i] = mixColor(d.h[i], 0xffffff, 40);
        p.tL[i] = mixColor(d.bg, d.h[i], 20);
    }
    if (id == 0)
    {
        // Dusk's tints are set by hand in the design
        static const uint32_t deep[4] = { 0xffc6a2, 0xffd27a, 0x8fe0d4, 0xc2cbff }, light[4] = { 0x3c2e2a, 0x3a3122, 0x1f3634, 0x2a2d45 };
        for (int i = 0; i < 4; i++) { p.tD[i] = deep[i]; p.tL[i] = light[i]; }
    }
    for (int i = 0; i < 8; i++)
    {
        p.ih[i] = i < 4 ? p.t[i] : d.h[i];
        p.ihD[i] = i < 4 ? p.tD[i] : mixColor(d.h[i], 0xffffff, 40);
        p.ihL[i] = i < 4 ? p.tL[i] : mixColor(d.bg, d.h[i], 20);
    }
    return p;
}
// The default look
inline Palette designPalette() { return themePalette(0); }
} // namespace ft

#endif /* FT_GFX_H_ */
