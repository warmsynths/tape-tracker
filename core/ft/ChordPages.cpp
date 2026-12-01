// The Harmony page (Bloom C3): key, scale, style, voicing, octave and humanise as rows of pads.
#include "App.h"
#include "Pen.h"
#include "MiniFmt.h"
#include "Chords.h"

namespace ft
{
namespace
{
int clampq(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
// the chord field behind each row of the page (the sound has its own page)
const int kRowField[6] = { 0, 1, 2, 4, 5, 6 };
} // namespace

void App::harmonyKey(int k)
{
    if (k == kUp) harmRow = clampq(harmRow - 1, 0, 5);
    else if (k == kDown) harmRow = clampq(harmRow + 1, 0, 5);
    else if (k == kLeft || k == kRight) { chField = kRowField[harmRow]; chordsJog(k == kRight ? 1 : -1); refresh(true); return; }
    else if (k == kB1) { chordsOff(); if (!padsChords) { hal.padsReleaseAll(); padsChords = true; } }
    else if (k == kB4) { if (chSound >= kSynthPresets) chSound = sndPreset; open(Screen::Sound); return; }
    else if (k == kB7 || (k == kB3 && shift)) // B7 Reset, or the design's Shift + B3
    {
        chordsReleaseAll();
        latchedMods = 0;
        updateMods();
        const uint8_t keep = chords.cfg.key;
        chords.init();
        chords.cfg.key = keep;
        chords.rebuild();
        soundMark();
    }
    else if (k == kB8 || k == kNote) { open(Screen::Chords); return; }
    refresh(true);
}

void App::harmonyJog(int delta)
{
    chField = kRowField[harmRow];
    chordsJog(delta);
    refresh(true);
}

void App::drawHarmony(Pen& p)
{
    const Palette& c = pal;
    const ChordCfg& cc = chords.cfg;
    p.topBar(model, true, "Chords - Harmony");
    char s1[100];
    fmt(s1, sizeof s1, "%s %s, %s style, %s voicing, octave %d.", Chords::keyName(cc.key), Chords::scaleName(cc.scale), Chords::styleName(cc.style), Chords::voicingName((int)cc.voicing), 3 + (int)cc.octave);
    p.text(16, 48, s1, F17B, c.text);
    p.text(16, 72, "Change the key and every chord moves with it. What you have recorded stays as it is.", F14, c.dim);
    auto row = [&](int y, const char* label, int count, int first, int w, int on, bool foc, const char* (*name)(int)) {
        if (foc) p.card(8, y - 6, 784, 48, mixColor(c.bg, c.text, 6));
        p.text(16, y + 9, label, F14B, c.text);
        for (int i = 0; i < count; i++)
        {
            const int x = 110 + i * (w + 6);
            const bool sel = first + i == on;
            p.round(x, y, w, 36, sel ? c.text : c.panel, 12);
            p.textMid(x, w, y + 9, name(first + i), F14B, sel ? c.bg : c.text);
        }
    };
    // key: twelve pills
    row(108, "Key", 12, 0, 50, cc.key, harmRow == 0, [](int i) { return Chords::keyName(i); });
    // the others show a window of up to six choices round the chosen one
    auto windowFirst = [](int on, int total, int show) { int f = on - show / 2; if (f < 0) f = 0; if (f > total - show) f = total - show; return f < 0 ? 0 : f; };
    {
        const int show = kScaleCount < 6 ? kScaleCount : 6;
        row(164, "Scale", show, windowFirst(cc.scale, kScaleCount, show), 106, cc.scale, harmRow == 1, [](int i) { return Chords::scaleName(i); });
    }
    {
        const int show = kStyleCount < 6 ? kStyleCount : 6;
        row(220, "Style", show, windowFirst(cc.style, kStyleCount, show), 106, cc.style, harmRow == 2, [](int i) { return Chords::styleName(i); });
    }
    row(276, "Voicing", kVoicings, 0, 106, (int)cc.voicing, harmRow == 3, [](int i) { return Chords::voicingName(i); });
    {
        static const char* const oct[5] = { "1", "2", "3", "4", "5" };
        (void)oct;
        row(332, "Octave", 5, 0, 106, (int)cc.octave + 2, harmRow == 4, [](int i) { static char b[4]; fmt(b, sizeof b, "%d", 1 + i); return (const char*)b; });
    }
    // humanise: a bar, kept compact so the sentence below still fits (the frames don't carry this row)
    {
        const int y = 368;
        const bool foc = harmRow == 5;
        p.text(16, y + 1, "Humanise", F14B, foc ? c.text : c.dim);
        p.round(110, y + 4, 500, 6, mixColor(c.bg, c.text, 22), 3);
        p.round(110, y + 4, 500 * cc.humanise / 100 > 6 ? 500 * cc.humanise / 100 : 6, 6, foc ? c.text : mixColor(c.bg, c.text, 55), 3);
        char b[12]; fmt(b, sizeof b, "%d%%", (int)cc.humanise);
        p.text(624, y + 1, b, F14B, c.text);
    }
    p.text(16, 396, "Up and Down pick a row, the jog or Left and Right change it.", F14B, c.text);
    p.text(16, 418, "The pads keep playing so you hear each change.", F12, c.dim);
    const char* l[8] = { padsChords ? "Pads: on" : "Pads: off", "", "", "Sound", "Harmony", "", "Reset", "Back" };
    p.buttons(l, (uint8_t)(16 | (padsChords ? 1 : 0)));
}
} // namespace ft
