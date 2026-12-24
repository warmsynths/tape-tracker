#ifndef FT_SEQ_TYPES_H_
#define FT_SEQ_TYPES_H_

#include <stdint.h>

// The drum sequencer's data: what a pattern is, without any sound or screen in it (design 7.1 to 7.9).
namespace ft
{
namespace seq
{
constexpr int kVoices = 16;    // the drum kit's voices, numbered as DrumKit numbers them
constexpr int kMaxSteps = 64;  // four bars of sixteenths
constexpr int kParts = 4;
constexpr int kLocks = 48;     // per-step locks one pattern can carry
constexpr int kUserSlots = 8;  // the slots A to H of the Patterns page
constexpr int kPreviewSlot = 8; // the library plays a beat here while you browse
constexpr int kUndoSlot = 9;   // the pattern as it was before the last change
constexpr int kSlots = 10;     // patterns kept in memory

enum DrumVoice : uint8_t { Shaker, Tamb, OpenAlt, Open, Conga, Rim, HatAlt, Hat, Clap, Bell, SnareAlt, Snare, Tom1, Tom2, KickAlt, Kick };
// The order the screens and the pads list the voices in (the design's): Kick, Kick alt, Snare, Snare alt, ...
constexpr uint8_t kUiOrder[kVoices] = { Kick, KickAlt, Snare, SnareAlt, Hat, HatAlt, Open, OpenAlt, Clap, Rim, Tom1, Tom2, Conga, Bell, Shaker, Tamb };

enum PartId : uint8_t { Intro, Main, Var, Fill };
enum Strength : uint8_t { Rest, Ghost, HitStep, Accent };

// What each step condition means (Elektron style); `pass` counts how many times the part has gone round
enum Cond : uint8_t { Always, Half1, Half2, Quarter1, Quarter2, Quarter3, Quarter4, OnFill, NotFill, First, NotFirst, kConds };
constexpr int kChanceCount = 5; // 0 always, then 75, 50, 25 and 12 percent
constexpr int kLenCount = 5;    // full, 3/4, 1/2, 1/4, choke

// One step of one voice, four bytes
struct Step
{
    uint8_t flags = 0;  // bits 0-1 strength, 2-3 ratchet (0 off, 1 x2, 2 x3, 3 x4), bit 4 ramp up, bits 5-7 length
    uint8_t cond = 0;   // bits 0-2 chance, bits 3-6 condition, bit 7 has a lock
    int8_t micro = 0;   // timing, percent of a step, -50 to +50
    uint8_t lock = 0;   // which lock, when bit 7 of cond is set

    Strength strength() const { return (Strength)(flags & 3); }
    void setStrength(Strength s) { flags = (uint8_t)((flags & ~3) | s); }
    int ratchet() const { return ((flags >> 2) & 3) == 0 ? 1 : ((flags >> 2) & 3) + 1; } // hits in the step: 1 to 4
    void setRatchet(int n) { flags = (uint8_t)((flags & ~0x0C) | ((n < 2 ? 0 : (n > 4 ? 3 : n - 1)) << 2)); }
    bool ramp() const { return (flags & 0x10) != 0; }
    void setRamp(bool r) { flags = (uint8_t)(r ? (flags | 0x10) : (flags & ~0x10)); }
    int length() const { return flags >> 5; }
    void setLength(int l) { flags = (uint8_t)((flags & 0x1F) | ((l < 0 ? 0 : (l > 4 ? 4 : l)) << 5)); }
    int chance() const { return cond & 7; }
    void setChance(int c) { cond = (uint8_t)((cond & ~7) | (c < 0 ? 0 : (c > 4 ? 4 : c))); }
    Cond condition() const { return (Cond)((cond >> 3) & 15); }
    void setCondition(Cond c) { cond = (uint8_t)((cond & ~0x78) | (c << 3)); }
    bool hasLock() const { return (cond & 0x80) != 0; }
    bool plain() const { return (flags & ~3) == 0 && (cond & 0x7F) == 0 && micro == 0 && !hasLock(); } // nothing but on/off and strength
};

// Per-step sound changes; only the parts named in `set` apply
struct Lock
{
    enum : uint8_t { kTune = 1, kDecay = 2, kTone = 4, kLevel = 8, kPan = 16 };
    int8_t tune = 0;   // semitones
    int8_t decay = 0;  // percent of the voice's own, -100 to +100
    int8_t tone = 0;
    int8_t level = 0;  // percent, -100 to +100
    int8_t pan = 0;    // -100 to +100
    uint8_t set = 0;
};

// Per-step filter changes, Mono synth's Filter page (design A4) - its own lock shape, not Lock
// above: a lane-based instrument's Filter page has nothing to do with Tune/Decay/Tone/Level/Pan.
// Only Cutoff and Resonance are real so far (the two the synth engine actually has a per-voice
// override for, Synth::noteOn's own cutoff/resonance parameters) - Type, Env amt, Attack, Decay,
// Key trk and Drive are real fields on the design's own Filter page but still only ever read from
// the one shared SynthPatch, so there's nothing per-instrument yet for a lock to override.
struct FilterLock
{
    enum : uint8_t { kCutoff = 1, kResonance = 2 };
    int8_t cutoff = 0;    // percent of the instrument's own Filter page value, -100 to +100
    int8_t resonance = 0; // percent, -100 to +100
    uint8_t set = 0;
};

// One voice's own settings in a pattern (design 7.3 and 7.5)
struct VoiceCfg
{
    uint8_t length = 0;    // steps before it starts again; 0: as long as the part (a shorter one is a polymeter)
    uint8_t speed = 1;     // 0 half, 1 normal, 2 double
    uint8_t swing = 0;     // 0: the pattern's swing, else percent (50 to 75)
    uint8_t kit = 255;     // 255: the pattern's kit
    uint8_t muted = 0;
    uint8_t level = 100;   // percent
    int8_t pan = 0;
    int8_t tune = 0;       // semitones
    int8_t decay = 0;      // percent of the kit's
    int8_t tone = 0;
    int8_t push = 0;       // humanise: how many milliseconds ahead (negative) or behind it sits
    uint8_t loose = 6;     // humanise: how many milliseconds it wanders
};

struct PartData
{
    uint8_t bars = 0;      // 0: this part is not used; else 1, 2 or 4
    Step steps[kVoices][kMaxSteps];
};

struct Pattern
{
    char name[24] = {};
    uint16_t bpm = 120;    // the tempo the beat was written at
    uint8_t swing = 50;    // percent, 50 straight, 66 triplet
    uint8_t scaleIdx = 1;  // design N2's "Scale": step size - index into kScaleMul/kScaleName (InstrumentPages.cpp), 1 is 1/16, the long-standing default
    uint8_t human = 30;    // 0 to 100
    uint8_t fillEvery = 0; // bars; 0 off
    uint8_t varEvery = 0;
    uint8_t velSpread = 12; // humanise: how far a velocity wanders at Human 100, percent
    uint8_t kit = 0;
    uint8_t beat = 255;    // the library beat it came from, 255 when written by hand
    uint8_t lockCount = 0;
    VoiceCfg voice[kVoices];
    Lock locks[kLocks];
    PartData part[kParts];

    void clear();
    int steps(PartId p) const { return part[p].bars * 16; }
};
} // namespace seq
} // namespace ft

#endif /* FT_SEQ_TYPES_H_ */
