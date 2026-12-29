// Drawing of the pages (every screen except the main one) into a Canvas, laid out exactly as
// in the design (docs/design, frames 4.2 to 4.13). Coordinates are the design's.
#include "App.h"
#include "Roles.h"
#include "Pen.h"
#include "loop_fill.h"
#include "BuildId.h"
#include "Mask.h"
#include "dsp/Drums.h"
#include "SoundArt.h"
#include <math.h>

namespace ft
{
namespace
{
const char* const kWindowName[5] = { "Off", "30 ms", "60 ms", "100 ms", "150 ms" };
const char* const kPreRollName[5] = { "0 ms", "60 ms", "120 ms", "250 ms", "500 ms" };
const char* const kRoundName[3] = { "Off", "0.1 BPM", "1 BPM" };
const char* const kFxName[(int)FxType::kCount] = { "Empty slot", "Jump back", "Jump back 2", "Stutter", "Reverse", "Pitch", "Bit-crush", "Overdrive", "Pan", "Low-pass", "High-pass", "Volume", "Random jumps", "Pitch steps" };
const char* const kSourceName[4] = { "Line", "Mic low", "Mic high", "Pads" };

void fxValue(const FxSlot& s, char* out, size_t n)
{
    char detail[24] = {};
    switch (s.type)
    {
        case FxType::Pitch: fmt(detail, sizeof detail, "%s%d st", s.semis < 0 ? "-" : "+", s.semis < 0 ? -s.semis : s.semis); break;
        case FxType::PitchSteps:
        {
            static const char* const names[5] = { "Mixed", "Fifths", "Octaves", "Thirds", "Sevenths" };
            fmt(detail, sizeof detail, "%s", names[s.semis < 0 || s.semis > 4 ? 0 : s.semis]);
            break;
        }
        case FxType::Stutter: fmt(detail, sizeof detail, "1/%d", s.amount < 25 ? 2 : s.amount < 50 ? 4 : s.amount < 75 ? 8 : 16); break;
        case FxType::Crush: case FxType::Drive: case FxType::LowPass: case FxType::HighPass: case FxType::Volume:
            fmt(detail, sizeof detail, "%d%%", s.amount); break;
        case FxType::Pan: { const int p = (int)s.amount - 100; fmt(detail, sizeof detail, "%s%d", p < 0 ? "L " : (p > 0 ? "R " : "C"), p < 0 ? -p : p); break; }
        default: break;
    }
    if (s.type == FxType::None) { out[0] = 0; return; }
    if (s.chance >= 100) fmt(out, n, "%s%s", detail, detail[0] ? ", always" : "always");
    else fmt(out, n, "%s%s%d%% of slices", detail, detail[0] ? ", " : "", s.chance);
}

void ms(char* out, size_t n, uint32_t frames, uint32_t rate)
{
    fmt(out, n, "%u ms", (unsigned)((uint64_t)frames * 1000 / (rate ? rate : 1)));
}

void dbText(char* out, size_t n, int tenths)
{
    const int a = tenths < 0 ? -tenths : tenths;
    fmt(out, n, "%s%d.%d dB", tenths < 0 ? "-" : "", a / 10, a % 10);
}
} // namespace

void App::buildPage()
{
    page.clear();
    Pen p(page, pal);
    if (current != Screen::Tempo) p.rect(0, 0, 800, 480, pal.bg);
    switch (current)
    {
        case Screen::Tempo: drawTempo(p); break;
        case Screen::Editor: drawEditor(p); break;
        case Screen::Glitch: drawGlitch(p); break;
        case Screen::Master: drawMaster(p); break;
        case Screen::Input: drawInput(p); break;
        case Screen::Project: drawProject(p); break;
        case Screen::NameEntry: drawNameEntry(p); break;
        case Screen::Settings: drawSettings(p); break;
        case Screen::Export: drawExport(p); break;
        case Screen::Pads: drawPads(p); break;
        case Screen::Memory: drawMemory(p); break;
        case Screen::Mixer: drawMixer(p); break;
        case Screen::PadSample: drawPadSample(p); break;
        case Screen::Chords: drawChords(p); break;
        case Screen::Play: drawPlayView(p); break;
        case Screen::Fx: drawFx(p); break;
        case Screen::ArmLevel: drawArmLevel(p); break;
        case Screen::Role: drawRole(p); break;
        case Screen::RoleSound: drawRoleSound(p); break;
        case Screen::Filter: drawFilter(p); break;
        case Screen::Sound: drawSound(p); break;
        case Screen::Seq: drawSeq(p); break;
        case Screen::SeqStep: drawSeqStep(p); break;
        case Screen::SeqLib: drawSeqLib(p); break;
        case Screen::SeqInfo: drawSeqInfo(p); break;
        case Screen::SeqVoice: drawSeqVoice(p); break;
        case Screen::SeqHuman: drawSeqHuman(p); break;
        case Screen::SeqMidi: drawSeqMidi(p); break;
        case Screen::SeqPat: drawSeqPat(p); break;
        case Screen::SeqChain: drawSeqChain(p); break;
        case Screen::SeqPrint: drawSeqPrint(p); break;
        case Screen::RecReady: drawReady(p); break;
        case Screen::LoopEdit: drawLoopEdit(p); break;
        case Screen::Harmony: drawHarmony(p); break;
        case Screen::InstrumentHome: drawInstrumentHome(p); break;
        case Screen::InstrumentPick: drawInstrumentPick(p); break;
        case Screen::BeatLibrary: drawInstrumentLibrary(p); break;
        case Screen::InstrumentSeq: drawInstrumentSeq(p); break;
        case Screen::PatternBank: drawPatternBank(p); break;
        case Screen::InstrumentMix: drawInstrumentMix(p); break;
        case Screen::Song: drawSong(p); break;
        case Screen::InstrumentExport: drawInstrumentExport(p); break;
        case Screen::InstrumentPerform: drawInstrumentPerform(p); break;
        case Screen::Calibrate: drawCalibrate(p); break;
        case Screen::Sets: drawSets(p); break;
        case Screen::SoundAdv: drawSoundAdv(p); break;
        case Screen::Load: drawLoad(p); break;
        case Screen::Resample: drawResample(p); break;
        case Screen::Device: if (fwUpdating) drawFirmwareUpdate(p); else drawDevice(p); break;
        default: break;
    }
    if (instrHeld && inInstrumentWorld()) drawInstrHeldOverlay(p); // design H3
    if (popupKind != Popup::None)
    {
        popupPage.clear();
        Pen pn(popupPage, pal);
        drawPopup(pn);
    }
}

static void heading(Pen& p, const View& v, const char* name, int /*y*/ = 40)
{
    // Bloom: the page's own name takes the top bar's name slot (the project name shows on Home only)
    p.topBar(v, true, name);
}

//--------------------------------------------------------------------------------------------
// 4.2 Starting tempo: a panel over the home screen
void App::drawTempo(Pen& p)
{
    const bool set_ = set.tempoTenths > 0;
    p.rect(0, 228, 800, 172, pal.panel);
    p.rect(0, 228, 800, 2, pal.text);
    p.text(14, 240, "Before the first take", F17B, pal.text);
    p.text(14, 262, "Set once per project. Free lets the first take decide the tempo.", F12, pal.dim);
    // The overlay's own backdrop is pal.panel, so an unfocused tile or pill drawn in plain pal.panel
    // would be invisible against it (only the focused ink-wash tile would show). A light wash over
    // panel keeps every one of them a real, visible card at rest; the focused tile stands out more.
    const uint32_t cellFill = mixColor(pal.panel, pal.text, 10);
    const char* freeSet[2] = { "Free", "Set" };
    p.pills(14, 284, freeSet, 2, set_ ? 1 : 0, 70, 30, cellFill);
    const bool tempoFocus = set_ && sRow == 0;
    p.round(166, 280, 280, 58, tempoFocus ? mixColor(pal.panel, pal.text, 14) : cellFill, 14);
    if (tempoFocus) { p.ring(166, 280, 280, 58, pal.text); p.ring(167, 281, 278, 56, pal.text); }
    p.text(178, 288, "Tempo", F12, pal.dim);
    char b[24];
    if (set_) fmt(b, sizeof b, "%u.%u BPM", set.tempoTenths / 10, set.tempoTenths % 10);
    else fmt(b, sizeof b, "Free");
    p.text(178, 306, b, F17B, set_ ? pal.text : pal.dim);
    static const char* const countName[5] = { "Off", "1 beat", "2 beats", "4 beats", "8 beats" };
    p.round(462, 280, 280, 58, sRow == 1 ? mixColor(pal.panel, pal.text, 14) : cellFill, 14);
    if (sRow == 1) { p.ring(462, 280, 280, 58, pal.text); p.ring(463, 281, 278, 56, pal.text); }
    p.text(474, 288, "Count-in", F12, pal.dim);
    p.text(474, 306, countName[set.countIdx > 4 ? 4 : set.countIdx], F17B, pal.text);
    p.round(14, 344, 197, 52, sRow == 2 ? mixColor(pal.panel, pal.text, 14) : cellFill, 14);
    if (sRow == 2) { p.ring(14, 344, 197, 52, pal.text); p.ring(15, 345, 195, 50, pal.text); }
    p.text(26, 350, "Wait for sound", F12, pal.dim);
    char w[24];
    if (set.waitSound) fmt(w, sizeof w, "On at %d dB", (int)set.waitDb);
    else fmt(w, sizeof w, "Off");
    p.text(26, 368, w, F17B, pal.text);
    const bool barsOn = set_;
    p.round(226, 344, 150, 52, set_ && sRow == 3 ? mixColor(pal.panel, pal.text, 14) : cellFill, 14);
    if (set_ && sRow == 3) { p.ring(226, 344, 150, 52, pal.text); p.ring(227, 345, 148, 50, pal.text); }
    p.text(238, 350, "Bars", F12, pal.dim);
    char bb[24];
    if (!set_) fmt(bb, sizeof bb, "-");
    else if (set.bars == 0) fmt(bb, sizeof bb, "Off");
    else fmt(bb, sizeof bb, "%d (%d s)", (int)set.bars, (int)((set.bars * 2400u + set.tempoTenths / 2) / set.tempoTenths));
    p.text(238, 368, bb, F17B, barsOn ? pal.text : pal.dim);
    char s1[110];
    if (set_)
    {
        char barsPhrase[32];
        if (set.bars == 0) fmt(barsPhrase, sizeof barsPhrase, "Stop ends it");
        else fmt(barsPhrase, sizeof barsPhrase, "%d bars", (int)set.bars);
        fmt(s1, sizeof s1, "Tempo %u.%u, a %s count-in, then %s.", set.tempoTenths / 10, set.tempoTenths % 10, countName[set.countIdx > 4 ? 4 : set.countIdx], barsPhrase);
    }
    else fmt(s1, sizeof s1, "Free tempo - the first take sets it.");
    p.text(394, 346, s1, F14B, pal.text);
    p.text(394, 368, "Left and Right pick a box, jog changes it. B3 switches Wait for sound.", F12, pal.dim);
}

//--------------------------------------------------------------------------------------------
// 4.4 Part Editor
void App::drawEditor(Pen& p)
{
    char title[48];
    { char nm[24]; trackLabel(editTrack, nm, sizeof nm); fmt(title, sizeof title, "Edit - Track %d %s", editTrack + 1, nm); }
    p.topBar(model, true, title);
    const uint32_t td = pal.tD[editTrack & 3], tl = pal.tL[editTrack & 3];
    const TrackCfg& c = hal.bank().cfg[editTrack];
    const uint32_t rate = hal.sampleRate();
    const uint32_t loop = session.loopFrames();
    char b[100];
    const int tw = p.tag(16, 41, sourceName(trackSource[editTrack]), false, 0, 0);
    static const char* const zoomName[4] = { "whole loop", "1/4", "1/16", "1/64" };
    fmt(b, sizeof b, "Grid %s - Snap 0 %s - Zoom %s", gridName(set.gridIdx), set.snapZero ? "on" : "off", editFieldIdx >= 4 ? zoomName[0] : zoomName[editZoom]);
    p.text(16 + tw + 12, 44, b, F12, pal.dim);
    p.text(600, 42, "Loop Mode", F12, pal.dim);
    p.text(670, 40, set.loopOnce ? "Play once" : "Repeat", F14, pal.text);

    // waveform, zoomed around the field being edited
    if (editWaveDirty) const_cast<App*>(this)->computeEditWave();
    p.card(20, 64, 760, 200, tl);
    p.g.color(td);
    if (set.waveBitmap) p.g.mask(kPageMaskSlot, 20, 64, kPageMaskW, kPageMaskH);
    else
    {
        uint8_t h[150];
        for (int i = 0; i < 150; i++)
        {
            int m = 0;
            for (int k = 0; k < 5; k++) if (editWave[i * 5 + k] > m) m = editWave[i * 5 + k];
            h[i] = (uint8_t)(2 + m * 170 / 255);
        }
        p.g.bars(25, 164, 5, 4, h, 150);
    }
    if (loop > 0)
    {
        const uint32_t ws = zoomStart(), span = zoomSpan();
        auto xOf = [&](int64_t pos) -> int {
            int64_t x = 20 + (pos - (int64_t)ws) * 760 / (int64_t)span;
            return x < 20 ? 20 : (x > 780 ? 780 : (int)x);
        };
        if (set.gridIdx > 0)
        {
            const uint32_t gs = gridFrames();
            if (span / gs <= 140)
                for (uint32_t pos = ((ws + gs - 1) / gs) * gs; pos < ws + span; pos += gs) p.rect(xOf(pos), 258, 1, 6, pal.dim);
        }
        const uint32_t end = c.trimEnd > loop ? loop : c.trimEnd;
        const int x0 = xOf(c.trimStart), x1 = xOf(end);
        p.g.alpha(170);
        p.rect(20, 64, x0 - 20 > 0 ? x0 - 20 : 0, 200, pal.bg);
        p.rect(x1, 64, 780 - x1 > 0 ? 780 - x1 : 0, 200, pal.bg);
        p.g.alpha(255);
        // the tab sits inside the card's own bottom edge, at y 238-256: the settings tiles start
        // right at y 260, and the old y 268 put the tab's "start"/"end" text under them - the tile
        // drawn afterward painted straight over it, confirmed by pixel-cropping the rendered canvas
        // (no pill or text survived at the old position, just the tile's own label).
        if (c.trimStart >= ws && c.trimStart <= ws + span) { p.rect(x0, 60, 3, 178, pal.text); p.pill(x0, 238, 46, 18, pal.text); p.textMid(x0, 46, 240, "start", F12, pal.bg); }
        if (end >= ws && end <= ws + span) { p.rect(x1 - 3, 60, 3, 178, pal.text); p.pill(x1 - 40, 238, 40, 18, pal.text); p.textMid(x1 - 40, 40, 240, "end", F12, pal.bg); }
        if (c.fadeIn > 0 && c.trimStart + c.fadeIn <= ws + span && c.trimStart + c.fadeIn >= ws) p.rect(xOf(c.trimStart + c.fadeIn), 64, 2, 24, td);
        if (c.fadeOut > 0 && end > c.fadeOut && end - c.fadeOut >= ws && end - c.fadeOut <= ws + span) p.rect(xOf(end - c.fadeOut), 64, 2, 24, td);
    }

    const int32_t off = userOffset[editTrack];
    const int offMs = (int)((off < 0 ? -(int64_t)off : (int64_t)off) * 1000 / (int)rate);
    const char* names[6] = { "Trim start", "Trim end", "Fade in", "Fade out", "Normalize", "Offset" };
    char v[6][24];
    ms(v[0], 24, c.trimStart, rate);
    ms(v[1], 24, (c.trimEnd > loop ? loop : c.trimEnd), rate);
    ms(v[2], 24, c.fadeIn, rate);
    ms(v[3], 24, c.fadeOut, rate);
    if (c.gain > 1.005f || c.gain < 0.995f) fmt(v[4], 24, "Applied");
    else
    {
        const int16_t* dd = partData[editTrack];
        const uint16_t pk = (dd != nullptr && loop > 0) ? loopPeakBlock(dd, loop, 0, (int)loop) : 0;
        fmt(v[4], 24, "peak %d dB", pk > 0 ? ampToDb((float)pk * c.gain / 32768.0f) : -60);
    }
    fmt(v[5], 24, "%s%d ms", off < 0 ? "-" : "+", offMs);
    for (int i = 0; i < 6; i++)
    {
        const int x = 16 + i * 129, y = 260;
        const bool f = i == editFieldIdx;
        p.round(x, y, 122, 58, f ? mixColor(pal.panel, pal.text, 14) : pal.panel, 14);
        if (f) { p.ring(x, y, 122, 58, pal.text); p.ring(x + 1, y + 1, 120, 56, pal.text); }
        p.text(x + 12, y + 8, names[i], F12, pal.dim);
        p.text(x + 12, y + 26, v[i], F17B, pal.text);
    }
    if (set.loopOnce) fmt(b, sizeof b, "Offset %s%d ms. In Play once, anything past the loop end is cut off.", off < 0 ? "-" : "+", offMs);
    else fmt(b, sizeof b, "Offset %s%d ms. In Repeat, the end of the part wraps to the start.", off < 0 ? "-" : "+", offMs);
    p.text(16, 336, b, F14B, pal.text);
    fmt(b, sizeof b, "Jog moves it, Shift+jog by 1 ms. Left/Right pick the field. Undo steps: %d.", editHist);
    p.text(16, 358, b, F12, pal.dim);
    const char* l[8] = { "Audition", "Normalize", "Undo", "Redo", set.snapZero ? "Snap 0 on" : "Snap 0 off", "Trim silence", "Cancel", "Done" };
    p.buttons(l, auditioning ? 1 : 0);
}

//--------------------------------------------------------------------------------------------
// 4.5 Glitch and live effects: four columns, four slots each
void App::drawGlitch(Pen& p)
{
    p.topBar(model, true, "Glitch");
    for (int t = 0; t < 4; t++)
    {
        const TrackCfg& c = hal.bank().cfg[t];
        const bool has = session.hasPart(t);
        const int y = 44 + t * 76;
        const uint32_t td = pal.tD[t], tl = pal.tL[t], tm = pal.t[t];
        const bool sel = t == gTrack;
        p.card(16, y, 124, 68, tl);
        if (sel) { p.ring(16, y, 124, 68, pal.text); p.ring(17, y + 1, 122, 66, pal.text); }
        p.dot(40, y + 22, 12, td);
        { char n[2] = { (char)('1' + t), 0 }; p.textMid(28, 24, y + 13, n, F14B, pal.bg); }
        char nm[24];
        trackLabel(t, nm, sizeof nm);
        p.text(60, y + 12, nm, F14B, pal.text);
        if (c.mute) p.text(28, y + 42, "Muted", F12, pal.dim);
        else if (sel) p.text(28, y + 42, "Selected", F12, pal.dim);
        if (!has)
        {
            p.card(148, y, 580, 68, mixColor(pal.bg, pal.text, 5));
            p.textMid(148, 580, y + 24, "No take yet, nothing to play with", F14, pal.dim);
        }
        else
        {
            for (int s = 0; s < 4; s++)
            {
                const FxSlot& f = c.slot[s];
                const int x = 148 + s * 146;
                const bool held = c.held[s], lat = f.on;
                p.round(x, y, 140, 68, held ? tm : (lat ? mixColor(pal.bg, tm, 30) : pal.panel), 14);
                if (lat) { p.ring(x, y, 140, 68, td); p.ring(x + 1, y + 1, 138, 66, td); }
                const uint32_t fg = held ? pal.bg : pal.text;
                p.text(x + 14, y + 14, kFxName[(int)f.type], F14B, fg);
                if (f.type != FxType::None)
                {
                    char v[32];
                    fxValue(f, v, sizeof v);
                    p.text(x + 14, y + 38, v, F12, held ? pal.bg : pal.dim);
                }
            }
        }
        p.round(736, y, 48, 68, c.mute ? pal.text : pal.panel, 14);
        p.textMid(736, 48, y + 24, "M", F14B, c.mute ? pal.bg : pal.text);
    }
    const TrackCfg& gc = hal.bank().cfg[gTrack];
    const FxSlot& gf = gc.slot[gSlot];
    char b1[80], b2[100];
    fmt(b1, sizeof b1, "Track %d, slot %d: %s. Pitch style: %s.", gTrack + 1, gSlot + 1, kFxName[(int)gf.type], gc.granular ? "Grain" : "Tape");
    fmt(b2, sizeof b2, "Hold B1-B4 to play, Shift+B1-B4 to latch. Up/Down picks the track, Left/Right the slot.");
    p.text(16, 396, b1, F14B, pal.text);
    p.text(16, 418, b2, F12, pal.dim);
    const char* l[8] = { "Slot 1", "Slot 2", "Slot 3", "Slot 4", "Clear", "Clear all", "Pitch", "Back" };
    uint8_t on = 0;
    for (int s = 0; s < 4; s++) if (gc.held[s] || gc.slot[s].on) on |= (uint8_t)(1u << s);
    p.buttons(l, on);
}

//--------------------------------------------------------------------------------------------
// C3 Pad sample settings (Sample Play button)
void App::drawPadSample(Pen& p)
{
    const int slot = hal.currentSample();
    PadSample s;
    const bool has = hal.padSample(slot, s);
    char b[64];
    fmt(b, sizeof b, "Pad %d%s%s", slot + 1, has ? " - " : "", has ? s.name : "");
    p.topBar(model, true, b, padsKeysMode ? "Keys mode" : "Pad mode");
    if (!has)
    {
        p.text(16, 100, "No sample on this pad.", F17B, pal.text);
        p.text(16, 122, "Load a sample with Sample Load, or press another pad to look at its sample.", F14, pal.dim);
        const char* l[8] = { "", "Keys", "Pad", "", "", "", "", "Back" };
        p.buttons(l, padsKeysMode ? 2 : 4);
        return;
    }
    // the waveform card. The picture itself keeps its native 760x200 mask geometry (it is the same
    // fixed-size bitmap the Editor page shares), framed in a taller rounded card than the frames show.
    p.round(16, 58, 768, 212, pal.panel, 16);
    p.g.color(pal.wave);
    if (set.waveBitmap)
    {
        if (padWaveFor != slot)
        {
            hal.padSampleWave(slot, padWave, 760);
            uploadPageMask(padWave, 86);
            padWaveFor = slot;
            editWaveDirty = true; // the editor shares the picture
        }
        p.g.mask(kPageMaskSlot, 20, 64, kPageMaskW, kPageMaskH);
    }
    else
    {
        uint8_t h[150];
        hal.padSampleWave(slot, h, 150);
        for (int i = 0; i < 150; i++) h[i] = (uint8_t)(2 + h[i] * 170 / 255);
        p.g.bars(25, 164, 5, 4, h, 150);
    }
    const int xs = 20 + (int)((uint32_t)s.start * 760 / 65535), xe = 20 + (int)((uint32_t)s.end * 760 / 65535);
    p.rect(20, 64, xs - 20, 200, mixColor(pal.bg, pal.panel, 70));
    p.rect(xe, 64, 780 - xe, 200, mixColor(pal.bg, pal.panel, 70));
    p.rect(xs, 64, 2, 200, pal.text);
    p.rect(xe - 2, 64, 2, 200, pal.text);
    if (s.loop) { p.rect(xs, 72, xe - xs, 4, pal.text); p.text(xs + 8, 78, "loop", F12, pal.text); }
    p.round(xs, 238, 46, 18, pal.text, 9);
    p.textMid(xs, 46, 241, "start", F12, pal.bg);
    p.round(xe - 40, 238, 40, 18, pal.text, 9);
    p.textMid(xe - 40, 40, 241, "end", F12, pal.bg);
    p.text(16, 286, s.loop ? "Loop: plays Start to End and repeats while the pad is held." : "One-shot: plays Start to End once. Audio outside Start and End is kept, not played.", F14, pal.text);
    // seven tiles in one row: Volume, Tune, Pan, Start, End, Loop, and the read-only Mode
    const char* names[7] = { "Volume", "Tune", "Pan", "Start", "End", "Loop", "Mode" };
    char v[7][24];
    { const int db10 = s.volume == 0 ? -600 : ampToDb((float)s.volume / 100.0f) * 10; const int a = db10 < 0 ? -db10 : db10; if (s.volume == 0) fmt(v[0], 24, "-inf dB"); else fmt(v[0], 24, "%s%d.%d dB", db10 < 0 ? "-" : "", a / 10, a % 10); }
    if (s.tuneCt != 0) fmt(v[1], 24, "%s%d st %s%d ct", s.tuneSt < 0 ? "-" : "+", s.tuneSt < 0 ? -s.tuneSt : s.tuneSt, s.tuneCt < 0 ? "-" : "+", s.tuneCt < 0 ? -s.tuneCt : s.tuneCt);
    else fmt(v[1], 24, "%s%d st", s.tuneSt < 0 ? "-" : "+", s.tuneSt < 0 ? -s.tuneSt : s.tuneSt);
    if (s.pan == 0) fmt(v[2], 24, "Centre"); else fmt(v[2], 24, "%s %d", s.pan < 0 ? "L" : "R", s.pan < 0 ? -s.pan : s.pan);
    { const uint32_t t1 = (uint32_t)((uint64_t)s.start * s.frames / 65535 * 1000 / hal.sampleRate()); fmt(v[3], 24, "%u.%03u s", t1 / 1000, t1 % 1000); }
    { const uint32_t t2 = (uint32_t)((uint64_t)s.end * s.frames / 65535 * 1000 / hal.sampleRate()); fmt(v[4], 24, "%u.%03u s", t2 / 1000, t2 % 1000); }
    fmt(v[5], 24, "%s", s.loop ? "On" : "Off");
    fmt(v[6], 24, "%s", padsKeysMode ? "Keys" : "Pad");
    for (int i = 0; i < 7; i++) p.tile(16 + i * 110, 310, 104, names[i], v[i], i == psField);
    const char* l[8] = { "Hear", "Keys", "Pad", "", "", "", "", "Back" };
    p.buttons(l, (uint8_t)((psAuditioning || s.loop ? 1 : 0) | (padsKeysMode ? 2 : 4)));
}

//--------------------------------------------------------------------------------------------
// C2 Load samples (Sample Load button)
static void tenthsMb(char* out, int size, uint32_t bytes)
{
    const uint32_t t = bytes / 100000;
    fmt(out, size, "%u.%u", t / 10, t % 10);
}

void App::drawLoad(Pen& p)
{
    heading(p, model, "Load samples");
    char b[96];
    // the folder, as a path from the card
    {
        int n = fmt(b, sizeof b, "SD");
        const char* d = ldDir;
        while (*d != 0 && n < 90)
        {
            if (*d == '/') { if (d[1] != 0) { b[n++] = ' '; b[n++] = '/'; b[n++] = ' '; } }
            else b[n++] = *d;
            d++;
        }
        b[n] = 0;
        p.text(140, 42, ldCard ? b : "SD", F12, pal.dim);
    }
    p.round(481, 32, 319, 368, pal.panel, 18);
    const bool haveFile = ldCard && ldCount > 0 && !ldEntry[ldSel].dir;
    // ---- the list on the left
    if (ldCard && ldCount > 0)
    {
        p.text(44, 63, "Name", F12, pal.dim);
        p.text(290, 63, "Length", F12, pal.dim);
        p.text(390, 63, "Size", F12, pal.dim);
        for (int r = 0; r < kLdRows; r++)
        {
            const int i = ldTop + r;
            if (i >= ldCount) break;
            const int y = 88 + r * 34;
            const bool sel = i == ldSel;
            if (sel) p.round(16, y - 8, 448, 32, mixColor(pal.bg, pal.text, 12), 12);
            // names that are too long lose their end
            char nm[52];
            int len = 0;
            for (; len < 47 && ldEntry[i].name[len] != 0; len++) nm[len] = ldEntry[i].name[len];
            nm[len] = 0;
            while (len > 3 && p.width(nm, sel ? F14B : F14) > 236) { nm[--len] = 0; nm[len - 1] = '.'; }
            p.text(44, y, nm, sel ? F14B : F14, pal.text);
            if (ldEntry[i].dir)
            {
                p.round(24, y + 4, 12, 9, pal.dim, 3);
                fmt(b, sizeof b, "%u file%s", ldEntry[i].count, ldEntry[i].count == 1 ? "" : "s");
                p.text(290, y, b, F14, pal.dim);
            }
            else
            {
                if (ldChannels[i] != 0) { fmt(b, sizeof b, "%u.%02u s", ldMs[i] / 1000, (ldMs[i] % 1000) / 10); p.text(290, y, b, F14, pal.text); }
                else p.text(290, y, "?", F14, pal.dim);
                fmt(b, sizeof b, "%u KB", (ldEntry[i].bytes + 500) / 1000);
                p.text(390, y, b, F14, pal.text);
            }
        }
    }
    else if (ldCard)
    {
        p.text(24, 83, "No WAV files in this folder.", F14, pal.text);
        p.text(24, 105, "B3 goes up a folder.", F12, pal.dim);
    }
    // ---- the right panel
    if (ldPreviewing) { p.round(494, 41, 96, 24, pal.meter, 12); p.dot(506, 53, 4, pal.bg); p.text(518, 44, "Hearing", F14B, pal.bg); }
    else p.text(494, 41, "Preview", F12, pal.dim);
    p.rect(494, 78, 292, 90, pal.waveBg);
    if (!ldCard) p.textMid(494, 292, 116, "No card", F14, pal.dim);
    else if (ldCount == 0) p.textMid(494, 292, 116, "Nothing to preview", F14, pal.dim);
    else
    {
        char nm[52];
        int len = 0;
        for (; len < 47 && ldEntry[ldSel].name[len] != 0; len++) nm[len] = ldEntry[ldSel].name[len];
        nm[len] = 0;
        while (len > 3 && p.width(nm, F14B) > 290) { nm[--len] = 0; nm[len - 1] = '.'; }
        p.text(494, 57, nm, F14B, pal.text);
        if (haveFile && ldWaveOk)
        {
            uint8_t h[58];
            for (int c = 0; c < 58; c++) h[c] = (uint8_t)(2 + ldWave[c] * 76 / 255);
            p.g.color(pal.wave);
            p.g.bars(496, 123, 5, 4, h, 58);
            if (ldPreviewing && ldMs[ldSel] > 0)
            {
                uint32_t at = (hal.millis() - ldPreviewAt) * 292 / ldMs[ldSel];
                if (at > 291) at = 291;
                p.rect(494 + (int)at, 78, 1, 90, pal.text);
            }
        }
        else if (haveFile) p.textMid(494, 292, 116, "Cannot read this file", F14, pal.dim);
        if (haveFile && ldPreviewing)
        {
            for (int d = -6; d <= 6; d++) p.rect(495, 184 + d, 13 - (d < 0 ? -d : d) * 2, 1, pal.text);
            fmt(b, sizeof b, "Previewing - %u.%02u s", ldMs[ldSel] / 1000, (ldMs[ldSel] % 1000) / 10);
            p.text(512, 176, b, F12, pal.dim);
        }
        else if (haveFile)
        {
            fmt(b, sizeof b, "%u.%02u s - %s", ldMs[ldSel] / 1000, (ldMs[ldSel] % 1000) / 10, ldChannels[ldSel] == 1 ? "mono" : "stereo");
            p.text(494, 176, b, F12, pal.dim);
        }
        else
        {
            fmt(b, sizeof b, "%u WAV file%s inside", ldEntry[ldSel].count, ldEntry[ldSel].count == 1 ? "" : "s");
            p.text(494, 176, b, F12, pal.dim);
        }
    }
    p.rect(481, 200, 319, 1, pal.frame);
    p.text(494, 211, "To slot", F12, pal.dim);
    fmt(b, sizeof b, "%d", ldSlot + 1);
    const int ex = p.text(494, 229, b, F17B, pal.text);
    char old[28];
    const bool used = ldCard && hal.sampleName(ldSlot, old, sizeof old);
    p.text(ex + 16, 231, used ? old : "Empty", F14, used ? pal.text : pal.dim);
    if (used && haveFile) p.text(494, 255, "Loading replaces it", F12, pal.warn);
    else p.text(494, 255, "Left/Right change the slot", F12, pal.dim);
    p.rect(481, 280, 319, 1, pal.frame);
    p.text(494, 291, "Memory left", F12, pal.dim);
    uint32_t usedBytes = 0, totalBytes = 0;
    hal.sampleMemory(usedBytes, totalBytes);
    char l1[16], l2[16];
    if (ldCard)
    {
        tenthsMb(l1, sizeof l1, totalBytes - usedBytes);
        tenthsMb(l2, sizeof l2, totalBytes);
        fmt(b, sizeof b, "%s of %s MB", l1, l2);
        p.text(494, 309, b, F14, pal.text);
    }
    else p.text(494, 309, "-", F14, pal.text);
    const int usedPx = (ldCard && totalBytes > 0) ? (int)((uint64_t)usedBytes * 292 / totalBytes) : 0;
    p.rect(494, 334, 292, 6, pal.track);
    if (usedPx > 0) p.rect(494, 334, usedPx, 6, pal.text);
    bool doesNotFit = false;
    if (ldCard && haveFile && ldChannels[ldSel] != 0)
    {
        PadSample was;
        const uint32_t freed = hal.padSample(ldSlot, was) ? was.bytes : 0;
        const uint32_t need = ldMs[ldSel] * 88u;
        const int64_t left = (int64_t)totalBytes - (int64_t)usedBytes + (int64_t)freed - (int64_t)need;
        doesNotFit = left < 0;
        // the memory this file would add, right after the current usage: apricot if it overflows the bar, else the meter tint
        if (totalBytes > 0 && need > 0)
        {
            int needPx = (int)((uint64_t)need * 292 / totalBytes);
            if (needPx < 2) needPx = 2;
            if (usedPx + needPx > 292) needPx = 292 - usedPx;
            if (needPx > 0) p.rect(494 + usedPx, 334, needPx, 6, doesNotFit ? pal.warn : pal.meter);
        }
        if (left >= 0) { tenthsMb(l1, sizeof l1, (uint32_t)left); fmt(b, sizeof b, "After loading: %s MB", l1); p.text(494, 349, b, F12, pal.dim); }
        else p.text(494, 349, "Does not fit", F12, pal.warn);
    }
    // ---- the hint and the buttons
    p.hint(!ldCard ? "Insert the SD card to list samples." : ldCount == 0 ? "Only WAV files are listed." : "Up/Down choose. Jog scrolls. Left/Right change the slot.");
    // Bloom's key row: Load, Hear (a play icon, drawn over the blank slot below), Up folder, Load next, ..., Back.
    const char* l[8] = { "Load", "", "Up folder", "Load next", "", "To track", "", "Back" };
    uint8_t dim = 1u << 5;
    if (!haveFile) dim |= (1u << 0) | (1u << 1) | (1u << 3);
    if (doesNotFit) dim |= (1u << 0) | (1u << 3); // A2: "Load goes dim" when the file does not fit
    p.buttons(l, ldPreviewing ? 2 : 0, -1, dim);
    p.glyph(3, 116, 455, pal.meter);
    p.text(135, 453, "Hear", F14B, (dim >> 1) & 1 ? pal.dim : (ldPreviewing ? pal.meter : pal.text));
}

//--------------------------------------------------------------------------------------------
// C4 Resample (Sample Rec button)
static int levelPx(int db)
{
    const int v = (db + 48) * 772 / 48;
    return v < 0 ? 0 : (v > 772 ? 772 : v);
}

void App::drawResample(Pen& p)
{
    heading(p, model, "Resample");
    const uint32_t rate = hal.sampleRate() ? hal.sampleRate() : 44100;
    const uint32_t loop = session.loopFrames();
    const uint32_t frames = loop * (uint32_t)rsLoops;
    uint32_t used = 0, total = 0;
    hal.sampleMemory(used, total);
    const uint32_t freeB = rsFreeBytes();
    Rs st = rsState;
    if ((st == Rs::Ready || st == Rs::Full)) st = (loop > 0 && frames * 2 > freeB) ? Rs::Full : Rs::Ready;
    const bool rec = st == Rs::Recording, full = st == Rs::Full, saved = st == Rs::Saved;
    char b[96], old[28];
    const bool hasOld = hal.sampleName(rsSlot, old, sizeof old);
    auto mb1 = [](uint32_t bytes, char* out, size_t n) { const uint32_t t = bytes / 100000; fmt(out, n, "%u.%u", t / 10, t % 10); };

    // the left card: the mix source, its meters and length
    p.round(16, 44, 372, 340, pal.panel, 18);
    if (rec) { p.ring(16, 44, 372, 340, pal.text); p.ring(17, 45, 370, 338, pal.text); }
    p.text(32, 52, "Mix", F17B, pal.text);
    p.text(32, 76, "After the lo-fi master - stereo", F12, pal.dim);
    {
        const char* t = rec ? "Recording" : saved ? "Saved" : full ? "Memory full" : "Ready";
        const int w = p.width(t, F14B) + ((saved || full) ? 20 : 30);
        const int x = 388 - w - 6;
        if (saved) { p.round(x, 50, w, 22, pal.text, 11); p.textMid(x, w, 53, t, F14B, pal.bg); }
        else if (full) { p.round(x, 50, w, 22, pal.warn, 11); p.textMid(x, w, 53, t, F14B, pal.bg); }
        else
        {
            // Ready and Recording both carry the dot in the design, not just Recording.
            p.round(x, 50, w, 22, mixColor(pal.bg, pal.text, 10), 11);
            p.dot(x + 12, 61, 4, pal.rec);
            p.text(x + 22, 53, t, F14B, pal.text);
        }
    }
    // L/R meters, -48 to 0 dB over a 300px scale
    for (int i = 0; i < 2; i++)
    {
        const int y = 100 + i * 28;
        int dl = -60;
        if (rec) dl = i ? rsLevelR : rsLevelL;
        else if (!saved && !full && hal.playerPlaying())
        {
            for (int t = 0; t < 4; t++) if (session.hasPart(t) && trackDb[t] > dl) dl = trackDb[t];
        }
        const int mw = (dl + 48) * 300 / 48;
        p.text(32, y, i ? "R" : "L", F14B, pal.text);
        p.rect(52, y + 2, 300, 10, pal.track);
        p.rect(52, y + 2, mw < 0 ? 0 : (mw > 300 ? 300 : mw), 10, rec ? pal.rec : pal.meter);
    }
    p.rect(32, 166, 340, 1, mixColor(pal.bg, pal.text, 15));
    p.text(32, 182, "Length", F12, pal.dim);
    {
        const uint32_t secT = (uint32_t)((uint64_t)frames * 100 / rate);
        const uint32_t doneT = (uint32_t)((uint64_t)jobDone * 100 / rate);
        if (rec) fmt(b, sizeof b, "%u.%02u of %u.%02u s", doneT / 100, doneT % 100, secT / 100, secT % 100);
        else if (saved)
        {
            char t10[16];
            mb1(rsBytesSaved, t10, sizeof t10);
            fmt(b, sizeof b, "%u.%02u s - %s MB", secT / 100, secT % 100, t10);
        }
        else fmt(b, sizeof b, "%d Loop%s - %u.%02u s", rsLoops, rsLoops == 1 ? "" : "s", secT / 100, secT % 100);
        p.text(32, 200, b, F17B, pal.text);
    }
    p.rect(32, 230, 340, 10, pal.track);
    if (rec) p.rect(32, 230, (int)((uint64_t)jobDone * 340 / (jobTotal ? jobTotal : 1)), 10, pal.rec);
    else if (saved) p.rect(32, 230, 340, 10, pal.text);
    if (!rec && !saved) p.text(32, 254, rsJogSlot ? "Jog: slot" : "Jog: 1 to 4 Loops", F12, pal.dim);

    // the right side: a sentence, then tiles for slot, length and name
    if (rec)
    {
        fmt(b, sizeof b, "Recording the mix into slot %d.", rsSlot + 1);
        p.text(404, 52, b, F17B, pal.text);
        p.text(404, 78, "It stops by itself at the loop end.", F12, pal.dim);
        p.round(404, 112, 380, 12, mixColor(pal.bg, pal.text, 18), 6);
        p.round(404, 112, (int)((uint64_t)jobDone * 380 / (jobTotal ? jobTotal : 1)), 12, pal.rec, 6);
        const uint32_t pct = jobTotal ? (uint32_t)((uint64_t)jobDone * 100 / jobTotal) : 0;
        const uint32_t leftT = (uint32_t)(((uint64_t)jobTotal - jobDone) * 100 / rate);
        fmt(b, sizeof b, "%u%% - %u.%02u s left", pct, leftT / 100, leftT % 100);
        p.text(404, 132, b, F14, pal.text);
    }
    else
    {
        p.text(404, 52, saved ? "Saved to the pads." : "Records the next loop into a pad.", F17B, pal.text);
        p.text(404, 78, saved ? "Hear plays it back; Again records over it." : "Starts on bar 1, stops at the loop end.", F12, pal.dim);
        char slotVal[32];
        fmt(slotVal, sizeof slotVal, saved ? "%d" : (hasOld ? "%d - over" : "%d - empty"), rsSlot + 1);
        p.tile(404, 112, 186, "Pad slot", slotVal, !saved);
        char lenVal[24];
        const uint32_t secT = (uint32_t)((uint64_t)frames * 100 / rate);
        if (saved) fmt(lenVal, sizeof lenVal, "%u.%02u s", secT / 100, secT % 100);
        else fmt(lenVal, sizeof lenVal, "%d loop%s", rsLoops, rsLoops == 1 ? "" : "s");
        p.tile(598, 112, 186, "Length", lenVal, false);
        p.tile(404, 180, 380, "Name", rsName, false);
        char need[16], free_[16];
        mb1(frames * 2, need, sizeof need);
        mb1(freeB, free_, sizeof free_);
        if (saved)
        {
            char usedMb[16];
            mb1(rsBytesSaved, usedMb, sizeof usedMb);
            fmt(b, sizeof b, "%s MB used - %s MB free", usedMb, free_);
        }
        else fmt(b, sizeof b, full ? "Needs %s MB - only %s MB free" : "Needs %s MB - %s MB free", need, free_);
        p.text(404, 256, b, F14, full ? pal.warn : pal.text);
    }

    // the mandatory sentence
    if (rec) fmt(b, sizeof b, "Recording bar by bar. Everything you hear, after the master, goes into pad %d.", rsSlot + 1);
    else if (saved) fmt(b, sizeof b, "Pad %d now holds %s. Again records over it.", rsSlot + 1, rsName);
    else if (full) fmt(b, sizeof b, "One loop needs more memory than is free. Free some in Load samples or Memory.");
    else fmt(b, sizeof b, "Ready. Rec starts at the next bar 1 and records %d loop%s of what you hear into pad %d.", rsLoops, rsLoops == 1 ? "" : "s", rsSlot + 1);
    p.rect(0, 400, 800, 1, pal.frame);
    p.text(16, 413, b, F14, full ? pal.warn : pal.text);

    // buttons: Stop while recording; Hear/Again/Name/Done once saved; otherwise Rec/Slot/Name/Back
    if (rec)
    {
        const char* l[8] = { "", "", "", "", "", "", "", "Back" };
        p.buttons(l, 0, -1, (1u << 1) | (1u << 2) | (1u << 7));
        p.rect(17, 455, 10, 10, pal.text);
        p.text(35, 451, "Cancel", F14, pal.text);
    }
    else if (saved)
    {
        const char* l[8] = { "", "", "Name", "", "", "", "", "Done" };
        p.buttons(l, rsPreviewing ? 1 : 0);
        p.glyph(3, 16, 455, pal.tD[2]);
        p.text(35, 451, "Hear", F14B, rsPreviewing ? pal.tD[2] : pal.text);
        p.text(135, 451, "Again", F14B, pal.text);
    }
    else
    {
        const char* l[8] = { "", "Slot", "Name", "", "", "", "", "Back" };
        p.buttons(l, 0, -1, full ? (1u << 0) : 0);
        if (!full) p.dot(22, 460, 5, pal.rec);
        p.text(35, 451, "Record", F14, full ? pal.dim : pal.text);
    }
}

//--------------------------------------------------------------------------------------------
// C5 Device settings (Config button)
namespace
{
const char* fitText2(Pen& p, const char* s, int font, int maxW, char* out, int cap);
} // namespace

void App::drawDevice(Pen& p)
{
    heading(p, model, "Device settings", 39);
    p.textRight(786, 42, "Saved on the device, for every project", F12, pal.dim);
    static const char* const groups[9] = { "MIDI", "USB audio", "Line input", "Volume", "Display", "Four-Track", "Chords", "Firmware", "About" };
    for (int g = 0; g < 9; g++)
    {
        const int y = 64 + g * 34;
        if (g == dvGroup) p.round(16, y, 172, 32, dvRows ? mixColor(pal.bg, pal.text, 16) : pal.text, 14);
        p.text(30, y + 8, groups[g], g == dvGroup ? F14B : F14, (g == dvGroup && !dvRows) ? pal.bg : pal.text);
    }
    p.rect(200, 64, 1, 300, pal.frame);
    // help needs real headroom: several of deviceRow's own sentences (e.g. Synth load's) run well
    // past 100 chars, and a plain fmt() truncation at a too-small buffer cuts them off mid-word -
    // confirmed by pixel-sampling the Theme row, whose help sentence rendered as "...Kept on the c".
    // name and val share deviceRow's single size argument, so they grow too, though neither needs it.
    char name[360], val[360], help[360];
    const int rows = deviceRowCount(dvGroup);
    char focusName[80] = "", focusHelp[360] = "";
    // Four-Track (10 rows, the longest group) must still land above the divider at y=376: at the
    // group list's own 34px pitch the 10th row's text ran past the divider into the sentence below
    // it (a real overlap, not just tight spacing), so content rows use a slightly tighter pitch than
    // the group sidebar's; 31px keeps every group, including the longest, inside y=64..376.
    const int rowPitch = 31;
    for (int r = 0; r < rows; r++)
    {
        deviceRow(dvGroup, r, name, val, help, 360);
        const int y = 64 + r * rowPitch;
        const bool focus = dvRows && r == dvRow;
        if (focus) p.round(208, y, 584, 32, mixColor(pal.bg, pal.text, 12), 14);
        p.text(216, y + 8, name, focus ? F14B : F14, pal.text);
        if (dvGroup == 4 && r == 3)
        {
            // Theme: the six palettes as small cards drawn in their own colours, the current one ringed.
            for (int t = 0; t < kThemeCount; t++)
            {
                const int sx = 500 + t * 28;
                p.round(sx, y - 1, 22, 22, themePalette(t).bg, 6);
                if (t == set.theme) p.ring(sx - 2, y - 3, 26, 26, pal.text);
            }
        }
        else p.text(500, y + 9, val, F14, pal.text);
        if (r == (dvRows ? dvRow : 0)) { fmt(focusName, sizeof focusName, "%s", name); fmt(focusHelp, sizeof focusHelp, "%s", help); }
    }
    p.rect(0, 376, 800, 1, pal.frame);
    char title[120];
    fmt(title, sizeof title, "%s - %s", focusName, groups[dvGroup]);
    p.text(14, 387, title, F17B, pal.text);
    // Clipped to what the line actually has room for (786 - 14 margin), with the established
    // ellipsis convention, rather than letting a long sentence run off the canvas edge unseen.
    char helpClipped[140];
    p.text(14, 411, fitText2(p, focusHelp, F14, 772, helpClipped, sizeof helpClipped), F14, pal.text);
    // Bloom's key rows: Firmware's Install stays on B1; Four-Track's Set level/Measure move to B5/B6.
    const char* l[8] = { dvGroup == 7 && fwCount > 0 ? "Install" : "", dvGroup == 8 ? "Clear peak" : "", "", "", dvGroup == 5 && dvRow == 3 ? "Set level" : "", dvGroup == 5 && dvRow == 4 ? "Measure" : "", "", "Back" };
    p.buttons(l);
}

void App::drawFirmwareUpdate(Pen& p)
{
    heading(p, model, "Updating firmware", 41);
    char b[100];
    fmt(b, sizeof b, "Installing from %s", fwNames[fwSel]);
    p.text(14, 77, b, F14, pal.text);
    const int pc = hal.firmwareProgress();
    p.rect(14, 112, 680, 10, pal.track);
    if (pc > 0) p.rect(14, 112, 680 * (pc > 100 ? 100 : pc) / 100, 10, pal.text);
    if (pc >= 0) { fmt(b, sizeof b, "%d%%", pc); p.textRight(786, 107, b, F17, pal.text); }
    p.text(14, 143, fwInstalled ? "Writing" : "Starting the updater", F12, pal.dim);
    p.rect(0, 180, 800, 1, pal.frame);
    p.text(14, 197, "Do not switch off or take out the card.", F17B, pal.warn);
    p.text(14, 225, "The Tracker restarts by itself when the update is done.", F14, pal.text);
    if (fwSavedFirst) fmt(b, sizeof b, "%s was saved before the update started.", projectName);
    else fmt(b, sizeof b, "%s had no changes to save.", projectName);
    p.text(14, 245, b, F14, pal.text);
    const char* l[8] = { "", "", "", "", "", "", "", "" };
    p.buttons(l);
}

//--------------------------------------------------------------------------------------------
// C1 Track mixer (Params button)
namespace
{
// Copies `s` into `out`, cut short (with two dots) so it is at most `maxW` pixels wide
const char* fitText2(Pen& p, const char* s, int font, int maxW, char* out, int cap)
{
    int n = 0;
    while (s[n] && n < cap - 3) { out[n] = s[n]; n++; }
    out[n] = 0;
    if (p.width(out, font) <= maxW) return out;
    while (n > 0 && p.width(out, font) + p.width("..", font) > maxW) out[--n] = 0;
    out[n] = '.'; out[n + 1] = '.'; out[n + 2] = 0;
    return out;
}
} // namespace

void App::drawMixer(Pen& p)
{
    const Palette& c = pal;
    p.topBar(model, true, "Mix");
    bool anySolo = false;
    for (int t = 0; t < 4; t++) if (hal.bank().cfg[t].solo && session.hasPart(t)) anySolo = true;
    // the column heads
    p.text(156, 42, "Level", F12, c.dim);
    if (mxView == 0)
    {
        p.textMid(470, 120, 42, "Pan", F12, c.dim);
        p.text(610, 42, "Reverb", F12, c.dim);
        p.text(700, 42, "Delay", F12, c.dim);
    }
    else
    {
        p.textMid(470, 120, 42, "Tone", F12, c.dim);
        p.text(610, 42, "Low", F12, c.dim);
        p.text(700, 42, "High", F12, c.dim);
    }
    auto dbText10 = [](char* out, int size, int db10) {
        const int a = db10 < 0 ? -db10 : db10;
        if (db10 <= -600) fmt(out, size, "-inf dB"); else fmt(out, size, "%s%d.%d dB", db10 < 0 ? "-" : "", a / 10, a % 10);
    };
    auto slider = [&](int x, int y, int w, int centre, int v, int range, uint32_t col) {
        // a track with a dot: v from -range to +range round the centre line
        p.round(x, y + 22, w, 6, mixColor(c.bg, c.text, 22), 3);
        p.rect(x + w / 2 - 1, y + 16, 2, 18, c.dim);
        (void)centre;
        p.dot(x + w / 2 + (w / 2 - 8) * v / range, y + 25, 7, col);
    };
    auto smallBar = [&](int x, int y, int w, int pct, uint32_t col) {
        p.round(x, y + 22, w, 6, mixColor(c.bg, c.text, 22), 3);
        if (pct > 0) p.round(x, y + 22, w * pct / 100 > 6 ? w * pct / 100 : 6, 6, col, 3);
    };
    for (int t = 0; t < 4; t++)
    {
        const TrackCfg& g = hal.bank().cfg[t];
        const bool has = session.hasPart(t);
        const bool off = !has || g.mute || (anySolo && !g.solo);
        const int y = 60 + t * 64;
        const uint32_t td = c.tD[t], tm = c.t[t], tl = c.tL[t];
        const bool sel = t == mxTrack;
        p.card(16, y, 124, 56, tl);
        p.dot(40, y + 20, 12, td);
        { char n[2] = { (char)('1' + t), 0 }; p.textMid(28, 24, y + 11, n, F14B, c.bg); }
        char nm[24], fb[24];
        trackLabel(t, nm, sizeof nm);
        p.text(60, y + 10, nm[0] ? (p.width(nm, F14B) > 76 ? (fb[0] = nm[0], fb[1] = 0, fb) : nm) : "", F14B, off ? c.dim : c.text);
        p.pill(28, y + 34, 26, 18, g.mute ? c.text : mixColor(tl, c.text, 12));
        p.textMid(28, 26, y + 36, "M", F14B, g.mute ? c.bg : c.text);
        p.pill(58, y + 34, 26, 18, g.solo ? c.text : mixColor(tl, c.text, 12));
        p.textMid(58, 26, y + 36, "S", F14B, g.solo ? c.bg : c.text);
        if (sel) { p.card(148, y, 312, 56, mixColor(c.bg, c.text, 8)); }
        // level and its live meter
        p.round(156, y + 16, 240, 10, mixColor(c.bg, c.text, 15), 5);
        const int lw = 240 * (g.levelDb10 + 600) / 660;
        if (lw > 0) p.round(156, y + 16, lw > 10 ? lw : 10, 10, off ? mixColor(c.bg, td, 40) : td, 5);
        char b[24];
        dbText10(b, sizeof b, g.levelDb10);
        p.textRight(452, y + 12, b, F14B, off ? c.dim : c.text);
        p.round(156, y + 34, 240, 4, mixColor(c.bg, c.text, 10), 2);
        const int mw = has ? 240 * model.lane[t].meter / 100 : 0;
        if (mw > 0) p.round(156, y + 34, mw > 4 ? mw : 4, 4, tm, 2);
        // the other controls
        if (mxView == 0)
        {
            slider(470, y, 120, 0, g.pan, 100, td);
            if (g.pan == 0) fmt(b, sizeof b, "centre"); else fmt(b, sizeof b, "%s %d", g.pan < 0 ? "L" : "R", g.pan < 0 ? -g.pan : g.pan);
            p.textMid(470, 120, y + 36, b, F12, c.dim);
            smallBar(610, y, 76, g.sendReverb, td);
            fmt(b, sizeof b, "%d%%", (int)g.sendReverb);
            p.text(610, y + 34, b, F12, c.dim);
            smallBar(700, y, 76, g.sendDelay, td);
            fmt(b, sizeof b, "%d%%", (int)g.sendDelay);
            p.text(700, y + 34, b, F12, c.dim);
        }
        else
        {
            slider(470, y, 120, 0, g.tone, 100, td);
            const int hz = toneCutoffHz(g.tone);
            if (g.tone == 0) fmt(b, sizeof b, "flat"); else if (hz >= 1000) fmt(b, sizeof b, "%s %d.%d kHz", g.tone < 0 ? "LP" : "HP", hz / 1000, (hz % 1000) / 100); else fmt(b, sizeof b, "%s %d Hz", g.tone < 0 ? "LP" : "HP", hz);
            p.textMid(470, 120, y + 36, b, F12, c.dim);
            slider(610, y, 76, 0, g.eqLo, 12, td);
            fmt(b, sizeof b, "%s%d dB", g.eqLo > 0 ? "+" : "", (int)g.eqLo);
            p.text(610, y + 34, b, F12, c.dim);
            slider(700, y, 76, 0, g.eqHi, 12, td);
            fmt(b, sizeof b, "%s%d dB", g.eqHi > 0 ? "+" : "", (int)g.eqHi);
            p.text(700, y + 34, b, F12, c.dim);
        }
        // the control in focus
        if (sel)
        {
            static const int fx[4] = { 152, 466, 604, 694 }, fw[4] = { 306, 132, 88, 88 };
            p.ring(fx[mxField & 3], y + 2, fw[mxField & 3], 52, c.text);
            p.ring(fx[mxField & 3] + 1, y + 3, fw[mxField & 3] - 2, 50, c.text);
        }
    }
    // the master
    {
        const LofiCfg& lc = hal.lofi().cfg;
        p.round(16, 322, 768, 46, c.panel, 14);
        p.text(28, 336, "Master", F14B, c.text);
        p.round(156, 340, 240, 10, mixColor(c.bg, c.text, 15), 5);
        p.round(156, 340, 240 * lc.volume / 100 > 10 ? 240 * lc.volume / 100 : 10, 10, c.text, 5);
        char b[48];
        dbText10(b, sizeof b, -(100 - lc.volume) * 480 / 100);
        p.textRight(452, 336, b, F14B, c.text);
        fmt(b, sizeof b, "Glue %d%%", (int)lc.glue);
        p.text(470, 336, b, F14, c.text);
        fmt(b, sizeof b, "Lo-fi - Saturation %d%%", (int)lc.sat);
        p.text(580, 336, b, F14, c.text);
    }
    // the sentence
    char s1[100], s2[120], f1[100];
    {
        const TrackCfg& sc = hal.bank().cfg[mxTrack];
        static const char* const names0[4] = { "level", "pan", "reverb send", "delay send" };
        static const char* const names1[4] = { "level", "tone", "low EQ", "high EQ" };
        char nm[24];
        trackLabel(mxTrack, nm, sizeof nm);
        fmt(s1, sizeof s1, "%s%s is in focus: %s. Jog changes it%s.", nm, sc.mute ? " (muted)" : "", (mxView == 0 ? names0 : names1)[mxField & 3], mxField == 0 ? "; Shift + jog moves in 0.1 dB steps" : "");
    }
    fmt(s2, sizeof s2, "Up and Down pick the track, Left and Right the control. B5 switches sends and tone.");
    p.text(16, 384, fitText2(p, s1, F14, 768, f1, sizeof f1), F14, c.text);
    p.text(16, 406, fitText2(p, s2, F12, 768, f1, sizeof f1), F12, c.dim);
    const char* l[8] = { "Play", "Rec", "Level", "Pan", mxView == 0 ? "Tone" : "Sends", "Effects", "Reset", "Back" };
    p.buttons(l, (uint8_t)((session.playing() ? 1 : 0) | (mxField == 0 ? 4 : 0) | (mxField == 1 ? 8 : 0)));
}

//--------------------------------------------------------------------------------------------
// 4.6 Lo-fi master
void App::drawMaster(Pen& p)
{
    const LofiCfg& c = hal.lofi().cfg;
    const bool byp = c.bypass;
    p.topBar(model, true, "Lo-fi master", byp ? "Bypass" : nullptr);
    const char* names[5] = { "Glue", "Saturation", "Wow & flutter", "Bit-crush", "Master volume" };
    for (int r = 0; r < 5; r++)
    {
        const int y = 36 + r * 72;
        const bool on = r == 0 ? c.glueOn : r == 1 ? c.satOn : r == 2 ? c.wowOn : r == 3 ? c.crushOn : true;
        const bool lit = on && !byp;
        if (r == mRow) { p.rect(0, y, 800, 70, pal.sel); p.rect(0, y, 800, 2, pal.text); }
        const uint32_t tc = lit ? pal.text : pal.dim;
        p.text(14, y + 10, names[r], F17B, tc);
        if (on) { if (byp) { p.frame(14, y + 38, 26, 18, pal.dim); p.text(20, y + 40, "ON", F12, pal.dim); } else { p.rect(14, y + 38, 26, 18, pal.meter); p.text(19, y + 40, "ON", F12, pal.bg); } }
        else { p.frame(14, y + 38, 33, 18, pal.dim); p.text(21, y + 40, "OFF", F12, pal.dim); }
        int pct = r == 0 ? c.glue : r == 1 ? c.sat : r == 2 ? c.wowDepth : r == 3 ? (16 - c.crushBits) * 100 / 12 : c.volume;
        p.bar(200, y + 30, 270, 6, pct, lit ? pal.text : pal.waveOff, pal.track);
        char v[24];
        if (r == 2) fmt(v, sizeof v, "Depth %d%%", c.wowDepth);
        else if (r == 3) fmt(v, sizeof v, "%d bit", c.crushBits);
        else if (r == 4) dbText(v, sizeof v, -(100 - c.volume) * 480 / 100);
        else fmt(v, sizeof v, "%d%%", pct);
        p.text(486, y + 23, v, F17B, tc);
        if (r == 0)
        {
            p.text(630, y + 10, "Gain reduction", F12, pal.dim);
            const int red = hal.lofi().gainReductionDb();
            fmt(v, sizeof v, "%d dB", red);
            p.text(630, y + 26, v, F17, pal.text);
            p.bar(630, y + 52, 150, 4, -red * 100 / 12, pal.meter, pal.track);
        }
        else if (r == 2) { fmt(v, sizeof v, "Speed %d.%d Hz", c.wowSpeed / 10, c.wowSpeed % 10); p.text(630, y + 23, v, F17, tc); }
        else if (r == 4)
        {
            p.text(630, y + 10, "Out", F12, pal.dim);
            p.bar(630, y + 30, 150, 4, model.master, pal.meter, pal.track);
            p.bar(630, y + 38, 150, 4, model.master, pal.meter, pal.track);
            p.rect(758, y + 26, 1, 20, pal.dim);
        }
    }
    if (byp)
    {
        p.rect(0, 400, 800, 40, pal.warn);
        p.text(14, 409, "BYPASS", F17B, pal.bg);
        p.text(100, 411, "Dry mix. B1 again switches the lo-fi chain back on.", F14, pal.bg);
    }
    else p.hint("Up/Down choose. Jog changes. Insert switches the focused control on or off.");
    const char* l[8] = { "Bypass all", "", "", "", "", "", "", "Back" };
    p.buttons(l, byp ? 1 : 0);
}

//--------------------------------------------------------------------------------------------
// 4.7 Input setup
void App::drawInput(Pen& p)
{
    p.topBar(model, true, "Input");
    const int sel = session.selected();
    const Source s = trackSource[sel];
    const uint32_t td = pal.tD[sel];
    // four source pads, two rows of two, the active one ink-filled
    static const char* const srcName[4] = { "Line", "Mic low gain", "Mic high gain", "Pads" };
    for (int i = 0; i < 4; i++)
    {
        const int x = 16 + (i % 2) * 192, y = 46 + (i / 2) * 76;
        const bool on = (int)s == i;
        p.round(x, y, 184, 68, on ? pal.text : pal.panel, 16);
        p.text(x + 16, y + 14, srcName[i], F14B, on ? pal.bg : pal.text);
        char sub[32];
        if (i == 0) fmt(sub, sizeof sub, "stereo, 0 to +22 dB");
        else if (i == 1) fmt(sub, sizeof sub, "mono, 0 to +25 dB");
        else if (i == 2) fmt(sub, sizeof sub, "mono, 0 to +44 dB");
        else fmt(sub, sizeof sub, "the pad sounds, no input");
        p.text(x + 16, y + 38, sub, F12, on ? mixColor(pal.bg, pal.text, 40) : pal.dim);
    }
    if (s != Source::Pads)
    {
        const int gain = hal.gain(s);
        const int maxDb = s == Source::Line ? 22 : s == Source::MicLow ? 25 : 44;
        char b[24];
        fmt(b, sizeof b, "+%d dB", gain * maxDb / 100);
        p.text(404, 50, "Gain", F12, pal.dim);
        p.textRight(784, 48, b, F17B, pal.text);
        p.bar(404, 78, 380, 8, gain, pal.text, mixColor(pal.bg, pal.text, 20));
        fmt(b, sizeof b, "0 to +%d dB", maxDb);
        p.text(404, 92, b, F12, pal.dim);
    }
    p.text(404, 126, "Monitoring", F12, pal.dim);
    const char* onOff[2] = { "Off", "On" };
    p.pills(604, 120, onOff, 2, monitorFor(s) ? 1 : 0, 87);
    // the feedback guard, as a quiet pill until it is acting
    const int red = hal.monitorReductionDb();
    const bool acting = red < 0;
    p.pill(404, 160, 380, 34, acting ? pal.text : pal.panel);
    p.dot(418, 172, 10, acting ? pal.bg : mixColor(pal.text, pal.panel, 35));
    char gb[48];
    if (acting) fmt(gb, sizeof gb, "Feedback guard acting, %d dB", red);
    else fmt(gb, sizeof gb, "Feedback guard standing by");
    p.text(436, 168, gb, F14B, acting ? pal.bg : pal.text);
    // L and R meters, in the armed track's colour, apricot at the top
    float l = 0, r = 0;
    hal.inputLevels(l, r);
    const char* chan[2] = { "L", "R" };
    const float amp[2] = { l, r };
    for (int i = 0; i < 2; i++)
    {
        const int y = 222 + i * 42;
        int db = amp[i] > 0.0004f ? ampToDb(amp[i]) : -60;
        if (db < -48) db = -48;
        int lit = (db + 48) * 26 / 48;
        if (lit < 0) lit = 0; if (lit > 26) lit = 26;
        p.text(16, y + 6, chan[i], F17B, pal.text);
        for (int c = 0; c < 26; c++)
            p.round(48 + c * 24, y, 20, 32, c < lit ? (c >= 21 ? pal.t[0] : td) : mixColor(pal.panel, pal.text, 10), 8);
        char db2[16];
        fmt(db2, sizeof db2, "%d dB", db);
        p.textRight(784, y + 7, db2, F14B, pal.text);
    }
    static const int tickDb[5] = { -48, -24, -12, -6, 0 };
    static const int tickIdx[5] = { 0, 9, 16, 21, 25 };
    for (int i = 0; i < 5; i++)
    {
        char t[8];
        fmt(t, sizeof t, "%d", tickDb[i]);
        p.text(48 + tickIdx[i] * 24, 310, t, F12, pal.dim);
    }
    char b1[110], b2[110];
    if (acting)
    {
        fmt(b1, sizeof b1, "Mic high at +%d dB. The guard is pulling the input down %d dB to stop a howl.", hal.gain(s) * 44 / 100, -red);
        fmt(b2, sizeof b2, "Turn the gain or the speakers down and it lets go. Shown in the top bar on every screen.");
    }
    else
    {
        fmt(b1, sizeof b1, "%s, monitoring %s.", srcName[(int)s], monitorFor(s) ? "on" : "off");
        fmt(b2, sizeof b2, "B1 to B4 pick the source. Jog sets the gain; each source keeps its own.");
    }
    p.text(16, 396, b1, F14B, pal.text);
    p.text(16, 418, b2, F12, pal.dim);
    const char* lab[8] = { "Line", "Mic low", "Mic high", "Pads", "Monitor", "", "", "Done" };
    p.buttons(lab, (uint8_t)((1u << (int)s) | (monitorFor(s) ? 16 : 0)));
}

//--------------------------------------------------------------------------------------------
// 4.8 Project
void App::drawProject(Pen& p)
{
    const Palette& c = pal;
    p.topBar(model, true, "Projects");
    const int perPage = 6;
    const int first = (listSel / perPage) * perPage;
    for (int i = first; i < listCount && i < first + perPage; i++)
    {
        const int y = 46 + (i - first) * 48;
        if (i == listSel) p.round(16, y, 400, 42, mixColor(c.bg, c.text, 10), 14);
        char fit[40];
        int n = 0; while (list[i][n] && n < 38) { fit[n] = list[i][n]; n++; } fit[n] = 0;
        while (n > 0 && p.width(fit, F14B) > 360) fit[--n] = 0;
        p.text(30, y + 4, fit, F14B, c.text);
        char b[40];
        if (listBars[i] > 0)
        {
            if (listTempo[i] > 0) fmt(b, sizeof b, "%d bars - %u.%u BPM", listBars[i], listTempo[i] / 10, listTempo[i] % 10);
            else fmt(b, sizeof b, "%d bars - free tempo", listBars[i]);
            p.text(30, y + 22, b, F12, c.dim);
        }
    }
    if (listCount == 0) p.text(30, 56, "No saved projects yet. Save makes one.", F14, c.dim);
    // the project that is open
    p.round(432, 46, 352, 282, c.panel, 18);
    char nm[40];
    int n = 0; while (model.project[n] && n < 38) { nm[n] = model.project[n]; n++; } nm[n] = 0;
    p.text(448, 60, nm, F17B, c.text);
    if (model.unsaved) p.dot(448 + p.width(nm, F17B) + 12, 72, 4, c.marker);
    p.text(448, 84, model.unsaved ? "Unsaved changes" : "Everything is saved", F14, c.text);
    const uint32_t loop = session.loopFrames();
    const uint32_t rate = hal.sampleRate() ? hal.sampleRate() : 44100;
    for (int t = 0; t < 4; t++)
    {
        const int y = 116 + t * 34;
        p.card(448, y, 320, 28, c.tL[t]);
        char tn[40];
        { char tl2[16]; trackLabel(t, tl2, sizeof tl2); fmt(tn, sizeof tn, "%d  %s", t + 1, tl2); }
        p.text(460, y + 5, tn, F14B, c.text);
        char dur[16];
        if (session.hasPart(t) && loop > 0)
        {
            const uint32_t tenths = (uint32_t)((uint64_t)loop * 10 / rate);
            fmt(dur, sizeof dur, "%u:%02u.%u", (unsigned)(tenths / 600), (unsigned)((tenths / 10) % 60), (unsigned)(tenths % 10));
        }
        else fmt(dur, sizeof dur, "empty");
        p.textRight(756, y + 6, dur, F12, session.hasPart(t) ? c.text : c.dim);
    }
    char b[64];
    char free_[16];
    {
        // the true current free space, not rsFreeBytes()'s resample-slot-overwrite figure
        uint32_t used = 0, total = 0;
        hal.sampleMemory(used, total);
        const uint32_t t = (total > used ? total - used : 0) / 100000;
        fmt(free_, sizeof free_, "%u.%u", t / 10, t % 10);
    }
    if (session.bars() > 0) fmt(b, sizeof b, "%d bars - %s BPM - %s MB free", session.bars(), model.tempo, free_); else fmt(b, sizeof b, "No loop yet - %s MB free", free_);
    p.text(448, 262, b, F14, c.text);
    p.text(448, 284, "Export writes a WAV of the loop, 1 to 16 repeats.", F12, c.dim);
    char s1[120], f1[120];
    fmt(s1, sizeof s1, "%s is open%s. Page %d of %d.", nm, model.unsaved ? " with unsaved changes" : "", first / perPage + 1, listCount > 0 ? (listCount + perPage - 1) / perPage : 1);
    int q = 0; while (s1[q] && q < 118) { f1[q] = s1[q]; q++; } f1[q] = 0;
    while (q > 0 && p.width(f1, F14B) > 768) f1[--q] = 0;
    p.text(16, 396, f1, F14B, c.text);
    p.text(16, 418, "Save keeps it; Open or New asks first if there are changes.", F12, c.dim);
    const char* l[8] = { "New", "Open", "Save", "Save as", "Rename", "Export", "Settings", "Back" };
    p.buttons(l, model.unsaved ? 4 : 0);
}

// Rename and Save as: a row of character cells and a picker
void App::drawNameEntry(Pen& p)
{
    p.topBar(model, true, "Name");
    const char* what = seqNameFor == 1 ? "a library search" : seqNameFor == 2 ? "the pattern" : nameForResample ? "the sample" : nameForSet >= 0 ? "the set" : nameForExport ? "the export" : nameForPattern ? "the pattern" : nameForSongLabel ? "the song row's label" : "the project";

    // The name field: a rounded card, the typed text, a cursor bar at the real cursor position.
    p.round(16, 46, 768, 52, pal.panel, 16);
    int len = 0;
    while (nameEdit[len] != 0) len++;
    if (len > 0) p.text(32, 61, nameEdit, F17B, pal.text);
    char sub[17];
    int i = 0;
    for (; i < nameCursor && i < len; i++) sub[i] = nameEdit[i];
    sub[i] = 0;
    p.rect(32 + p.width(sub, F17B) + 2, 58, 2, 28, pal.text);
    char cnt[16];
    fmt(cnt, sizeof cnt, "%d of 16", nameCursor + 1);
    p.textRight(784, 63, cnt, F12, pal.dim);

    char path[64];
    if (nameForSet >= 0) fmt(path, sizeof path, "Shown as Set %d in Chords - Sets", nameForSet + 1);
    else if (nameForExport) fmt(path, sizeof path, "Saves to /EXPORT/%s.wav", nameEdit);
    else if (nameForPattern) fmt(path, sizeof path, "Shown as pattern %d's name in the bank", currentPatternSlot + 1);
    else if (nameForSongLabel) fmt(path, sizeof path, "Shown as row %d's label in the song", songCursor + 1);
    else fmt(path, sizeof path, seqNameFor == 1 ? "Finds beats whose name, artist or drummer has %s" : seqNameFor == 2 ? "Saves to /PATTERNS/%s" : nameForResample ? "Saves to /SAMPLES/%s" : "Saves to /PROJECTS/%s", nameEdit);
    p.text(16, 108, path, F12, pal.dim);

    // The on-screen 48-pad keyboard (Bloom's grid48): A-L, M-X, Y/Z/0-9, then symbols, Space, Del.
    for (int row = 0; row < 4; row++)
    {
        for (int col = 0; col < 12; col++)
        {
            const int x = 16 + col * 63 + (col >= 8 ? 14 : 0), y = 132 + row * 62;
            char ch = 0;
            const char* label = nullptr;
            bool disabled = false;
            if (row == 0) ch = (char)('A' + col);
            else if (row == 1) ch = (char)('M' + col);
            else if (row == 2) ch = col < 2 ? (char)('Y' + col) : (char)('0' + (col - 2));
            else if (col == 0) ch = '-';
            else if (col == 1) ch = '_';
            else if (col == 10) label = "Space";
            else if (col == 11) label = "Del";
            else disabled = true;
            const bool onCursor = !disabled && label == nullptr && nameCursor < len && nameEdit[nameCursor] == ch;
            p.round(x, y, 57, 56, onCursor ? pal.text : disabled ? mixColor(pal.bg, pal.text, 4) : pal.panel, 12);
            if (disabled) continue;
            char cb[2] = { ch, 0 };
            p.textMid(x, 57, y + (label ? 20 : 19), label ? label : cb, label ? F12 : F14B, onCursor ? pal.bg : (label ? pal.dim : pal.text));
        }
    }

    char s1[110], s2[110];
    fmt(s1, sizeof s1, "Naming %s. Press a pad for its letter, or turn the jog to pick one.", what);
    fmt(s2, sizeof s2, "Left and Right move the cursor. Save keeps %s and goes back.", nameEdit[0] != 0 ? nameEdit : "it");
    p.text(16, 396, s1, F14B, pal.text);
    p.text(16, 418, s2, F12, pal.dim);
    const char* l[8] = { "Delete", "Space", "", "", "", "", "Cancel", "Save" };
    p.buttons(l, 1u << 7);
}

//--------------------------------------------------------------------------------------------
// 4.9 Four-Track settings
void App::drawSettings(Pen& p)
{
    heading(p, model, "Four-Track settings", 38);
    char b[64];
    fmt(b, sizeof b, "This project - saved with %s", projectName);
    p.text(14, 68, b, F12, pal.dim);
    p.rect(0, 87, 800, 1, pal.frame);
    const char* names[13] = { "Loop Mode", "Click", "Count-in", "Wait for sound", "Grid", "Snap cuts to zero", "Alignment window", "Pre-roll", "Tempo rounding", "Wait level", "Input source", "Gain", "Monitoring default" };
    static const char* const countName[5] = { "Off", "1 beat", "2 beats", "4 beats", "8 beats" };
    char v[13][24];
    fmt(v[0], 24, "%s", set.loopOnce ? "Play once" : "Repeat");
    fmt(v[1], 24, "%s", set.click ? "On" : "Off");
    fmt(v[2], 24, "%s", countName[set.countIdx > 4 ? 4 : set.countIdx]);
    fmt(v[3], 24, "%s", set.waitSound ? "On" : "Off");
    fmt(v[4], 24, "%s", gridName(set.gridIdx));
    fmt(v[5], 24, "%s", set.snapZero ? "On" : "Off");
    fmt(v[6], 24, "%s", kWindowName[set.windowIdx]);
    fmt(v[7], 24, "%s", kPreRollName[set.preRollIdx]);
    fmt(v[8], 24, "%s", kRoundName[set.roundIdx]);
    fmt(v[9], 24, "%d dB", (int)set.waitDb);
    fmt(v[10], 24, "%s", kSourceName[(int)trackSource[session.selected()]]);
    const Source s = trackSource[session.selected()];
    if (s == Source::Pads) fmt(v[11], 24, "-");
    else fmt(v[11], 24, "+%d dB", hal.gain(s) * (s == Source::Line ? 22 : s == Source::MicLow ? 25 : 44) / 100);
    fmt(v[12], 24, "Line %s - Mic %s", set.monitorLine ? "on" : "off", set.monitorMic ? "on" : "off");
    for (int i = 0; i < 13; i++)
    {
        if (i == 6) { p.text(14, 90 + 6 * 22 + 2, "This device - every project", F12, pal.dim); p.rect(0, 90 + 6 * 22 + 21, 800, 1, pal.frame); }
        const int y = 90 + i * 22 + (i >= 6 ? 24 : 0);
        if (i == sRow) { p.rect(0, y - 4, 800, 22, pal.sel); p.rect(0, y - 4, 800, 2, pal.text); }
        p.text(24, y, names[i], F14, pal.text);
        p.text(330, y - 1, v[i], F17B, pal.text);
    }
    static const char* const help[13] = {
        "Repeat wraps a shifted Part round the Loop; Play once cuts what passes the end.",
        "A click plays with the loop (Shift + Play switches it too).",
        "How many clicks play before the first take. Free tempo counts at 120 BPM.",
        "The first take waits: Rec arms it and recording begins when the input is loud enough.",
        "The steps for moving a Part and cutting in the Part Editor.",
        "Cuts in the Part Editor land on the nearest zero crossing, so they do not click.",
        "A new Part whose first sound lands this close to the loop start is moved onto it.",
        "How long before the loop start a Part begins recording, so nothing is missed.",
        "Rounds the tempo worked out from the first take.",
        "How loud the input has to be to start a take that is waiting for sound.",
        "Where the selected track records from.",
        "The input gain for that source.",
        "Monitoring on or off when a source is chosen." };
    p.text(14, 412, help[sRow], F14, pal.text);
    p.textRight(786, 44, FT_BUILD_ID, F12, pal.dim); // the firmware and the emulator are built from the same sources and carry the same id
    const char* l[8] = { "", "", "", "", "", "", "", "Back" };
    p.buttons(l);
}

//--------------------------------------------------------------------------------------------
// 4.10 Export WAV (also shows saving and opening a project)
void App::drawExport(Pen& p)
{
    const bool saving = job == Job::Save, loading = job == Job::Load;
    p.topBar(model, true, saving ? "Save project" : loading ? "Open project" : "Export");
    const uint32_t rate = hal.sampleRate() ? hal.sampleRate() : 1;
    const uint32_t loop = session.loopFrames();
    const char* base = exportName[0] != 0 ? exportName : projectName;
    char b[100], s1[110], s2[110];

    // A 4-segment strip of "Loop N" blocks: a stand-in for the file as repeats, filling as they
    // are picked or written (always 4 slots shown, even past 4 repeats - a preview, not a 1:1 count).
    auto blocks = [&](int y, int fill)
    {
        p.round(16, y, 768, 40, pal.panel, 12);
        for (int i = 0; i < 4; i++)
        {
            char lbl[12];
            fmt(lbl, sizeof lbl, "Loop %d", i + 1);
            p.round(20 + i * 191, y + 4, 187, 32, i < fill ? mixColor(pal.bg, pal.text, 35) : mixColor(pal.bg, pal.text, 10), 10);
            p.textMid(20 + i * 191, 187, y + 11, lbl, F12, pal.text);
        }
    };
    auto fmtMB = [&](uint32_t bytes, char* out, int sz)
    {
        const uint32_t tenths = (uint32_t)((uint64_t)bytes * 10 / (1024 * 1024));
        fmt(out, sz, "%u.%u MB", tenths / 10, tenths % 10);
    };

    if (job == Job::None)
    {
        p.text(16, 48, "Export the loop as a WAV", F17B, pal.text);
        p.text(16, 72, "Pick how many times it repeats. The mix and the master are included.", F14, pal.dim);
        p.text(16, 104, "Repeats", F14B, pal.text);
        for (int i = 0; i < 16; i++)
        {
            const int x = 16 + i * 48;
            const bool on = i + 1 == exportRepeats;
            p.round(x, 128, 44, 44, on ? pal.text : pal.panel, 12);
            fmt(b, sizeof b, "%d", i + 1);
            p.textMid(x, 44, 140, b, F14B, on ? pal.bg : pal.text);
        }
        blocks(192, exportRepeats < 4 ? exportRepeats : 4);
        const uint32_t hund = (uint32_t)((uint64_t)loop * 100 / rate);
        const uint32_t tot = hund * (uint32_t)exportRepeats;
        char wav[64], len[32];
        fmt(wav, sizeof wav, "/EXPORT/%s x%d.wav", base, exportRepeats);
        fmt(len, sizeof len, "%u.%u s", tot / 100, (tot % 100) / 10);
        p.tile(16, 254, 520, "Writes to", wav);
        p.tile(544, 254, 240, "Length", len);
        fmt(s1, sizeof s1, "%d repeats of the %u.%02u s loop, %u.%u s. Start writes it to the card.", exportRepeats, hund / 100, hund % 100, tot / 100, (tot % 100) / 10);
        fmt(s2, sizeof s2, "Jog picks 1 to 16 repeats. Name changes the file name. Record mix (B7) records live instead.");
        p.text(16, 396, s1, F14B, pal.text);
        p.text(16, 418, s2, F12, pal.dim);
        const char* l[8] = { "Start", "Name", "", "", "", "", "Record mix", "Cancel" };
        p.buttons(l, 1u << 0);
        return;
    }
    if (job == Job::MixRec || job == Job::MixFinish)
    {
        const uint32_t secs = rate ? mixFrames / rate : 0;
        if (job == Job::MixRec)
        {
            p.text(16, 48, "Recording the mix", F17B, pal.text);
            fmt(b, sizeof b, "%u:%02u", secs / 60, secs % 60);
            p.text(16, 72, b, F14, pal.dim);
            p.tile(16, 104, 240, "Elapsed", b, true);
            fmt(s1, sizeof s1, "Recording the mix, %u:%02u so far. Play, jam and change things - everything you hear is recorded.", secs / 60, secs % 60);
            fmt(s2, sizeof s2, "No length limit. Stop ends it and saves the file.");
            p.text(16, 396, s1, F14B, pal.text);
            p.text(16, 418, s2, F12, pal.dim);
            const char* l[8] = { "", "", "", "", "", "", "", "Stop" };
            p.buttons(l);
        }
        else
        {
            p.text(16, 48, "Saving the mix", F17B, pal.text);
            p.bar(16, 120, 768, 16, exportPercent, pal.text, pal.track);
            fmt(b, sizeof b, "%d%%", exportPercent);
            p.text(16, 146, b, F14, pal.text);
            fmt(s1, sizeof s1, "Writing the mix to the card, %d%% done.", exportPercent);
            p.text(16, 396, s1, F14B, pal.text);
            const char* l[8] = {};
            p.buttons(l);
        }
        return;
    }
    if (job == Job::Done)
    {
        if (mixFrames > 0 && mixCopied >= mixFrames * 4)
        {
            const uint32_t secs = rate ? mixFrames / rate : 0;
            fmt(b, sizeof b, "Saved %s", mixWav + 8);
            p.text(16, 48, b, F17B, pal.text);
            p.text(16, 72, "In /EXPORT on the card.", F14, pal.dim);
            char dur[24], size[24];
            fmt(dur, sizeof dur, "%u:%02u", secs / 60, secs % 60);
            fmtMB(mixFrames * 4 + 44, size, sizeof size);
            p.tile(16, 184, 372, "File", mixWav + 8);
            p.tile(396, 184, 186, "Length", dur);
            p.tile(590, 184, 194, "Size", size);
            p.text(16, 396, "Done. Copy it from /EXPORT on the card to any computer.", F14B, pal.text);
            p.text(16, 418, "Close goes back to Projects.", F12, pal.dim);
            const char* l2[8] = { "", "", "", "", "", "", "", "Close" };
            p.buttons(l2, 1u << 7);
            return;
        }
        fmt(b, sizeof b, "Saved %s x%d.wav", base, exportRepeats);
        p.text(16, 48, b, F17B, pal.text);
        p.text(16, 72, "In /EXPORT on the card.", F14, pal.dim);
        blocks(120, exportRepeats < 4 ? exportRepeats : 4);
        char file[48], len[24], size[24];
        fmt(file, sizeof file, "%s x%d.wav", base, exportRepeats);
        const uint32_t tot10 = (uint32_t)((uint64_t)loop * exportRepeats * 10 / rate);
        fmt(len, sizeof len, "%u.%u s", tot10 / 10, tot10 % 10);
        fmtMB((uint32_t)((uint64_t)loop * exportRepeats * 2) + 44, size, sizeof size);
        p.tile(16, 184, 372, "File", file);
        p.tile(396, 184, 186, "Length", len);
        p.tile(590, 184, 194, "Size", size);
        p.text(16, 396, "Done. Copy it from /EXPORT on the card to any computer.", F14B, pal.text);
        p.text(16, 418, "Close goes back to Projects.", F12, pal.dim);
        const char* l[8] = { "", "", "", "", "", "", "", "Close" };
        p.buttons(l, 1u << 7);
        return;
    }
    if (job == Job::Export)
    {
        const uint32_t loopLen = loop ? loop : 1;
        int curRepeat = (int)(jobDone / loopLen) + 1;
        if (curRepeat > exportRepeats) curRepeat = exportRepeats;
        fmt(b, sizeof b, "Writing %s x%d.wav", base, exportRepeats);
        p.text(16, 48, b, F17B, pal.text);
        fmt(b, sizeof b, "Repeat %d of %d", curRepeat, exportRepeats);
        p.text(16, 72, b, F14, pal.dim);
        p.bar(16, 120, 768, 16, exportPercent, pal.text, pal.track);
        const uint32_t remain = jobTotal > jobDone ? jobTotal - jobDone : 0;
        const uint32_t remainS = remain / rate;
        fmt(b, sizeof b, "%d%% - about %u s left", exportPercent, remainS);
        p.text(16, 146, b, F14, pal.text);
        blocks(192, curRepeat < 4 ? curRepeat : 4);
        fmt(s1, sizeof s1, "Writing repeat %d of %d. About %u s left.", curRepeat, exportRepeats, remainS);
        fmt(s2, sizeof s2, "Cancel stops and deletes the half-written file.");
        p.text(16, 396, s1, F14B, pal.text);
        p.text(16, 418, s2, F12, pal.dim);
        const char* l[8] = { "", "", "", "", "", "", "", "Cancel" };
        p.buttons(l);
        return;
    }
    // Save / Load: not in the Bloom frames (they cover Export only), so this keeps the same
    // card/tile/sentence language rather than guessing at a frame that was never drawn.
    fmt(b, sizeof b, "%s %s", saving ? "Saving" : "Opening", projectName);
    p.text(16, 48, b, F17B, pal.text);
    p.bar(16, 120, 768, 16, exportPercent, pal.text, pal.track);
    fmt(b, sizeof b, "%d%%", exportPercent);
    p.text(16, 146, b, F14, pal.text);
    fmt(s1, sizeof s1, "%s %s, %d%% done.", saving ? "Saving" : "Opening", projectName, exportPercent);
    p.text(16, 396, s1, F14B, pal.text);
    const char* l[8] = { "", "", "", "", "", "", "", "Cancel" };
    p.buttons(l);
}

//--------------------------------------------------------------------------------------------
// 4.11 Pads
void App::drawPads(Pen& p)
{
    p.topBar(model, true, "Pads");
    p.text(16, 48, "Pad mode", F17B, pal.text);
    p.text(16, 72, "What the 48 pads play when a track uses samples.", F14, pal.dim);
    const bool keys = padsKeysMode;
    char nm[32], b[64];
    for (int k = 0; k < 2; k++)
    {
        const int x = 16 + k * 388;
        const bool active = ((k == 1) == keys);
        p.round(x, 104, 380, 270, pal.panel, 18);
        if (active) { p.ring(x, 104, 380, 270, pal.text); p.ring(x + 1, 105, 378, 268, pal.text); }
        p.text(x + 18, 120, k ? "Keys mode" : "Pad mode", F17B, pal.text);
        p.text(x + 18, 144, k ? "One sample across all 48, a semitone apart" : "Each pad plays its own sample", F12, pal.dim);
        int loaded = 0;
        for (int i = 0; i < 48; i++)
        {
            const int cx = x + 18 + (i % 12) * 29, cy = 172 + (i / 12) * 26;
            uint32_t col;
            if (k == 1) col = (i % 12 == 0) ? pal.text : mixColor(pal.bg, pal.text, 45);
            else
            {
                const bool has = hal.sampleName(i, nm, sizeof nm);
                if (has) loaded++;
                col = i == hal.currentSample() ? pal.text : has ? mixColor(pal.bg, pal.text, 45) : mixColor(pal.bg, pal.text, 10);
            }
            p.rect(cx, cy, 24, 21, col);
        }
        if (k == 0)
        {
            const bool has = hal.sampleName(hal.currentSample(), nm, sizeof nm);
            fmt(b, sizeof b, "Pad %d - %s", hal.currentSample() + 1, has ? nm : "empty");
            p.text(x + 18, 290, b, F14B, pal.text);
            fmt(b, sizeof b, "%d of 48 loaded - Shift + pad opens its settings", loaded);
            p.text(x + 18, 312, b, F12, pal.dim);
        }
        else
        {
            p.text(x + 18, 290, "The root note repeats on pads 1, 13, 25 and 37", F14B, pal.text);
            p.text(x + 18, 312, "Each row is an octave, the root on the left", F12, pal.dim);
        }
    }
    p.text(16, 396, keys ? "Keys mode is on for the whole pad set: one sample plays across all 48." : "Pad mode is on for the whole pad set: each pad plays its own sample.", F14B, pal.text);
    p.text(16, 418, "Switching keeps every sample loaded.", F12, pal.dim);
    const char* l[8] = { "Pad mode", "Keys mode", "", "", "", "", "Memory", "Back" };
    p.buttons(l, (uint8_t)((keys ? 2 : 1) | 64));
}

//--------------------------------------------------------------------------------------------
// N2 Memory (Sample Play/Config, B7 from Pads)
void App::drawMemory(Pen& p)
{
    p.topBar(model, true, "Memory");
    p.text(16, 48, "Memory", F17B, pal.text);
    p.text(16, 72, "Recording time, samples and the project on the card.", F14, pal.dim);
    p.text(16, 108, "Tracks", F14B, pal.text);
    const uint32_t rate = hal.sampleRate() ? hal.sampleRate() : 1;
    const uint32_t loopSec = session.loopFrames() / rate;
    const uint32_t trackSec = loopSec > kMaxTakeSeconds ? kMaxTakeSeconds : loopSec;
    char b[80];
    int usedTracks = 0;
    for (int t = 0; t < 4; t++) if (session.hasPart(t)) usedTracks++;
    fmt(b, sizeof b, "%u.0 s of %u s", (unsigned)(usedTracks * trackSec), (unsigned)(kMaxTakeSeconds * 4));
    p.textRight(784, 108, b, F14B, pal.text);
    for (int t = 0; t < 4; t++)
    {
        const int y = 134 + t * 30;
        const uint32_t sec = session.hasPart(t) ? trackSec : 0;
        p.text(16, y, model.lane[t].name, F14, pal.text);
        p.bar(140, y + 6, 520, 10, (int)(sec * 100 / (kMaxTakeSeconds ? kMaxTakeSeconds : 1)), pal.tD[t], pal.track);
        fmt(b, sizeof b, "%u.0 of %u s", (unsigned)sec, (unsigned)kMaxTakeSeconds);
        p.textRight(784, y, b, F14, pal.dim);
    }
    p.text(16, 270, "Samples", F14B, pal.text);
    uint32_t used = 0, total = 0;
    hal.sampleMemory(used, total);
    p.bar(140, 276, 520, 10, total ? (int)((uint64_t)used * 100 / total) : 0, pal.text, pal.track);
    fmt(b, sizeof b, "%u.%u of %u.%u MB", used / 1000000, (used % 1000000) / 100000, total / 1000000, (total % 1000000) / 100000);
    p.textRight(784, 270, b, F14, pal.dim);
    p.text(16, 310, "Project", F14B, pal.text);
    fmt(b, sizeof b, "%s - saved on the card", projectName);
    p.text(140, 310, b, F14, pal.text);
    fmt(b, sizeof b, "%d of 4 tracks used, %u.%u of %u.%u MB of samples.", usedTracks, used / 1000000, (used % 1000000) / 100000, total / 1000000, (total % 1000000) / 100000);
    p.text(16, 396, b, F14B, pal.text);
    p.text(16, 418, "A take stops by itself when its track is full. Clearing a pad frees its sample memory.", F12, pal.dim);
    const char* l[8] = { "", "", "", "", "", "", "Pads", "Back" };
    p.buttons(l);
}

//--------------------------------------------------------------------------------------------
// 4.13 Popups and notices: a box over whatever is on the screen
namespace
{
// Bloom's shared popup frame (the frames' ghost()/pop()): a dimmed scrim below the top bar, a
// rounded panel, a title, up to 3 lines of body text, then up to 3 right-aligned choice pads
// that mirror the physical key row, B6 to B8 right to left. The frames fix the panel at
// 580 x 248 at (110, 92); popups with their own bigger layout (Copy, Bounce, Clear) ask for more.
struct Choice { const char* label; bool dot; };
void popScrim(Pen& p, const Palette& c)
{
    p.g.color(c.bg);
    p.g.alpha(184); // 72%, as the frames specify
    p.g.rect(0, 36, 800, 400);
    p.g.alpha(255);
}
void popPanel(Pen& p, const Palette& c, const char* title, const char* const* lines, int lineCount, int panelY = 92, int panelH = 248)
{
    popScrim(p, c);
    p.round(110, panelY, 580, panelH, c.panel, 18);
    p.text(136, panelY + 24, title, F17B, c.text);
    for (int i = 0; i < lineCount; i++) p.text(136, panelY + 56 + i * 22, lines[i], F14, c.text);
}
void popChoices(Pen& p, const Palette& c, const Choice* choices, int count, int selIndex, int panelY = 92, int panelH = 248)
{
    const int y = panelY + panelH - 72;
    for (int i = 0; i < count; i++)
    {
        const int x = 508 - (count - 1 - i) * 164;
        const bool on = i == selIndex;
        p.round(x, y, 156, 48, on ? c.text : mixColor(c.panel, c.text, 10), 14);
        const int tx0 = choices[i].dot ? x + 12 : x;
        // the frames' red dot is a 10px circle at (x+18, y+19); its centre (what p.dot takes) is
        // 5px lower than that corner, which the x side already added but the y side had not
        if (choices[i].dot) p.dot(x + 23, y + 24, 5, c.rec);
        p.textMid(tx0, 156, y + 15, choices[i].label, F14B, on ? c.bg : c.text);
    }
}
} // namespace

void App::drawPopup(Pen& p)
{
    const Palette& c = pal;
    char l1[48];
    switch (popupKind)
    {
        case Popup::Replace:
        {
            const int t = session.selected();
            char h[40]; fmt(h, sizeof h, "Replace the Part on %s?", model.lane[t].name);
            fmt(l1, sizeof l1, "Recording starts on the next bar 1 and records over it.");
            const char* lines[2] = { l1, "The earlier take stays for Undo until you record again." };
            popPanel(p, c, h, lines, 2);
            const uint32_t td = c.tD[t], tl = c.tL[t];
            p.round(136, 200, 528, 50, tl, 12);
            const Lane& L = model.lane[t];
            if (L.waveCount > 0)
            {
                uint8_t hh[120];
                for (int i = 0; i < L.waveCount; i++) hh[i] = (uint8_t)(2 + (L.wave[i] * 36) / 255);
                p.g.color(td);
                p.g.bars(146, 225, 508 / L.waveCount, 508 / L.waveCount > 1 ? 508 / L.waveCount - 1 : 1, hh, L.waveCount);
            }
            const Choice ch[2] = { { "Cancel", false }, { "Replace", true } };
            popChoices(p, c, ch, 2, 1);
            const char* l[8] = { "", "", "", "", "", "", "Cancel", "Replace" };
            p.buttons(l, 0, 7);
            return;
        }
        case Popup::NoSound:
        {
            fmt(l1, sizeof l1, "Nothing has reached the input for 8 seconds.");
            const char* lines[2] = { l1, "Check the cable, the source and the gain." };
            popPanel(p, c, "No sound on the input", lines, 2);
            // the frames' empty meter is meter(136, 212, 26, 0, 16, 18): 26 square cells, 16x18, 20px
            // pitch - this drew 16 cells at 18x40 on a 26px pitch with rounded corners, more than
            // double the real height and 10 cells short
            for (int i = 0; i < 26; i++) p.rect(136 + i * 20, 212, 16, 18, mixColor(c.bg, c.text, 10));
            const Choice ch[2] = { { "Cancel", false }, { "Retry", false } };
            popChoices(p, c, ch, 2, 1);
            const char* l[8] = { "", "", "", "", "", "", "Cancel", "Retry" };
            p.buttons(l, 1u << 7);
            return;
        }
        case Popup::NotArmed:
        {
            const char* lines[1] = { "Record a first take, then choose a track." };
            popPanel(p, c, "Nothing to record", lines, 1);
            const Choice ch[1] = { { "OK", false } };
            popChoices(p, c, ch, 1, 0);
            const char* l[8] = { "", "", "", "", "", "", "", "OK" };
            p.buttons(l, 1u << 7);
            return;
        }
        case Popup::SdMissing:
        {
            const bool onLoad = current == Screen::Load;
            const char* lines[2] = { onLoad ? "Samples cannot be listed or loaded." : "Put the card back in to save, load or export.", onLoad ? "Insert the card and press Retry." : "Recording and playing keep working from memory." };
            popPanel(p, c, "No SD card", lines, 2);
            const Choice ch[2] = { { "Back", false }, { "Retry", false } };
            popChoices(p, c, ch, 2, 1);
            const char* l[8] = { "", "", "", "", "", "", "Back", "Retry" };
            p.buttons(l, 1u << 7);
            return;
        }
        case Popup::Unsaved:
        {
            const char* lines[2] = { "This project has changes that are not saved.", "Save them first?" };
            popPanel(p, c, "Unsaved changes", lines, 2);
            const Choice ch[3] = { { "Cancel", false }, { "Don't save", false }, { "Save", false } };
            popChoices(p, c, ch, 3, 2);
            const char* l[8] = { "", "", "", "", "", "Cancel", "Don't save", "Save" };
            p.buttons(l, 1u << 7);
            return;
        }
        case Popup::Message:
        {
            const char* head = popupArg == 3 ? "Cannot open" : popupArg == 4 ? "Nothing to export" : (popupArg == 1 || popupArg == 5) ? "Memory full" : popupArg == 2 ? "Nothing to undo" : popupArg == 6 ? "Cannot load" : popupArg == 7 ? "Nothing to resample" : popupArg == 8 ? "Nothing to copy or undo" : popupArg == 9 ? "Nothing to clear" : popupArg == 10 ? "Cannot double" : popupArg == 11 ? "Too long to double" : "Notice";
            const char* line1 = popupArg == 3 ? "This file is not a Four-Track project." : popupArg == 4 ? "Record something first." : popupArg == 1 ? "No room for another Part." : popupArg == 2 ? "There is no earlier take on this track." : popupArg == 5 ? "This sample does not fit in the sample memory." : popupArg == 6 ? "Only 8, 16 and 24 bit PCM WAV files load." : popupArg == 7 ? "Record a Part first." : popupArg == 8 ? "Select a track with a Part. Shift + Copy undoes the last copy or clear." : popupArg == 9 ? "There is no Part to clear." : popupArg == 10 ? "A loop of whole bars is needed, with nothing recording." : popupArg == 11 ? "Doubled it would be longer than 20 s." : popupArg == 12 ? "Bounce needs an empty track. Clear one first." : "";
            const char* lines[1] = { line1 };
            popPanel(p, c, head, lines, 1);
            const Choice ch[1] = { { "OK", false } };
            popChoices(p, c, ch, 1, 0);
            const char* l[8] = { "", "", "", "", "", "", "", "OK" };
            p.buttons(l, 1u << 7);
            return;
        }
        case Popup::ReplaceSlot:
        {
            char n[28], a[48], b[56];
            int len = 0;
            hal.sampleName(ldSlot, n, sizeof n);
            fmt(a, sizeof a, "Slot %d has %s.", ldSlot + 1, n);
            char nm[28];
            for (; len < 27 && ldEntry[ldSel].name[len] != 0; len++) nm[len] = ldEntry[ldSel].name[len];
            nm[len] = 0;
            if (len > 4 && nm[len - 4] == '.') nm[len - 4] = 0;
            fmt(b, sizeof b, "%s takes its place on the pads.", nm);
            char h[28]; fmt(h, sizeof h, "Replace slot %d?", ldSlot + 1);
            const char* lines[3] = { a, b, "Parts already recorded from the pads do not change." };
            popPanel(p, c, h, lines, 3);
            const Choice ch[2] = { { "Cancel", false }, { "Replace", false } };
            popChoices(p, c, ch, 2, 1);
            const char* l[8] = { "", "", "", "", "", "", "Cancel", "Replace" };
            p.buttons(l, 1u << 7);
            return;
        }
        case Popup::Busy:
        {
            char t[60];
            fmt(t, sizeof t, "Keeping the old Part on Track %d so Shift + Copy can bring it back.", bkDst + 1);
            const char* lines[1] = { t };
            popPanel(p, c, "Copying", lines, 1, 157, 122);
            p.round(174, 240, 452, 8, c.track, 4);
            p.round(174, 240, 452 * popupArg / 100 > 8 ? 452 * popupArg / 100 : 8, 8, c.text, 4);
            char pct[8]; fmt(pct, sizeof pct, "%d%%", popupArg);
            p.textRight(626, 256, pct, F12, c.dim);
            const char* none[8] = {};
            p.buttons(none);
            return;
        }
        case Popup::Copy:
        {
            const int src = session.selected();
            char t[40]; fmt(t, sizeof t, "Copy Track %d to ...", src + 1);
            const char* lines[3] = { "The copy keeps trims, fades and Offset.", "Level, pan and effect slots stay with the target track.", "Shift + Copy undoes it. Bounce mixes tracks onto an empty one." };
            popPanel(p, c, t, lines, 3, 70, 290);
            for (int i = 0; i < 4; i++)
            {
                const int x = 136 + i * 134, y = 130;
                const bool source = i == src;
                p.round(x, y, 124, 62, (!source && i == copyTarget) ? mixColor(c.panel, c.text, 10) : c.panel, 14);
                char tt[20]; fmt(tt, sizeof tt, "%d %s", i + 1, model.lane[i].name);
                p.text(x + 10, y + 10, tt, F14B, source ? c.dim : c.text);
                p.text(x + 10, y + 34, source ? "Source" : (session.hasPart(i) ? "Has a Part" : "Empty"), F12, c.dim);
            }
            if (session.hasPart(copyTarget))
            {
                char tt[48]; fmt(tt, sizeof tt, "Track %d has a Part. Copying replaces it.", copyTarget + 1);
                p.text(136, 200, tt, F12, c.warn);
            }
            const Choice ch[2] = { { "Cancel", false }, { "Copy", false } };
            popChoices(p, c, ch, 2, 1, 70, 290);
            const char* lc[8] = { "Track 1", "Track 2", "Track 3", "Track 4", "Bounce", "", "Cancel", "Copy" };
            p.buttons(lc, (uint8_t)(1u << copyTarget), -1, (uint8_t)(1u << src));
            return;
        }
        case Popup::Bounce:
        {
            char t[48]; fmt(t, sizeof t, "Bounce onto Track %d", bounceTarget + 1);
            const char* lines[3] = { "Tracks 1 to 4 pick what is mixed. Level, mute, trims, fades and", "Offset are baked in. The result is mono; sends and tone are not.", bounceClear ? "The mixed tracks are cleared afterwards." : "The mixed tracks stay as they are." };
            popPanel(p, c, t, lines, 3, 70, 290);
            for (int i = 0; i < 4; i++)
            {
                const int x = 136 + i * 134, y = 130;
                const bool tgt = i == bounceTarget;
                p.round(x, y, 124, 62, ((bounceSel >> i) & 1) != 0 ? mixColor(c.panel, c.text, 10) : c.panel, 14);
                char tt[20]; fmt(tt, sizeof tt, "%d %s", i + 1, model.lane[i].name);
                p.text(x + 10, y + 10, tt, F14B, (tgt || !session.hasPart(i)) ? c.dim : c.text);
                p.text(x + 10, y + 34, tgt ? "Target" : !session.hasPart(i) ? "Empty" : (((bounceSel >> i) & 1) ? "Mixed in" : "Left out"), F12, c.dim);
            }
            const Choice ch[2] = { { "Cancel", false }, { "Bounce", false } };
            popChoices(p, c, ch, 2, 1, 70, 290);
            const char* lc[8] = { "1", "2", "3", "4", bounceClear ? "Clear: on" : "Clear: off", "", "Cancel", "Bounce" };
            p.buttons(lc, bounceSel, -1, bounceTarget >= 0 ? (uint8_t)(1u << bounceTarget) : 0);
            return;
        }
        case Popup::Clear:
        {
            const int sel = session.selected();
            char h[32];
            if (clearAll) fmt(h, sizeof h, "Clear all tracks?"); else fmt(h, sizeof h, "Clear Track %d?", sel + 1);
            const uint32_t rate = hal.sampleRate() ? hal.sampleRate() : 44100;
            const uint32_t hund = (uint32_t)((uint64_t)session.loopFrames() * 100 / rate);
            int parts = 0;
            for (int i = 0; i < 4; i++) if (session.hasPart(i)) parts++;
            char t1[56];
            if (clearAll) fmt(t1, sizeof t1, "%d Part%s, %u.%02u s each", parts, parts == 1 ? "" : "s", hund / 100, hund % 100);
            else fmt(t1, sizeof t1, "%s - %u.%02u s", model.lane[sel].name, hund / 100, hund % 100);
            const char* lines[3] = { t1, "The Loop and tempo stay as they are.", clearAll ? "Clear keeps the Loop, tempo, glitch and mixer settings. Reset all forgets those too." : "Shift + Copy brings it back. Shift + Delete clears all tracks." };
            popPanel(p, c, h, lines, 3);
            const Choice ch[2] = { { "Cancel", false }, { "Clear", false } };
            popChoices(p, c, ch, 2, 1);
            const char* lc[8] = { "", "", "", "", "", clearAll ? "Reset all" : "", "Cancel", "Clear" };
            p.buttons(lc, 1u << 7);
            return;
        }
        default: return;
    }
}
//--------------------------------------------------------------------------------------------
// C10 Chords (Note button)
// The chord pad map as the design draws it: left hand columns 1 to 8, right hand 9 to 12
static int slen(const char* s) { int n = 0; while (s[n] != 0) n++; return n; }
// The pad map's columns and rows, exactly as the design places them (PX/padMap in the frames):
// column pitch 63 (57 wide, 6 apart), an extra 14 px gap before the right hand (col 8);
// row pitch 64 (58 tall, 6 apart), an extra 4 px gap before the note rows (row 2).
static const int kPadX[12] = { 16, 79, 142, 205, 268, 331, 394, 457, 534, 597, 660, 723 };
static const int kPadY[4] = { 140, 204, 272, 336 };
static const int kPadH[4] = { 58, 58, 58, 58 };

void App::drawChordPad(Pen& p, int pad, int px, int py, int pw, int ph)
{
    const PadInfo pi = Chords::info(pad);
    const bool held = heldCount[pad] != 0;
    char name[24], out[8];
    chords.label(pad, name, sizeof name);
    const int len = slen(name);
    uint32_t fill = pal.panel, ink = pal.text;
    int font = F17B;
    bool stroke = false;
    uint32_t strokeColour = pal.dim;
    switch (pi.role)
    {
        case Role::Chord:
        {
            static const int famHue2[3] = { 2, 3, 0 };
            const int fh = famHue2[(int)chords.family(pad) % 3];
            font = len >= 5 ? F14B : F17B;
            fill = held ? pal.t[fh] : pal.tL[fh];
            ink = held ? pal.bg : pal.text;
            break;
        }
        case Role::Note:
        {
            static const int famHue3[3] = { 2, 3, 0 };
            const bool tone = chords.isChordTone(pad);
            const int fh = lastFamily >= 0 ? famHue3[lastFamily % 3] : 2;
            font = tone ? F17B : F17;
            ink = tone ? pal.text : pal.dim;
            if (tone) fill = pal.tL[fh];
            if (held) { fill = pal.t[fh]; ink = pal.bg; }
            break;
        }
        case Role::Mod:
        {
            const bool latched = (latchedMods >> pi.index) & 1;
            const bool on = ((chords.mods >> pi.index) & 1) != 0;
            font = on ? F17B : F17;
            fill = mixColor(pal.bg, pal.text, 7);
            if (on) { fill = pal.text; ink = latched ? pal.marker : pal.bg; }
            break;
        }
        case Role::Style:
            font = chords.styleChosen(pi.index) ? F14B : F14;
            if (len > 6) font = F12;
            fill = mixColor(pal.bg, pal.text, 7);
            if (chords.styleChosen(pi.index)) { fill = mixColor(pal.bg, pal.text, 22); ink = pal.text; }
            break;
        case Role::Hold:
            font = F14;
            fill = mixColor(pal.bg, pal.text, 7);
            if (chHold) { fill = pal.marker; ink = pal.bg; font = F14B; }
            break;
        default:
            font = held ? F14B : F14;
            fill = mixColor(pal.bg, pal.text, 7);
            if (held) fill = pal.sel;
            break;
    }
    p.card(px, py, pw, ph, fill);
    int ty = py + ph / 2 - 9;
    if (stroke) ty = py + ph / 2 - 12;
    p.textMid(px, pw, ty, name, font, ink);
    if ((usedPads[session.selected() & 3] >> pad) & 1) p.rect(px + pw - 9, py + 4, 5, 5, held ? pal.bg : pal.marker);
    if (pi.role == Role::Chord)
    {
        chords.outsideName(pad, out, sizeof out);
        if (out[0] != 0) p.textMid(px, pw, py + ph - 20, out, F12, pal.dim);
    }
}

void App::drawChords(Pen& p)
{
    const Palette& pc = pal;
    p.topBar(model, true, "Chords");
    const ChordCfg& c = chords.cfg;
    static const int famOfCol[3] = { 2, 3, 0 }; // home, away, tension take the mint, sky and orange hues
    (void)famOfCol;
    uint8_t ln[kMaxChordNotes];
    const int lnCount = (lastChordName[0] != 0 && lastFamily >= 0) ? chords.lastChord(ln) : 0;
    // the family hue: Home mint, Away sky, Tension orange (as the chord pads carry them)
    static const int famHue[3] = { 2, 3, 0 };
    char b[100];
    if (lnCount > 0)
    {
        // what is sounding: its name, its job, its notes, where it wants to go
        const int fh = famHue[lastFamily < 0 || lastFamily > 2 ? 0 : lastFamily];
        p.text(16, 48, lastChordName, F17B, pc.text);
        static const char* const famName[3] = { "Home", "Away", "Tension" };
        const char* fnm = famName[lastFamily < 0 || lastFamily > 2 ? 0 : lastFamily];
        const int fw = p.width(fnm, F14B) + 24;
        p.pill(16, 74, fw, 22, pc.tL[fh]);
        p.textMid(16, fw, 76, fnm, F14B, pc.text);
        char notes[48];
        int nn = 0;
        for (int i = 0; i < lnCount && nn < 40; i++) { const char* k = Chords::keyName(ln[i] % 12); for (; *k && nn < 44; k++) notes[nn++] = *k; if (i + 1 < lnCount) notes[nn++] = ' '; }
        notes[nn] = 0;
        fmt(b, sizeof b, "in %s %s - %s", Chords::keyName(c.key), Chords::scaleName(c.scale), notes);
        p.text(16 + fw + 10, 77, b, F14, pc.text);
        const char* tonic = Chords::keyName(c.key);
        if (lastFamily == 2) fmt(b, sizeof b, "It wants to go home to %s.", tonic);
        else if (lastFamily == 1) fmt(b, sizeof b, "It moves away from home (%s).", tonic);
        else fmt(b, sizeof b, "It sits at home in %s.", tonic);
        p.text(16, 102, b, F14, pc.dim);
    }
    else
    {
        fmt(b, sizeof b, "%s %s", Chords::keyName(c.key), Chords::scaleName(c.scale));
        p.text(16, 48, b, F17B, pc.text);
        p.text(16, 72, "Each chord is coloured by its job in the key.", F14, pc.text);
        static const char* const fam[3] = { "Home - I iii vi", "Away - ii IV", "Tension - V vii" };
        static const int fw[3] = { 116, 96, 124 };
        int fx = 16;
        for (int i = 0; i < 3; i++)
        {
            p.pill(fx, 96, fw[i], 22, pc.tL[famHue[i]]);
            p.textMid(fx, fw[i], 98, fam[i], F14B, pc.text);
            fx += fw[i] + 6;
        }
    }
    // a keyboard of two octaves with the sounding notes lit, the root in the deep shade
    {
        const int kx = 404, ky = 46;
        const int fh = famHue[lastFamily < 0 || lastFamily > 2 ? 0 : lastFamily];
        static const int whiteSemi[7] = { 0, 2, 4, 5, 7, 9, 11 };
        auto litKey = [&](int semi) {
            for (int i = 0; i < lnCount; i++)
            {
                int m = (int)ln[i] - 48; // C3 is the first key
                m = ((m % 24) + 24) % 24;
                if (m == semi) return i == 0 ? 2 : 1;
            }
            return 0;
        };
        for (int i = 0; i < 14; i++)
        {
            const int semi = (i / 7) * 12 + whiteSemi[i % 7];
            const int lit = litKey(semi);
            p.round(kx + i * 27, ky, 26, 64, lit ? (lit == 2 ? pc.tD[fh] : pc.t[fh]) : mixColor(pc.bg, pc.text, 84), 5);
            if (lit) { const char* kn = Chords::keyName(semi % 12); p.textMid(kx + i * 27, 26, ky + 44, kn, F14B, pc.bg); }
        }
        static const int blackAfter[5] = { 0, 1, 3, 4, 5 };
        for (int o = 0; o < 2; o++)
            for (int q = 0; q < 5; q++)
            {
                const int semi = o * 12 + whiteSemi[blackAfter[q]] + 1;
                const int lit = litKey(semi);
                p.round(kx + (o * 7 + blackAfter[q] + 1) * 27 - 8, ky, 15, 38, lit ? (lit == 2 ? pc.tD[fh] : pc.t[fh]) : pc.bg, 4);
            }
    }
    // the numerals over the chord columns, in the chord family colours
    static const char* const roman[8] = { "I", "ii", "iii", "IV", "V", "vi", "vii", "I" };
    static const int famOf[7] = { 0, 1, 0, 1, 2, 0, 2 };
    for (int col = 0; col < 8; col++) p.textMid(kPadX[col], 57, 122, roman[col], F12, pal.t[famOf[col % 7]]);
    for (int pad = 0; pad < 48; pad++)
    {
        const int col = pad % 12, row = pad / 12;
        drawChordPad(p, pad, kPadX[col], kPadY[row], 57, kPadH[row]); // full 58px tall, as kPadY's own pitch assumes (a stale "- 4" here used to shrink every pad 4px short and widen every row gap by 4px past the frames' 6/10/6)
    }
    p.text(16, 412, "Left hand: chords on rows 1 and 2, notes below. Right hand: hold a modifier (double-tap latches), tap a style.", F12, pal.dim);
    const char* l[8] = { "Play", "Rec", "Harmony", "Sound", "Sets", "", padsChords ? "Pads: on" : "Pads: off", "Back" };
    p.buttons(l, (uint8_t)((session.playing() ? 1 : 0) | (padsChords ? 64 : 0)));
}

// 6.4 Play view: the selected Part's lane, the other tracks in one line, and the chord pads
void App::drawPlayView(Pen& p)
{
    // 65 px pitch (59 wide, 6 apart): the frames' own 63-pitch pad grid widened the row-label-free
    // way, kept within this screen's existing right edge. This used to be a 63-wide pad at roughly
    // the same pitch (62 or 63) - touching, even overlapping by 1px in places - confirmed by
    // pixel-sampling a row of it; same for the 0px gaps the old py/ph pitch left between rows 0-1
    // and 2-3 (only row 1-2 had the frames' extra note-row gap).
    // Rows end at y 378, the same budget the role-map grid below uses, so the grid never reaches
    // the shared sentence/hint line fixed at y 378/400 (the old py/ph pitch ended at 402, running
    // 24px into it - confirmed by pixel-sampling: the grid's last row and the hint text were
    // genuinely interleaved, not just close). drawChordPad centres its own content on ph/2, so the
    // shorter row still fits a chord name or note label at this size, the same way the role pad
    // grid's own 46px rows already do.
    static const int px[12] = { 14, 79, 144, 209, 274, 339, 404, 469, 534, 599, 664, 729 };
    static const int py[4] = { 172, 224, 276, 332 };
    static const int ph[4] = { 46, 46, 46, 46 };
    // The top bar and a plain bar ruler at its own 170/600, not Home's new shared-timeline one
    // (Home's stage0 now draws that timeline's grid and loop tabs, which do not apply here).
    p.topBar(model, true, "Play");
    switch (model.statusKind)
    {
        case 1: for (int d = -5; d <= 5; d++) p.rect(14, 43 + d, 12 - (d < 0 ? -d : d) * 2, 1, pal.text); break;
        case 2: p.dot(19, 43, 5, pal.rec); break;
        case 3: p.dot(19, 43, 5, pal.sel); break;
        default: p.rect(14, 38, 10, 10, pal.text); break;
    }
    const int sel = session.selected();
    const Lane& L = model.lane[sel];
    const TrackRole selRole = selectedRole();
    // Bloom's chord strip: when this track is Bass, Melody, or the Chords track itself, and a
    // progression has been recorded, the plain bar ruler becomes the recorded chords, coloured by
    // family, with a now/next readout in place of the ordinary status note.
    const bool chordAware = chordEvCount > 0 && model.loopFrames > 0 &&
        (selRole == TrackRole::Bass || selRole == TrackRole::Melody || selRole == TrackRole::Chords);
    p.text(32, 36, model.status, F14, model.statusKind == 2 ? pal.rec : pal.text);
    if (!chordAware && model.statusNote[0] != 0) p.text(174, 36, model.statusNote, F12, pal.dim);
    // The strip takes the ordinary status-note/bar-ruler row: each block is the chord's own name,
    // the playhead tick shows which one is sounding now, so no separate "now" readout is needed.
    if (chordAware) drawChordStrip(p, 170, 34, 600, 14, model.posFrames);
    else if (model.loopFrames > 0 && model.barCount > 0)
    {
        for (int b = 0; b < model.barCount; b++)
        {
            const int bx = 170 + (b * 600) / model.barCount;
            p.rect(bx, 34, 1, 14, pal.dim);
            char n[4];
            fmt(n, sizeof n, "%d", b + 1);
            p.text(bx + 4, 34, n, F12, pal.dim);
        }
    }
    p.text(720 + (64 - p.width(model.pos, F14B)) / 2, 11, model.pos, F14B, pal.text);
    const int ly = 58, lh = 80, wx = 170, ww = 600;
    const uint32_t tdk = pal.tD[sel & 3], tlt = pal.tL[sel & 3];
    // A count-in beat flashes the card toward the track's own darker tint and fades, matching the
    // pad lights' flash-and-fade so the beat is as visible here as it is on the pads.
    p.card(14, ly, 772, lh, L.countInPulse > 0 ? mixColor(tlt, tdk, L.countInPulse * 2 / 5) : tlt);
    if (L.active) { p.ring(14, ly, 772, lh, tdk); p.ring(15, ly + 1, 770, lh - 2, tdk); }
    else if (L.countInPulse > 0)
    {
        const uint32_t ringColor = mixColor(tlt, tdk, L.countInPulse);
        p.ring(14, ly, 772, lh, ringColor);
        p.ring(15, ly + 1, 770, lh - 2, ringColor);
    }
    char b[16];
    fmt(b, sizeof b, "%d", sel + 1);
    p.dot(32, ly + 20, 11, tdk);
    p.textMid(22, 20, ly + 12, b, F14B, pal.bg);
    p.text(50, ly + 10, L.name, F17B, pal.text);
    if (L.tag[0] != 0) p.text(26, ly + 40, L.tag, F12, pal.dim);
    if (L.active) { p.dot(34, ly + 62, 4, pal.rec); p.text(44, ly + 56, "Recording", F12, pal.text); }
    if (L.active && session.mode() == FourTrackSession::Mode::RecordingPart)
    {
        // what is being recorded, drawn as it comes in
        p.g.color(tdk);
        for (int i = 0; i < 120; i++)
        {
            if (liveWave[i] == 0) continue;
            const int h = 2 + liveWave[i] * (lh - 14) / 255;
            p.g.rect(wx + i * ww / 120, ly + lh / 2 - h / 2, ww / 120, h);
        }
    }
    else if (L.hasPart && L.waveCount > 0)
    {
        if (L.bitmap)
        {
            p.g.color(tdk);
            p.g.mask(sel * 3, wx, ly, ww, lh);
        }
        else
        {
            p.g.color(tdk);
            for (int i = 0; i < L.waveCount; i++)
            {
                const int h = 2 + L.wave[i] * (lh - 14) / 255;
                p.g.rect(wx + i * ww / L.waveCount, ly + lh / 2 - h / 2, ww / L.waveCount - 1, h);
            }
        }
    }
    else
    {
        p.text(wx + 8, ly + 14, L.msg1[0] != 0 ? L.msg1 : "Empty track", F17B, L.msg1[0] != 0 ? pal.text : pal.dim);
        if (L.msg2[0] != 0) p.text(wx + 8, ly + 44, L.msg2, F14, pal.text);
    }
    const int bars = model.barCount;
    for (int i = 1; i < bars && i < 16; i++) p.rect(wx + i * ww / bars, ly, 1, lh, pal.frame);
    if (model.loopFrames > 0)
    {
        const int hx = wx + (int)((uint64_t)model.posFrames * ww / model.loopFrames);
        p.g.color(0x000000);
        p.g.alpha(110);
        p.g.rect(hx, ly, wx + ww - hx, lh); // what the playhead has not reached is darker
        p.g.alpha(255);
        p.rect(hx, ly, 2, lh, pal.text);
    }
    if (L.muted) { p.g.color(0x000000); p.g.alpha(150); p.g.rect(wx, ly, ww, lh); p.g.alpha(255); }
    // the other tracks in one line, the chord at the right
    int x = 14;
    for (int t = 0; t < 4; t++)
    {
        if (t == sel) continue;
        const Lane& O = model.lane[t];
        p.card(x, 144, 124, 22, pal.tL[t & 3]);
        fmt(b, sizeof b, "%d", t + 1);
        p.text(x + 8, 148, b, F12, pal.dim);
        p.text(x + 24, 148, O.hasPart ? (O.tag[0] != 0 ? O.tag : "Part") : "empty", F12, O.hasPart ? pal.text : pal.dim);
        if (O.muted) { p.card(x + 98, 147, 20, 16, pal.sel); p.text(x + 103, 148, "M", F12, pal.text); }
        x += 130;
    }
    const TrackRole role = selectedRole();
    const bool roleMap = role == TrackRole::Bass || role == TrackRole::Melody || role == TrackRole::Drums;
    if (roleMap)
    {
        // the role's own pad map: row labels at the left, pads 6 px apart both ways (design 6.5's
        // grid48 convention), inside the width this row-labelled layout actually has. This had
        // (a) 57-wide columns at a 57 pitch - col 0..11 literally touching with no gap at all,
        // confirmed by pixel-sampling a row: a hard colour-to-colour edge, not even the 1px
        // antialiasing a true gap leaves - the same stale pitch the Chords pad grid (C1/C2) was
        // fixed away from in a463429 but this copy of it was never updated; and (b) 52-tall rows
        // at the same 52 pitch, leaving rows 0-1 and 1-2 touching too (confirmed the same way).
        // Columns are narrowed from the frames' 57 px to 53 so a real 6 px gap fits in the span
        // this screen already gives the grid (x 84 to 786, left of x 84 reserved for the row
        // labels the frames don't draw).
        static const int rx[12] = { 84, 143, 202, 261, 320, 379, 438, 497, 556, 615, 674, 733 };
        constexpr int kRoleColW = 53;
        constexpr int kRoleRowH = 46, kRoleRowY0 = 172;
        static const int ry[4] = { kRoleRowY0, kRoleRowY0 + 52, kRoleRowY0 + 104, kRoleRowY0 + 160 };
        char st[40];
        fmt(st, sizeof st, "%s - %s", roleName((int)role), roleSoundName(role, roleSound[(int)role]));
        p.text(590, 148, st, F12, pal.dim);
        static const char* const labels[3][4] = { { "HIGH", "MID", "LOW", "SAFE" }, { "HIGH", "MID", "LOW", "SAFE" }, { "HIP-HOP", "DANCE", "LIVE", "REPEAT" } };
        const int li = role == TrackRole::Bass ? 0 : role == TrackRole::Melody ? 1 : 2;
        for (int r = 0; r < 4; r++) p.text(14, ry[r] + 16, labels[li][r], F12, pal.dim);
        // the divider between the note columns and the right-hand function columns: col 7 (the
        // last note column) used to reach past the old divider's x, so it sat under the pad and
        // was fully painted over, confirmed invisible by pixel-sampling; now centred in the real
        // 6 px gap between col 7 and col 8.
        p.rect((rx[7] + kRoleColW + rx[8]) / 2, kRoleRowY0, 1, ry[3] + kRoleRowH - kRoleRowY0, pal.frame);
        for (int pad = 0; pad < 48; pad++) drawRolePad(p, pad, rx[pad % 12], ry[pad / 12], kRoleColW, kRoleRowH);
    }
    else
    {
        if (lastChordName[0] != 0 && lastFamily >= 0)
        {
            p.text(590, 142, lastChordName, F17B, pal.t[lastFamily]);
            p.text(670, 148, lastFamily == 2 ? "Tension" : lastFamily == 1 ? "Away" : "Home", F12, pal.dim);
        }
        else p.text(590, 148, "Play a chord", F12, pal.dim);
        p.rect((px[7] + 59 + px[8]) / 2, 172, 1, py[3] + ph[3] - 172, pal.frame);
        for (int pad = 0; pad < 48; pad++) drawChordPad(p, pad, px[pad % 12], py[pad / 12], 59, ph[pad / 12]);
    }
    drawLayer(2, 0, model, pal, p.g);
    drawLayer(2, 1, model, pal, p.g);
}

void App::drawSets(Pen& p)
{
    p.topBar(model, true, "Chords - Sets");
    p.text(16, 48, "Chord sets", F17B, pal.text);
    p.text(16, 72, "A set keeps key, scale, style, sound, voicing, octave and play style.", F14, pal.dim);
    for (int i = 0; i < 8; i++)
    {
        const int x = 16 + (i % 4) * 194, y = 104 + (i / 4) * 116;
        const bool focus = i == setSel;
        p.round(x, y, 186, 108, focus ? mixColor(pal.bg, pal.text, 14) : setUsed[i] ? pal.panel : mixColor(pal.bg, pal.text, 4), 16);
        if (focus) p.frame(x, y, 186, 108, pal.text);
        char b[16];
        fmt(b, sizeof b, "Set %d", i + 1);
        p.text(x + 16, y + 14, b, F12, pal.dim);
        if (setUsed[i])
        {
            // the frames clip the name to a 156px box (overflow: hidden); p.text never clips, so a
            // name wide enough (bold caps near the 13-char limit) ran past the card into the next one
            char nmFit[16];
            p.text(x + 16, y + 36, fitText2(p, setNames[i], F17B, 156, nmFit, sizeof nmFit), F17B, pal.text);
            char sm[64];
            setsSummary(setData[i], sm, sizeof sm);
            p.text(x + 16, y + 62, sm, F12, pal.dim);
            if (setLoaded == i)
            {
                // the frames' dot is an 8px circle at (x+16, y+86); p.dot takes a centre, so it needs
                // its radius added on both axes, not just drawn straight from that top-left corner
                p.dot(x + 20, y + 90, 4, pal.marker);
                p.text(x + 30, y + 82, "in use", F12, pal.text);
            }
        }
        else p.text(x + 16, y + 36, focus ? "Empty - saving here" : "Empty", F14B, focus ? pal.text : pal.dim);
    }
    char s1[100], s2[100];
    char cur[64];
    uint8_t blob[138];
    packSet(blob);
    setsSummary(blob, cur, sizeof cur);
    if (setUsed[setSel]) fmt(s1, sizeof s1, "Set %d holds %s. Save overwrites it with the chords as they are now.", setSel + 1, setNames[setSel]);
    else fmt(s1, sizeof s1, "Set %d is empty. Save stores the chords as they are now: %s.", setSel + 1, cur);
    fmt(s2, sizeof s2, "Load asks first if the chords have unsaved changes. Recorded Parts are never stored in a set.");
    p.text(16, 396, s1, F14B, pal.text);
    p.text(16, 418, s2, F12, pal.dim);
    const char* l[8] = { "Save", "Load", "Rename", "", "", "Clear", "", "Back" };
    p.buttons(l, 1, -1, (uint8_t)(setUsed[setSel] ? 0 : ((1u << 1) | (1u << 2) | (1u << 5))));
}

//--------------------------------------------------------------------------------------------
// C11 Sound (Instr button)
static uint32_t patchSig(const SynthPatch& q)
{
    auto f = [](float v) { return (uint32_t)(v * 1000.0f + 1000.0f); };
    uint32_t h = (uint32_t)q.osc * 7919u;
    h = h * 31u + f(q.attack); h = h * 31u + f(q.decay); h = h * 31u + f(q.sustain); h = h * 31u + f(q.release);
    h = h * 31u + f(q.shape); h = h * 31u + f(q.pulse);
    return h;
}

void App::soundArtSync()
{
    if (!hal.maskDefault()) return;
    if (!artStatic)
    {
        artStatic = true;
        uint8_t ring[kDialBytes];
        artDialRing(ring);
        hal.maskWrite(kArtDialSlot, 0, ring, kDialBytes);
        for (int i = 0; i < kSynthPresets; i++)
        {
            uint8_t c[kCycleBytes];
            artPatchCycle(synthPreset(i), c);
            hal.maskWrite(kArtCycleSlot + i, 0, c, kCycleBytes);
        }
        artSig = 0;
    }
    const SynthPatch now = synthApply(sndBase, sndMacros);
    const uint32_t sig = patchSig(now) | 1u;
    if (sig != artSig)
    {
        artSig = sig;
        uint8_t wave[kNoteBytes], sil[kNoteBytes];
        artNote(now, wave, sil);
        hal.maskWrite(kArtNoteSlot, 0, wave, kNoteBytes);
        hal.maskWrite(kArtSilSlot, 0, sil, kNoteBytes);
    }
}

// 6.2 Sound: twelve patch tiles, the one-note picture and eight dials
void App::drawSound(Pen& p)
{
    p.topBar(model, true, "Chords - Sound");
    soundArtSync();
    const bool art = hal.maskDefault();
    const SynthPatch cur = synthApply(sndBase, sndMacros);
    // the patch tiles, 3 x 4
    for (int i = 0; i < kSynthPresets; i++)
    {
        const int x = 16 + (i % 3) * 128, y = 46 + (i / 3) * 84;
        const bool on = i == sndPreset;
        p.round(x, y, 122, 78, on ? pal.tL[1] : pal.panel, 14);
        if (on) { p.ring(x, y, 122, 78, pal.tD[1]); if (sndField == 0) p.ring(x + 1, y + 1, 120, 76, pal.tD[1]); }
        p.text(x + 12, y + 10, synthPreset(i).kind, F12, pal.dim);
        char nmFit[24];
        p.text(x + 12, y + 25, fitText2(p, synthPreset(i).name, F17B, 104, nmFit, sizeof nmFit), F17B, pal.text);
        if (art)
        {
            p.g.color(on ? pal.tD[1] : pal.wave);
            p.g.mask(kArtCycleSlot + i, x + 30, y + 50, kCycleW, kCycleH);
        }
    }
    // what the patch is
    const int nx = p.text(412, 48, cur.name, F17B, pal.text);
    const bool tweaked = sndMacros.any() || soundEdited();
    int kx = p.text(nx + 10, 54, synthPreset(sndPreset).kind, F12, pal.dim);
    if (tweaked)
    {
        p.rect(kx + 12, 55, 6, 6, pal.marker);
        p.text(kx + 22, 54, soundEdited() ? "Edited" : "Tweaked", F12, pal.marker);
    }
    p.text(412, 70, cur.blurb, F14, pal.dim);
    // one note of it
    p.round(412, 96, 372, 92, pal.panel, 14);
    p.text(424, 102, "One note", F12, pal.dim);
    p.text(424, 168, "press - hold - release", F12, pal.dim);
    if (art)
    {
        // the art picture is a fixed 376 x 48 (SoundArt.h); the card is a touch narrower (372), so
        // it sits flush with the card's left edge rather than at the label's indent
        p.g.color(tweaked ? pal.marker : pal.tD[1]);
        p.g.alpha(41);
        p.g.mask(kArtSilSlot, 412, 122, kNoteW, kNoteH);
        p.g.alpha(255);
        p.g.mask(kArtNoteSlot, 412, 122, kNoteW, kNoteH);
        p.rect(412 + kNoteW * 55 / 100, 122, 1, kNoteH, pal.frame);
    }
    // the eight knobs as bars that grow left or right of zero, in two columns
    for (int i = 0; i < kSynthMacros; i++)
    {
        const int cx0 = i < 4 ? 404 : 598, y = 206 + (i % 4) * 34;
        const bool focus = sndField == i + 1;
        const int m = sndMacros.v[i];
        if (focus) p.card(cx0 - 6, y - 5, 192, 30, mixColor(pal.bg, pal.text, 7));
        p.text(cx0, y, synthMacroName(i), F14B, pal.text);
        const int bx = cx0 + 64, bw = 90;
        p.round(bx, y + 7, bw, 6, mixColor(pal.bg, pal.text, 22), 3);
        p.rect(bx + bw / 2 - 1, y + 3, 2, 14, pal.dim);
        if (m != 0)
        {
            const int len = (bw / 2) * (m < 0 ? -m : m) / kMacroRange;
            p.round(m > 0 ? bx + bw / 2 : bx + bw / 2 - len, y + 7, len > 4 ? len : 4, 6, pal.tD[1], 3);
        }
        char v[8];
        if (m == 0) fmt(v, sizeof v, "0"); else fmt(v, sizeof v, "%s%d", m > 0 ? "+" : "-", m > 0 ? m : -m);
        p.textRight(cx0 + 184, y, v, F14B, m == 0 ? pal.dim : pal.tD[1]);
        if (focus) { p.ring(cx0 - 6, y - 5, 192, 30, pal.text); }
    }
    p.text(16, 396, "Shaping the sound.", F14B, pal.text);
    p.text(16, 418, "Jog changes the patch or knob. Hold B1 to hear it. B4 opens Humanise and the other feel settings.", F12, pal.dim);
    const char* l[8] = { "Hear", "", "Reset patch", "Humanise", "Knobs to 0", "", "Advanced", "Back" };
    p.buttons(l, hearPad >= 0 ? 1 : 0);
}

void App::drawSoundAdv(Pen& p)
{
    p.topBar(model, true, "Chords - Advanced");
    const SynthPatch& orig = synthPreset(sndPreset);
    const int rows = kSynthParams / 2; // the real synth (28 settings) has more rows than the frames'
                                       // 24-setting example; kept at the frames' row pitch (24 px)
    // The frames mark each cluster of related rows with a bold label in the chord colour at the row's
    // left edge (Osc 1/Filter/Amp, Filter env/LFO/Drive/Voice) - missing entirely before this, since
    // the real 28-param layout doesn't share the mock's exact row count per group.
    static const struct { int col, row; const char* label; } kGroups[] = {
        { 0, 0, "Osc" }, { 0, 6, "Filter" }, { 0, 10, "Amp" },
        { 1, 0, "Filter env" }, { 1, 4, "LFO" }, { 1, 8, "FX" }, { 1, 12, "Voice" },
    };
    bool anyChanged = false;
    for (int i = 0; i < kSynthParams; i++)
    {
        const int col = i / rows, row = i % rows;
        const int x = 16 + col * 392, y = 50 + row * 24;
        const bool focus = i == advField;
        if (focus) p.card(x - 8, y - 4, 384, 26, mixColor(pal.bg, pal.text, 10));
        for (const auto& g : kGroups) if (g.col == col && g.row == row) { p.text(x, y, g.label, F14B, pal.tD[1]); break; }
        const bool changed = synthParamGet(orig, i) != synthParamGet(sndBase, i);
        if (changed) anyChanged = true;
        p.text(x + 88, y, synthParamName(i), F14, pal.text);
        char v[24];
        synthParamText(sndBase, i, v, sizeof v);
        p.textRight(x + 376, y, v, F14B, changed ? pal.tD[1] : pal.text);
        p.round(x + 184, y + 7, 110, 6, mixColor(pal.bg, pal.text, 20), 3);
        const int len = (int)(synthParamFraction(sndBase, i) * 110.0f);
        if (len > 0) p.round(x + 184, y + 7, len, 6, pal.tD[1], 3);
    }
    char s1[100], s2[100];
    if (anyChanged)
    {
        char vv[24];
        synthParamText(sndBase, advField, vv, sizeof vv);
        fmt(s1, sizeof s1, "%s, edited: %s is %s.", synthPreset(sndPreset).name, synthParamName(advField), vv);
    }
    else fmt(s1, sizeof s1, "%s. Up and Down pick a row, jog changes it.", synthPreset(sndPreset).name);
    fmt(s2, sizeof s2, "Left and Right switch column. Reset all puts the patch back as saved.");
    p.text(16, 396, s1, F14B, pal.text);
    p.text(16, 418, s2, F12, pal.dim);
    const char* l[8] = { "Hear", "Rec", "Reset one", "Reset all", "", "", "Patch", "Back" };
    p.buttons(l, hearPad >= 0 ? 1 : 0);
}

//--------------------------------------------------------------------------------------------
// Input latency test
void App::drawCalibrate(Pen& p)
{
    p.topBar(model, true, "Calibrate");
    char b[100];
    const uint32_t rate = hal.sampleRate() ? hal.sampleRate() : 44100;
    const char* l[8] = { "", "", "", "", "", "", "", "" };

    // The two source cards and the cable between them: steady across every state.
    p.round(16, 48, 170, 72, pal.panel, 16);
    p.text(32, 62, "Output", F17B, pal.text);
    p.text(32, 88, "headphone socket", F12, pal.dim);
    p.rect(186, 82, 140, 4, pal.text);
    p.round(326, 48, 170, 72, pal.panel, 16);
    p.text(342, 62, "Line in", F17B, pal.text);
    p.text(342, 88, "left or stereo", F12, pal.dim);

    // The three steps as pills: 0 not started, 1 current, 2 done.
    static const char* const steps[3] = { "Connect the cable", "Measure", "Use the result" };
    for (int i = 0; i < 3; i++)
    {
        const int y = 48 + i * 26;
        const int st = calState == CalState::Done ? (i < 2 ? 2 : 1) : calState == CalState::Running ? (i < 1 ? 2 : i == 1 ? 1 : 0) : (i == 0 ? 1 : 0);
        p.round(520, y, 264, 22, st == 1 ? pal.text : mixColor(pal.bg, pal.text, st ? 12 : 5), 11);
        fmt(b, sizeof b, "%d  %s%s", i + 1, steps[i], st == 2 ? " - done" : "");
        p.text(532, y + 2, b, F14B, st == 1 ? pal.bg : st ? pal.text : pal.dim);
    }

    switch (calState)
    {
        case CalState::Ready:
        {
            p.text(16, 150, "Measured", F14B, pal.dim);
            const int t10 = (int)((int64_t)latencyFrames * 10000 / (int64_t)rate);
            fmt(b, sizeof b, "Now %d.%d ms", t10 / 10, t10 % 10);
            p.textRight(786, 150, b, F14B, pal.text);
            p.bar(16, 176, 768, 14, 0, pal.meter, pal.track);
            if (!calibrateAllowed())
            {
                p.text(16, 205, "Clear all Parts first (Shift + Delete), then come back. The test uses Track 4.", F14, pal.warn);
                fmt(b, sizeof b, "The test needs an empty Track 4 - nothing to measure with yet. Now: %d.%d ms.", t10 / 10, t10 % 10);
            }
            else fmt(b, sizeof b, "Connect the output to the line input, turn the volume to about 40, then Start. Now: %d.%d ms.", t10 / 10, t10 % 10);
            p.text(16, 396, b, F14B, pal.text);
            p.text(16, 418, "Sends clicks out and times them coming back in, 10 times, in about 5 s.", F12, pal.dim);
            l[6] = "Cancel";
            l[7] = "Start";
            p.buttons(l, 1u << 7, -1, calibrateAllowed() ? 0 : (uint8_t)(1u << 7));
            break;
        }
        case CalState::Running:
        {
            p.text(16, 150, "Measuring", F14B, pal.dim);
            fmt(b, sizeof b, "%d%%", calPercent);
            p.textRight(786, 150, b, F14B, pal.text);
            p.bar(16, 176, 768, 14, calPercent, pal.meter, pal.track);
            const int lit = calPercent * 10 / 100;
            // the frames' dots are a 16px box at y 206 (a circle, so its centre - what p.dot takes - is
            // 8px, its radius, lower); drawing the centre at 206 put the whole row 8px high, half-closing
            // the gap under the progress bar above
            for (int i = 0; i < 10; i++) p.dot(24 + i * 26, 214, 8, i < lit ? pal.text : mixColor(pal.bg, pal.text, 15));
            fmt(b, sizeof b, "%d of 10 clicks came back", lit);
            p.text(290, 205, b, F14, pal.text);
            p.text(16, 396, "Sending a click out and timing it back in, 10 times. Keep the cable in and stay quiet.", F14B, pal.text);
            p.text(16, 418, "About 5 s. Cancel keeps the old value.", F12, pal.dim);
            l[6] = "Cancel";
            p.buttons(l);
            break;
        }
        case CalState::Done:
        {
            p.text(16, 150, "Measured", F14B, pal.dim);
            p.bar(16, 176, 768, 14, 100, pal.meter, pal.track);
            for (int i = 0; i < 10; i++) p.dot(24 + i * 26, 214, 8, i < calResult.count ? pal.text : mixColor(pal.bg, pal.text, 15));
            fmt(b, sizeof b, "%d of 10 clicks came back", calResult.count);
            p.text(290, 205, b, F14, pal.text);
            const int t10 = (int)((int64_t)calResult.frames * 10000 / (int64_t)rate);
            const int before10 = (int)((int64_t)latencyFrames * 10000 / (int64_t)rate);
            const int spread10 = (int)((int64_t)calResult.spread * 10000 / (int64_t)rate);
            char tNow[24], tBefore[24], tSpread[32];
            fmt(tNow, sizeof tNow, "%d.%d ms", t10 / 10, t10 % 10);
            fmt(tBefore, sizeof tBefore, "%d.%d ms", before10 / 10, before10 % 10);
            fmt(tSpread, sizeof tSpread, "%d.%d ms%s", spread10 / 10, spread10 % 10, calResult.spread * 20 < (int)rate ? " - clean" : "");
            p.tile(16, 246, 240, "Input latency", tNow, true);
            p.tile(264, 246, 240, "Before", tBefore);
            p.tile(512, 246, 272, "Spread", tSpread);
            fmt(b, sizeof b, "Measured %s. New takes move %s earlier, so they sit where you played them.", tNow, tNow);
            p.text(16, 396, b, F14B, pal.text);
            p.text(16, 418, "Keep saves it as Input latency. Retry measures once more.", F12, pal.dim);
            l[0] = "Retry";
            l[6] = "Cancel";
            l[7] = "Keep";
            p.buttons(l, 1u << 7);
            break;
        }
        case CalState::Failed:
        {
            const char* why = calWhy == 1 ? "Heard nothing. Is the cable in the line input, and the volume up?"
                            : calWhy == 2 ? "The clicks did not agree. Check the cable and try again."
                            : calWhy == 3 ? "The result was out of range (over 90 ms). Check the cable."
                            : calWhy == 4 ? "Too few clicks were heard. Turn the volume up a little and try again."
                            : calWhy == 5 ? "This build cannot run the test."
                                          : "The recording did not start. Try again.";
            p.text(16, 150, "Measuring", F14B, pal.dim);
            p.bar(16, 176, 768, 14, 0, pal.warn, pal.track);
            p.text(16, 396, "The test did not work.", F14B, pal.warn);
            p.text(16, 418, why, F12, pal.dim);
            l[6] = "Back";
            l[7] = "Retry";
            p.buttons(l, 1u << 7);
            break;
        }
    }
}
} // namespace ft
