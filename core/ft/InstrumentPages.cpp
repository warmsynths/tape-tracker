// The Instrument Sequencer rebuild's own screens, drawn from the live Claude Design canvas
// (https://claude.ai/code/artifact/05dae240-01e1-4bf4-9024-8a9cb3d80e68, "Instrument Sequencer.dc.html",
// frames H1/H2, I1, S1, S2). Reached from Main with Shift + Instr (App::key()) - confirmed free on
// real hardware (fFourTrack.cpp's button registration), unlike the Song key this used before.
//
// All four machines are real - a slot can be set to any of them, and its steps actually hold data
// and really play. Chord, Mono and Sampler steps each carry their own chord, note or slice
// (StepNote in seq/Instrument.h) - Up/Down (and, for Mono, Left/Right for octave) change which one
// a pad places next; a lit step keeps showing what it was actually given. Sampler's own "slice" is
// its loaded pad-sample slot (Hal's existing PadSample, shared global storage) with start/end
// narrowed to that slice's share of the range right before each trigger - no new audio data, no
// new Hal method, just the same start/end fields the old pad-sample screens already read and
// write. Home's "now"/level/sound-name rows aren't drawn yet either - they need real synth
// integration (a later stage); the step count shown instead is real, computed from the
// instrument's own data.
#include "App.h"
#include "Chords.h"
#include "Pen.h"
#include "seq/PadMap.h"

namespace ft
{
namespace
{
// A plain file-scope constant, not a function-local static: a local static with a non-trivial
// type needs the compiler's guard-variable machinery for thread-safe one-time init, which nothing
// else in this freestanding/bare-metal codebase relies on (the wasm build even disables it
// explicitly - see build_wasm.sh's -fno-threadsafe-statics). File-scope statics don't need it.
const seq::Instrument kEmptyInstrument;
// The design's own four machine glyphs (icon() in the .dc.html), pixel for pixel.
void machineIcon(Pen& p, seq::Machine m, int x, int y, uint32_t col)
{
    switch (m)
    {
        case seq::Machine::Drum:
            p.rect(x, y, 6, 6, col); p.rect(x + 8, y, 6, 6, col); p.rect(x, y + 7, 6, 6, col); p.rect(x + 8, y + 7, 6, 6, col);
            break;
        case seq::Machine::Chord:
            p.rect(x, y, 14, 3, col); p.rect(x + 2, y + 5, 10, 3, col); p.rect(x, y + 10, 14, 3, col);
            break;
        case seq::Machine::Mono:
            p.rect(x, y + 10, 4, 3, col); p.rect(x + 5, y + 5, 4, 3, col); p.rect(x + 10, y, 4, 3, col);
            break;
        case seq::Machine::Sampler:
        {
            const int h[5] = { 5, 11, 7, 13, 4 };
            for (int i = 0; i < 5; i++) p.rect(x + i * 3, y + (14 - h[i]) / 2, 2, h[i], col); // (13 - h) / 2, rounded to nearest like the design's Math.round
            break;
        }
        default: break;
    }
}
int instrumentSteps(const seq::Instrument& ins); // defined below - shared by Home's step count (design N2's polymeter)
int countSteps(const seq::Instrument& ins)
{
    // Counts only over the instrument's own active length (16 or 32 steps - design N2's polymeter):
    // a step beyond that range is never played, so it shouldn't inflate Home's count or fill bar
    // even though shrinking from 2 bars to 1 doesn't clear whatever was sitting in the other half.
    const int own = ins.machine == seq::Machine::Empty ? 0 : instrumentSteps(ins);
    int n = 0;
    if (ins.machine == seq::Machine::Drum)
    {
        for (int v = 0; v < seq::kVoices; v++)
            for (int s = 0; s < own; s++)
                if (ins.drum.part[seq::Main].steps[v][s].strength() != seq::Rest) n++;
    }
    else if (ins.machine != seq::Machine::Empty)
    {
        for (int s = 0; s < own; s++)
            if (ins.lane.part[seq::Main].steps[s].strength() != seq::Rest) n++;
    }
    return n;
}
// The 7 diatonic chords of the instrument's key and scale (I, ii, iii, IV, V, vi, vii), reusing
// Chords.h's own scale tables rather than a second copy of the theory. Each chord's tones are
// semitone offsets from the instrument's key root, per ChordDef's own contract - a chord built on
// a higher scale degree naturally needs offsets above 11 once its third or fifth wraps past the
// seventh degree back into the next octave, which this accounts for (`idx / 7` below).
const char* const kChordLabel[7] = { "I", "ii", "iii", "IV", "V", "vi", "vii" };
// The Trig page a held step opens onto (design A2): names matching what Drums' own step-detail
// already uses (SeqPages.cpp) rather than inventing them twice.
const char* const kCondName[seq::kConds] = { "Always", "Half 1", "Half 2", "Qtr 1", "Qtr 2", "Qtr 3", "Qtr 4", "On fill", "Not fill", "First", "Not first" };
const char* const kStrengthName[4] = { "Rest", "Ghost", "Hit", "Accent" };
const char* const kLenName[5] = { "Full", "3/4", "1/2", "1/4", "Choke" };
int clampv(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
// Drum kit's Sound page (design A5): the same five fields as a Lock, named in the page order so
// the voice-wide value (VoiceCfg) and a step's lock read the same labels either way.
const char* const kSoundName[5] = { "Tune", "Decay", "Tone", "Level", "Pan" };

// The Trig page's five plain fields (Velocity, Length, Micro, Condition, Retrig), as a value a
// single held step edits one at a time (instrumentSeqJog) or a selected range of steps (design A8,
// App::rangeApply) converges together - the same clamp/wrap math either way, so it lives once.
int trigFieldGet(const seq::Step& s, int field)
{
    switch (field)
    {
        case 0: return s.strength();
        case 1: return s.length();
        case 2: return s.micro;
        case 3: return s.condition();
        case 4: return s.ratchet();
        default: return 0;
    }
}
void trigFieldSet(seq::Step& s, int field, int v)
{
    switch (field)
    {
        case 0: s.setStrength((seq::Strength)v); break;
        case 1: s.setLength(v); break;
        case 2: s.micro = (int8_t)v; break;
        case 3: s.setCondition((seq::Cond)v); break;
        case 4: s.setRatchet(v); break;
        default: break;
    }
}
int trigFieldNext(int field, int cur, int dir)
{
    switch (field)
    {
        case 0: return cur + dir < seq::Rest ? seq::Rest : (cur + dir > seq::Accent ? seq::Accent : cur + dir);
        case 1: return cur + dir < 0 ? 0 : (cur + dir > 4 ? 4 : cur + dir);
        case 2: { const int m = cur + dir * 5; return m < -50 ? -50 : (m > 50 ? 50 : m); }
        case 3: return ((cur + dir) % seq::kConds + seq::kConds) % seq::kConds;
        case 4: return cur + dir < 1 ? 1 : (cur + dir > 4 ? 4 : cur + dir);
        default: return cur;
    }
}
void sortAscending4(int8_t* v, int n)
{
    for (int i = 1; i < n; i++) { const int8_t x = v[i]; int j = i - 1; while (j >= 0 && v[j] > x) { v[j + 1] = v[j]; j--; } v[j + 1] = x; }
}

// A lock's own set/clamp for one of the 5 Sound fields (design A2/A5) - shared by the single held-
// step editor and the range editor, so both apply the exact same math.
void lockFieldApply(seq::Lock& lk, int field, int value)
{
    switch (field)
    {
        case 0: lk.tune = (int8_t)clampv(value, -24, 24); lk.set |= seq::Lock::kTune; break;
        case 1: lk.decay = (int8_t)clampv(value, -100, 100); lk.set |= seq::Lock::kDecay; break;
        case 2: lk.tone = (int8_t)clampv(value, -100, 100); lk.set |= seq::Lock::kTone; break;
        case 3: lk.level = (int8_t)clampv(value, -100, 100); lk.set |= seq::Lock::kLevel; break;
        case 4: lk.pan = (int8_t)clampv(value, -100, 100); lk.set |= seq::Lock::kPan; break;
        default: break;
    }
}
int lockFieldGet(const seq::Lock& lk, int field)
{
    switch (field)
    {
        case 0: return lk.tune;
        case 1: return lk.decay;
        case 2: return lk.tone;
        case 3: return lk.level;
        case 4: return lk.pan;
        default: return 0;
    }
}

// Mono synth's Filter page lock (design A4) - the same idea as lockFieldApply/Get above, just the
// two real fields (Cutoff, Resonance) instead of Drum's five.
void filterLockFieldApply(seq::FilterLock& lk, int field, int value)
{
    switch (field)
    {
        case 0: lk.cutoff = (int8_t)clampv(value, -100, 100); lk.set |= seq::FilterLock::kCutoff; break;
        case 1: lk.resonance = (int8_t)clampv(value, -100, 100); lk.set |= seq::FilterLock::kResonance; break;
        default: break;
    }
}
int filterLockFieldGet(const seq::FilterLock& lk, int field)
{
    switch (field)
    {
        case 0: return lk.cutoff;
        case 1: return lk.resonance;
        default: return 0;
    }
}

// The same transform the old Chords role already applies to a live-played chord (Chords.cpp's
// voice() - sortAscending there is file-local, so this is its own small copy against a 4-note
// stack rather than exposing that function): Open spreads the third up an octave; Drop2 takes the
// chord's own fifth down an octave to become its new bass note - genuinely below the root, which
// is exactly why ChordDef::tones is signed.
void applyVoicing(int8_t* tones, int count, uint8_t voicing)
{
    if (voicing == 1 && count > 2) { tones[1] = (int8_t)(tones[1] + 12); sortAscending4(tones, count); }
    else if (voicing == 2 && count > 3) { tones[count - 2] = (int8_t)(tones[count - 2] - 12); sortAscending4(tones, count); }
}

// Builds the key's 7 diatonic chords as full sevenths (root, third, fifth, seventh), not plain
// triads - matching the old Chords role's own top row (design "the top row is sevenths") and
// giving Drop2 (below) an actual fourth note to drop. Called again whenever Scale or Voicing
// changes (instrumentSeqJog), so every step's existing chord choice (just an index, 0 to 6) keeps
// meaning "the key's ii chord" etc. and simply sounds different afterward - the musically correct
// way to let a pattern's harmony evolve without re-entering every step.
void buildDiatonicChords(seq::Instrument& ins)
{
    const uint8_t* semis = Chords::scaleSemis(ins.scale);
    for (int d = 0; d < 7; d++)
    {
        seq::ChordDef& c = ins.chords[d];
        c.count = 4;
        for (int k = 0; k < 4; k++)
        {
            const int idx = d + 2 * k;
            c.tones[k] = (int8_t)(semis[idx % 7] + 12 * (idx / 7));
        }
        applyVoicing(c.tones, c.count, ins.voicing);
        // The same Home (I, iii, vi) / Away (ii, IV) / Tension (V, vii) split Chords::family() uses.
        c.job = (d == 0 || d == 2 || d == 5) ? seq::ChordJob::Home : (d == 1 || d == 3) ? seq::ChordJob::Away : seq::ChordJob::Tension;
    }
    ins.chordCount = 7;
}

constexpr int kChordShapes = 9;
const char* kShapeName[kChordShapes] = { "Triad", "Sus2", "Sus4", "6", "7", "Maj7", "Add9", "9", "Flip" };

// A chord's raw tone stack for a given diatonic degree and Shape (design A2b), before voicing -
// the same scale-tonic-relative convention buildDiatonicChords uses above (tones[0] is the chord's
// own root offset from the scale's tonic, not 0), so the two agree exactly when shape is Seven
// (the default every step already had). The interval choices themselves - sus2/sus4 fixed a major
// 2nd/perfect 4th above the root regardless of the scale, 6/maj7 fixed a major 6th/7th, a plain "9"
// only adding a 9th when the scale's own 2nd degree happens to be a whole step above the root
// (else it would be a flat ninth, left out, same as the old live-pad Chords.cpp already decided) -
// are the exact ones the old Chords role's pad modifiers already use (sus2/sus4/6/7/maj7/add9/9/
// flip), reused rather than reinvented; only Add9 forces a 9th regardless, since it is asked for
// explicitly rather than following the scale.
void buildShapedChord(int8_t* tones, int& count, int shape, int degree, const uint8_t* semis)
{
    auto stepAt = [&](int k) { const int idx = degree + k; return semis[idx % 7] + 12 * (idx / 7); };
    const int root = stepAt(0);
    const int third = stepAt(2) - root, fifth = stepAt(4) - root, seventh = stepAt(6) - root, secondUp = stepAt(1) - root;
    int8_t iv[5];
    int n = 0;
    iv[n++] = 0;
    iv[n++] = (int8_t)(shape == 1 ? 2 : shape == 2 ? 5 : third); // Sus2, Sus4 replace the third
    iv[n++] = (int8_t)fifth;
    bool wantSeventh = false;
    int seventhValue = seventh;
    if (shape == 3) iv[n++] = 9; // 6
    else if (shape == 5) { wantSeventh = true; seventhValue = 11; } // Maj7
    else if (shape == 4 || shape == 7 || shape == 8) wantSeventh = true; // 7, 9 and Flip (inverting the 7) all carry the scale's own seventh
    if (wantSeventh) iv[n++] = (int8_t)seventhValue;
    if (shape == 6) iv[n++] = 14; // Add9: a major ninth, asked for explicitly
    else if (shape == 7 && secondUp == 2) iv[n++] = 14; // 9: only when the scale's own ninth isn't flat
    sortAscending4(iv, n);
    if (shape == 8 && n > 1) { iv[0] = (int8_t)(iv[0] + 12); sortAscending4(iv, n); } // Flip
    for (int i = 0; i < n; i++) tones[i] = (int8_t)(iv[i] + root);
    count = n;
}

// The Mixer's fader (design M1): -24 to 0 dB, applied to a step's own velocity as it triggers. A
// fixed-point table (gain * 128, unity at levelDb 0) rather than powf() - exact, and doesn't pull
// a libm call into the per-step trigger path for what is only ever one of 25 whole-dB values.
// levelDb10 is stored in tenths (design M1's "Shift + jog: 0.1 dB") - linearly interpolated here
// between the two adjacent whole-dB table entries rather than growing the table tenfold; dB is
// already a log scale, so a straight line between two adjacent 1 dB points is a close enough
// approximation of the true curve over that small a step, same spirit as a dB meter's own ballistics.
int applyLevel(int vel, int levelDb10)
{
    static const uint8_t kGain128[25] = { 8, 9, 10, 11, 13, 14, 16, 18, 20, 23, 26, 29, 32, 36, 40, 45, 51, 57, 64, 72, 81, 91, 102, 114, 128 };
    const int clamped = levelDb10 < -240 ? -240 : (levelDb10 > 0 ? 0 : levelDb10);
    const int whole = -clamped / 10, frac = -clamped % 10; // whole dB below 0, and the tenths past it
    const int iLo = whole > 24 ? 24 : whole, iHi = whole + 1 > 24 ? 24 : whole + 1;
    const int gain128 = kGain128[24 - iLo] + (kGain128[24 - iHi] - kGain128[24 - iLo]) * frac / 10;
    const int v = (vel * gain128 + 64) / 128;
    return v < 1 ? 1 : (v > 127 ? 127 : v); // never fully silent from the fader alone - that's Mute's job
}

// Design N2's polymeter: an instrument's own loop length, in steps - 16 or 32 (1 or 2 bars). Falls
// back to 32 if a freshly-made Instrument somehow has bars at 0 (shouldn't happen - setMachine()
// always sets 2 - but a silent wrap-by-zero would be far worse than a safe default).
int instrumentSteps(const seq::Instrument& ins)
{
    const int s = ins.machine == seq::Machine::Drum ? ins.drum.steps(seq::Main) : ins.lane.steps(seq::Main);
    return s > 0 ? s : 32;
}
// Design N2's "Scale" - a pattern's own step size, index into these two tables. 1 (1/16) is the
// long-standing default and was the only speed anything ever ran at before this existed, so it has
// to be the baseline multiplier (x1) for every pattern saved before this field did.
const float kScaleMul[4] = { 0.5f, 1.0f, 2.0f, 4.0f };
const char* const kScaleName[4] = { "1/32", "1/16", "1/8", "1/4" };
uint32_t stepMsFor(int bpm, int scaleIdx)
{
    if (scaleIdx < 0 || scaleIdx > 3) scaleIdx = 1;
    const uint32_t base = 60000u / (uint32_t)(bpm > 0 ? bpm : 120) / 4u;
    const uint32_t ms = (uint32_t)((float)base * kScaleMul[scaleIdx]);
    return ms ? ms : 1;
}
} // namespace

const seq::Instrument& App::instrumentAt(int slot) const
{
    // Hal has no storage for this slot (yet, or on this build): read as empty
    seq::Instrument* p = hal.instrument(slot);
    return p != nullptr ? *p : kEmptyInstrument;
}

// `degree` is a scale degree (0 to 6), or 7 for the root again an octave up; `octaveShift` is on
// top of that (the step's own payload - see StepNote in seq/Instrument.h). Reuses Chords.h's own
// scale tables rather than a second copy of the theory, the same way buildDiatonicChords() does.
int App::monoNoteFor(const seq::Instrument& ins, int degree, int octaveShift) const
{
    int key = ins.key;
    if (ins.follows >= 0 && ins.follows < seq::kInstruments)
    {
        const seq::Instrument& f = instrumentAt(ins.follows);
        if (f.machine == seq::Machine::Chord) key = f.key;
    }
    const uint8_t* semis = Chords::scaleSemis(ins.scale);
    const int d7 = ((degree % 7) + 7) % 7;
    const int degOct = (degree - d7) / 7;
    return 48 + key + semis[d7] + 12 * degOct + 12 * octaveShift; // 48 = C3, a plain bass/lead register
}

// Cycles through "off" (-1) and every other slot that is a Chord synth (a Mono synth can only
// follow a Chord synth - monoNoteFor only reads ins.key when f.machine == Machine::Chord). Bounded
// so an instrument with no Chord synth anywhere else just returns to Off instead of looping forever.
int App::nextFollowTarget(int slot, int current, int dir) const
{
    int v = current;
    for (int tries = 0; tries < seq::kInstruments + 2; tries++)
    {
        v += dir;
        if (v < -1) v = seq::kInstruments - 1;
        if (v >= seq::kInstruments) v = -1;
        if (v == -1) return -1;
        if (v == slot) continue;
        if (instrumentAt(v).machine == seq::Machine::Chord) return v;
    }
    return -1;
}

void App::drawInstrumentHome(Pen& p) const
{
    const Palette& c = pal;
    p.text(16, 9, "Instrument Sequencer", F17B, c.text);
    {
        // The project's shared tempo and swing (design H1's "Jog: Tempo. Shift + jog: swing") -
        // the current pattern's own BankPattern.bpm/.swing, which every instrument's own bpm/swing
        // is kept in sync with (instrumentHomeJog, patternLoad) so instrumentStartClock's per-
        // machine lookup doesn't need to change.
        const seq::BankPattern* bp = hal.patternBank(currentPatternSlot);
        char tempo[24];
        if (shift) fmt(tempo, sizeof tempo, "Swing %d%%", bp != nullptr ? bp->swing : 50);
        else fmt(tempo, sizeof tempo, "%d BPM", bp != nullptr ? bp->bpm : 120);
        p.text(500, 9, tempo, F17B, c.text);
    }
    if (shift) p.text(650, 9, "Mute mode", F17B, c.text); // design H2: a chip in the top bar while Shift is held

    for (int i = 0; i < seq::kInstruments; i++)
    {
        const seq::Instrument& ins = instrumentAt(i);
        const int x = i * 100 + 4;
        char n[8]; fmt(n, sizeof n, "%d", i + 1);

        if (ins.empty())
        {
            p.round(x, 44, 92, 342, mixColor(c.bg, c.text, 4), 16);
            p.dot(x + 22, 66, 12, mixColor(c.bg, c.text, 20));
            p.textMid(x + 10, 24, 57, n, F14B, c.text);
            p.text(x + 40, 57, "Empty", F14B, c.dim);
            char press[16]; fmt(press, sizeof press, "Press %s", n);
            p.text(x + 10, 166, press, F14B, c.text);
            p.text(x + 10, 186, "to pick a", F12, c.dim);
            p.text(x + 10, 202, "machine", F12, c.dim);
            continue;
        }

        const uint32_t m = c.ih[i], d = c.ihD[i], l = c.ihL[i];
        p.round(x, 44, 92, 342, ins.muted ? c.panel : l, 16);
        if (instPlay[i].muteQueuedTo >= 0)
        {
            // A mute or unmute waiting for the next bar (design H2): a deep outline in the
            // instrument's OWN hue (design: "if (cue) B(x, 44, 92, 342, d, 2, 16)"), not flat ink -
            // distinct from the plain Muted/unmuted look so it reads as pending.
            // Two short lines, not one long one - the column is only 92px wide.
            p.ring(x, 44, 92, 342, d);
            p.text(x + 10, 322, instPlay[i].muteQueuedTo ? "Mute" : "Unmute", F12, c.text);
            p.text(x + 10, 338, "next bar", F12, c.text);
        }
        p.dot(x + 22, 66, 12, ins.muted ? mixColor(c.bg, c.text, 30) : d);
        p.textMid(x + 10, 24, 57, n, F14B, ins.muted ? c.text : c.bg);
        p.text(x + 40, 57, ins.name, F14B, ins.muted ? c.dim : c.text);
        machineIcon(p, ins.machine, x + 10, 89, ins.muted ? c.dim : d);
        p.text(x + 30, 86, seq::Instrument::machineName(ins.machine), F12, c.dim);
        if (ins.muted) p.text(x + 10, 166, "Muted", F14B, c.text);
        else
        {
            // a plain fill bar instead of drawing all 32 steps individually - a full per-instrument
            // grid here would be the exact ~5 KB-for-256-cells trap the round-8 brief warned about
            // for Drums, multiplied by 8 instruments; the real grid lives on its own sequencer.
            const int used = countSteps(ins);
            // Normalized against the instrument's own active length (design N2's polymeter), not a
            // flat 32 - otherwise a 1-bar instrument's bar would read half as full as it really is.
            p.bar(x + 10, 130, 72, 6, used * 100 / instrumentSteps(ins), m, mixColor(c.bg, c.text, 10));
            p.text(x + 10, 166, "steps", F12, c.dim);
            char usedStr[16]; fmt(usedStr, sizeof usedStr, "%d", used);
            p.text(x + 10, 182, usedStr, F17B, c.text);

            // "what it is playing now" (design H1): the chord or note at the current playhead step,
            // reusing the exact labels the sequencer's own step grid already shows for them. Drum
            // kit's own voice names run too long for a 72px-wide card (e.g. "Closed hat") and several
            // can hit the same step at once, so this is Chord synth and Mono synth only for now.
            if (instAllPlaying && (ins.machine == seq::Machine::Chord || ins.machine == seq::Machine::Mono))
            {
                const int step = instPlay[i].lastStep;
                if (step >= 0 && ins.lane.part[seq::Main].steps[step].strength() != seq::Rest)
                {
                    static const char* const kNoteNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
                    const seq::StepNote& n = ins.lane.part[seq::Main].note[step];
                    const char* now = ins.machine == seq::Machine::Chord ? kChordLabel[n.value % 7] : kNoteNames[((monoNoteFor(ins, n.value, n.octave) % 12) + 12) % 12];
                    char buf[16]; fmt(buf, sizeof buf, "Now: %s", now);
                    p.text(x + 10, 206, buf, F14B, c.text);
                }
            }

            // A simple level indicator (design H1's "a level meter"): the Mixer's own fader position.
            p.text(x + 10, 236, "Level", F12, c.dim);
            p.bar(x + 10, 252, 72, 6, (ins.levelDb10 + 240) * 100 / 240, m, mixColor(c.bg, c.text, 10));
        }
        p.round(x + 10, 354, 34, 22, ins.muted ? c.text : mixColor(c.bg, c.text, 8), 11);
        p.textMid(x + 10, 34, 356, "M", F14B, ins.muted ? c.bg : c.text);
        p.round(x + 48, 354, 34, 22, ins.solo ? c.text : mixColor(c.bg, c.text, 8), 11);
        p.textMid(x + 48, 34, 356, "S", F14B, ins.solo ? c.bg : c.text);
    }

    p.text(16, 396, soloArmed ? "Solo armed - press a key to solo that instrument, or Copy again to cancel." :
        (instAllPlaying ? "Playing. All four machines run together." : "Stopped. All four machines - Drum kit, Chord synth, Mono synth, Sampler - are real."), F14B, c.text);
    p.text(16, 418, "Shift + key: mute/unmute (twice: now). Copy, then key: solo. B1 to B8 open an instrument.", F12, c.dim);

    const char* labels[8];
    uint8_t dimMask = 0;
    for (int i = 0; i < seq::kInstruments; i++)
    {
        labels[i] = instrumentAt(i).empty() ? "Empty" : instrumentAt(i).name;
        if (instrumentAt(i).muted) dimMask = (uint8_t)(dimMask | (1 << i));
    }
    p.buttons(labels, 0, -1, dimMask);
}

// Home's jog (design H1/H2): plain jog is the project's shared tempo, Shift + jog its swing -
// the current pattern's own BankPattern.bpm/.swing, kept in sync with every instrument's own
// bpm/swing (instrumentStartClock's per-machine lookup reads those directly and doesn't need to
// change). Live while playing: a tempo change recomputes instPlay[]'s stepMs immediately rather
// than waiting for the next Play.
void App::instrumentHomeJog(int delta)
{
    seq::BankPattern* bp = hal.patternBank(currentPatternSlot);
    if (shift)
    {
        int v = (bp != nullptr ? bp->swing : 50) + delta;
        v = v < 50 ? 50 : (v > 75 ? 75 : v);
        if (bp != nullptr) bp->swing = (uint8_t)v;
        for (int i = 0; i < seq::kInstruments; i++)
        {
            seq::Instrument* ins = instrumentSlot(i);
            if (ins == nullptr) continue;
            if (ins->machine == seq::Machine::Drum) ins->drum.swing = (uint8_t)v;
            else if (ins->machine != seq::Machine::Empty) ins->lane.swing = (uint8_t)v;
        }
    }
    else
    {
        int v = (bp != nullptr ? bp->bpm : 120) + delta;
        v = v < 40 ? 40 : (v > 300 ? 300 : v);
        if (bp != nullptr) bp->bpm = (uint16_t)v;
        for (int i = 0; i < seq::kInstruments; i++)
        {
            seq::Instrument* ins = instrumentSlot(i);
            if (ins == nullptr) continue;
            int scaleIdx = 1;
            if (ins->machine == seq::Machine::Drum) { ins->drum.bpm = (uint16_t)v; scaleIdx = ins->drum.scaleIdx; }
            else if (ins->machine != seq::Machine::Empty) { ins->lane.bpm = (uint16_t)v; scaleIdx = ins->lane.scaleIdx; }
            if (instAllPlaying) instPlay[i].stepMs = stepMsFor(v, scaleIdx);
        }
    }
    refresh(true);
}

void App::instrumentHomeKey(int k)
{
    // Play is a real toggle, not just a start: the real hardware has no separate Stop key that
    // reaches here (fFourTrack.cpp never sends kStop at all - only the old Main screen's B2 is
    // wired to mean Stop, and B1-B8 are already spent here on slot-select, per the design's own
    // rule that B1-B8 are never spent on transport). kStop is kept as a harmless synonym - useful
    // for tests - but pressing Play again is the only way to stop this on real hardware.
    if (k == kPlay) { if (instAllPlaying) instrumentStopAll(); else instrumentPlayAll(); refresh(true); return; }
    if (k == kStop) { instrumentStopAll(); refresh(true); return; }
    if (shift)
    {
        for (int i = 0; i < seq::kInstruments; i++)
            if (k == kB1 + i) { instrumentToggleMute(i); return; }
    }
    // Copy has no held-state on this hardware (it's an ordinary button, unlike Shift, which the
    // interface layer tracks continuously) - so Solo is press-Copy-then-press-a-key, the same
    // two-step arm/resolve shape Pattern bank's own Copy already uses, not a "hold both" gesture.
    if (k == kCopy) { soloArmed = !soloArmed; refresh(true); return; } // pressed again: cancel
    if (soloArmed)
    {
        soloArmed = false;
        for (int i = 0; i < seq::kInstruments; i++)
            if (k == kB1 + i) { instrumentToggleSolo(i); return; }
        refresh(true);
        return; // any other key just cancels the arm instead of doing its usual thing
    }
    for (int i = 0; i < seq::kInstruments; i++)
    {
        if (k != kB1 + i) continue;
        instSelected = i;
        if (instrumentAt(i).empty()) { pickFocus = 0; open(Screen::InstrumentPick); }
        else { seqVoiceSel = seq::Kick; chordFocus = 0; monoDegreeFocus = 0; monoOctFocus = 0; samplerSliceFocus = 0; heldStep = -1; pendingHoldPad = -1; seqPage = 0; soundFocus = 0; rangeStart = -1; rangeEnd = -1; open(Screen::InstrumentSeq); }
        return;
    }
}

//--------------------------------------------------------------------------------------------
// Choosing a machine for an empty slot (design I1)

namespace
{
const char* const kMachineLine1[4] = { "Drum", "Chord", "Mono", "Sampler" };
const char* const kMachineLine2[4] = { "kit", "synth", "synth", "" };
const char* const kMachineDesc[4][3] = {
    { "16 voices,", "one sound", "each" },
    { "chords that", "explain", "themselves" },
    { "bass or lead", "that follows", "the chords" },
    { "one sample", "cut into", "slices" },
};
} // namespace

void App::drawInstrumentPick(Pen& p) const
{
    const Palette& c = pal;
    char title[48]; fmt(title, sizeof title, "Instrument %d is empty. What should it be?", instSelected + 1);
    char hdr[32]; fmt(hdr, sizeof hdr, "%d - Choose a machine", instSelected + 1); // design I1: "8 . Choose a machine"
    p.text(16, 9, hdr, F17B, c.text);
    p.text(16, 46, title, F17B, c.text);
    p.text(16, 70, "The machine decides its sound pages and what the pads play in Play mode.", F14, c.dim);

    for (int i = 0; i < 4; i++)
    {
        const int x = i * 100 + 4;
        const bool focus = i == pickFocus;
        p.round(x, 102, 92, 272, focus ? mixColor(c.bg, c.text, 14) : c.panel, 16);
        if (focus) p.ring(x, 102, 92, 272, c.text);
        machineIcon(p, (seq::Machine)(i + 1), x + 12, 116, c.text);
        p.text(x + 12, 140, kMachineLine1[i], F17B, c.text);
        if (kMachineLine2[i][0]) p.text(x + 12, 160, kMachineLine2[i], F17B, c.text);
        for (int j = 0; j < 3; j++) p.text(x + 12, 194 + j * 16, kMachineDesc[i][j], F12, c.dim);
    }

    const int i = pickFocus, x = 404;
    p.round(x, 102, 380, 272, c.panel, 18);
    char name[32]; fmt(name, sizeof name, "%s %s", kMachineLine1[i], kMachineLine2[i]);
    p.text(x + 16, 116, name, F17B, c.text);
    for (int j = 0; j < 3; j++) p.text(x + 16, 142 + j * 20, kMachineDesc[i][j], F14, c.text);

    char hint1[80]; fmt(hint1, sizeof hint1, "%s %s is in focus for instrument %d. Next picks its sound.", kMachineLine1[i], kMachineLine2[i], instSelected + 1);
    p.text(16, 396, hint1, F14B, c.text);
    p.text(16, 418, "B1 to B4 choose the machine drawn above them. B7 cancels, B8 goes on.", F12, c.dim);
    const char* labels[8] = { "Drum kit", "Chords", "Mono", "Sampler", "", "", "Cancel", "Next" };
    p.buttons(labels, (uint8_t)(1 << pickFocus));
}

void App::instrumentPickKey(int k)
{
    if (k == kB1) pickFocus = 0;
    else if (k == kB2) pickFocus = 1;
    else if (k == kB3) pickFocus = 2;
    else if (k == kB4) pickFocus = 3;
    else if (k == kLeft) pickFocus = (pickFocus + 3) % 4;
    else if (k == kRight) pickFocus = (pickFocus + 1) % 4;
    else if (k == kB7) { open(Screen::InstrumentHome); return; }
    else if (k == kB8)
    {
        seq::Instrument* ins = instrumentSlot(instSelected);
        if (ins != nullptr) ins->setMachine((seq::Machine)(pickFocus + 1));
        // setMachine() itself leaves Chord synth with just one safe default chord (index 0, a plain
        // major triad) - expand that into the key's full 7 diatonic chords, so there is something
        // real to choose per step right away.
        if (ins != nullptr && ins->machine == seq::Machine::Chord) buildDiatonicChords(*ins);
        seqVoiceSel = seq::Kick;
        chordFocus = 0; monoDegreeFocus = 0; monoOctFocus = 0; samplerSliceFocus = 0; heldStep = -1; pendingHoldPad = -1; seqPage = 0; soundFocus = 0; rangeStart = -1; rangeEnd = -1;
        // Drum kit's Next opens the beat library first (design I1/I2) instead of landing straight
        // on an empty grid - Load/Empty there is what finally takes you to the sequencer, so the
        // clock-join-if-already-playing step (below) happens there instead of here for Drum.
        if (ins != nullptr && ins->machine == seq::Machine::Drum) { libHearing = false; libPreviewStep = -1; open(Screen::BeatLibrary); return; }
        // If playback is already running, this freshly-configured instrument needs to join in with
        // a real clock right away - otherwise it sits with a zero stepMs and floods instrumentTickAll
        // (now - lastStepAt < 0 is never true, so it would "advance" on every single tick forever).
        if (instAllPlaying && ins != nullptr) instrumentStartClock(instSelected);
        open(Screen::InstrumentSeq);
        return;
    }
    refresh(true);
}

//--------------------------------------------------------------------------------------------
// The beat library (design I2/I3): Drum kit's Next lands here instead of an empty grid. One real,
// fully-specified beat for now (see the scope note on the header declarations) - Amen, Brother,
// the break every drum machine library has, with the exact hit pattern it's known for.
namespace
{
struct LibHit { uint8_t step; bool accent; };
// Kick on 1 and the and-of-3 (steps 0, 16: accented; 2, 10, 11, 18, 26: ghosted), snare on 2 and 4
// with ghost notes around them, closed hat on every 8th note, open hat answering it twice a bar.
const LibHit kAmenKick[7] = { { 0, true }, { 2, false }, { 10, false }, { 11, false }, { 16, true }, { 18, false }, { 26, false } };
const LibHit kAmenSnare[10] = { { 4, true }, { 7, false }, { 9, false }, { 12, true }, { 15, false }, { 20, true }, { 23, false }, { 25, false }, { 28, true }, { 31, false } };
const int kAmenHatCount = 16; // every even step: 0, 2, 4 ... 30
const uint8_t kAmenOpenHat[2] = { 14, 30 };
} // namespace

void App::libraryLoad(int slot)
{
    seq::Instrument* ins = instrumentSlot(slot);
    if (ins == nullptr || ins->machine != seq::Machine::Drum) return;
    seq::PartData& part = ins->drum.part[seq::Main];
    for (const LibHit& h : kAmenKick) part.steps[seq::Kick][h.step].setStrength(h.accent ? seq::HitStep : seq::Ghost);
    for (const LibHit& h : kAmenSnare) part.steps[seq::Snare][h.step].setStrength(h.accent ? seq::HitStep : seq::Ghost);
    for (int i = 0; i < kAmenHatCount; i++) part.steps[seq::Hat][i * 2].setStrength(seq::HitStep);
    for (uint8_t s : kAmenOpenHat) part.steps[seq::Open][s].setStrength(seq::HitStep);
    part.bars = 2; // 32 steps, matching the beat's own two bars
    ins->drum.bpm = 115; // the project's own starting tempo - the beat plays at this, not its original 136
    ins->drum.swing = 58;
    ins->drum.beat = 0; // Pattern::beat already exists for exactly this: 255 means written by hand
}

void App::instrumentLibraryKey(int k)
{
    if (k == kB1) { libHearing = !libHearing; libPreviewStep = -1; if (!libHearing) libPreviewAt = 0; refresh(true); return; }
    if (k == kB2) // Load: into the instrument just picked
    {
        libraryLoad(instSelected);
        libHearing = false;
        seqVoiceSel = seq::Kick; seqPage = 0;
        if (instAllPlaying) instrumentStartClock(instSelected);
        open(Screen::InstrumentSeq);
        return;
    }
    if (k == kB7) // Empty: straight to the sequencer, no steps - setMachine() already cleared it
    {
        libHearing = false;
        if (instAllPlaying) instrumentStartClock(instSelected);
        open(Screen::InstrumentSeq);
        return;
    }
    if (k == kB8) { libHearing = false; open(Screen::InstrumentPick); return; } // Back
    refresh(true);
}

// Called every App::tick() while Hear is on: a real preview through the synth (not a placeholder),
// stepping the one built-in beat at the project's own starting tempo regardless of which screen
// state loop it's being read from - this never touches any instrument's own data.
void App::instrumentLibraryTick()
{
    if (!libHearing) return;
    const uint32_t stepMs = 60000u / 115u / 4u;
    const uint32_t now = hal.millis();
    if (libPreviewAt == 0) { libPreviewAt = now; libPreviewStep = -1; }
    if (now - libPreviewAt < stepMs) return;
    libPreviewAt += stepMs;
    libPreviewStep = (libPreviewStep + 1) % 32;
    for (const LibHit& h : kAmenKick) if (h.step == libPreviewStep) hal.synthDrum(seq::Kick, h.accent ? 127 : 70, nullptr);
    for (const LibHit& h : kAmenSnare) if (h.step == libPreviewStep) hal.synthDrum(seq::Snare, h.accent ? 127 : 70, nullptr);
    if (libPreviewStep % 2 == 0) hal.synthDrum(seq::Hat, 90, nullptr);
    for (uint8_t s : kAmenOpenHat) if (s == libPreviewStep) hal.synthDrum(seq::Open, 100, nullptr);
}

void App::drawInstrumentLibrary(Pen& p) const
{
    const Palette& c = pal;
    char hdr[48]; fmt(hdr, sizeof hdr, "%d - Drum kit - start from a beat", instSelected + 1);
    p.text(16, 9, hdr, F17B, c.text);
    p.text(16, 42, "Pick a beat to load into the steps, or start Empty.", F14, c.dim);

    static const char* const kGenres[8] = { "Breakbeat", "Hip-Hop", "Lo-Fi", "House", "Trap", "Drum & Bass", "Funk", "More" };
    for (int i = 0; i < 8; i++)
    {
        const int y = 70 + i * 24;
        const bool on = i == 0;
        p.text(16, y, kGenres[i], F14B, on ? c.text : mixColor(c.bg, c.text, 25));
        if (!on) p.text(104, y, "not added yet", F12, mixColor(c.bg, c.text, 15));
    }

    p.round(240, 70, 300, 232, c.panel, 16);
    p.text(256, 86, "Amen, Brother", F17B, c.text);
    p.text(256, 108, "The Winstons - 1969", F14, c.dim);
    p.text(256, 136, "136 BPM - plays at 115", F14B, c.text);
    p.text(256, 156, "Swung 58% - 2 bars, 32 steps", F12, c.dim); // design I2: the beat's own authored swing, not the instrument's current one
    p.text(256, 186, "Kick on 1 and the and-of-3,", F14, c.text);
    p.text(256, 204, "ghost snares around 2 and 4.", F14, c.text);
    p.text(256, 232, libHearing ? "Hearing it now" : "Hear to preview it", F12, libHearing ? c.text : c.dim);

    p.text(16, 396, "22 swung breakbeats are planned here; only Amen, Brother is real so far.", F14B, c.text);
    p.text(16, 418, "Load puts it in this instrument's steps, at the project tempo. Empty starts blank.", F12, c.dim);
    const char* labels[8] = { libHearing ? "Stop" : "Hear", "Load", "", "", "", "", "Empty", "Back" };
    p.buttons(labels, libHearing ? 1 : 0);
}

//--------------------------------------------------------------------------------------------
// One instrument's own sequencer: Drum kit (design S1) and Chord synth (design S2) are real.

namespace
{
// The step grid's screen position, matching the design's stepGrid()/rhMap() layout exactly
// (seq::padToStep/instrumentToPad already number steps and pads the same way).
int stepX(int col) { return 16 + col * 61 + (col >= 4 ? 8 : 0); }
constexpr int kStepW = 56, kStepH = 52, kStepY0 = 62;
} // namespace

void App::drawInstrumentSeq(Pen& p) const
{
    const Palette& c = pal;
    const seq::Instrument& ins = instrumentAt(instSelected);
    const uint32_t m = c.ih[instSelected], d = c.ihD[instSelected];
    char title[32]; fmt(title, sizeof title, "%d %s - %s", instSelected + 1, ins.name, seq::Instrument::machineName(ins.machine));
    p.text(16, 9, title, F17B, c.text);

    if (ins.machine == seq::Machine::Empty)
    {
        p.text(16, 48, "This slot is empty.", F17B, c.text);
        p.text(16, 72, "Go back and press B8 to pick a machine for it.", F14, c.dim);
        const char* labels[8] = { "", "", "", "", "", "", "", "Home" };
        p.buttons(labels);
        return;
    }

    const int playStep = instAllPlaying ? instPlay[instSelected].lastStep : -1;
    const int ownSteps = instrumentSteps(ins); // design N2's polymeter - a shorter instrument's steps past its own length are inert
    static const char* const kNoteNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    for (int step = 0; step < 32; step++)
    {
        const int col = step & 7, row = step >> 3, x = stepX(col), y = kStepY0 + row * (kStepH + 6);
        if (step >= ownSteps) { p.round(x, y, kStepW, kStepH, mixColor(c.bg, c.panel, 50), 12); continue; } // outside this instrument's own loop length
        bool on = false; const char* label = nullptr; char sliceBuf[8]; seq::Strength st = seq::Rest;
        if (ins.machine == seq::Machine::Drum) { st = ins.drum.part[seq::Main].steps[seqVoiceSel][step].strength(); on = st != seq::Rest; }
        else
        {
            st = ins.lane.part[seq::Main].steps[step].strength(); on = st != seq::Rest;
            if (on)
            {
                // Each step holds its own chord, note or slice now (StepNote in seq/Instrument.h),
                // not one fixed value for the whole pattern - so the label comes from that step's
                // own data.
                const seq::StepNote& n = ins.lane.part[seq::Main].note[step];
                if (ins.machine == seq::Machine::Chord) label = kChordLabel[n.value % 7];
                else if (ins.machine == seq::Machine::Mono) label = kNoteNames[((monoNoteFor(ins, n.value, n.octave) % 12) + 12) % 12];
                else { fmt(sliceBuf, sizeof sliceBuf, "S%d", n.value + 1); label = sliceBuf; } // Sampler: which slice, 1-based for display
            }
        }
        // Design A5: "Ghost notes are a faded fill" - a step's own strength (Rest/Ghost/Hit/Accent,
        // already real and editable from the held-step Trig page) now actually shows on the grid,
        // not just in that editor.
        const bool ghostFill = st == seq::Ghost;
        const uint32_t fill = ghostFill ? mixColor(c.panel, m, 45) : (on ? m : c.panel);
        p.round(x, y, kStepW, kStepH, fill, 12);
        if (on && label) p.textMid(x, kStepW, y + (kStepH - 18) / 2, label, F14B, ghostFill ? c.text : c.bg);
        else if (!on && step % 4 == 0) { char b[8]; fmt(b, sizeof b, "%d.%d", (step >> 4) + 1, ((step >> 2) & 3) + 1); p.text(x + 6, y + 4, b, F12, c.dim); }
        if (step == playStep) p.rect(x + 10, y + kStepH - 7, kStepW - 20, 3, on ? c.bg : c.text);
        if (step == heldStep) p.ring(x, y, kStepW, kStepH, c.text);
        if (rangeStart >= 0 && step >= (rangeStart < rangeEnd ? rangeStart : rangeEnd) && step <= (rangeStart < rangeEnd ? rangeEnd : rangeStart)) p.ring(x, y, kStepW, kStepH, c.text);
    }

    if (heldStep >= 0 && ins.machine == seq::Machine::Drum && seqPage == 1)
    {
        // Holding a step on the Sound page (design A2/A5): the same five fields as the voice's own
        // Sound page below, but as a lock on just this one step - set only shows what's actually
        // locked (Lock::set), not the voice's base value, so it's clear what this step overrides.
        const seq::Step& hs = ins.drum.part[seq::Main].steps[seqVoiceSel][heldStep];
        const seq::Lock* lk = hs.hasLock() && hs.lock < ins.drum.lockCount ? &ins.drum.locks[hs.lock] : nullptr;
        char hdr[32]; fmt(hdr, sizeof hdr, "Step %d held - Sound page", heldStep + 1);
        p.text(16, 42, hdr, F12, c.dim);
        char tiles[5][24];
        const uint8_t bits[5] = { seq::Lock::kTune, seq::Lock::kDecay, seq::Lock::kTone, seq::Lock::kLevel, seq::Lock::kPan };
        const int vals[5] = { lk ? lk->tune : 0, lk ? lk->decay : 0, lk ? lk->tone : 0, lk ? lk->level : 0, lk ? lk->pan : 0 };
        for (int i = 0; i < 5; i++)
        {
            const bool locked = lk != nullptr && (lk->set & bits[i]) != 0;
            if (locked) fmt(tiles[i], sizeof tiles[i], "%s: %+d", kSoundName[i], vals[i]);
            else fmt(tiles[i], sizeof tiles[i], "%s: -", kSoundName[i]);
            p.text(16, 300 + i * 20, tiles[i], i == heldTileFocus ? F14B : F12, i == heldTileFocus ? c.text : c.dim);
        }
        p.text(16, 418, "B1 to B5 focus a lock, jog sets it. Shift + key clears it. Let go to stop.", F12, c.dim);
        const char* labels[8] = { tiles[0], tiles[1], tiles[2], tiles[3], tiles[4], "", "", "" };
        p.buttons(labels, (uint8_t)(1 << heldTileFocus));
        return;
    }
    if (heldStep >= 0 && ins.machine == seq::Machine::Mono && seqPage == 1)
    {
        // Holding a step on the Filter page (design A4): Cutoff/Resonance as a lock on just this
        // one step - same "set only shows what's actually locked" shape as Drum's Sound page above.
        const seq::Step& hs = ins.lane.part[seq::Main].steps[heldStep];
        const seq::FilterLock* lk = hs.hasLock() && hs.lock < ins.lane.lockCount ? &ins.lane.locks[hs.lock] : nullptr;
        char hdr[32]; fmt(hdr, sizeof hdr, "Step %d held - Filter page", heldStep + 1);
        p.text(16, 42, hdr, F12, c.dim);
        char tiles[2][24];
        const uint8_t bits[2] = { seq::FilterLock::kCutoff, seq::FilterLock::kResonance };
        static const char* const kFilterName[2] = { "Cutoff", "Reso" };
        const int vals[2] = { lk ? lk->cutoff : 0, lk ? lk->resonance : 0 };
        for (int i = 0; i < 2; i++)
        {
            const bool locked = lk != nullptr && (lk->set & bits[i]) != 0;
            if (locked) fmt(tiles[i], sizeof tiles[i], "%s: %+d", kFilterName[i], vals[i]);
            else fmt(tiles[i], sizeof tiles[i], "%s: -", kFilterName[i]);
            p.text(16, 300 + i * 20, tiles[i], i == heldTileFocus ? F14B : F12, i == heldTileFocus ? c.text : c.dim);
        }
        p.text(16, 418, "B1 to B2 focus a lock, jog sets it. Shift + key clears it. Let go to stop.", F12, c.dim);
        const char* labels[8] = { tiles[0], tiles[1], "", "", "", "", "", "" };
        p.buttons(labels, (uint8_t)(1 << heldTileFocus));
        return;
    }
    if (heldStep >= 0 && seqPage == 0)
    {
        // Holding a step (design A2): the keys and jog switch to that step's own Trig values -
        // the step grid above is unchanged, only this panel and the keys differ. Chord synth gets a
        // 6th tile, Shape (design A2b) - the other machines have nothing to put there yet.
        const bool isChord = ins.machine == seq::Machine::Chord;
        const int nTiles = isChord ? 6 : 5;
        const seq::Step& hs = ins.machine == seq::Machine::Drum ? ins.drum.part[seq::Main].steps[seqVoiceSel][heldStep] : ins.lane.part[seq::Main].steps[heldStep];
        char hdr[32]; fmt(hdr, sizeof hdr, "Step %d held - Trig page", heldStep + 1);
        p.text(16, 42, hdr, F12, c.dim);
        char tiles[6][24];
        fmt(tiles[0], sizeof tiles[0], "Velocity: %s", kStrengthName[hs.strength()]);
        fmt(tiles[1], sizeof tiles[1], "Length: %s", kLenName[hs.length()]);
        fmt(tiles[2], sizeof tiles[2], "Micro: %+d", hs.micro);
        fmt(tiles[3], sizeof tiles[3], "Plays: %s", kCondName[hs.condition()]);
        fmt(tiles[4], sizeof tiles[4], "Retrig: x%d", hs.ratchet());
        if (isChord) fmt(tiles[5], sizeof tiles[5], "Shape: %s", kShapeName[ins.lane.part[seq::Main].note[heldStep].shape % kChordShapes]);
        const int yTop = isChord ? 280 : 300; // 6 tiles need to start higher to still end at the same bottom row
        for (int i = 0; i < nTiles; i++) p.text(16, yTop + i * 20, tiles[i], i == heldTileFocus ? F14B : F12, i == heldTileFocus ? c.text : c.dim);
        p.text(16, 418, isChord ? "B1 to B6 focus a value; the jog changes it. Let go to stop." : "B1 to B5 focus a value; the jog changes it. Let go to stop editing.", F12, c.dim);
        const char* labels[8] = { tiles[0], tiles[1], tiles[2], tiles[3], tiles[4], isChord ? tiles[5] : "", "", "" };
        p.buttons(labels, (uint8_t)(1 << heldTileFocus));
        return;
    }

    if (rangeStart >= 0 && ins.machine == seq::Machine::Drum && seqPage == 1)
    {
        // A selected range on the Sound page (design A2/A5/A8 together): same "varies" idea as the
        // Trig range below, but over each step's Lock rather than its Trig bits - a step with no
        // lock at all reads as unlocked, same as "-" does for a single held step above.
        const int lo = rangeStart < rangeEnd ? rangeStart : rangeEnd;
        const int hi = rangeStart < rangeEnd ? rangeEnd : rangeStart;
        char hdr[40]; fmt(hdr, sizeof hdr, "Steps %d to %d selected - Sound page", lo + 1, hi + 1);
        p.text(16, 42, hdr, F12, c.dim);
        const uint8_t bits[5] = { seq::Lock::kTune, seq::Lock::kDecay, seq::Lock::kTone, seq::Lock::kLevel, seq::Lock::kPan };
        auto lockAt = [&](int st) -> const seq::Lock* {
            const seq::Step& s = ins.drum.part[seq::Main].steps[seqVoiceSel][st];
            return s.hasLock() && s.lock < ins.drum.lockCount ? &ins.drum.locks[s.lock] : nullptr;
        };
        char tiles[5][24];
        for (int f = 0; f < 5; f++)
        {
            const seq::Lock* l0 = lockAt(lo);
            const bool locked0 = l0 != nullptr && (l0->set & bits[f]) != 0;
            const int v0 = locked0 ? lockFieldGet(*l0, f) : 0;
            bool varies = false;
            for (int st = lo + 1; st <= hi && !varies; st++)
            {
                const seq::Lock* l = lockAt(st);
                const bool lockedN = l != nullptr && (l->set & bits[f]) != 0;
                if (lockedN != locked0 || (lockedN && lockFieldGet(*l, f) != v0)) varies = true;
            }
            if (varies) fmt(tiles[f], sizeof tiles[f], "%s: varies", kSoundName[f]);
            else if (locked0) fmt(tiles[f], sizeof tiles[f], "%s: %+d", kSoundName[f], v0);
            else fmt(tiles[f], sizeof tiles[f], "%s: -", kSoundName[f]);
            p.text(16, 300 + f * 20, tiles[f], f == heldTileFocus ? F14B : F12, f == heldTileFocus ? c.text : c.dim);
        }
        p.text(16, 418, "B1-B5 focus a lock, jog sets it on every step. Shift + key clears it.", F12, c.dim);
        const char* labels[8] = { tiles[0], tiles[1], tiles[2], tiles[3], tiles[4], "", "", "" };
        p.buttons(labels, (uint8_t)(1 << heldTileFocus));
        return;
    }
    if (rangeStart >= 0 && ins.machine == seq::Machine::Mono && seqPage == 1)
    {
        // A selected range on the Filter page (design A2/A4/A8 together): same "varies" idea as
        // Drum's Sound-page range above, over FilterLock instead of Lock.
        const int lo = rangeStart < rangeEnd ? rangeStart : rangeEnd;
        const int hi = rangeStart < rangeEnd ? rangeEnd : rangeStart;
        char hdr[40]; fmt(hdr, sizeof hdr, "Steps %d to %d selected - Filter page", lo + 1, hi + 1);
        p.text(16, 42, hdr, F12, c.dim);
        const uint8_t bits[2] = { seq::FilterLock::kCutoff, seq::FilterLock::kResonance };
        static const char* const kFilterName[2] = { "Cutoff", "Reso" };
        auto lockAt = [&](int st) -> const seq::FilterLock* {
            const seq::Step& s = ins.lane.part[seq::Main].steps[st];
            return s.hasLock() && s.lock < ins.lane.lockCount ? &ins.lane.locks[s.lock] : nullptr;
        };
        char tiles[2][24];
        for (int f = 0; f < 2; f++)
        {
            const seq::FilterLock* l0 = lockAt(lo);
            const bool locked0 = l0 != nullptr && (l0->set & bits[f]) != 0;
            const int v0 = locked0 ? filterLockFieldGet(*l0, f) : 0;
            bool varies = false;
            for (int st = lo + 1; st <= hi && !varies; st++)
            {
                const seq::FilterLock* l = lockAt(st);
                const bool lockedN = l != nullptr && (l->set & bits[f]) != 0;
                if (lockedN != locked0 || (lockedN && filterLockFieldGet(*l, f) != v0)) varies = true;
            }
            if (varies) fmt(tiles[f], sizeof tiles[f], "%s: varies", kFilterName[f]);
            else if (locked0) fmt(tiles[f], sizeof tiles[f], "%s: %+d", kFilterName[f], v0);
            else fmt(tiles[f], sizeof tiles[f], "%s: -", kFilterName[f]);
            p.text(16, 300 + f * 20, tiles[f], f == heldTileFocus ? F14B : F12, f == heldTileFocus ? c.text : c.dim);
        }
        p.text(16, 418, "B1-B2 focus a lock, jog sets it on every step. Shift + key clears it.", F12, c.dim);
        const char* labels[8] = { tiles[0], tiles[1], "", "", "", "", "", "" };
        p.buttons(labels, (uint8_t)(1 << heldTileFocus));
        return;
    }
    if (rangeStart >= 0 && seqPage == 0)
    {
        // A selected range (design A8): each tile reads "varies" when the steps in it disagree,
        // the same way the design describes - turning the jog (App::rangeApply) converges them.
        // Chord synth gets a 6th tile, Shape, the range version of the held-step panel above.
        const bool isChord = ins.machine == seq::Machine::Chord;
        const int nTiles = isChord ? 6 : 5;
        const int lo = rangeStart < rangeEnd ? rangeStart : rangeEnd;
        const int hi = rangeStart < rangeEnd ? rangeEnd : rangeStart;
        char hdr[40]; fmt(hdr, sizeof hdr, "Steps %d to %d selected - Trig page", lo + 1, hi + 1);
        p.text(16, 42, hdr, F12, c.dim);
        auto stepAt = [&](int st) -> const seq::Step& { return ins.machine == seq::Machine::Drum ? ins.drum.part[seq::Main].steps[seqVoiceSel][st] : ins.lane.part[seq::Main].steps[st]; };
        char tiles[6][24];
        for (int f = 0; f < 5; f++)
        {
            const int v0 = trigFieldGet(stepAt(lo), f);
            bool varies = false;
            for (int st = lo + 1; st <= hi && !varies; st++) if (trigFieldGet(stepAt(st), f) != v0) varies = true;
            if (varies) fmt(tiles[f], sizeof tiles[f], "%s: varies", f == 0 ? "Velocity" : f == 1 ? "Length" : f == 2 ? "Micro" : f == 3 ? "Plays" : "Retrig");
            else if (f == 0) fmt(tiles[f], sizeof tiles[f], "Velocity: %s", kStrengthName[v0]);
            else if (f == 1) fmt(tiles[f], sizeof tiles[f], "Length: %s", kLenName[v0]);
            else if (f == 2) fmt(tiles[f], sizeof tiles[f], "Micro: %+d", v0);
            else if (f == 3) fmt(tiles[f], sizeof tiles[f], "Plays: %s", kCondName[v0]);
            else fmt(tiles[f], sizeof tiles[f], "Retrig: x%d", v0);
        }
        if (isChord)
        {
            const uint8_t sh0 = ins.lane.part[seq::Main].note[lo].shape;
            bool varies = false;
            for (int st = lo + 1; st <= hi && !varies; st++) if (ins.lane.part[seq::Main].note[st].shape != sh0) varies = true;
            if (varies) fmt(tiles[5], sizeof tiles[5], "Shape: varies");
            else fmt(tiles[5], sizeof tiles[5], "Shape: %s", kShapeName[sh0 % kChordShapes]);
        }
        const int yTop = isChord ? 280 : 300;
        for (int f = 0; f < nTiles; f++) p.text(16, yTop + f * 20, tiles[f], f == heldTileFocus ? F14B : F12, f == heldTileFocus ? c.text : c.dim);
        p.text(16, 418, isChord ? "B1 to B6 focus a value; the jog sets it on every step." : "B1 to B5 focus a value; the jog sets it on every selected step.", F12, c.dim);
        const char* labels[8] = { tiles[0], tiles[1], tiles[2], tiles[3], tiles[4], isChord ? tiles[5] : "", "", "" };
        p.buttons(labels, (uint8_t)(1 << heldTileFocus));
        return;
    }

    if (ins.machine == seq::Machine::Drum && seqPage == 1)
    {
        // Sound page (design A5), no step held: the voice's own pattern-wide setting (VoiceCfg) -
        // what a per-step lock, above, then adds to on top of this.
        const seq::VoiceCfg& vc = ins.drum.voice[seqVoiceSel];
        p.text(16, 42, "The voice's own sound - every step plays it, unless that step locks one.", F12, c.dim);
        char vn[24]; fmt(vn, sizeof vn, "Voice: %s", seqVoiceName(seqVoiceSel));
        p.text(16, 220, vn, F14B, c.text);
        char tiles[5][24];
        fmt(tiles[0], sizeof tiles[0], "Tune: %+d st", vc.tune);
        fmt(tiles[1], sizeof tiles[1], "Decay: %+d%%", vc.decay);
        fmt(tiles[2], sizeof tiles[2], "Tone: %+d%%", vc.tone);
        fmt(tiles[3], sizeof tiles[3], "Level: %d%%", vc.level);
        fmt(tiles[4], sizeof tiles[4], "Pan: %+d", vc.pan);
        for (int i = 0; i < 5; i++) p.text(16, 260 + i * 20, tiles[i], i == soundFocus ? F14B : F12, i == soundFocus ? c.text : c.dim);
        p.text(16, 396, "Up/Down: voice. Left/Right: Trig page. Hold a step, or Shift + two, to lock.", F12, c.dim);
        p.text(16, 418, "Play/Stop play every instrument together. B8 goes back to the instruments.", F12, c.dim);
        const char* labels[8] = { tiles[0], tiles[1], tiles[2], tiles[3], tiles[4], "", "", "Home" };
        p.buttons(labels, (uint8_t)(1 << soundFocus));
        return;
    }
    if (ins.machine == seq::Machine::Drum)
    {
        const int ownSteps = instrumentSteps(ins);
        const int ownBars = ins.drum.part[seq::Main].bars;
        char hdr[64]; fmt(hdr, sizeof hdr, "Steps 1 to %d - %d bar%s - pads toggle a hit", ownSteps, ownBars, ownBars == 1 ? "" : "s");
        p.text(16, 42, hdr, F12, c.dim);
        char vn[24]; fmt(vn, sizeof vn, "Voice: %s", seqVoiceName(seqVoiceSel));
        p.text(16, 300, vn, F14B, c.text);
        p.text(16, 320, "Up/Down change the voice. Left/Right: Sound page. Hold a step to edit it.", F12, c.dim);
        p.text(16, 356, "Shift + a step, then another: select a range to edit together.", F12, c.dim);
        char hint1[64]; fmt(hint1, sizeof hint1, "%s in Drums. Pads 1 to 32 toggle a hit for this voice.", seqVoiceName(seqVoiceSel));
        p.text(16, 396, hint1, F14B, c.text);
    }
    else if (ins.machine == seq::Machine::Chord && seqPage == 2)
    {
        // Key page (design A10's "the machine's own page", Chord synth's Harmony - A10 keeps it
        // last in the page order, after Voicing, which is why it's seqPage 2 and Voicing is 1):
        // every chord's notes come from here - Scale changes the chord table itself
        // (buildDiatonicChords), not just this page's own display.
        p.text(16, 42, "The key every chord is drawn from.", F12, c.dim);
        char tiles[2][24];
        fmt(tiles[0], sizeof tiles[0], "Key: %s", Chords::keyName(ins.key));
        fmt(tiles[1], sizeof tiles[1], "Scale: %s", Chords::scaleName(ins.scale));
        for (int i = 0; i < 2; i++) p.text(16, 260 + i * 20, tiles[i], i == keyFocus ? F14B : F12, i == keyFocus ? c.text : c.dim);
        p.text(16, 396, "Left: Voicing page. Right: Trig page.", F12, c.dim);
        p.text(16, 418, "Play/Stop play every instrument together. B8 goes back to the instruments.", F12, c.dim);
        const char* labels[8] = { tiles[0], tiles[1], "", "", "", "", "", "Home" };
        p.buttons(labels, (uint8_t)(1 << keyFocus));
        return;
    }
    else if (ins.machine == seq::Machine::Chord && seqPage == 1)
    {
        // Voicing page (design A10: "the Chord synth adds Voicing before Filter and keeps Harmony
        // last" - so Voicing sits right after Trig, at seqPage 1): Close (plain stacked thirds),
        // Open (the third moved up an octave) or Drop2 (the fifth dropped an octave to become the
        // new bass note) - the same real transform the old Chords role already applies to a chord
        // played live, reused here on the diatonic table instead of reimplemented.
        p.text(16, 42, "How every chord is spread - every step re-voices at once, nothing to re-enter.", F12, c.dim);
        char tile[24]; fmt(tile, sizeof tile, "Voicing: %s", Chords::voicingName(ins.voicing));
        p.text(16, 260, tile, F14B, c.text);
        p.text(16, 396, "Left: Trig page. Right: Key page.", F12, c.dim);
        p.text(16, 418, "Play/Stop play every instrument together. B8 goes back to the instruments.", F12, c.dim);
        const char* labels[8] = { tile, "", "", "", "", "", "", "Home" };
        p.buttons(labels, 1);
        return;
    }
    else if (ins.machine == seq::Machine::Chord)
    {
        static const char* const kChordJob[7] = { "Home", "Away", "Home", "Away", "Tension", "Home", "Tension" };
        const int cf = chordFocus % 7;
        char hdr[56]; fmt(hdr, sizeof hdr, "Steps 1 to %d - each can hold its own chord of the key", instrumentSteps(ins));
        p.text(16, 42, hdr, F12, c.dim);
        char cn[40]; fmt(cn, sizeof cn, "Chord to place: %s (%s)", kChordLabel[cf], kChordJob[cf]);
        p.text(16, 300, cn, F14B, c.text);
        p.text(16, 320, "Up/Down change which chord a pad places. Left: Key page. Right: Voicing page. Hold a step to edit it.", F12, c.dim);
        p.text(16, 356, "Shift + a step, then another: select a range to edit together.", F12, c.dim);
        char hint1[80]; fmt(hint1, sizeof hint1, "Chords. Pads 1 to 32 place %s on that step; press again to remove or replace it.", kChordLabel[cf]);
        p.text(16, 396, hint1, F14B, c.text);
    }
    else if (ins.machine == seq::Machine::Sampler && seqPage == 1)
    {
        // Sampler's own Sample page (design A6's own settings): which loaded sample this
        // instrument plays, and how many equal slices it's cut into - the two things a step's own
        // slice index (StepNote::value) needs to mean anything. No per-step lock here: a slice
        // choice is already per-step (the note itself), there's nothing further to override.
        p.text(16, 42, "Which loaded sample this plays, and how many slices it's cut into.", F12, c.dim);
        char tiles[2][32];
        char name[24];
        if (ins.sampleSlot < 48 && hal.sampleName(ins.sampleSlot, name, sizeof name)) fmt(tiles[0], sizeof tiles[0], "Sample: %d %s", ins.sampleSlot + 1, name);
        else if (ins.sampleSlot < 48) fmt(tiles[0], sizeof tiles[0], "Sample: %d", ins.sampleSlot + 1);
        else fmt(tiles[0], sizeof tiles[0], "Sample: none loaded");
        fmt(tiles[1], sizeof tiles[1], "Slices: %d", ins.sliceCount);
        for (int i = 0; i < 2; i++) p.text(16, 260 + i * 20, tiles[i], i == soundFocus ? F14B : F12, i == soundFocus ? c.text : c.dim);
        p.text(16, 396, "Left: Trig page. Load or Resample a sound first (Sample Load/Rec).", F12, c.dim);
        p.text(16, 418, "Play/Stop play every instrument together. B8 goes back to the instruments.", F12, c.dim);
        const char* labels[8] = { tiles[0], tiles[1], "", "", "", "", "", "Home" };
        p.buttons(labels, (uint8_t)(1 << soundFocus));
        return;
    }
    else if (ins.machine == seq::Machine::Sampler)
    {
        char hdr[64]; fmt(hdr, sizeof hdr, "Steps 1 to %d - each can hold its own slice", instrumentSteps(ins));
        p.text(16, 42, hdr, F12, c.dim);
        char sn[32]; fmt(sn, sizeof sn, "Slice to place: %d of %d", samplerSliceFocus + 1, ins.sliceCount);
        p.text(16, 300, sn, F14B, c.text);
        p.text(16, 320, "Up/Down change which slice a pad places. Right: Sample page. Hold a step to edit it.", F12, c.dim);
        p.text(16, 356, "Shift + a step, then another: select a range to edit together.", F12, c.dim);
        char hint1[80]; fmt(hint1, sizeof hint1, "Chops. Pads 1 to 32 place slice %d on that step; press again to remove or replace it.", samplerSliceFocus + 1);
        p.text(16, 396, hint1, F14B, c.text);
    }
    else if (seqPage == 2)
    {
        // Mono synth's own Key page (design A9): Key, Scale and Follows - the first place any of
        // the three can actually be set; monoNoteFor already reads all of them. Design A10's "own
        // page last" rule puts this at seqPage 2, after Filter (seqPage 1), not right after Trig.
        p.text(16, 42, "The key and scale every note is drawn from, and what it can follow.", F12, c.dim);
        char tiles[3][24];
        fmt(tiles[0], sizeof tiles[0], "Key: %s", Chords::keyName(ins.key));
        fmt(tiles[1], sizeof tiles[1], "Scale: %s", Chords::scaleName(ins.scale));
        if (ins.follows >= 0 && ins.follows < seq::kInstruments) fmt(tiles[2], sizeof tiles[2], "Follows: %d %s", ins.follows + 1, instrumentAt(ins.follows).name);
        else fmt(tiles[2], sizeof tiles[2], "Follows: Off");
        for (int i = 0; i < 3; i++) p.text(16, 240 + i * 20, tiles[i], i == keyFocus ? F14B : F12, i == keyFocus ? c.text : c.dim);
        if (ins.follows >= 0) p.text(16, 320, "Key is borrowed from what it follows; Scale still applies here.", F12, c.dim);
        p.text(16, 396, "Left: Filter page. Right: Trig page. Shift + Left/Right (on Trig): octave.", F12, c.dim);
        p.text(16, 418, "Play/Stop play every instrument together. B8 goes back to the instruments.", F12, c.dim);
        const char* labels[8] = { tiles[0], tiles[1], tiles[2], "", "", "", "", "Home" };
        p.buttons(labels, (uint8_t)(1 << keyFocus));
        return;
    }
    else if (seqPage == 1)
    {
        // Filter page (design A4): only Cutoff and Resonance are real - see FilterLock's own
        // comment on why the design's other six tiles (Type, Env amt, Attack, Decay, Key trk,
        // Drive) aren't drawn as if they did something. Every note plays through this. Design
        // A10's canonical order puts Filter right after Trig (seqPage 1) - Key/Follow (the
        // machine's own page) comes last, at seqPage 2.
        p.text(16, 42, "Shapes every note's tone - every note plays through it, unless a step locks it.", F12, c.dim);
        char tiles[2][24];
        fmt(tiles[0], sizeof tiles[0], "Cutoff: %d%%", ins.lane.filter.cutoff);
        fmt(tiles[1], sizeof tiles[1], "Reso: %d%%", ins.lane.filter.resonance);
        for (int i = 0; i < 2; i++) p.text(16, 260 + i * 20, tiles[i], i == soundFocus ? F14B : F12, i == soundFocus ? c.text : c.dim);
        p.text(16, 396, "Left: Trig page. Right: Key page. Hold a step, or Shift + two, to lock it there.", F12, c.dim);
        p.text(16, 418, "Play/Stop play every instrument together. B8 goes back to the instruments.", F12, c.dim);
        const char* labels[8] = { tiles[0], tiles[1], "", "", "", "", "", "Home" };
        p.buttons(labels, (uint8_t)(1 << soundFocus));
        return;
    }
    else
    {
        const int previewNote = monoNoteFor(ins, monoDegreeFocus, monoOctFocus);
        char hdr[56]; fmt(hdr, sizeof hdr, "Steps 1 to %d - each can hold its own note of the key", instrumentSteps(ins));
        p.text(16, 42, hdr, F12, c.dim);
        char nv[40]; fmt(nv, sizeof nv, "Note to place: %s, octave %+d", kNoteNames[((previewNote % 12) + 12) % 12], monoOctFocus);
        p.text(16, 300, nv, F14B, c.text);
        p.text(16, 320, ins.follows >= 0 ? "Following another instrument's key. Up/Down note. Right: Filter page. Left: Key page." : "Up/Down change the note. Right: Filter page. Left: Key page. Shift + Left/Right: octave.", F12, c.dim);
        p.text(16, 356, "Shift + a step, then another: select a range to edit together.", F12, c.dim);
        p.text(16, 396, "Mono. Pads 1 to 32 place that note on the step; press again to remove or replace it.", F14B, c.text);
    }
    p.text(16, 418, "Play/Stop play every instrument together. B8 goes back to the instruments.", F12, c.dim);
    const char* labels[8] = { "", "", "", "", "", "", "", "Home" };
    p.buttons(labels);
}

const char* App::seqVoiceName(int voice)
{
    static const char* const names[seq::kVoices] = { "Shaker", "Tamb", "Open alt", "Open hat", "Conga", "Rim", "Hat alt", "Closed hat", "Clap", "Bell", "Snare alt", "Snare", "Tom 1", "Tom 2", "Kick alt", "Kick" };
    return voice >= 0 && voice < seq::kVoices ? names[voice] : "";
}

void App::instrumentSeqKey(int k)
{
    const seq::Instrument& ins = instrumentAt(instSelected);
    // Playback is now the shared, global transport (instAllPlaying) - leaving this one
    // instrument's screen no longer stops it; only pressing Play again, or backing all the way
    // out to Main (App::back()), does. Real Play toggle, not a start-only key - see the same
    // note on instrumentHomeKey about why there's no separate real Stop key reaching here.
    if (k == kB8) { heldStep = -1; pendingHoldPad = -1; rangeStart = -1; rangeEnd = -1; open(Screen::InstrumentHome); return; }
    if (k == kPlay) { if (instAllPlaying) instrumentStopAll(); else instrumentPlayAll(); refresh(true); return; }
    if (k == kStop) { instrumentStopAll(); refresh(true); return; }
    // Mono synth's own octave shift (unrelated to pages) is Shift + Left/Right now, so every
    // machine's plain Left/Right means the same thing - see the note on keyFocus in App.h.
    if (ins.machine == seq::Machine::Mono && shift && (k == kLeft || k == kRight))
    {
        monoOctFocus = (monoOctFocus + (k == kRight ? 1 : -1) + 7) % 5 - 2; // wraps -2..2
        refresh(true);
        return;
    }
    // Left/Right switch pages (design A1's own key for this is Up/Down - moved here because Drum
    // kit's Up/Down already picks the voice; see the note on seqPage in App.h). Works whether or
    // not a step is held, same as the design's "Hold step + Up, Down: page through its settings" -
    // except on Chord/Mono synth, which have nothing step-specific on their Key page, so a held
    // step is released rather than carried across (there is nothing there to keep editing).
    if (ins.machine != seq::Machine::Empty && (k == kLeft || k == kRight))
    {
        // Chord synth has three pages (Trig, Voicing, Key - design A10: "the Chord synth adds
        // Voicing before Filter and keeps Harmony last", so Key/Harmony is the last of the three
        // here too); Mono synth has three too now (Trig, Filter, Key - design A10 keeps its own
        // page, Key/Follow, last here too, same as Chord); Drum kit and
        // Sampler have two each (Trig and Sound, Trig and Sample).
        const int pages = (ins.machine == seq::Machine::Chord || ins.machine == seq::Machine::Mono) ? 3 : 2;
        seqPage = (seqPage + (k == kRight ? 1 : -1) + pages) % pages;
        heldTileFocus = 0;
        soundFocus = 0;
        keyFocus = 0;
        rangeStart = -1; rangeEnd = -1; // kept simple: a range doesn't carry across a page switch
        if (ins.machine != seq::Machine::Drum) { heldStep = -1; pendingHoldPad = -1; }
        refresh(true);
        return;
    }
    if (rangeStart >= 0)
    {
        // A selected range (design A8): B1 to B5 focus one of the five tiles, same as a single
        // held step - instrumentSeqJog then converges every step in the range onto one shared
        // value. On Drum kit's Sound page, Shift + a key clears that lock across the whole range
        // instead of focusing it, generalising A2's single-step "Shift + key: Clear that lock".
        if (shift && ins.machine == seq::Machine::Drum && seqPage == 1)
        {
            seq::Instrument* mut = instrumentSlot(instSelected);
            const int lo = rangeStart < rangeEnd ? rangeStart : rangeEnd;
            const int hi = rangeStart < rangeEnd ? rangeEnd : rangeStart;
            for (int i = 0; i < 5; i++)
            {
                if (k != kB1 + i) continue;
                for (int st = lo; st <= hi; st++)
                {
                    seq::Lock* lk = drumLockForStep(mut, seqVoiceSel, st);
                    if (lk != nullptr) lk->set &= (uint8_t)~(1u << i);
                }
                refresh(true);
                return;
            }
        }
        if (shift && ins.machine == seq::Machine::Mono && seqPage == 1)
        {
            seq::Instrument* mut = instrumentSlot(instSelected);
            const int lo = rangeStart < rangeEnd ? rangeStart : rangeEnd;
            const int hi = rangeStart < rangeEnd ? rangeEnd : rangeStart;
            for (int i = 0; i < 2; i++)
            {
                if (k != kB1 + i) continue;
                for (int st = lo; st <= hi; st++)
                {
                    seq::FilterLock* lk = monoFilterLockForStep(mut, st);
                    if (lk != nullptr) lk->set &= (uint8_t)~(1u << i);
                }
                refresh(true);
                return;
            }
        }
        {
            const int n = (ins.machine == seq::Machine::Chord && seqPage == 0) ? 6 : (ins.machine == seq::Machine::Mono && seqPage == 1) ? 2 : 5;
            for (int i = 0; i < n; i++) if (k == kB1 + i) { heldTileFocus = i; break; }
        }
        refresh(true);
        return;
    }
    if (heldStep >= 0)
    {
        // Holding a step (design A2): B1 to B5 are the current page's five tiles (six on Chord
        // synth's Trig page, design A2b's Shape); the jog (instrumentSeqJog) changes whichever is
        // focused. On the Sound page, Shift + a key clears that one lock instead of focusing it
        // (A2's "Hold step + Shift + key: Clear that lock").
        if (shift && ins.machine == seq::Machine::Drum && seqPage == 1)
        {
            seq::Instrument* mut = instrumentSlot(instSelected);
            seq::Lock* lk = drumLockFor(mut, seqVoiceSel);
            for (int i = 0; i < 5; i++)
            {
                if (k != kB1 + i) continue;
                if (lk != nullptr) lk->set &= (uint8_t)~(1u << i);
                refresh(true);
                return;
            }
        }
        if (shift && ins.machine == seq::Machine::Mono && seqPage == 1)
        {
            seq::Instrument* mut = instrumentSlot(instSelected);
            seq::FilterLock* lk = monoFilterLockFor(mut);
            for (int i = 0; i < 2; i++)
            {
                if (k != kB1 + i) continue;
                if (lk != nullptr) lk->set &= (uint8_t)~(1u << i);
                refresh(true);
                return;
            }
        }
        {
            const int n = (ins.machine == seq::Machine::Chord && seqPage == 0) ? 6 : (ins.machine == seq::Machine::Mono && seqPage == 1) ? 2 : 5;
            for (int i = 0; i < n; i++) if (k == kB1 + i) { heldTileFocus = i; break; }
        }
        refresh(true);
        return;
    }
    if (ins.machine == seq::Machine::Drum && seqPage == 0 && (k == kUp || k == kDown))
    {
        int i = 0; for (; i < seq::kVoices; i++) if (seq::kUiOrder[i] == seqVoiceSel) break;
        seqVoiceSel = seq::kUiOrder[(i + (k == kUp ? seq::kVoices - 1 : 1)) % seq::kVoices];
    }
    else if (ins.machine == seq::Machine::Drum && seqPage == 1)
    {
        for (int i = 0; i < 5; i++) if (k == kB1 + i) { soundFocus = i; break; }
    }
    else if (ins.machine == seq::Machine::Chord && seqPage == 0 && (k == kUp || k == kDown) && ins.chordCount > 0)
    {
        chordFocus = (chordFocus + (k == kUp ? ins.chordCount - 1 : 1)) % ins.chordCount;
    }
    else if (ins.machine == seq::Machine::Chord && seqPage == 2)
    {
        for (int i = 0; i < 2; i++) if (k == kB1 + i) { keyFocus = i; break; }
    }
    else if (ins.machine == seq::Machine::Chord && seqPage == 1)
    {
        if (k == kB1) keyFocus = 0; // the page's one tile - B1 only, but matches every other page's "focus, then jog" shape
    }
    else if (ins.machine == seq::Machine::Mono && seqPage == 0 && (k == kUp || k == kDown))
    {
        monoDegreeFocus = (monoDegreeFocus + (k == kUp ? 7 : 1)) % 8;
    }
    else if (ins.machine == seq::Machine::Mono && seqPage == 2)
    {
        for (int i = 0; i < 3; i++) if (k == kB1 + i) { keyFocus = i; break; }
    }
    else if (ins.machine == seq::Machine::Mono && seqPage == 1)
    {
        // Filter page (design A4): only Cutoff (B1) and Resonance (B2) are real so far - the
        // design's other six tiles (Type, Env amt, Attack, Decay, Key trk, Drive) have no
        // per-instrument DSP to point at yet (see FilterLock's own comment), so there's nothing
        // honest to put on B3 to B8 until that exists.
        for (int i = 0; i < 2; i++) if (k == kB1 + i) { soundFocus = i; break; }
    }
    else if (ins.machine == seq::Machine::Sampler && seqPage == 0 && (k == kUp || k == kDown) && ins.sliceCount > 0)
    {
        samplerSliceFocus = (samplerSliceFocus + (k == kUp ? ins.sliceCount - 1 : 1)) % ins.sliceCount;
    }
    else if (ins.machine == seq::Machine::Sampler && seqPage == 1)
    {
        for (int i = 0; i < 2; i++) if (k == kB1 + i) { soundFocus = i; break; }
    }
    refresh(true);
}

// One instrument's own step boundary: see instrumentAdvanceOne for how this is actually used.
// This overload reads the right Step for the held step, whatever the machine is - Drum kit's steps
// are per-voice (seqVoiceSel, the voice currently in view), Chord and Mono synth have one lane.
seq::Step* App::heldStepPtr(seq::Instrument* ins, int voice) const { return stepPtrAt(ins, voice, heldStep); }

seq::Step* App::stepPtrAt(seq::Instrument* ins, int voice, int step) const
{
    if (ins == nullptr || step < 0) return nullptr;
    if (ins->machine == seq::Machine::Drum) return &ins->drum.part[seq::Main].steps[voice][step];
    if (ins->machine == seq::Machine::Chord || ins->machine == seq::Machine::Mono || ins->machine == seq::Machine::Sampler) return &ins->lane.part[seq::Main].steps[step];
    return nullptr;
}

// The held step's own Lock on Drum kit's Sound page (design A2/A5): allocates a fresh one from the
// pattern's shared pool (SeqTypes.h's Lock/lockCount) the first time this step is touched, same as
// the old Drums role's own sequencer screens already do (SeqPages.cpp's lockFor()) - this is that
// same, already-tested mechanism, not a new one.
seq::Lock* App::drumLockForStep(seq::Instrument* ins, int voice, int step) const
{
    if (ins == nullptr || step < 0 || ins->machine != seq::Machine::Drum) return nullptr;
    seq::Pattern& pat = ins->drum;
    seq::Step& st = pat.part[seq::Main].steps[voice][step];
    if (st.hasLock() && st.lock < pat.lockCount) return &pat.locks[st.lock];
    if (pat.lockCount >= seq::kLocks) return nullptr;
    pat.locks[pat.lockCount] = seq::Lock();
    st.lock = pat.lockCount++;
    st.cond |= 0x80; // Step::hasLock()'s bit; SeqTypes.h has no setter for it, same as SeqPages.cpp
    return &pat.locks[st.lock];
}

seq::Lock* App::drumLockFor(seq::Instrument* ins, int voice) const
{
    return drumLockForStep(ins, voice, heldStep);
}

// Mono synth's own Filter page (design A4) - the same allocate-on-demand shape as Drum kit's
// drumLockForStep, just reading/writing the lane's own FilterLock array instead of the Pattern's.
seq::FilterLock* App::monoFilterLockForStep(seq::Instrument* ins, int step) const
{
    if (ins == nullptr || step < 0 || ins->machine != seq::Machine::Mono) return nullptr;
    seq::LanePattern& pat = ins->lane;
    seq::Step& st = pat.part[seq::Main].steps[step];
    if (st.hasLock() && st.lock < pat.lockCount) return &pat.locks[st.lock];
    if (pat.lockCount >= seq::kLocks) return nullptr;
    pat.locks[pat.lockCount] = seq::FilterLock();
    st.lock = pat.lockCount++;
    st.cond |= 0x80; // Step::hasLock()'s bit; SeqTypes.h has no setter for it, same as SeqPages.cpp
    return &pat.locks[st.lock];
}

seq::FilterLock* App::monoFilterLockFor(seq::Instrument* ins) const
{
    return monoFilterLockForStep(ins, heldStep);
}

void App::instrumentSeqJog(int delta)
{
    if (delta == 0) return;
    seq::Instrument* ins = instrumentSlot(instSelected);
    if (ins == nullptr) return;
    const int dir = delta > 0 ? 1 : -1;
    if (rangeStart >= 0) { rangeApply(heldTileFocus, dir); return; }
    if (heldStep < 0 && ins->machine == seq::Machine::Drum && seqPage == 1)
    {
        // Drum kit's Sound page (design A5), no step held: the jog changes the current voice's own
        // pattern-wide setting (VoiceCfg) - what a per-step lock, below, then adds to on top of it.
        seq::VoiceCfg& vc = ins->drum.voice[seqVoiceSel];
        switch (soundFocus)
        {
            case 0: vc.tune = (int8_t)clampv((int)vc.tune + dir, -24, 24); break;
            case 1: vc.decay = (int8_t)clampv((int)vc.decay + dir * (shift ? 1 : 5), -100, 100); break;
            case 2: vc.tone = (int8_t)clampv((int)vc.tone + dir * (shift ? 1 : 5), -100, 100); break;
            case 3: vc.level = (uint8_t)clampv((int)vc.level + dir * (shift ? 1 : 5), 0, 200); break;
            case 4: vc.pan = (int8_t)clampv((int)vc.pan + dir * (shift ? 1 : 5), -100, 100); break;
            default: break;
        }
        refresh(true);
        return;
    }
    if (heldStep < 0 && ins->machine == seq::Machine::Mono && seqPage == 1)
    {
        // Mono synth's Filter page (design A4), no step held: the jog changes the instrument's own
        // pattern-wide Cutoff/Resonance - what a per-step lock, below, then adds to on top of it.
        switch (soundFocus)
        {
            case 0: ins->lane.filter.cutoff = (uint8_t)clampv((int)ins->lane.filter.cutoff + dir * (shift ? 1 : 5), 0, 100); break;
            case 1: ins->lane.filter.resonance = (uint8_t)clampv((int)ins->lane.filter.resonance + dir * (shift ? 1 : 5), 0, 100); break;
            default: break;
        }
        refresh(true);
        return;
    }
    if (heldStep < 0 && ins->machine == seq::Machine::Sampler && seqPage == 1)
    {
        // Sampler's own Sample page: which loaded sample (B1), and how many equal slices it's cut
        // into (B2, one of 4/8/16/32 only - not a free range, since a step's own slice index has
        // to stay meaningful). Changing Slices clamps the dialed-in slice (samplerSliceFocus) back
        // into range if it shrinks past it - existing steps keep whatever slice number they already
        // hold, even if that number is now past the new, smaller count (same "don't silently rewrite
        // a step's own data" rule Lengths/polymeter already follows elsewhere).
        if (soundFocus == 0)
        {
            int v = (ins->sampleSlot >= 48 ? -1 : (int)ins->sampleSlot) + dir;
            ins->sampleSlot = (uint8_t)(v < 0 ? 255 : (v > 47 ? 47 : v));
        }
        else if (soundFocus == 1)
        {
            static const uint8_t opts[4] = { 4, 8, 16, 32 };
            int i = 0; for (; i < 4; i++) if (opts[i] == ins->sliceCount) break;
            if (i >= 4) i = 1; // a sliceCount that's never matched one of the four options defaults near the middle
            i = (i + dir + 4) % 4;
            ins->sliceCount = opts[i];
            if (samplerSliceFocus >= ins->sliceCount) samplerSliceFocus = ins->sliceCount - 1;
        }
        refresh(true);
        return;
    }
    if (ins->machine == seq::Machine::Chord && seqPage == 2)
    {
        // Chord synth's Key page (design A10's "the machine's own page", kept last in the page
        // order): Key is free (nothing caches it - it's added at trigger time,
        // InstrumentPages.cpp's instrumentAdvanceOne); Scale rebuilds the chord table in place, so
        // existing steps keep their chord's scale degree but now voice the new scale, which is the
        // musically correct thing to do.
        if (keyFocus == 0) ins->key = (uint8_t)(((int)ins->key + dir + 12) % 12);
        else if (keyFocus == 1) { ins->scale = (uint8_t)(((int)ins->scale + dir + kScaleCount) % kScaleCount); buildDiatonicChords(*ins); }
        refresh(true);
        return;
    }
    if (ins->machine == seq::Machine::Chord && seqPage == 1)
    {
        // Voicing page (design A10: sits right after Trig, before Key/Harmony): Close, Open or
        // Drop2 - rebuilds the chord table the same way Scale does, so every step's chord
        // re-voices immediately, not just new ones from here on.
        ins->voicing = (uint8_t)(((int)ins->voicing + dir + kVoicings) % kVoicings);
        buildDiatonicChords(*ins);
        refresh(true);
        return;
    }
    if (ins->machine == seq::Machine::Mono && seqPage == 2)
    {
        // Mono synth's own Key page (design A9): Key and Scale, same as Chord synth's, plus Follows -
        // monoNoteFor already reads all three; this is simply the first way to ever set them.
        if (keyFocus == 0) ins->key = (uint8_t)(((int)ins->key + dir + 12) % 12);
        else if (keyFocus == 1) ins->scale = (uint8_t)(((int)ins->scale + dir + kScaleCount) % kScaleCount);
        else if (keyFocus == 2) ins->follows = (int8_t)nextFollowTarget(instSelected, ins->follows, dir);
        refresh(true);
        return;
    }
    if (heldStep < 0) return;
    if (ins->machine == seq::Machine::Drum && seqPage == 1)
    {
        // The held step's own lock (design A2): the same five fields as the Sound page above, added
        // on top of the voice's own value for just this one step.
        seq::Lock* lk = drumLockFor(ins, seqVoiceSel);
        if (lk == nullptr) return;
        const int step = (heldTileFocus == 0) ? dir : dir * (shift ? 1 : 5);
        lockFieldApply(*lk, heldTileFocus, lockFieldGet(*lk, heldTileFocus) + step);
        refresh(true);
        return;
    }
    if (ins->machine == seq::Machine::Mono && seqPage == 1)
    {
        // The held step's own Filter lock (design A4): Cutoff/Resonance added on top of the
        // instrument's own pattern-wide value for just this one step - same shape as Drum's lock.
        seq::FilterLock* lk = monoFilterLockFor(ins);
        if (lk == nullptr) return;
        const int step = dir * (shift ? 1 : 5);
        filterLockFieldApply(*lk, heldTileFocus, filterLockFieldGet(*lk, heldTileFocus) + step);
        refresh(true);
        return;
    }
    if (ins->machine == seq::Machine::Chord && seqPage == 0 && heldTileFocus == 5)
    {
        // The held step's own Shape (design A2b): a plain per-step field, not a Lock - every step
        // already has one (StepNote::shape), the same way it already has a Length or a Condition.
        seq::StepNote& n = ins->lane.part[seq::Main].note[heldStep];
        n.shape = (uint8_t)(((int)n.shape + dir + kChordShapes) % kChordShapes);
        refresh(true);
        return;
    }
    seq::Step* s = heldStepPtr(ins, seqVoiceSel);
    if (s == nullptr) return;
    trigFieldSet(*s, heldTileFocus, trigFieldNext(heldTileFocus, trigFieldGet(*s, heldTileFocus), dir));
    refresh(true);
}

// A selected range of steps (design A8): reads the lowest step's own value for the focused field,
// nudges it once (trigFieldNext - the same clamp/wrap every single-step edit already uses), then
// writes that one result to every step in the range - converging them to a shared value rather than
// nudging each independently, since the latter would never resolve a "the steps differ" state.
void App::rangeApply(int field, int dir)
{
    seq::Instrument* ins = instrumentSlot(instSelected);
    if (ins == nullptr || rangeStart < 0) return;
    const int lo = rangeStart < rangeEnd ? rangeStart : rangeEnd;
    const int hi = rangeStart < rangeEnd ? rangeEnd : rangeStart;
    if (ins->machine == seq::Machine::Drum && seqPage == 1)
    {
        // Drum kit's Sound page (design A2/A8 together): same convergence idea as the Trig case
        // below, but onto a per-step Lock instead of the step's own bits - allocating one for
        // every step in the range, same as holding each one individually would.
        seq::Lock* first = drumLockForStep(ins, seqVoiceSel, lo);
        if (first == nullptr) return;
        const int step = (field == 0) ? dir : dir * (shift ? 1 : 5);
        const int next = lockFieldGet(*first, field) + step;
        for (int st = lo; st <= hi; st++)
        {
            seq::Lock* lk = drumLockForStep(ins, seqVoiceSel, st);
            if (lk != nullptr) lockFieldApply(*lk, field, next);
        }
        refresh(true);
        return;
    }
    if (ins->machine == seq::Machine::Mono && seqPage == 1)
    {
        // Mono synth's Filter page (design A4), the range version of the single held-step case
        // above: same convergence shape as Drum's, onto a FilterLock instead of a Lock.
        seq::FilterLock* first = monoFilterLockForStep(ins, lo);
        if (first == nullptr) return;
        const int step = dir * (shift ? 1 : 5);
        const int next = filterLockFieldGet(*first, field) + step;
        for (int st = lo; st <= hi; st++)
        {
            seq::FilterLock* lk = monoFilterLockForStep(ins, st);
            if (lk != nullptr) filterLockFieldApply(*lk, field, next);
        }
        refresh(true);
        return;
    }
    if (ins->machine == seq::Machine::Chord && field == 5)
    {
        // Shape (design A2b), the range version of the single held-step case above: converge every
        // step in the range onto the lowest one's Shape, nudged once - same rule as every other field.
        seq::LanePart& part = ins->lane.part[seq::Main];
        const uint8_t next = (uint8_t)(((int)part.note[lo].shape + dir + kChordShapes) % kChordShapes);
        for (int st = lo; st <= hi; st++) part.note[st].shape = next;
        refresh(true);
        return;
    }
    seq::Step* first = stepPtrAt(ins, seqVoiceSel, lo);
    if (first == nullptr) return;
    const int next = trigFieldNext(field, trigFieldGet(*first, field), dir);
    for (int st = lo; st <= hi; st++)
    {
        seq::Step* s = stepPtrAt(ins, seqVoiceSel, st);
        if (s != nullptr) trigFieldSet(*s, field, next);
    }
    refresh(true);
}

// All 8 instruments play together on one shared, main-loop-driven clock, each at its own pattern's
// tempo. This trades away Drum kit's previous sample-accurate timing (it used to run through the
// real audio-interrupt engine, seq::Engine/DrumKit, which only exists once and can't represent 8
// independent, possibly-mixed-type instruments at once without a much bigger DSP rearchitecture)
// for genuine simultaneity - every instrument actually sounds together now, just on a coarser
// (main-loop-tick) clock than the audio engine's own sample-accurate one.
void App::instrumentStartClock(int slot)
{
    const seq::Instrument& ins = instrumentAt(slot);
    const int bpm = ins.machine == seq::Machine::Drum
        ? (ins.drum.bpm > 0 ? ins.drum.bpm : 120)
        : (ins.lane.bpm > 0 ? ins.lane.bpm : 120);
    const int scaleIdx = ins.machine == seq::Machine::Drum ? ins.drum.scaleIdx : ins.lane.scaleIdx;
    instPlay[slot].stepMs = stepMsFor(bpm, scaleIdx);
    instPlay[slot].lastStepAt = hal.millis();
    instPlay[slot].lastStep = -1;
    instPlay[slot].noteOn = false;
}

void App::instrumentPlayAll()
{
    for (int i = 0; i < seq::kInstruments; i++)
    {
        const seq::Instrument& ins = instrumentAt(i);
        if (ins.machine == seq::Machine::Empty) continue;
        instrumentStartClock(i);
    }
    instAllPlaying = true;
}

void App::instrumentStopAll()
{
    if (!instAllPlaying) return;
    for (int i = 0; i < seq::kInstruments; i++) instrumentReleaseOne(i);
    instAllPlaying = false;
    for (int i = 0; i < seq::kInstruments; i++) instPlay[i].lastStep = -1;
    songPlaying = false; // any Stop, from any screen, cancels auto-advance - a later Play elsewhere shouldn't inherit it
}

// Loads a row's pattern, resets its repeat countdown, and re-picks which configured instrument is
// "governing" (the longest one, so every shorter instrument in the row gets to finish its own bar
// before the row moves on - see the App.h comment above songRows for why that's the rule). Shared
// by Play cueing row 0, a row tap, and songAdvanceRow moving on by itself.
// Shared by songCueRow and songEnterFinalRepeat: after switching which pattern slot is actually
// loaded, restart every configured instrument's clock (if already playing) and re-pick which one
// is "governing" (the longest), since the newly-loaded pattern's own instrument lengths can differ
// from whatever was playing before it (N2's polymeter) - a row's Fill pattern is a real, separately
// authored pattern, so there's no guarantee it shares the row's own pattern's lengths.
// Pure: which of the 8 slots is configured and has the longest loop, right now - the same search
// songResyncClocks does, factored out so design N4's live pattern-cue recorder (patternBankKey's
// own Rec handling) can read it without that function's own clock-restart side effect, since N4
// isn't driven by Song's own row-cueing machinery at all.
int App::currentGoverningSlot() const
{
    int best = -1, maxSteps = -1;
    for (int i = 0; i < seq::kInstruments; i++)
    {
        const seq::Instrument& ins = instrumentAt(i);
        if (ins.machine == seq::Machine::Empty) continue;
        const int steps = instrumentSteps(ins);
        if (steps > maxSteps) { maxSteps = steps; best = i; }
    }
    return best;
}

void App::songResyncClocks()
{
    songGoverningSlot = currentGoverningSlot();
    for (int i = 0; i < seq::kInstruments; i++)
    {
        if (instrumentAt(i).machine == seq::Machine::Empty) continue;
        if (instAllPlaying) instrumentStartClock(i); // already playing: restart cleanly at step 0 instead of continuing mid-pattern from wherever things left off
    }
}

// Design G4: keeps the 32-pad window (songWindowStart) over whichever 32-row block contains
// `row` - called everywhere songCursor or songActiveRow changes, so the window always follows
// without a separate manual scroll/follow gesture (see the field comment in App.h for why this
// architecture doesn't have the design's own jog-scrolls-the-window gesture).
void App::songFollowRow(int row)
{
    if (row < 0 || row >= seq::kMaxSongRows) return;
    const int ws = (row / 32) * 32;
    if (ws != songWindowStart) songWindowStart = ws;
}

void App::songCueRow(int row)
{
    if (row < 0 || row >= songRowCount) return;
    patternSwitch(songRows[row].pattern);
    songActiveRow = row;
    songFollowRow(row);
    songRepeatsLeft = songRows[row].repeats;
    songResyncClocks();
    // A fresh row never starts ramping - songEnterFinalRepeat (below, or from instrumentAdvanceOne
    // once Repeats counts down to 1) is the only place a ramp turns on, so a previous row's ramp
    // never bleeds into one that isn't configured for it.
    songRamping = false;
    // A 1-repeat row's only repeat is also its last one - swap straight to its Fill (if it has one)
    // rather than playing the row's own pattern first and switching away from it a step later.
    if (songRepeatsLeft == 1) songEnterFinalRepeat();
}

// Called once a row's final repeat begins (from songCueRow, for a 1-repeat row, or from
// instrumentAdvanceOne the moment Repeats counts down to exactly 1) - design G2's fill-on-last-bar.
// If the row has a Fill pattern set, that plays instead of the row's own pattern for this one
// repeat only; songAdvanceRow (reached when Repeats then hits 0) moves on to the next row's own
// pattern as normal, regardless of whether a Fill played here. A row with no Fill configured is a
// no-op: its last repeat plays exactly like every other one.
bool App::songEnterFinalRepeat()
{
    if (songActiveRow < 0 || songActiveRow >= songRowCount) return false;
    const seq::SongRow& row = songRows[songActiveRow];
    bool loadedFill = false;
    if (row.fillPattern < seq::kPatternSlots)
    {
        patternSwitch(row.fillPattern);
        songResyncClocks();
        loadedFill = true;
    }
    // Design G2's tempo ramp: set up AFTER any Fill swap above, so a ramping row with a Fill ramps
    // against the Fill's own governing instrument and step count (songResyncClocks already
    // recomputed both), not the row's original pattern's - the final repeat really does play the
    // Fill, so that's what "how far through this repeat" has to mean.
    if (row.rampTempo && songGoverningSlot >= 0)
    {
        const seq::Instrument& gov = instrumentAt(songGoverningSlot);
        const int fromBpm = gov.machine == seq::Machine::Drum ? gov.drum.bpm : gov.lane.bpm;
        const int nextRowIdx = songNextRow(songActiveRow);
        const seq::BankPattern* nextBp = hal.patternBank(songRows[nextRowIdx].pattern);
        songRampFromBpm = fromBpm > 0 ? fromBpm : 120;
        songRampToBpm = (nextBp != nullptr && nextBp->bpm > 0) ? (int)nextBp->bpm : 120;
        songRampStepsTotal = instrumentSteps(gov);
        songRampStepsDone = 0;
        songRamping = songRampStepsTotal > 0;
    }
    else songRamping = false;
    return loadedFill;
}

// Called from instrumentAdvanceOne right as the governing instrument wraps back to step 0 - i.e.
// it just finished one full loop of the active row's pattern. Counts that loop against Repeats;
// once they're used up, moves to the next row, looping back to the first row at the end rather
// than stopping (a song plays through, it doesn't just run out).
// Pure: what row comes after `from`, honouring the loop range (design G3) the same way
// songAdvanceRow actually moves to it - factored out so songEnterFinalRepeat can peek at the
// upcoming row's own tempo (design G2's ramp) without actually switching to it yet.
int App::songNextRow(int from) const
{
    if (songRowCount == 0) return 0;
    int next = from + 1;
    const bool haveLoop = songLoopStart >= 0 && songLoopEnd >= 0 && songLoopStart < songRowCount && songLoopEnd < songRowCount;
    const int lo = haveLoop ? (songLoopStart < songLoopEnd ? songLoopStart : songLoopEnd) : -1;
    const int hi = haveLoop ? (songLoopStart < songLoopEnd ? songLoopEnd : songLoopStart) : -1;
    if (haveLoop && from >= lo && from <= hi)
    {
        // Already inside the loop range: wrap within it instead of the whole song.
        if (next > hi) next = lo;
    }
    else if (next < 0 || next >= songRowCount)
    {
        // No loop range, or `from` was outside it and this would run off the real end of the
        // song: wrap to the start of the whole song, same as before G3 existed. A range doesn't
        // forcibly pull playback into it - it only redirects a wrap that happens from within it.
        next = 0;
    }
    return next;
}

void App::songAdvanceRow()
{
    if (songRowCount == 0) return;
    songCueRow(songNextRow(songActiveRow));
}

// Releases whatever `slot` currently has sounding - only Chord/Mono ever hold a note open; a Drum
// hit is a one-shot trigger with nothing to release.
void App::instrumentReleaseOne(int slot)
{
    InstPlayState& st = instPlay[slot];
    if (!st.noteOn) return;
    const seq::Instrument& ins = instrumentAt(slot);
    st.noteOn = false;
    if (st.lastStep < 0) return; // nothing was actually triggered yet
    const seq::StepNote& n = ins.lane.part[seq::Main].note[st.lastStep]; // what that step's own hit was
    // Synth::noteOff looks a voice up by its exact note number (Synth.cpp: "v.gate && v.midi ==
    // note"), so a release has to add back the same Transpose (the pattern's own, plus the active
    // song row's) that the note-on in instrumentAdvanceOne added - otherwise, with a nonzero
    // Transpose in effect, this call's note number never matches the voice that's actually
    // sounding, and it never gets released at all. This was a real pre-existing gap: the pattern's
    // own Transpose shipped without this file being updated to match, and nothing had it nonzero
    // during a held note until now to surface it.
    const int rowTranspose = (songActiveRow >= 0 && songActiveRow < songRowCount) ? songRows[songActiveRow].transpose : 0;
    if (ins.machine == seq::Machine::Chord)
    {
        if (n.value >= ins.chordCount) return;
        const seq::ChordDef& ch = ins.chords[n.value];
        for (int i = 0; i < ch.count; i++) hal.synthNote(60 + ins.key + ch.tones[i] + ins.lane.transpose + rowTranspose, 0, false);
    }
    else if (ins.machine == seq::Machine::Mono) hal.synthNote(monoNoteFor(ins, n.value, n.octave) + ins.lane.transpose + rowTranspose, 0, false);
}

// One instrument's own step boundary: release whatever it last sounded, then trigger whatever its
// new current step calls for.
void App::instrumentAdvanceOne(int slot)
{
    instrumentReleaseOne(slot);
    InstPlayState& st = instPlay[slot];
    const seq::Instrument& ins = instrumentAt(slot);
    // Polymeter (design N2): each instrument wraps on its own length, not a fixed 32, so a shorter
    // one can loop against a longer one instead of staying in lockstep.
    const int totalSteps = instrumentSteps(ins);
    // Checked BEFORE the increment: this step is the last one of the pattern, so this advance is
    // the one that completes a full loop. Checking lastStep == 0 AFTER incrementing instead would
    // also be true on the very first tick (lastStep goes from its initial -1 to 0), which would
    // wrongly fire the row-advance below the instant Play is pressed, not after an actual loop.
    const bool completedLoop = (st.lastStep == totalSteps - 1);
    st.lastStep = (st.lastStep + 1) % totalSteps;
    // Song auto-advance: the governing (longest) instrument in the active row just finished one
    // full loop of its own pattern. Checked here, before any mute/solo early return below, so a
    // muted governing instrument still advances the song on schedule - it just doesn't sound.
    // songAdvanceRow() restarts every instrument's clock for the new row (instrumentStartClock),
    // which also resets THIS slot's own lastStep/lastStepAt - returning immediately afterward
    // avoids then acting on this call's now-stale `ins`/`st` references.
    if (songPlaying && slot == songGoverningSlot && completedLoop)
    {
        if (--songRepeatsLeft <= 0) { songAdvanceRow(); return; }
        // Just reached the final repeat (Repeats was more than 1, so this is a genuine transition,
        // not the same "1-repeat row starts straight on its last repeat" case songCueRow already
        // handles) - swap in the row's Fill pattern now, for this one repeat. Only return early
        // when a Fill actually loaded (songEnterFinalRepeat's own return value): that's the only
        // case where this slot's own lastStep/lastStepAt was just reset out from under it (via
        // songResyncClocks), same reasoning as songAdvanceRow above. A row with no Fill set must
        // NOT return here - nothing changed, and this step's own note still needs to trigger below.
        if (songRepeatsLeft == 1 && songEnterFinalRepeat()) return;
    }
    // Design G2's tempo ramp: one more governing step has completed - instrumentTickAll reads this
    // count, against songRampStepsTotal, to interpolate the current effective bpm. Placed after the
    // block above (not before) so a tick that just reset the ramp (a fresh final repeat starting,
    // via songEnterFinalRepeat) counts from that reset's own 0, not one step ahead of it.
    if (songPlaying && songRamping && slot == songGoverningSlot) songRampStepsDone++;
    // Design N4: one more full loop of the pattern being live-recorded just completed - count it
    // against the row currently being built. Independent of songPlaying (N4 isn't Song's own
    // playback - it's plain Play, started directly by patRecToggle), so this has to use its own
    // patRecGoverningSlot rather than songGoverningSlot, which the Song screen's row data doesn't
    // own anything about here. completedLoop, not just "this slot ticked" - this counts loops, not
    // steps (the ramp-steps-done increment just above is the one that wants every step).
    if (patRecActive && slot == patRecGoverningSlot && completedLoop && songRowCount > 0)
    {
        uint8_t& rep = songRows[songRowCount - 1].repeats;
        if (rep < 255) rep++;
    }
    if (st.muteQueuedTo >= 0 && st.lastStep % 16 == 0)
    {
        // A mute or unmute queued for "the next bar" (design H2) applies right as a new one starts,
        // in time to affect this very step - 16 steps is a bar, same as BankTrack's own `bars` unit.
        seq::Instrument* mut = instrumentSlot(slot);
        if (mut != nullptr) mut->muted = (bool)st.muteQueuedTo;
        st.muteQueuedTo = -1;
    }
    if (ins.muted) return; // still advances in step with everything else - just doesn't sound
    if (!ins.solo) { for (int i = 0; i < seq::kInstruments; i++) if (instrumentAt(i).solo) return; } // someone else is soloed and this isn't them
    // The currently active song row's own Mutes (design G2) - a row can silence an instrument just
    // for itself, on top of (not instead of) that instrument's own Home-screen mute. Two rows can
    // point at the exact same pattern and still sound different this way (e.g. a lead that only
    // plays in the chorus row, not the verse row using the same beat).
    if (songActiveRow >= 0 && songActiveRow < songRowCount && (songRows[songActiveRow].mutes & (1u << slot))) return;
    // The active row's own Transpose (design G2) - stacks on top of the pattern's own Transpose at
    // the two note-trigger sites below, the same additive relationship Mutes has to an instrument's
    // own mute just above.
    const int rowTranspose = (songActiveRow >= 0 && songActiveRow < songRowCount) ? songRows[songActiveRow].transpose : 0;
    if (ins.machine == seq::Machine::Drum)
    {
        for (int v = 0; v < seq::kVoices; v++)
        {
            const seq::Step& s = ins.drum.part[seq::Main].steps[v][st.lastStep];
            if (s.strength() == seq::Rest) continue;
            // The voice's own Sound page setting (VoiceCfg), plus this step's lock on top of it if
            // it has one - the same combination the old Drums role's engine applies (Sequencer.cpp),
            // now reaching this machine's simpler, main-loop-driven trigger path too.
            const seq::VoiceCfg& vc = ins.drum.voice[v];
            Hal::SynthOpt opt;
            opt.tune = vc.tune; opt.decay = vc.decay; opt.tone = vc.tone; opt.pan = (float)vc.pan / 100.0f;
            float level = (float)vc.level / 100.0f;
            if (s.hasLock() && s.lock < ins.drum.lockCount)
            {
                const seq::Lock& lk = ins.drum.locks[s.lock];
                if (lk.set & seq::Lock::kTune) opt.tune = (int8_t)(opt.tune + lk.tune);
                if (lk.set & seq::Lock::kDecay) opt.decay = (int8_t)(opt.decay + lk.decay);
                if (lk.set & seq::Lock::kTone) opt.tone = (int8_t)(opt.tone + lk.tone);
                if (lk.set & seq::Lock::kLevel) level *= (100.0f + (float)lk.level) / 100.0f;
                if (lk.set & seq::Lock::kPan) opt.pan += (float)lk.pan / 100.0f;
            }
            // The Mixer's own pan (design M1) stacks on top of the voice's own, same relationship
            // as every other "pattern/instrument value, song row adds to it" pair in this codebase
            // - Drums.cpp's own trigger clamps the result to -1..1, so summing freely here is fine.
            opt.pan += (float)ins.pan / 100.0f;
            opt.sendReverb = (float)ins.sendReverb / 100.0f;
            opt.sendDelay = (float)ins.sendDelay / 100.0f;
            opt.level = level < 0.0f ? 0.0f : level;
            hal.synthDrum(v, applyLevel(s.strength() == seq::Accent ? 118 : (s.strength() == seq::HitStep ? 92 : 38), ins.levelDb10), &opt);
        }
        return;
    }
    const seq::Step& s = ins.lane.part[seq::Main].steps[st.lastStep];
    if (s.strength() == seq::Rest) return;
    const int vel = applyLevel(s.strength() == seq::Accent ? 118 : (s.strength() == seq::HitStep ? 92 : 38), ins.levelDb10);
    const seq::StepNote& n = ins.lane.part[seq::Main].note[st.lastStep]; // which chord or note this step chose
    if (ins.machine == seq::Machine::Chord && n.value < ins.chordCount)
    {
        // Built fresh from this step's own Shape (design A2b), not the pattern's precomputed table -
        // that table only ever holds the default shape (Seven), same as every step had before Shape
        // existed. Shape Seven reproduces it exactly (buildShapedChord's own comment), so this costs
        // nothing in practice for a step that never touched Shape.
        int8_t tones[5]; int count = 0;
        buildShapedChord(tones, count, n.shape, n.value, Chords::scaleSemis(ins.scale));
        applyVoicing(tones, count, ins.voicing);
        const float panF = (float)ins.pan / 100.0f; // the Mixer's own pan (design M1) - Chord synth has no per-voice pan of its own, so this is simply the instrument's whole pan
        const float sendRevF = (float)ins.sendReverb / 100.0f, sendDelF = (float)ins.sendDelay / 100.0f; // the Mixer's own sends (design M1) - same reasoning as panF
        for (int i = 0; i < count; i++) hal.synthNote(60 + ins.key + tones[i] + ins.lane.transpose + rowTranspose, vel, true, nullptr, nullptr, panF, sendRevF, sendDelF);
        st.noteOn = true;
    }
    else if (ins.machine == seq::Machine::Mono)
    {
        // The instrument's own Filter page (design A4) - cutoff/resonance 0-100, plus this step's
        // own lock on top if it has one, converted to the 0-1 range Synth::noteOn expects.
        int cutoff = ins.lane.filter.cutoff, resonance = ins.lane.filter.resonance;
        if (s.hasLock() && s.lock < ins.lane.lockCount)
        {
            const seq::FilterLock& lk = ins.lane.locks[s.lock];
            if (lk.set & seq::FilterLock::kCutoff) cutoff += lk.cutoff;
            if (lk.set & seq::FilterLock::kResonance) resonance += lk.resonance;
        }
        const float cutoffF = clampv(cutoff, 0, 100) / 100.0f, resonanceF = clampv(resonance, 0, 100) / 100.0f;
        const float panF = (float)ins.pan / 100.0f; // the Mixer's own pan (design M1) - same reasoning as Chord synth's own, just above
        const float sendRevF = (float)ins.sendReverb / 100.0f, sendDelF = (float)ins.sendDelay / 100.0f;
        hal.synthNote(monoNoteFor(ins, n.value, n.octave) + ins.lane.transpose + rowTranspose, vel, true, &cutoffF, &resonanceF, panF, sendRevF, sendDelF);
        st.noteOn = true;
    }
    else if (ins.machine == seq::Machine::Sampler && ins.sampleSlot < 48 && n.value < ins.sliceCount)
    {
        // A "slice" is this instrument's own loaded sample (Hal's existing global pad-sample
        // slot - no new audio data, no new Hal method) with its start/end narrowed to this one
        // slice's own share of whatever range is already set, right before triggering it -
        // reusing the exact same real engine fields the pad-sample screens already read and
        // write (FourTrackHal::setPadSample's startPoint/endPoint), proven out long before the
        // Instrument Sequencer existed. A fixed, neutral trigger note (60): nothing here
        // pitch-shifts - slicing is about position, not pitch.
        PadSample ps;
        if (hal.padSample(ins.sampleSlot, ps))
        {
            const uint32_t lo = ps.start;
            const uint32_t hi = ps.end > ps.start ? (uint32_t)ps.end : (uint32_t)65535;
            const uint32_t span = hi - lo;
            PadSample slice = ps;
            slice.start = (uint16_t)(lo + (uint64_t)n.value * span / ins.sliceCount);
            slice.end = (uint16_t)(lo + (uint64_t)(n.value + 1) * span / ins.sliceCount);
            slice.loop = false; // always a one-shot - looping would never let the next hit actually cut in
            hal.setPadSample(ins.sampleSlot, slice);
            hal.sampleNote(ins.sampleSlot, 60, vel, true);
        }
    }
}

// Called every App::tick(): advances every currently-playing instrument independently, each only
// when its own clock reaches its next step.
void App::instrumentTickAll()
{
    if (!instAllPlaying) return;
    const uint32_t now = hal.millis();
    bool any = false;
    for (int i = 0; i < seq::kInstruments; i++)
    {
        const seq::Instrument& ins = instrumentAt(i);
        if (ins.machine == seq::Machine::Empty) continue;
        InstPlayState& st = instPlay[i];
        // Design G2's tempo ramp: only the governing instrument's own effective stepMs is
        // overridden here, per tick, from the interpolated bpm - st.stepMs itself (the "base"
        // tempo, reapplied fresh at every row/clock restart) is left alone so nothing has to
        // remember to undo this once the ramp ends; it just stops being computed.
        uint32_t effStepMs = st.stepMs;
        if (songPlaying && songRamping && i == songGoverningSlot && songRampStepsTotal > 0)
        {
            const int scaleIdx = ins.machine == seq::Machine::Drum ? ins.drum.scaleIdx : ins.lane.scaleIdx;
            const float frac = clampv(songRampStepsDone, 0, songRampStepsTotal) / (float)songRampStepsTotal;
            const int curBpm = songRampFromBpm + (int)((songRampToBpm - songRampFromBpm) * frac);
            effStepMs = stepMsFor(curBpm, scaleIdx);
        }
        // Swing (design N1/N2's own field, instrumentHomeJog's Shift + jog): delays every other
        // 16th note by a share of the step, and gives back the same amount right after it so the
        // pair's total duration - and the tempo - doesn't drift. 50 is straight (no delay);
        // Pattern/LanePattern both clamp it to 50-75 in instrumentHomeJog. The very first step ever
        // (lastStep still -1, nothing came before it to compensate for) is never shortened - only an
        // even step reached FROM a delayed odd one gives anything back.
        const int steps = instrumentSteps(ins);
        const int nextStep = steps > 0 ? (st.lastStep + 1) % steps : 0;
        const bool prevOdd = st.lastStep >= 0 && (st.lastStep & 1) != 0;
        const int swing = ins.machine == seq::Machine::Drum ? ins.drum.swing : ins.lane.swing;
        const int32_t extra = (int32_t)effStepMs * (swing - 50) / 50;
        const int32_t adj = (nextStep & 1) ? extra : (prevOdd ? -extra : 0);
        const uint32_t wait = (uint32_t)((int32_t)effStepMs + adj);
        if (now - st.lastStepAt < wait) continue;
        st.lastStepAt += wait;
        instrumentAdvanceOne(i);
        any = true;
    }
    if (any) refresh(true);
}

void App::instrumentSeqPad(int pad, bool down, int velocity)
{
    (void)velocity;
    const int step = seq::padToStep(pad);
    if (step < 0) return; // only the step grid does anything here yet
    if (step >= instrumentSteps(instrumentAt(instSelected))) return; // outside this instrument's own loop length (design N2's polymeter) - inert
    // A range of steps (design A8) works on the Trig page for every machine, and on Drum kit's
    // Sound page and Mono synth's Filter page too (design A2's "Shift + key: Clear that lock",
    // generalised to a range of them).
    if (shift && (seqPage == 0 || (instrumentAt(instSelected).machine == seq::Machine::Drum && seqPage == 1) ||
        (instrumentAt(instSelected).machine == seq::Machine::Mono && seqPage == 1)))
    {
        // Shift + a step starts it; Shift + another extends it; Shift + the only selected step
        // again lets go. Acts on press, like every other Shift + key gesture - there is no
        // hold/tap distinction to wait and see here.
        if (!down) return;
        heldStep = -1; pendingHoldPad = -1; // a range and a single held step are mutually exclusive
        if (rangeStart == step && rangeEnd == step) { rangeStart = -1; rangeEnd = -1; }
        else if (rangeStart < 0) { rangeStart = step; rangeEnd = step; heldTileFocus = 0; }
        else rangeEnd = step;
        refresh(true);
        return;
    }
    if (down)
    {
        if (heldStep == step)
        {
            // A down while this exact step is already held: either a deliberate second press
            // meaning "leave" (handled on its own release below, once pendingExitStep isn't
            // pending for it), or the real hardware noise this whole mechanism exists to absorb.
            // Either way, any exit this step's held view was about to settle into is stale now.
            pendingExitStep = -1;
            return;
        }
        // Don't toggle yet - wait to see whether this turns into a genuine hold
        // (instrumentSeqHoldTick) or a plain tap (handled below, on release).
        pendingHoldPad = pad;
        pendingHoldAt = hal.millis();
        return;
    }
    if (pendingHoldPad == pad) pendingHoldPad = -1;
    if (heldStep == step)
    {
        // Don't end the hold on this release yet - instrumentSeqHoldTick only commits it once the
        // pad has stayed quiet for a short settle window (see the field comment in App.h for why).
        pendingExitStep = step;
        pendingExitAt = hal.millis();
        return;
    }
    seq::Instrument* ins = instrumentSlot(instSelected);
    if (ins == nullptr) return;
    if (ins->machine == seq::Machine::Drum)
    {
        seq::Step& s = ins->drum.part[seq::Main].steps[seqVoiceSel][step];
        s.setStrength(s.strength() == seq::Rest ? seq::HitStep : seq::Rest);
    }
    else if (ins->machine == seq::Machine::Chord || ins->machine == seq::Machine::Mono || ins->machine == seq::Machine::Sampler)
    {
        seq::LanePart& part = ins->lane.part[seq::Main];
        seq::Step& s = part.steps[step];
        const bool was = s.strength() != seq::Rest;
        const seq::StepNote want = ins->machine == seq::Machine::Chord
            ? seq::StepNote{ (uint8_t)chordFocus, 0 }
            : ins->machine == seq::Machine::Mono
                ? seq::StepNote{ (uint8_t)monoDegreeFocus, (int8_t)monoOctFocus }
                : seq::StepNote{ (uint8_t)samplerSliceFocus, 0 };
        if (!was) { s.setStrength(seq::HitStep); part.note[step] = want; }
        else if (part.note[step].value == want.value && part.note[step].octave == want.octave) s.setStrength(seq::Rest);
        else part.note[step] = want; // already on with something else chosen - retarget it to the focus instead of clearing
    }
    refresh(true);
}

// Called every App::tick(): promotes a pad that's been down past the hold threshold into a genuine
// held step, same spirit as the design's own "hold a step" gesture (A2) - 300ms, a plain, ordinary
// long-press threshold, not a value taken from anywhere else in this codebase. Also settles a
// pending exit (see App.h's field comment): a release only actually ends the held view once the
// pad has stayed quiet for this same kind of short window, so real hardware's occasional up/down
// noise right around a hold being promoted can't end it before a finger has actually lifted.
void App::instrumentSeqHoldTick()
{
    if (pendingHoldPad >= 0 && hal.millis() - pendingHoldAt >= 300)
    {
        const int step = seq::padToStep(pendingHoldPad);
        pendingHoldPad = -1;
        if (step >= 0)
        {
            heldStep = step;
            heldTileFocus = 0;
            rangeStart = -1; rangeEnd = -1; // a range and a single held step are mutually exclusive
            pendingExitStep = -1; // this pad just came back - any exit it was about to settle into is stale
            refresh(true);
        }
    }
    if (pendingExitStep >= 0 && hal.millis() - pendingExitAt >= 80)
    {
        if (heldStep == pendingExitStep) { heldStep = -1; refresh(true); }
        pendingExitStep = -1;
    }
}

//--------------------------------------------------------------------------------------------
// Pattern bank (design N1/N2): switching a slot copies step data in and out of the live
// instruments, so instrumentTickAll/instrumentAdvanceOne and every per-instrument screen above
// keep reading `ins.drum`/`ins.lane` exactly as they always have - a pattern switch is a pure
// data copy, not a new code path for playback or editing to go through.

void App::patternSaveCurrent(int slot)
{
    seq::BankPattern* bp = hal.patternBank(slot);
    if (bp == nullptr) return;
    bp->used = true;
    for (int i = 0; i < seq::kInstruments; i++)
    {
        const seq::Instrument& ins = instrumentAt(i);
        seq::BankTrack& t = bp->track[i];
        if (ins.machine == seq::Machine::Drum)
        {
            for (int v = 0; v < seq::kVoices; v++)
                for (int s = 0; s < 32; s++) t.drumSteps[v][s] = ins.drum.part[seq::Main].steps[v][s];
            t.bars = ins.drum.part[seq::Main].bars;
        }
        else if (ins.machine != seq::Machine::Empty)
        {
            for (int s = 0; s < 32; s++) { t.laneSteps[s] = ins.lane.part[seq::Main].steps[s]; t.laneNote[s] = ins.lane.part[seq::Main].note[s]; }
            t.bars = ins.lane.part[seq::Main].bars;
        }
    }
}

// If a step is actually sounding (instPlay[i].noteOn) at the moment a switch lands on its exact
// step index, the release that follows reads the NEW pattern's note there, not the one that was
// really triggered - a switch is a deliberate, occasional action, not continuous editing, so this
// narrow glitch window is accepted rather than engineered around for this first pass.
void App::patternLoad(int slot)
{
    seq::BankPattern* bp = hal.patternBank(slot);
    const bool used = bp != nullptr && bp->used; // a never-saved slot is a real, empty pattern - it
                                                  // clears every instrument's steps, not a no-op that
                                                  // leaves whatever the previous pattern had showing
    // Tempo and swing (design N1/N2) are the pattern's own, not duplicated per BankTrack - a fresh,
    // never-saved BankPattern already defaults to 120/50, the right fallback either way.
    const uint16_t bpm = bp != nullptr ? bp->bpm : 120;
    const uint8_t swing = bp != nullptr ? bp->swing : 50;
    const uint8_t scaleIdx = bp != nullptr ? bp->scaleIdx : 1;
    const int8_t transpose = bp != nullptr ? bp->transpose : 0;
    for (int i = 0; i < seq::kInstruments; i++)
    {
        seq::Instrument* ins = instrumentSlot(i);
        if (ins == nullptr) continue;
        if (ins->machine == seq::Machine::Drum)
        {
            for (int v = 0; v < seq::kVoices; v++)
                for (int s = 0; s < 32; s++) ins->drum.part[seq::Main].steps[v][s] = used ? bp->track[i].drumSteps[v][s] : seq::Step();
            ins->drum.part[seq::Main].bars = used ? bp->track[i].bars : 2;
            ins->drum.bpm = bpm; ins->drum.swing = swing; ins->drum.scaleIdx = scaleIdx;
        }
        else if (ins->machine != seq::Machine::Empty)
        {
            for (int s = 0; s < 32; s++)
            {
                ins->lane.part[seq::Main].steps[s] = used ? bp->track[i].laneSteps[s] : seq::Step();
                ins->lane.part[seq::Main].note[s] = used ? bp->track[i].laneNote[s] : seq::StepNote();
            }
            ins->lane.part[seq::Main].bars = used ? bp->track[i].bars : 2;
            ins->lane.bpm = bpm; ins->lane.swing = swing; ins->lane.scaleIdx = scaleIdx; ins->lane.transpose = transpose;
        }
        else continue;
        if (instAllPlaying) instPlay[i].stepMs = stepMsFor(bpm, scaleIdx);
    }
}

void App::patternSwitch(int slot)
{
    if (slot < 0 || slot >= seq::kPatternSlots || slot == currentPatternSlot) return;
    patternSaveCurrent(currentPatternSlot); // what's being left saves first, same as N1/N2 describe
    currentPatternSlot = slot;
    patternLoad(slot); // a never-saved slot loads as genuinely empty, not whatever was just playing
}

// Copy/paste (design N3): dst gets a plain struct copy of src's saved data - safe since BankPattern
// holds no pointers. If src is the slot currently showing, its live edits are saved first so the
// copy is of what's actually on screen, not a stale save from the last time it was left. If dst is
// the slot currently showing, the live instruments are reloaded so the paste is seen immediately.
void App::patternPaste(int src, int dst)
{
    if (src < 0 || dst < 0 || src == dst || src >= seq::kPatternSlots || dst >= seq::kPatternSlots) return;
    if (src == currentPatternSlot) patternSaveCurrent(src);
    seq::BankPattern* s = hal.patternBank(src);
    seq::BankPattern* d = hal.patternBank(dst);
    if (s == nullptr || d == nullptr) return;
    *d = *s;
    if (dst == currentPatternSlot) patternLoad(dst);
}

void App::patternBankKey(int k)
{
    if (k == kB8)
    {
        patternCopySource = -1; patternPasteConfirm = -1;
        patternHeldSlot = -1; pendingHoldPatternPad = -1;
        open(Screen::InstrumentHome);
        return;
    }
    // Play/Stop are global transport, reachable from every Instrument Sequencer screen - see the
    // same note on instrumentHomeKey about why Play is a real toggle and kStop a harmless synonym.
    if (k == kPlay) { if (instAllPlaying) instrumentStopAll(); else instrumentPlayAll(); refresh(true); return; }
    if (k == kStop) { instrumentStopAll(); refresh(true); return; }
    // Design N4: Rec, on the plain pattern grid (not holding a slot's own settings), starts or
    // stops recording every pattern cued from here as a growing set of Song rows.
    if (k == kRec && patternHeldSlot < 0) { patRecToggle(); return; }
    if (patternHeldSlot >= 0)
    {
        // Holding a slot (design N2): B1 Name and B3 Lengths are the two of its eight settings
        // that are real this pass - Up/Down pick which instrument Lengths edits, its jog sets bars.
        if (k == kB1 && shift)
        {
            nameForPattern = true;
            const seq::BankPattern* bp = hal.patternBank(patternHeldSlot);
            fmt(nameEdit, sizeof(nameEdit), "%s", bp != nullptr ? bp->name : "");
            nameCursor = 0; nameChar = 0;
            open(Screen::NameEntry);
            return;
        }
        if (k == kB3) { patternHeldFocus = 0; refresh(true); return; }
        if (k == kB4) { patternHeldFocus = 4; refresh(true); return; } // design N2's Fill
        if (k == kB5) { patternHeldFocus = 1; refresh(true); return; }
        if (k == kB6) { patternHeldFocus = 2; refresh(true); return; }
        if (k == kB7) { patternHeldFocus = 3; refresh(true); return; } // design N2's "In song" (B8 there, but B8 is every screen's own "leave" here - see the note where Transpose picked B6 for the same reason)
        if (k == kUp || k == kDown)
        {
            if (patternHeldFocus != 0) return; // Scale/Transpose are one shared value, not per-instrument - Up/Down has nothing to pick
            patternLengthsInst = (patternLengthsInst + (k == kUp ? seq::kInstruments - 1 : 1)) % seq::kInstruments;
            refresh(true);
        }
        return;
    }
    // kCopy (design N1/N3) toggles copying the current slot; pressed again while already copying,
    // it cancels instead - the same single key starts and backs out of the gesture.
    if (k == kCopy)
    {
        if (patternCopySource >= 0) { patternCopySource = -1; patternPasteConfirm = -1; }
        else { patternCopySource = currentPatternSlot; patternPasteConfirm = -1; }
        refresh(true);
        return;
    }
    refresh(true);
}

// A slot's own Lengths (design N2): if it's the slot currently loaded into the live instruments,
// edit their real `bars` directly, so it takes effect immediately; otherwise edit the bank's own
// saved copy, since that instrument isn't loaded anywhere right now. Capped at 2 bars (32 steps) -
// a 4-bar pattern would need 64 steps per instrument per slot, which the bank's fixed-size storage
// (PatternBank.h's own ~560 KB-for-32-slots tradeoff) has no room for across all 32 slots.
void App::patternLengthsJog(int dir)
{
    if (patternHeldSlot < 0) return;
    const int i = patternLengthsInst;
    if (patternHeldSlot == currentPatternSlot)
    {
        seq::Instrument* ins = instrumentSlot(i);
        if (ins == nullptr || ins->empty()) return;
        uint8_t& bars = ins->machine == seq::Machine::Drum ? ins->drum.part[seq::Main].bars : ins->lane.part[seq::Main].bars;
        bars = bars >= 2 ? 1 : 2;
    }
    else
    {
        seq::BankPattern* bp = hal.patternBank(patternHeldSlot);
        if (bp == nullptr || instrumentAt(i).empty()) return;
        seq::BankTrack& t = bp->track[i];
        t.bars = t.bars >= 2 ? 1 : 2;
        bp->used = true; // otherwise patternLoad treats a never-saved slot as blank and discards this
    }
    (void)dir; // only two values to toggle between - either direction does the same thing
    refresh(true);
}

// A pattern's own Scale (design N2's step size, B5): unlike Lengths, this is one shared value for
// the whole pattern - same shape as Swing/Tempo, not per-instrument - so it writes BankPattern's
// own scaleIdx and, if this is the live slot, every configured instrument's scaleIdx too, exactly
// mirroring how tempo/swing already propagate in instrumentHomeJog/patternLoad.
void App::patternScaleJog(int dir)
{
    if (patternHeldSlot < 0) return;
    seq::BankPattern* bp = hal.patternBank(patternHeldSlot);
    if (bp == nullptr) return;
    int v = (int)bp->scaleIdx + (dir > 0 ? 1 : -1);
    v = v < 0 ? 0 : (v > 3 ? 3 : v);
    bp->scaleIdx = (uint8_t)v;
    bp->used = true; // otherwise patternLoad treats a never-saved slot as blank and discards this
    if (patternHeldSlot == currentPatternSlot)
    {
        for (int i = 0; i < seq::kInstruments; i++)
        {
            seq::Instrument* ins = instrumentSlot(i);
            if (ins == nullptr) continue;
            int bpm = 120;
            if (ins->machine == seq::Machine::Drum) { ins->drum.scaleIdx = (uint8_t)v; bpm = ins->drum.bpm; }
            else if (ins->machine != seq::Machine::Empty) { ins->lane.scaleIdx = (uint8_t)v; bpm = ins->lane.bpm; }
            else continue;
            if (instAllPlaying) instPlay[i].stepMs = stepMsFor(bpm, v);
        }
    }
    refresh(true);
}

// A pattern's own Transpose (design N2's B6): one shared value for the whole pattern, same shape
// as Scale/Swing - but only Chord synth and Mono synth read it (instrumentAdvanceOne adds it at
// trigger time). Drum kit has no field for it at all - transposing a drum hit isn't a meaningful
// idea the way it is for a chord or note, so a Drum instrument is simply skipped when this
// propagates, the same way Lengths already skips an Empty one.
void App::patternTransposeJog(int dir)
{
    if (patternHeldSlot < 0) return;
    seq::BankPattern* bp = hal.patternBank(patternHeldSlot);
    if (bp == nullptr) return;
    int v = (int)bp->transpose + (dir > 0 ? 1 : -1);
    v = v < -24 ? -24 : (v > 24 ? 24 : v);
    bp->transpose = (int8_t)v;
    bp->used = true; // otherwise patternLoad treats a never-saved slot as blank and discards this
    if (patternHeldSlot == currentPatternSlot)
    {
        for (int i = 0; i < seq::kInstruments; i++)
        {
            seq::Instrument* ins = instrumentSlot(i);
            if (ins == nullptr || ins->machine == seq::Machine::Empty || ins->machine == seq::Machine::Drum) continue;
            ins->lane.transpose = (int8_t)v;
        }
    }
    refresh(true);
}

// A pattern's own Fill (design N2's B4): which bank slot, if any, becomes the default fill for a
// new Song row created to point at this pattern (songKey's Insert, and patRecAppendRow for the
// live arranger) - not itself a live behaviour, just a starting value a row can still override.
// Cycles Off (255, same sentinel SongRow::fillPattern already uses) then every other used-or-
// current slot, skipping this pattern itself - same shape as nextFollowTarget just above.
void App::patternFillJog(int dir)
{
    if (patternHeldSlot < 0) return;
    seq::BankPattern* bp = hal.patternBank(patternHeldSlot);
    if (bp == nullptr) return;
    int v = bp->fillPattern == 255 ? -1 : (int)bp->fillPattern;
    for (int tries = 0; tries < seq::kPatternSlots + 2; tries++)
    {
        v += dir;
        if (v < -1) v = seq::kPatternSlots - 1;
        if (v >= seq::kPatternSlots) v = -1;
        if (v == -1) { bp->fillPattern = 255; bp->used = true; refresh(true); return; }
        if (v == patternHeldSlot) continue;
        const seq::BankPattern* cand = hal.patternBank(v);
        if ((cand != nullptr && cand->used) || v == currentPatternSlot)
        {
            bp->fillPattern = (uint8_t)v;
            bp->used = true;
            refresh(true);
            return;
        }
    }
}

void App::patternBankPad(int pad, bool down)
{
    const int slot = seq::padToStep(pad); // the left hand's 32 pads map onto the 32 slots directly
    if (slot < 0 || slot >= seq::kPatternSlots) return;
    if (patternCopySource >= 0)
    {
        // Resolves on release, same as the plain switch below - not on press, so cancelling by
        // tapping the copy-source pad itself doesn't leave a stray matching release event to fall
        // through into the switch path once patternCopySource has already gone back to -1.
        if (down) return;
        if (patternPasteConfirm >= 0)
        {
            // Already asked once (design N3's "the one place the screen asks twice"): only pressing
            // that exact destination again confirms the overwrite - any other pad, including the
            // copied slot itself, is the design's "any other key: Cancel", and does nothing else.
            if (slot == patternPasteConfirm) patternPaste(patternCopySource, slot);
            patternCopySource = -1;
            patternPasteConfirm = -1;
            refresh(true);
            return;
        }
        // Tapping the slot being copied again cancels, same as pressing Copy a second time.
        if (slot == patternCopySource) { patternCopySource = -1; refresh(true); return; }
        const seq::BankPattern* bp = hal.patternBank(slot);
        if (bp != nullptr && bp->used) { patternPasteConfirm = slot; refresh(true); return; } // has steps already - ask once before overwriting it
        patternPaste(patternCopySource, slot); // nothing there to lose - paste straight away
        patternCopySource = -1;
        refresh(true);
        return;
    }
    if (down)
    {
        if (patternHeldSlot == slot) { pendingExitSlot = -1; return; } // noise or a deliberate exit tap - see its release below
        // Don't switch yet - wait to see whether this turns into a genuine hold (design N2's
        // settings panel, patternBankHoldTick) or a plain tap (switch, handled below on release).
        pendingHoldPatternPad = pad;
        pendingHoldPatternAt = hal.millis();
        return;
    }
    if (pendingHoldPatternPad == pad) pendingHoldPatternPad = -1;
    if (patternHeldSlot == slot)
    {
        // Don't end the hold on this release yet - patternBankHoldTick only commits it once the pad
        // has stayed quiet for a short settle window (pendingExitSlot, same defence and reason as
        // instrumentSeqPad's pendingExitStep in App.h).
        pendingExitSlot = slot;
        pendingExitSlotAt = hal.millis();
        return;
    }
    patternSwitch(slot);
    songActiveRow = -1; // picking a pattern directly here means you're not following a song row anymore
    songPlaying = false; // ...and the song shouldn't keep auto-advancing out from under a manual choice either
    if (patRecActive) patRecAppendRow(slot); // design N4: every cue while recording becomes the next row, even a repeat of the same pattern as before - this is a literal record of what was played
    refresh(true);
}

// Design N4's "Arranging live - Rec in Pattern view": Rec on the plain pattern grid. Starting
// also starts playback if nothing is playing yet - there is no beat to record cues against
// otherwise - and begins the first row from whatever pattern is already current. Stopping only
// stops the recording itself; playback keeps running, same as a record-arm toggle never implying
// a transport stop.
void App::patRecToggle()
{
    if (patRecActive)
    {
        patRecCloseRow(); // floor the row being built at Repeats >= 1 before letting go of it
        patRecActive = false;
        refresh(true);
        return;
    }
    if (!instAllPlaying) instrumentPlayAll();
    patRecActive = true;
    patRecAppendRow(currentPatternSlot);
}

// Ends whatever row is currently being built: a row that never saw one full loop complete still
// gets Repeats 1 (it was cued and presumably meant to play at least once), rather than being left
// at a meaningless 0 that songCueRow/instrumentAdvanceOne were never designed to handle.
void App::patRecCloseRow()
{
    if (songRowCount > 0 && songRows[songRowCount - 1].repeats == 0) songRows[songRowCount - 1].repeats = 1;
}

void App::patRecAppendRow(int pattern)
{
    patRecCloseRow();
    if (songRowCount >= seq::kMaxSongRows) return; // full - the cue still switched the pattern (patternSwitch already ran), it just isn't recorded as a new row
    songRows[songRowCount] = seq::SongRow();
    songRows[songRowCount].pattern = (uint8_t)pattern;
    // design N2's Fill: a row made live this way starts with its pattern's own default too
    const seq::BankPattern* fillBp = hal.patternBank(pattern);
    songRows[songRowCount].fillPattern = fillBp != nullptr ? fillBp->fillPattern : 255;
    songRows[songRowCount].repeats = 0; // design N4: counted up live as full loops complete (instrumentAdvanceOne's own patRecActive check), floored to 1 by patRecCloseRow if none ever do
    songRowCount++;
    songFollowRow(songRowCount - 1); // design G4: keep the window on the row actually being built
    patRecGoverningSlot = currentGoverningSlot();
}

// Called every App::tick(): promotes a slot pad that's been down past the hold threshold into a
// genuinely held slot (design N2), same 300ms threshold and spirit as instrumentSeqHoldTick. Also
// settles a pending exit the same way instrumentSeqHoldTick does.
void App::patternBankHoldTick()
{
    if (pendingHoldPatternPad >= 0 && hal.millis() - pendingHoldPatternAt >= 300)
    {
        const int slot = seq::padToStep(pendingHoldPatternPad);
        pendingHoldPatternPad = -1;
        if (slot >= 0)
        {
            patternHeldSlot = slot;
            patternLengthsInst = 0;
            patternHeldFocus = 0;
            pendingExitSlot = -1;
            refresh(true);
        }
    }
    if (pendingExitSlot >= 0 && hal.millis() - pendingExitSlotAt >= 80)
    {
        if (patternHeldSlot == pendingExitSlot) { patternHeldSlot = -1; refresh(true); }
        pendingExitSlot = -1;
    }
}

void App::drawPatternBank(Pen& p) const
{
    const Palette& c = pal;
    p.text(16, 9, "Patterns", F17B, c.text);
    if (patternHeldSlot >= 0)
        p.text(16, 42, patternHeldFocus == 1 ? "B3: back to Lengths. The jog sets this pattern's Scale (step size)." :
            patternHeldFocus == 2 ? "B3: back to Lengths. The jog sets this pattern's Transpose (Chord/Mono only)." :
            patternHeldFocus == 3 ? "B3: back to Lengths. Which song rows play this pattern - read-only." :
            patternHeldFocus == 4 ? "B3: back to Lengths. The jog sets which pattern this one defaults to filling with." :
            "Shift + B1: name it. B4: Fill. B5: Scale. B6: Transpose. B7: In song. Up, Down pick an instrument for Lengths; the jog sets it.", F12, c.text);
    else if (patternPasteConfirm >= 0)
    {
        char hdr[64]; fmt(hdr, sizeof hdr, "Pattern %d has steps. Press it again to overwrite it.", patternPasteConfirm + 1);
        p.text(16, 42, hdr, F12, c.warn);
    }
    else if (patternCopySource >= 0)
        p.text(16, 42, "Copying. Press a pad to paste there, or the copied pad again to cancel.", F12, c.text);
    else
        p.text(16, 42, "Switching saves the pattern you're leaving, then loads the one you pick.", F12, c.dim);
    for (int slot = 0; slot < seq::kPatternSlots; slot++)
    {
        const int col = slot & 7, row = slot >> 3, x = stepX(col), y = kStepY0 + row * (kStepH + 6);
        const bool here = slot == currentPatternSlot;
        const seq::BankPattern* bp = hal.patternBank(slot);
        const bool used = bp != nullptr && bp->used;
        const bool isCopySource = slot == patternCopySource;
        const bool isPasteConfirm = slot == patternPasteConfirm;
        uint32_t fill = here ? c.text : (used ? mixColor(c.bg, c.text, 16) : c.panel);
        if (isPasteConfirm) fill = c.warn;
        else if (isCopySource) fill = c.sel;
        p.round(x, y, kStepW, kStepH, fill, 12);
        if (slot == patternHeldSlot) p.ring(x, y, kStepW, kStepH, c.text);
        char label[8]; fmt(label, sizeof label, "%d", slot + 1);
        const uint32_t labelColor = (here || isCopySource || isPasteConfirm) ? c.bg : c.text;
        p.textMid(x, kStepW, y + (kStepH - 18) / 2, label, F14B, labelColor);
    }
    if (patternHeldSlot >= 0)
    {
        // Holding a slot (design N2): Name (Shift + B1) and Lengths (B3) are real this pass (see
        // the note on patternHeldSlot in App.h) - one line per instrument, the focused one bold,
        // showing what its length will be (or already is, if this is the current slot) once set.
        char hdr[56];
        {
            const seq::BankPattern* bp = hal.patternBank(patternHeldSlot);
            if (bp != nullptr && bp->name[0]) fmt(hdr, sizeof hdr, "Pattern %d held - \"%s\"", patternHeldSlot + 1, bp->name);
            else fmt(hdr, sizeof hdr, "Pattern %d held - unnamed", patternHeldSlot + 1);
        }
        p.text(16, 294, hdr, F12, c.dim);
        if (patternHeldFocus == 1)
        {
            const seq::BankPattern* bp = hal.patternBank(patternHeldSlot);
            const int si = bp != nullptr ? bp->scaleIdx : 1;
            char line[32]; fmt(line, sizeof line, "Scale: %s", kScaleName[si]);
            p.text(16, 324, line, F17B, c.text);
        }
        else if (patternHeldFocus == 2)
        {
            const seq::BankPattern* bp = hal.patternBank(patternHeldSlot);
            const int tr = bp != nullptr ? bp->transpose : 0;
            char line[40]; fmt(line, sizeof line, "Transpose: %+d", tr);
            p.text(16, 324, line, F17B, c.text);
            p.text(16, 348, "Drum kit doesn't use this - only Chord synth and Mono synth do.", F12, c.dim);
        }
        else if (patternHeldFocus == 3)
        {
            // design N2's "In song" (B8 there; B7 here - see the note where this key is bound):
            // read-only for this pass - the design's "editing changes them all" has no clear
            // meaning here, since every listed row already points at exactly this pattern by
            // definition; changing that relationship is Song's own job (tap a row, or Delete it).
            char line[64];
            if (songRowCount == 0) fmt(line, sizeof line, "Not in the song - it's empty.");
            else
            {
                char rows[48] = {}; int pos = 0, n = 0;
                for (int i = 0; i < songRowCount && n < 8; i++)
                {
                    if (songRows[i].pattern != patternHeldSlot) continue;
                    char one[8]; fmt(one, sizeof one, n == 0 ? "%d" : ", %d", i + 1);
                    for (int c2 = 0; one[c2] != 0 && pos < (int)sizeof(rows) - 1; c2++) rows[pos++] = one[c2];
                    rows[pos] = 0;
                    n++;
                }
                if (n == 0) fmt(line, sizeof line, "Not used by any row in the song.");
                else fmt(line, sizeof line, "In song, row%s %s", n == 1 ? "" : "s", rows);
            }
            p.text(16, 324, line, F17B, c.text);
        }
        else if (patternHeldFocus == 4)
        {
            // design N2's Fill (B4): a default, not a live behaviour - see patternFillJog's own comment.
            const seq::BankPattern* bp = hal.patternBank(patternHeldSlot);
            const int fp = bp != nullptr ? bp->fillPattern : 255;
            char line[48];
            if (fp == 255) fmt(line, sizeof line, "Fill: off");
            else fmt(line, sizeof line, "Fill: pattern %d", fp + 1);
            p.text(16, 324, line, F17B, c.text);
            p.text(16, 348, "A new Song row made from this pattern starts with this as its own fill.", F12, c.dim);
        }
        else for (int i = 0; i < seq::kInstruments; i++)
        {
            const seq::Instrument& ins = instrumentAt(i);
            char line[32];
            if (ins.empty()) fmt(line, sizeof line, "%d: Empty", i + 1);
            else
            {
                const seq::BankPattern* bp = hal.patternBank(patternHeldSlot);
                const int bars = patternHeldSlot == currentPatternSlot
                    ? (ins.machine == seq::Machine::Drum ? ins.drum.part[seq::Main].bars : ins.lane.part[seq::Main].bars)
                    : (bp != nullptr ? bp->track[i].bars : 2);
                fmt(line, sizeof line, "%d %s: %d bar%s", i + 1, ins.name, bars, bars == 1 ? "" : "s");
            }
            const int col = i / 4, row = i % 4;
            p.text(16 + col * 254, 314 + row * 20, line, i == patternLengthsInst ? F14B : F12, i == patternLengthsInst ? c.text : c.dim);
        }
        p.text(16, 418, "Let go to stop. B8 goes back to the instruments.", F12, c.dim);
        const char* labels[8] = { "Name", "", "Lengths", "Fill", "Scale", "Transpose", "In song", "Home" };
        p.buttons(labels, (uint8_t)(1 << (patternHeldFocus == 1 ? 4 : (patternHeldFocus == 2 ? 5 : (patternHeldFocus == 3 ? 6 : (patternHeldFocus == 4 ? 3 : 2))))));
        return;
    }
    if (patRecActive)
    {
        // Design N4: "the growing edge and the chip are the only red" - a small red dot plus
        // REC, and a strip of the rows built so far (the last 16, to keep this screen's own
        // byte budget bounded regardless of how long a song grows), the newest one in red.
        p.dot(20, 306, 10, c.rec);
        p.text(34, 300, "REC - recording the song", F14B, c.rec);
        const int shown = songRowCount < 16 ? songRowCount : 16;
        const int firstShown = songRowCount - shown;
        for (int i = 0; i < shown; i++)
        {
            const int row = firstShown + i;
            const bool newest = row == songRowCount - 1;
            p.round(20 + i * 20, 326, 16, 16, newest ? c.rec : mixColor(c.bg, c.text, 16), 4);
        }
        char hint1[80]; fmt(hint1, sizeof hint1, "%d row%s so far. Tap a pad to cue the next one.", songRowCount, songRowCount == 1 ? "" : "s");
        p.text(16, 396, hint1, F14B, c.text);
        p.text(16, 418, "Rec again to stop recording - playback keeps going either way.", F12, c.dim);
    }
    else
    {
        char hint1[80];
        {
            const seq::BankPattern* cur = hal.patternBank(currentPatternSlot);
            if (cur != nullptr && cur->name[0]) fmt(hint1, sizeof hint1, "Pattern %d, \"%s\", is current. Press a pad to switch.", currentPatternSlot + 1, cur->name);
            else fmt(hint1, sizeof hint1, "Pattern %d is current. Press a pad to switch to it.", currentPatternSlot + 1);
        }
        p.text(16, 396, hint1, F14B, c.text);
        p.text(16, 418, "B8 goes back to the instruments. Copy: copy this pattern to another slot. Hold a slot: name, lengths. Rec: record the song live.", F12, c.dim);
    }
    const char* labels[8] = { "", "", "", "", "", "", "", "Home" };
    p.buttons(labels);
}

//--------------------------------------------------------------------------------------------
// Song (design G1): a real row list (pattern + repeats). One deliberate, documented deviation
// from the design here: G1 puts the 16 patterns on the right-hand physical pads (design O1), but
// that whole right-hand pad architecture is explicitly not built yet (the user's own call earlier
// this session: deepen the existing B1-B8 model first, not O2's pad redesign). So a row's pattern
// is set the same way Scale/Transpose already are - B3 focuses it, the jog cycles it - rather than
// inventing a second, inconsistent input scheme just for this screen.
void App::songKey(int k)
{
    if (k == kFile) { open(Screen::InstrumentHome); return; }
    if (k == kPlay)
    {
        // Shift + Play is already spent globally (it toggles the metronome click, everywhere,
        // long before this screen existed), so plain Play is what's actually available here - it
        // cues a starting row and then actually plays the arrangement: instrumentPlayAll() starts
        // every instrument's clock, and from there instrumentAdvanceOne's own songPlaying check
        // walks the rows forward on its own (see songAdvanceRow) - this is no longer just "start
        // and sit on row 0."
        if (instAllPlaying) instrumentStopAll();
        else
        {
            // Design G3: if a loop range is set, start right at it rather than row 0 - the point
            // of looping a range is to iterate it, not to walk through everything before it first.
            const int startRow = (songLoopStart >= 0 && songLoopEnd >= 0) ? (songLoopStart < songLoopEnd ? songLoopStart : songLoopEnd) : 0;
            if (songRowCount > 0) { songCueRow(startRow); songPlaying = true; }
            instrumentPlayAll();
        }
        refresh(true);
        return;
    }
    if (k == kStop) { instrumentStopAll(); refresh(true); return; }
    // Mutes (design G2), while that tile is focused: Shift + B1 to B8 toggles that instrument's
    // bit on the CURSOR row - direct and immediate, not queued like Home's live mute, since this is
    // song data being edited, not a live performance toggle.
    if (shift && songFocus == 3 && songRowCount > 0 && k >= kB1 && k <= kB8)
    {
        songRows[songCursor].mutes ^= (uint8_t)(1u << (k - kB1));
        refresh(true);
        return;
    }
    // Design G2's tempo ramp toggle, on the cursor row - Shift + B7 rather than plain B7 since B7
    // (no Shift) already focuses Transpose's own tile for jogging, same reasoning as every other
    // Shift-modified key on this screen.
    if (shift && k == kB7 && songRowCount > 0)
    {
        songRows[songCursor].rampTempo = !songRows[songCursor].rampTempo;
        refresh(true);
        return;
    }
    // Shift + B5 opens Custom text entry for the cursor row's Label, from any tile - B5 itself
    // (no Shift) just focuses Label, same shape as Shift + B1 opening a pattern's Name elsewhere.
    if (shift && k == kB5 && songRowCount > 0)
    {
        nameForSongLabel = true;
        fmt(nameEdit, sizeof(nameEdit), "%s", songRows[songCursor].customLabel);
        nameCursor = 0; nameChar = 0;
        open(Screen::NameEntry);
        return;
    }
    if (k == kB1) // Insert: a new row after the cursor (or the first one, if the song is empty)
    {
        if (songRowCount < seq::kMaxSongRows)
        {
            const int at = songRowCount == 0 ? 0 : songCursor + 1;
            for (int i = songRowCount; i > at; i--) songRows[i] = songRows[i - 1];
            songRows[at] = seq::SongRow();
            songRows[at].pattern = (uint8_t)currentPatternSlot;
            // design N2's Fill: a new row starts with its pattern's own default, not always "off"
            const seq::BankPattern* bp = hal.patternBank(currentPatternSlot);
            songRows[at].fillPattern = bp != nullptr ? bp->fillPattern : 255;
            songRowCount++;
            songCursor = at;
            songFollowRow(songCursor);
        }
        refresh(true);
        return;
    }
    if (k == kB2) // Delete: remove the cursor row
    {
        if (songRowCount > 0)
        {
            for (int i = songCursor; i < songRowCount - 1; i++) songRows[i] = songRows[i + 1];
            songRowCount--;
            if (songCursor >= songRowCount) songCursor = songRowCount > 0 ? songRowCount - 1 : 0;
            songFollowRow(songCursor);
        }
        refresh(true);
        return;
    }
    if (k == kB3) { songFocus = 0; refresh(true); return; } // Pattern
    if (k == kB4) { songFocus = 1; refresh(true); return; } // Repeats
    if (k == kB5) { songFocus = 2; refresh(true); return; } // Label
    if (k == kB6) { songFocus = 3; refresh(true); return; } // Mutes
    if (k == kB7) { songFocus = 4; refresh(true); return; } // Transpose
    if (k == kB8) { songFocus = 5; refresh(true); return; } // Fill
    if (k == kUp) { if (songCursor > 0) { songCursor--; songFollowRow(songCursor); } refresh(true); return; }
    if (k == kDown) { if (songCursor < songRowCount - 1) { songCursor++; songFollowRow(songCursor); } refresh(true); return; }
}

void App::songPad(int pad, bool down)
{
    if (!down) return;
    const int padRow = seq::padToStep(pad);
    if (padRow < 0) return;
    const int row = padRow + songWindowStart; // design G4: the pad's own row offset by whichever 32-row block is currently windowed into view
    if (row >= songRowCount) return;
    if (shift)
    {
        // Design G3's range select/loop: the exact same gesture the Trig page's own range select
        // uses (instrumentSeqPad) - Shift + a row starts it, Shift + another extends it, Shift +
        // the only selected row again lets go. Doesn't also move the cursor or cue the row - a
        // Shift + tap here is about the loop range, not "jump there."
        if (songLoopStart == row && songLoopEnd == row) { songLoopStart = -1; songLoopEnd = -1; }
        else if (songLoopStart < 0) { songLoopStart = row; songLoopEnd = row; }
        else songLoopEnd = row;
        refresh(true);
        return;
    }
    songCursor = row;
    // "Tap a row: jump there" (design G1): jumps immediately rather than waiting for the end of
    // the current row - still true even now that auto-advance exists, since there's no reason to
    // make a manual jump wait. If the song is already playing, this also resumes auto-advance from
    // the tapped row onward (songPlaying); if it's stopped, this only auditions the row, same as
    // tapping a pattern directly in the bank.
    songCueRow(row);
    if (instAllPlaying) songPlaying = true;
    refresh(true);
}

void App::songJog(int delta)
{
    if (songRowCount == 0 || songCursor < 0 || songCursor >= songRowCount) return;
    seq::SongRow& row = songRows[songCursor];
    if (songFocus == 1)
    {
        int v = (int)row.repeats + delta;
        row.repeats = (uint8_t)(v < 1 ? 1 : (v > 16 ? 16 : v));
    }
    else if (songFocus == 2)
    {
        int v = ((int)row.label + delta) % seq::kRowLabelCount;
        row.label = (uint8_t)(v < 0 ? v + seq::kRowLabelCount : v);
    }
    else if (songFocus == 3)
    {
        // Mutes has no numeric value for the jog to move - it's set with Shift + B1 to B8 instead.
    }
    else if (songFocus == 4)
    {
        // Same ±24 clamp as the pattern's own Transpose (patternTransposeJog) - this one stacks on
        // top of it (instrumentAdvanceOne adds both), the same way this row's Mutes stack on top of
        // an instrument's own Home-screen mute rather than replacing it.
        int v = (int)row.transpose + (delta > 0 ? 1 : -1);
        row.transpose = (int8_t)(v < -24 ? -24 : (v > 24 ? 24 : v));
    }
    else if (songFocus == 5)
    {
        // Design G2's fill-on-last-bar: cycles through "None" (255, one step below slot 0) and the
        // 32 bank slots, same range the Pattern field itself cycles, just with the extra "None"
        // rest position below slot 0 for "this row has no Fill."
        int v = (row.fillPattern >= seq::kPatternSlots ? -1 : (int)row.fillPattern) + (delta > 0 ? 1 : -1);
        row.fillPattern = (uint8_t)(v < 0 ? 255 : (v > seq::kPatternSlots - 1 ? seq::kPatternSlots - 1 : v));
    }
    else
    {
        int v = (int)row.pattern + delta;
        row.pattern = (uint8_t)(v < 0 ? 0 : (v > seq::kPatternSlots - 1 ? seq::kPatternSlots - 1 : v));
    }
    refresh(true);
}

void App::drawSong(Pen& p) const
{
    const Palette& c = pal;
    p.text(16, 9, "Song", F17B, c.text);
    if (songRowCount == 0)
        p.text(16, 42, "Empty. B1 (Insert) adds a row using the pattern you're currently on.", F12, c.text);
    else if (songRowCount > 32)
    {
        // Design G4: past 32 rows, say which block the pads are currently showing - the design's
        // own heading ("rows 33 to 64"), since there's no finer per-row scroll position to report
        // with this architecture's block-paged window (songWindowStart).
        char hdr[64]; fmt(hdr, sizeof hdr, "Rows %d to %d. Tap a row to cue it, Shift + a row for a loop range.", songWindowStart + 1, songWindowStart + 32);
        p.text(16, 42, hdr, F12, c.text);
    }
    else
        p.text(16, 42, "Tap a row to cue it, Shift + a row to set a loop range. B3-B8 pick a field for the jog.", F12, c.text);
    // Design G3's loop range (songLoopStart/End, set via Shift + a row in songPad) - drawn as a
    // ring distinct from songActiveRow's own (c.meter, "sounding right now"), since both can be
    // true for the same row at once (the loop's own start, say, while it's actively playing).
    const bool haveLoopRange = songLoopStart >= 0 && songLoopEnd >= 0;
    const int loopLo = haveLoopRange ? (songLoopStart < songLoopEnd ? songLoopStart : songLoopEnd) : -1;
    const int loopHi = haveLoopRange ? (songLoopStart < songLoopEnd ? songLoopEnd : songLoopStart) : -1;
    for (int pad = 0; pad < 32; pad++)
    {
        const int row = pad + songWindowStart; // design G4: the pad's own row, offset by the windowed block
        const int col = pad & 7, r = pad >> 3, x = stepX(col), y = kStepY0 + r * (kStepH + 6);
        const bool has = row < songRowCount;
        const bool cur = row == songCursor && songRowCount > 0;
        p.round(x, y, kStepW, kStepH, cur ? c.text : (has ? mixColor(c.bg, c.text, 16) : c.panel), 12);
        if (haveLoopRange && row >= loopLo && row <= loopHi) p.ring(x, y, kStepW, kStepH, c.sel);
        if (songPlaying && row == songActiveRow) p.ring(x, y, kStepW, kStepH, c.meter); // the row actually sounding right now, which can differ from the edit cursor once auto-advance has moved on
        char label[16];
        if (has) fmt(label, sizeof label, "%d: P%d", row + 1, songRows[row].pattern + 1);
        else fmt(label, sizeof label, "%d", row + 1);
        p.textMid(x, kStepW, y + (kStepH - 18) / 2, label, F14B, cur ? c.bg : c.text);
        if (has && songRows[row].repeats != 1)
        {
            char rep[8]; fmt(rep, sizeof rep, "x%d", songRows[row].repeats);
            p.textMid(x, kStepW, y + (kStepH - 18) / 2 + 16, rep, F12, cur ? c.bg : c.dim);
        }
    }
    if (songRowCount > 0)
    {
        const seq::SongRow& row = songRows[songCursor];
        char hdr[48]; fmt(hdr, sizeof hdr, "Row %d of %d", songCursor + 1, songRowCount);
        p.text(16, 294, hdr, F12, c.dim);
        char line[48]; fmt(line, sizeof line, "Pattern %d, x%d", row.pattern + 1, row.repeats);
        p.text(16, 316, line, F17B, songFocus <= 1 ? c.text : c.dim);

        const char* labelText = (row.label == seq::kRowLabelCount - 1 && row.customLabel[0]) ? row.customLabel : seq::rowLabelName(row.label);
        char labelLine[32]; fmt(labelLine, sizeof labelLine, "Label: %s", labelText);
        p.text(16, 344, labelLine, F14B, songFocus == 2 ? c.text : c.dim);

        char muteLine[64];
        if (row.mutes == 0) fmt(muteLine, sizeof muteLine, "Mutes: every instrument plays");
        else
        {
            char nums[48] = {}; int pos = 0, n = 0;
            for (int i = 0; i < seq::kInstruments; i++)
            {
                if ((row.mutes & (1u << i)) == 0) continue;
                char one[6]; fmt(one, sizeof one, n == 0 ? "%d" : ", %d", i + 1);
                for (int c2 = 0; one[c2] != 0 && pos < (int)sizeof(nums) - 1; c2++) nums[pos++] = one[c2];
                nums[pos] = 0;
                n++;
            }
            fmt(muteLine, sizeof muteLine, "Mutes: %s muted here", nums);
        }
        p.text(16, 366, muteLine, F14B, songFocus == 3 ? c.text : c.dim);

        // Design G2's per-row Transpose - stacks on top of (not instead of) the pattern's own
        // Transpose at the two note-trigger sites in instrumentAdvanceOne, the same additive
        // relationship this row's Mutes has to an instrument's own Home-screen mute.
        // Shift + B7 (this same tile's key) toggles rampTempo - shown as a suffix here rather than
        // its own line, since there's no vertical room left above the button row for a sixth line.
        char trLine[64];
        const char* rampSuffix = row.rampTempo ? " - ramping tempo to next row" : "";
        if (row.transpose == 0) fmt(trLine, sizeof trLine, "Transpose: none for this row%s", rampSuffix);
        else fmt(trLine, sizeof trLine, "Transpose: %+d%s", row.transpose, rampSuffix);
        p.text(16, 388, trLine, F14B, songFocus == 4 ? c.text : c.dim);

        // Design G2's fill-on-last-bar - a separate, fully authored pattern that plays in place of
        // this row's own pattern for its last repeat only (songEnterFinalRepeat).
        char fillLine[32];
        if (row.fillPattern >= seq::kPatternSlots) fmt(fillLine, sizeof fillLine, "Fill: none for this row");
        else fmt(fillLine, sizeof fillLine, "Fill: Pattern %d, last repeat", row.fillPattern + 1);
        p.text(16, 410, fillLine, F14B, songFocus == 5 ? c.text : c.dim);
    }
    char playHint[80];
    if (haveLoopRange) fmt(playHint, sizeof playHint, songPlaying ? "Playing - looping rows %d-%d." : "Play loops rows %d-%d, starting there.", loopLo + 1, loopHi + 1);
    else fmt(playHint, sizeof playHint, "%s", songPlaying ? "Playing the song - advances row to row by itself, loops at the end." : "Play starts the song from row 1 and advances through it on its own.");
    p.text(16, 432, playHint, F12, c.dim);
    const char* labels[8] = { "Insert", "Delete", "Pattern", "Repeats", "Label", "Mutes", "Transpose", "Fill" };
    p.buttons(labels, (uint8_t)(1 << (songFocus == 0 ? 2 : (songFocus == 1 ? 3 : (songFocus == 2 ? 4 : (songFocus == 3 ? 5 : (songFocus == 4 ? 6 : 7)))))));
}

//--------------------------------------------------------------------------------------------
// Export (design X1-X3): renders Song or the current Pattern to a real WAV file, captured live
// through Hal's existing mixRecStart/mixRecRead - the same tap the old Four-Track role's own
// export already used (FourTrackHal::mixRecStart, connected to the real output's own final
// mixer) - while the Instrument Sequencer actually plays the thing being exported. There's no
// offline render path, so this takes as long as the content itself does. Mix only this pass -
// see the comment on Screen::InstrumentExport in App.h for why stems aren't built yet.

// One loop of `slot`'s own longest-configured instrument, at that pattern's own tempo/scale. The
// current slot reads live instrument data (more authoritative than its own bank copy, which is
// only as fresh as the last save); any other slot peeks the bank directly, the same way
// songEnterFinalRepeat already peeks a different row's own bpm for design G2's tempo ramp.
uint32_t App::patternDurationMs(int slot) const
{
    if (slot == currentPatternSlot)
    {
        const int gov = currentGoverningSlot();
        if (gov < 0) return 0;
        const seq::Instrument& g = instrumentAt(gov);
        const int bpm = g.machine == seq::Machine::Drum ? g.drum.bpm : g.lane.bpm;
        const int scaleIdx = g.machine == seq::Machine::Drum ? g.drum.scaleIdx : g.lane.scaleIdx;
        return (uint32_t)instrumentSteps(g) * stepMsFor(bpm, scaleIdx);
    }
    const seq::BankPattern* bp = hal.patternBank(slot);
    if (bp == nullptr) return 0;
    int maxSteps = 0;
    for (int i = 0; i < seq::kInstruments; i++)
    {
        if (instrumentAt(i).empty()) continue; // a slot's own bank data has no machine identity - that lives on the live instrument, which is the same across every pattern
        const int steps = bp->track[i].bars >= 2 ? 32 : 16;
        if (steps > maxSteps) maxSteps = steps;
    }
    return maxSteps > 0 ? (uint32_t)maxSteps * stepMsFor(bp->bpm, bp->scaleIdx) : 0;
}

// Builds a standard 44-byte canonical PCM WAV header for `frames` of 16-bit stereo audio at the
// Hal's own sample rate - written byte by byte (not by overlaying strWavFileHeader, whose struct
// layout isn't guaranteed portable between this build and the ARM one) so every field lands at
// its documented offset regardless.
static void buildWavHeader(uint8_t* h, uint32_t frames, uint32_t rate)
{
    auto u32 = [&](int off, uint32_t v) { h[off] = (uint8_t)v; h[off + 1] = (uint8_t)(v >> 8); h[off + 2] = (uint8_t)(v >> 16); h[off + 3] = (uint8_t)(v >> 24); };
    auto u16 = [&](int off, uint16_t v) { h[off] = (uint8_t)v; h[off + 1] = (uint8_t)(v >> 8); };
    const uint32_t dataBytes = frames * 4u; // stereo, 16-bit
    h[0] = 'R'; h[1] = 'I'; h[2] = 'F'; h[3] = 'F';
    u32(4, 36 + dataBytes);
    h[8] = 'W'; h[9] = 'A'; h[10] = 'V'; h[11] = 'E';
    h[12] = 'f'; h[13] = 'm'; h[14] = 't'; h[15] = ' ';
    u32(16, 16);
    u16(20, 1); // PCM
    u16(22, 2); // stereo
    u32(24, rate);
    u32(28, rate * 4u); // byte rate
    u16(32, 4); // block align
    u16(34, 16); // bits per sample
    h[36] = 'd'; h[37] = 'a'; h[38] = 't'; h[39] = 'a';
    u32(40, dataBytes);
}

void App::exportStart()
{
    exportTotalMs = exportWhat == ExportWhat::Pattern ? patternDurationMs(currentPatternSlot) : 0;
    if (exportWhat == ExportWhat::Song) for (int i = 0; i < songRowCount; i++) exportTotalMs += patternDurationMs(songRows[i].pattern) * songRows[i].repeats;
    if (exportWhat == ExportWhat::Range && songLoopStart >= 0)
        for (int i = songLoopStart; i <= songLoopEnd; i++) exportTotalMs += patternDurationMs(songRows[i].pattern) * songRows[i].repeats;
    if (exportTotalMs == 0) { refresh(true); return; } // nothing configured to render - stay on X1 rather than produce an empty file

    // No leading slash: FourTrackHal::fileWrite's own fullPath() then resolves this under
    // FourTrack/ (ensureFolders() already creates FourTrack/Exports specifically for this,
    // alongside Projects/undo/Drums - this folder has been sitting there unused until now).
    // A leading slash would land it loose at the SD card's own root instead, and previewFile's
    // own path-splitting (strrchr on '/') doesn't handle a root-level file with no folder
    // component correctly - one more reason this needs the Exports subfolder, not root.
    const char* whatName = exportWhat == ExportWhat::Song ? "song" : (exportWhat == ExportWhat::Range ? "range" : "pattern");
    fmt(exportPath, sizeof exportPath, "Exports/Export_%s_%u.wav", whatName, (unsigned)hal.millis()); // %u, not %lu - this codebase's own fmt() (MiniFmt.h) has no 'l' length modifier at all
    const uint32_t totalFrames = (uint32_t)((uint64_t)exportTotalMs * hal.sampleRate() / 1000u) + (exportTails ? hal.sampleRate() * 2u : 0u); // the tail's own 2 extra seconds, already accounted for in the header if it's on
    uint8_t header[44];
    buildWavHeader(header, totalFrames, hal.sampleRate());
    hal.fileWrite(exportPath, header, sizeof header, false); // false: create/truncate, so every append below lands after this header and nothing else

    if (exportWhat == ExportWhat::Pattern) instrumentPlayAll(); // already restarts every configured instrument's own clock at step 0, which is what duration math above (one loop from the start) assumes
    else if (exportWhat == ExportWhat::Range) { songCueRow(songLoopStart); songPlaying = true; instrumentPlayAll(); }
    else { songCueRow(0); songPlaying = true; instrumentPlayAll(); }
    exportGoverningSlot = currentGoverningSlot();
    exportLastSeenStep = -1;
    exportSawLastRow = exportWhat == ExportWhat::Range ? songLoopStart == songLoopEnd : songRowCount <= 1; // a single-row range (or a 1-row song) is already its own last row
    exportFrames = 0;
    exportElapsedMs = 0;
    exportLastTickMs = hal.millis();
    exportTailsPending = false;
    exportTailMsLeft = 0;
    hal.mixRecStart();
    exportState = ExportState::Rendering;
    refresh(true);
}

void App::exportCancel()
{
    hal.mixRecStop();
    hal.fileRemove(exportPath);
    instrumentStopAll();
    exportState = ExportState::Idle;
    refresh(true);
}

void App::exportFinish()
{
    hal.mixRecStop();
    instrumentStopAll();
    exportState = ExportState::Done;
    refresh(true);
}

void App::exportTick()
{
    if (exportState != ExportState::Rendering) return;
    int16_t buf[256 * 2];
    int n;
    while ((n = hal.mixRecRead(buf, 256)) > 0)
    {
        hal.fileWrite(exportPath, buf, (uint32_t)n * 4u, true);
        exportFrames += (uint32_t)n;
    }
    const uint32_t now = hal.millis();
    const uint32_t dtMs = now - exportLastTickMs;
    exportLastTickMs = now;
    exportElapsedMs += dtMs;

    bool reachedEnd = false;
    if (exportWhat == ExportWhat::Pattern)
    {
        if (exportGoverningSlot >= 0)
        {
            const int step = instPlay[exportGoverningSlot].lastStep;
            if (exportLastSeenStep >= 0 && step < exportLastSeenStep) reachedEnd = true; // wrapped back to 0: one full loop done
            exportLastSeenStep = step;
        }
    }
    else if (exportWhat == ExportWhat::Range)
    {
        // Same shape as Song's own detector just below, but watching for a wrap back to the
        // range's own start (songLoopStart) rather than row 0 - Play already loops playback
        // within the range on its own (design G3), so this just needs to notice it happening once.
        if (songActiveRow == songLoopEnd) exportSawLastRow = true;
        if (exportSawLastRow && songActiveRow == songLoopStart && exportElapsedMs > 200) reachedEnd = true;
    }
    else
    {
        if (songActiveRow == songRowCount - 1) exportSawLastRow = true;
        if (exportSawLastRow && songActiveRow == 0 && exportElapsedMs > 200) reachedEnd = true; // the >200ms guard is so cueing row 0 at the very start of a 1-row song doesn't immediately look like "already wrapped"
    }

    if (reachedEnd && !exportTailsPending)
    {
        if (exportTails) { exportTailsPending = true; exportTailMsLeft = 2000; }
        else { exportFinish(); return; }
    }
    if (exportTailsPending)
    {
        exportTailMsLeft -= (int)dtMs;
        if (exportTailMsLeft <= 0) exportFinish();
    }
}

void App::instrumentExportKey(int k)
{
    if (exportState == ExportState::Rendering) { if (k == kB8) exportCancel(); return; } // nothing else is live while rendering - X2's only control
    if (exportState == ExportState::Done)
    {
        if (k == kB1) { exportHearing = !exportHearing; hal.previewFile(exportPath, exportHearing); refresh(true); return; }
        if (k == kB2) { exportState = ExportState::Idle; exportHearing = false; hal.previewFile(exportPath, false); refresh(true); return; } // "Again": back to X1 with the same settings
        if (k == kB8) { if (exportHearing) hal.previewFile(exportPath, false); exportHearing = false; exportState = ExportState::Idle; open(Screen::InstrumentHome); return; }
        return;
    }
    // X1: choosing what and how.
    if (k == kSampleRec && exportState == ExportState::Idle) { open(Screen::InstrumentHome); return; } // pressed again from X1 itself: leave, same shape as every other Instrument Sequencer screen
    if (k == kB1) // design X1: "Song, the selected rows, or the playing pattern" - cycles all three
    {
        exportWhat = exportWhat == ExportWhat::Pattern ? ExportWhat::Song : (exportWhat == ExportWhat::Song ? ExportWhat::Range : ExportWhat::Pattern);
        refresh(true);
        return;
    }
    if (k == kB5) { exportTails = !exportTails; refresh(true); return; }
    if (k == kB8) { exportStart(); return; }
}

void App::drawInstrumentExport(Pen& p) const
{
    const Palette& c = pal;
    p.text(16, 9, "Export", F17B, c.text);
    if (exportState == ExportState::Rendering)
    {
        const uint32_t total = exportTotalMs + (exportTails ? 2000u : 0u);
        const int pct = total > 0 ? (int)(exportElapsedMs * 100u / total) : 0;
        p.text(16, 60, exportTailsPending ? "Letting reverb and delay ring out..." : "Rendering...", F17B, c.text);
        p.round(16, 100, 400, 20, mixColor(c.bg, c.text, 16), 10);
        p.round(16, 100, 400 * (pct > 100 ? 100 : pct) / 100, 20, c.rec, 10);
        char pctLine[8]; fmt(pctLine, sizeof pctLine, "%d%%", pct > 100 ? 100 : pct);
        p.text(16, 130, pctLine, F14B, c.dim);
        p.text(16, 418, "B8 cancels and deletes the half-written file.", F12, c.dim);
        const char* labels[8] = { "", "", "", "", "", "", "", "Cancel" };
        p.buttons(labels);
        return;
    }
    if (exportState == ExportState::Done)
    {
        p.text(16, 60, "Done", F17B, c.text);
        char line[64]; fmt(line, sizeof line, "FourTrack/%s, %u KB", exportPath, (unsigned)(hal.fileSize(exportPath) / 1024u)); // design X3's "the files with their sizes and the folder they are in" - exportPath itself is already relative to FourTrack/ (see exportStart's own comment on why)
        p.text(16, 92, line, F14B, c.text);
        p.text(16, 418, exportHearing ? "Playing back - B1 to stop." : "B1 hears it back. B2 renders again. B8 leaves.", F12, c.dim);
        const char* labels[8] = { exportHearing ? "Stop" : "Hear mix", "Again", "", "", "", "", "", "Home" };
        p.buttons(labels, (uint8_t)(1 | 2));
        return;
    }
    char whatLine[48]; fmt(whatLine, sizeof whatLine, "What: %s", exportWhat == ExportWhat::Song ? "the song" : (exportWhat == ExportWhat::Range ? "the selected rows" : "the current pattern"));
    p.text(16, 60, whatLine, F17B, c.text);
    char tailsLine[32]; fmt(tailsLine, sizeof tailsLine, "Tails: %s", exportTails ? "on" : "off");
    p.text(16, 90, tailsLine, F14B, c.dim);
    if (exportWhat == ExportWhat::Song && songRowCount == 0) p.text(16, 396, "The song is empty - nothing to render.", F14B, c.warn);
    else if (exportWhat == ExportWhat::Pattern && currentGoverningSlot() < 0) p.text(16, 396, "No instrument is configured - nothing to render.", F14B, c.warn);
    else if (exportWhat == ExportWhat::Range && songLoopStart < 0) p.text(16, 396, "No rows are selected - hold Shift on Song to select a range first.", F14B, c.warn);
    else p.text(16, 396, "B8 renders the mix to a WAV file on the SD card.", F14B, c.text);
    p.text(16, 418, "B1: Song, Range or Pattern. B5: Tails (let reverb/delay ring out). Stems aren't built yet.", F12, c.dim);
    const char* labels[8] = { "What", "", "", "", "Tails", "", "", "Render" };
    p.buttons(labels);
}

//--------------------------------------------------------------------------------------------
// Perform: a Glitch-style live performance layer for the Instrument Sequencer - hold B1 to B4 to
// glitch the mix while it plays, see PerformFx.h and Synth::renderPerformFx for how that actually
// reaches the audio (a lock-free pointer Hal owns, exactly like the old Glitch screen's own
// hal.bank().cfg[t].held[] already works between App::key()/keyUp() and TrackBank::render()).

void App::instrumentPerformKey(int k)
{
    // Play/Stop are global transport, reachable from every Instrument Sequencer screen - see the
    // same note on instrumentHomeKey about why Play is a real toggle and kStop a harmless synonym.
    if (k == kPlay) { if (instAllPlaying) instrumentStopAll(); else instrumentPlayAll(); refresh(true); return; }
    if (k == kStop) { instrumentStopAll(); refresh(true); return; }
    if (k == kPerformance || k == kB8) { open(Screen::InstrumentHome); return; } // pressed again from Perform itself, or B8: leave, same shape as every other Instrument Sequencer screen
    PerformFxState* fx = hal.performFx();
    if (fx == nullptr) return;
    if (k >= kB1 && k <= kB4)
    {
        const int i = k - kB1;
        performFocus = i; // so the jog shapes whichever key was last pressed, held or not
        fx->held[i] = true;
        refresh(true);
    }
}

void App::instrumentPerformJog(int delta)
{
    PerformFxState* fx = hal.performFx();
    if (fx == nullptr) return;
    const int step = shift ? 1 : 10;
    int v = (int)fx->amount[performFocus] + (delta > 0 ? step : -step);
    fx->amount[performFocus] = (uint8_t)(v < 0 ? 0 : (v > 100 ? 100 : v));
    refresh(true);
}

void App::drawInstrumentPerform(Pen& p) const
{
    const Palette& c = pal;
    p.text(16, 9, "Perform", F17B, c.text);
    p.text(16, 42, "Hold a key to glitch the mix while it plays. The jog shapes whichever you last pressed.", F12, c.dim);
    static const char* const kNames[PerformFxState::kCount] = { "Filter", "Crush", "Drive", "Volume" };
    const PerformFxState* fx = hal.performFx();
    const char* labels[8] = { kNames[0], kNames[1], kNames[2], kNames[3], "", "", "", "Home" };
    uint8_t lit = (uint8_t)(1 << 7);
    for (int i = 0; i < PerformFxState::kCount; i++)
    {
        char line[24]; fmt(line, sizeof line, "%s: %d%%", kNames[i], fx != nullptr ? fx->amount[i] : 0);
        const bool focused = i == performFocus;
        const bool held = fx != nullptr && fx->held[i];
        p.text(16, 90 + i * 28, line, focused ? F17B : F14B, held ? c.rec : (focused ? c.text : c.dim));
        if (focused) lit = (uint8_t)(lit | (1 << i));
    }
    p.text(16, 418, "Play/Stop play every instrument together.", F12, c.dim);
    p.buttons(labels, lit);
}

//--------------------------------------------------------------------------------------------
// Mixer (design M1): level, pan and the reverb/delay sends are all real - see applyLevel above,
// Synth::render's own panL/panR and sendRev/sendDel, and FourTrackHal::connectRecorder's own
// comment on why this is a second, independent SendFx unit rather than the old Four-Track role's.

void App::instrumentMixKey(int k)
{
    if (k == kMaster) { back(); return; } // pressed again, from the mixer itself: leave to Main
    // Play/Stop are global transport, reachable from every Instrument Sequencer screen - see the
    // same note on instrumentHomeKey about why Play is a real toggle and kStop a harmless synonym.
    if (k == kPlay) { if (instAllPlaying) instrumentStopAll(); else instrumentPlayAll(); refresh(true); return; }
    if (k == kStop) { instrumentStopAll(); refresh(true); return; }
    // Level, Pan, Reverb send, Delay send - same wrap-around cycle every other screen's own
    // Left/Right page-switch already uses (e.g. instrumentSeqKey's seqPage).
    if (k == kLeft) { mixField = (mixField + 3) % 4; refresh(true); return; }
    if (k == kRight) { mixField = (mixField + 1) % 4; refresh(true); return; }
    if (shift)
    {
        for (int i = 0; i < seq::kInstruments; i++)
            if (k == kB1 + i) { instrumentToggleMute(i); return; }
    }
    if (k == kCopy) { soloArmed = !soloArmed; refresh(true); return; } // see instrumentHomeKey's comment
    if (soloArmed)
    {
        soloArmed = false;
        for (int i = 0; i < seq::kInstruments; i++)
            if (k == kB1 + i) { instrumentToggleSolo(i); return; }
        refresh(true);
        return;
    }
    for (int i = 0; i < seq::kInstruments; i++)
        if (k == kB1 + i) { mixFocus = i; refresh(true); return; }
}

// Shift + a key (design H2) queues the opposite of the instrument's current state for the start of
// the next bar, rather than flipping it immediately - so *new* steps don't start or stop mid-bar.
// A note already ringing is a separate concern and isn't held hostage to that wait: muting always
// cuts it right away, the same immediate behaviour this already had before queuing existed. Pressing
// the gesture again while the same change is already queued ("Shift + key twice") applies the actual
// mute/unmute state right now too, instead of waiting. Not playing at all: nothing is going to reach
// a bar boundary, so it applies immediately either way - there's no live performance to protect.
// Copy + a key (no design-documented gesture for Solo - see the field comment on
// seq::Instrument::solo for why this one was picked). Immediate: recomputes who's silenced by
// solo right after the toggle and cuts anything now-silent immediately, the same asymmetry Mute
// already has (muting cuts right away; nothing newly audible needs a cut, it just plays normally
// from here).
void App::instrumentToggleSolo(int slot)
{
    seq::Instrument* ins = instrumentSlot(slot);
    if (ins == nullptr) return;
    ins->solo = !ins->solo;
    bool anySolo = false;
    for (int i = 0; i < seq::kInstruments; i++) if (instrumentAt(i).solo) { anySolo = true; break; }
    for (int i = 0; i < seq::kInstruments; i++)
    {
        const seq::Instrument& q = instrumentAt(i);
        if (!q.muted && anySolo && !q.solo) instrumentReleaseOne(i);
    }
    refresh(true);
}

void App::instrumentToggleMute(int slot)
{
    seq::Instrument* ins = instrumentSlot(slot);
    if (ins == nullptr) return;
    InstPlayState& st = instPlay[slot];
    const int8_t want = ins->muted ? 0 : 1;
    if (want == 1) instrumentReleaseOne(slot); // cut anything ringing immediately, queued or not
    if (!instAllPlaying || st.muteQueuedTo == want)
    {
        ins->muted = (bool)want;
        st.muteQueuedTo = -1;
    }
    else
    {
        st.muteQueuedTo = want;
    }
    refresh(true);
}

void App::instrumentMixJog(int delta)
{
    seq::Instrument* ins = instrumentSlot(mixFocus);
    if (ins == nullptr) return;
    if (mixField == 1)
    {
        // Same step sizes as Drum kit's own Sound-page Pan (instrumentSeqJog) - 5 per click, 1
        // with Shift held, clamped to the same -100 to +100 range.
        const int step = shift ? 1 : 5;
        int pan = ins->pan + (delta > 0 ? step : -step);
        ins->pan = (int8_t)(pan < -100 ? -100 : (pan > 100 ? 100 : pan));
        refresh(true);
        return;
    }
    if (mixField == 2 || mixField == 3)
    {
        // The sends are 0 to 100, not -100 to +100 - same step sizes as Pan, just clamped at 0
        // on the low end instead of being able to go negative.
        const int step = shift ? 1 : 5;
        uint8_t& send = mixField == 2 ? ins->sendReverb : ins->sendDelay;
        int v = (int)send + (delta > 0 ? step : -step);
        send = (uint8_t)(v < 0 ? 0 : (v > 100 ? 100 : v));
        refresh(true);
        return;
    }
    // design M1's "Jog: Level. Shift + jog: 0.1 dB" - same coarse/fine shape and step sizes as the
    // old Mixer's own TrackCfg::levelDb10 (Pages.cpp's mxField == 0 jog), just a narrower range.
    const int step = shift ? 1 : 5;
    int db10 = ins->levelDb10 + (delta > 0 ? step : -step);
    ins->levelDb10 = (int16_t)(db10 < -240 ? -240 : (db10 > 0 ? 0 : db10));
    refresh(true);
}

void App::drawInstrumentMix(Pen& p) const
{
    const Palette& c = pal;
    p.text(16, 9, "Mix", F17B, c.text);
    for (int i = 0; i < seq::kInstruments; i++)
    {
        const seq::Instrument& ins = instrumentAt(i);
        const int x = i * 100 + 4;
        char n[8]; fmt(n, sizeof n, "%d", i + 1);
        if (ins.empty())
        {
            p.round(x, 44, 92, 342, mixColor(c.bg, c.text, 4), 16);
            p.dot(x + 22, 66, 12, mixColor(c.bg, c.text, 20));
            p.textMid(x + 10, 24, 57, n, F14B, c.text);
            p.text(x + 40, 57, "Empty", F14B, c.dim);
            continue;
        }
        const uint32_t m = c.ih[i], d = c.ihD[i], l = c.ihL[i];
        p.round(x, 44, 92, 342, ins.muted ? c.panel : l, 16);
        if (i == mixFocus) p.ring(x, 44, 92, 342, c.text);
        p.dot(x + 22, 66, 12, ins.muted ? mixColor(c.bg, c.text, 30) : d);
        p.textMid(x + 10, 24, 57, n, F14B, ins.muted ? c.text : c.bg);
        p.text(x + 40, 57, ins.name, F14B, ins.muted ? c.dim : c.text);

        const bool levelFocused = i == mixFocus && mixField == 0, panFocused = i == mixFocus && mixField == 1;
        const bool revFocused = i == mixFocus && mixField == 2, dlyFocused = i == mixFocus && mixField == 3;
        const int fh = 168, fill = fh * (240 + ins.levelDb10) / 240;
        p.round(x + 14, 92, 14, fh, mixColor(c.bg, c.text, levelFocused ? 20 : 12), 7);
        p.round(x + 14, 92 + fh - fill, 14, fill, d, 7);
        char db[12]; // design M1's "Shift + jog: 0.1 dB" - the same tenths display as the old Mixer's own dbText10
        { const int a = ins.levelDb10 < 0 ? -ins.levelDb10 : ins.levelDb10; fmt(db, sizeof db, "%s%d.%d", ins.levelDb10 < 0 ? "-" : "", a / 10, a % 10); }
        p.text(x + 44, 92, db, F17B, c.text);
        p.text(x + 44, 112, "dB", F12, c.dim);

        // Pan - real: splits a melodic voice's output across left/right at the synth itself
        // (Synth::render), or stacks on Drum kit's own per-voice Sound-page pan. Rev/Dly - real:
        // each instrument's own send amount into the shared SendFx unit (FourTrackHal's own
        // comment on instSeqFx explains why it's independent of the old Four-Track role's).
        p.round(x + 10, 278, 72, 6, mixColor(c.bg, c.text, panFocused ? 28 : 20), 3);
        p.rect(x + 45, 273, 2, 16, c.dim);
        const int panDotX = x + 10 + 3 + ((int)ins.pan + 100) * 66 / 200; // the track's own 72px width, inset 3px either side so the dot never clips its rounded ends
        p.dot(panDotX, 281, 6, d);
        char panLabel[12];
        if (ins.pan == 0) fmt(panLabel, sizeof panLabel, "centre");
        else fmt(panLabel, sizeof panLabel, ins.pan < 0 ? "L%d" : "R%d", ins.pan < 0 ? -ins.pan : ins.pan);
        p.text(x + 10, 290, panLabel, F12, c.dim);
        p.text(x + 10, 310, "Rev", F12, revFocused ? c.text : c.dim);
        p.round(x + 38, 316, 44, 5, mixColor(c.bg, c.text, revFocused ? 28 : 20), 2);
        p.round(x + 38, 316, 44 * ins.sendReverb / 100, 5, d, 2);
        p.text(x + 10, 328, "Dly", F12, dlyFocused ? c.text : c.dim);
        p.round(x + 38, 334, 44, 5, mixColor(c.bg, c.text, dlyFocused ? 28 : 20), 2);
        p.round(x + 38, 334, 44 * ins.sendDelay / 100, 5, d, 2);

        p.round(x + 10, 356, 34, 22, ins.muted ? c.text : mixColor(c.bg, c.text, 8), 11);
        p.textMid(x + 10, 34, 358, "M", F14B, ins.muted ? c.bg : c.text);
        p.round(x + 48, 356, 34, 22, ins.solo ? c.text : mixColor(c.bg, c.text, 8), 11);
        p.textMid(x + 48, 34, 358, "S", F14B, ins.solo ? c.bg : c.text);
    }
    if (soloArmed) p.text(16, 396, "Solo armed - press a key to solo that instrument, or Copy again to cancel.", F14B, c.text);
    else
    {
        const char* fieldName[4] = { "level", "pan", "reverb send", "delay send" };
        char hint1[96]; fmt(hint1, sizeof hint1, "Instrument %d is in focus. Turn the jog for its %s.", mixFocus + 1, fieldName[mixField]);
        p.text(16, 396, hint1, F14B, c.text);
    }
    p.text(16, 418, "B1 to B8 focus; Left/Right cycle Level/Pan/Rev/Dly; Shift + key mutes, Copy then key solos.", F12, c.dim);
    const char* labels[8];
    for (int i = 0; i < seq::kInstruments; i++) labels[i] = instrumentAt(i).empty() ? "Empty" : instrumentAt(i).name;
    p.buttons(labels, (uint8_t)(1 << mixFocus));
}

//--------------------------------------------------------------------------------------------
// The physical pads' own backlight - real feedback on the hardware itself, not just the screen.
// Same throttle (40ms) and lightSent[]/hal.padLight() mechanism the old Drums role's own
// seqLights() already uses; serviceLights() redirects here for every Instrument-world screen.

void App::instrumentLights()
{
    const uint32_t now = hal.millis();
    if (lightsOn && now - lightTimer < 40) return;
    lightTimer = now;
    lightsOn = true;
    if (current == Screen::InstrumentSeq)
    {
        const seq::Instrument& ins = instrumentAt(instSelected);
        const bool hasSteps = ins.machine == seq::Machine::Drum || ins.machine == seq::Machine::Chord || ins.machine == seq::Machine::Mono;
        const int playStep = instAllPlaying ? instPlay[instSelected].lastStep : -1;
        const int rLo = rangeStart >= 0 ? (rangeStart < rangeEnd ? rangeStart : rangeEnd) : -1;
        const int rHi = rangeStart >= 0 ? (rangeStart < rangeEnd ? rangeEnd : rangeStart) : -1;
        for (int pad = 0; pad < 48; pad++)
        {
            const int step = seq::padToStep(pad);
            int lv = 0;
            if (hasSteps && step >= 0)
            {
                const seq::Step& s = ins.machine == seq::Machine::Drum ? ins.drum.part[seq::Main].steps[seqVoiceSel][step] : ins.lane.part[seq::Main].steps[step];
                // Off, a dim glow (Ghost), a clear glow (Hit) or full (Accent) - set steps light up,
                // the whole reason this exists; a rest stays dark rather than a uniform half-light.
                switch (s.strength())
                {
                    case seq::Rest: lv = 2; break;
                    case seq::Ghost: lv = 10; break;
                    case seq::HitStep: lv = 20; break;
                    case seq::Accent: lv = 31; break;
                }
                if (rLo >= 0 && step >= rLo && step <= rHi && lv < 24) lv = 24; // a selected range reads clearly even over a rest
                if (step == heldStep || step == playStep) lv = 31;
            }
            if (lightSent[pad] != (uint8_t)lv) { lightSent[pad] = (uint8_t)lv; hal.padLight(pad, lv); }
        }
        return;
    }
    if (current == Screen::PatternBank)
    {
        for (int pad = 0; pad < 48; pad++)
        {
            const int slot = seq::padToStep(pad); // the left hand's 32 pads map onto the 32 slots directly
            int lv = 0;
            if (slot >= 0 && slot < seq::kPatternSlots)
            {
                const seq::BankPattern* bp = hal.patternBank(slot);
                lv = slot == currentPatternSlot ? 31 : ((bp != nullptr && bp->used) ? 14 : 3);
            }
            if (lightSent[pad] != (uint8_t)lv) { lightSent[pad] = (uint8_t)lv; hal.padLight(pad, lv); }
        }
        return;
    }
    if (current == Screen::Song)
    {
        for (int pad = 0; pad < 48; pad++)
        {
            int lv = 0;
            const int padRow = seq::padToStep(pad); // left hand: whichever 32-row block songWindowStart currently shows (design G4)
            if (padRow >= 0)
            {
                const int row = padRow + songWindowStart;
                lv = row == songCursor ? 31 : (row < songRowCount ? 14 : 3);
            }
            else if (seq::padIsRightHand(pad))
            {
                const int patIdx = seq::rightHandRow(pad) * 4 + seq::rightHandCol(pad); // all 16 right-hand pads: patterns A01-A16
                const bool isCursorsPattern = songCursor >= 0 && songCursor < songRowCount && songRows[songCursor].pattern == patIdx;
                const seq::BankPattern* bp = hal.patternBank(patIdx);
                lv = isCursorsPattern ? 31 : ((bp != nullptr && bp->used) ? 14 : 3);
            }
            if (lightSent[pad] != (uint8_t)lv) { lightSent[pad] = (uint8_t)lv; hal.padLight(pad, lv); }
        }
        return;
    }
    // Home, the machine picker, the Mixer, Perform: B1 to B8 are hardware keys on these screens,
    // not pads - nothing real for the pads themselves to show.
    for (int pad = 0; pad < 48; pad++) if (lightSent[pad] != 0) { lightSent[pad] = 0; hal.padLight(pad, 0); }
}

// Design H3: drawn over whatever screen is already showing while Instr is held, so B1-B8's
// temporary meaning (jump to that instrument) is visible instead of silent. A thin strip, not a
// full popup - the screen underneath stays exactly as it was, same as Home's own mute chip (H2)
// staying light-touch over H1 rather than replacing it.
void App::drawInstrHeldOverlay(Pen& p) const
{
    const Palette& c = pal;
    p.rect(0, 0, 800, 34, c.panel);
    p.rect(0, 33, 800, 1, c.dim);
    p.text(10, 9, "Instr held - B1 to B8 jumps, Shift + key mutes", F12, c.dim);
    const int w = 94;
    for (int i = 0; i < seq::kInstruments; i++)
    {
        const seq::Instrument& ins = instrumentAt(i);
        const int x = 800 - (seq::kInstruments - i) * w;
        char label[20];
        fmt(label, sizeof label, "%d %s", i + 1, ins.empty() ? "-" : ins.name);
        p.textMid(x, w - 4, 11, label, F12, i == instSelected ? c.text : c.ih[i]);
    }
}
} // namespace ft
