#ifndef FT_SEQ_INSTRUMENT_H_
#define FT_SEQ_INSTRUMENT_H_

#include "SeqTypes.h"

// The Instrument Sequencer's project model: a project is 8 instrument slots ("machines"), each
// with its own step sequence, played live - nothing is ever recorded as audio. Pure data, no
// sound or screen in it, mirroring how SeqTypes.h holds the drum sequencer's data.
//
// A Drum kit instrument reuses the existing drum `Pattern` (SeqTypes.h) verbatim: a 16-voice grid,
// unchanged. Chord synth, Mono synth and Sampler are single-lane instruments instead - one step
// lane, where each step also carries a small payload (which chord, which scale degree, which
// sample slice): `LanePattern` below, reusing `Step`'s existing strength/ratchet/condition/micro/
// lock bit-packing and adding just the payload a drum step didn't need (its "voice" was implicit
// in which of the 16 lanes it sat in; a single lane has nowhere to encode that, so it needs a
// field for it).
namespace ft
{
namespace seq
{
enum class Machine : uint8_t { Empty, Drum, Chord, Mono, Sampler };
constexpr int kInstruments = 8;

// A single-lane step's payload, on top of its Step (strength/ratchet/condition/micro/lock, reused
// as-is). What `value` and `octave` mean depends on the owning Instrument's machine:
//   Chord:   value is an index into the Instrument's own chord table (0 to chordCount - 1).
//   Mono:    value is a scale degree (0 to 7); octave is the octave row shift from the base.
//   Sampler: value is a slice index (0 to sliceCount - 1); octave unused.
// A Drum machine never uses this - its payload is which of kVoices fired, already the array index.
// `shape` is Chord synth only (design A2b): which of the 9 chord shapes this step plays - see
// kShapeName/kChordShapes in InstrumentPages.cpp. Defaults to Seven, matching the sound every step
// already had before this field existed (buildDiatonicChords' own sevenths).
struct StepNote
{
    uint8_t value = 0;
    int8_t octave = 0;
    uint8_t shape = 4;
};

struct LanePart
{
    uint8_t bars = 0;               // 0: unused; else 1, 2 or 4 - matches PartData::bars
    Step steps[kMaxSteps];
    StepNote note[kMaxSteps];
};

// Mono synth's own Filter page (design A4) - meaningful only for Machine::Mono; Chord/Sampler
// instruments carry it but never read it. 0-100, not 0-1 like SynthPatch's own fields: these are
// the UI's own units, converted at trigger time (instrumentAdvanceOne) the same way Drum kit's
// VoiceCfg percentages already are.
struct LaneFilterCfg
{
    uint8_t cutoff = 50;
    uint8_t resonance = 20;
};

// The single-lane analogue of `Pattern`, for Chord synth, Mono synth and Sampler instruments.
struct LanePattern
{
    char name[24] = {};
    uint16_t bpm = 120;
    uint8_t swing = 50;
    uint8_t scaleIdx = 1; // design N2's "Scale": step size - see seq::Pattern::scaleIdx's own comment
    int8_t transpose = 0; // design N2's "Transpose" (B6) - semitones added at trigger time, this
                           // pattern's own value (BankPattern.transpose), not per-step. Drum kit has
                           // no equivalent field - transposing a drum voice isn't a meaningful idea
                           // the way it is for a chord or note, so this only exists on LanePattern.
    LaneFilterCfg filter; // Mono synth's own Filter page (design A4) - see its own comment above
    uint8_t human = 30;
    uint8_t fillEvery = 0, varEvery = 0;
    uint8_t lockCount = 0;
    FilterLock locks[kLocks]; // was unused `Lock locks[kLocks]` - Drum's own 5-field shape never
                               // fit a lane instrument; nothing referenced it until Filter did
    LanePart part[kParts];

    void clear() { *this = LanePattern(); }
    int steps(PartId p) const { return part[p].bars * 16; }
};

// A chord as Chord synth stores it: up to 5 tones (semitone offsets from the key's root), and the
// job it plays in the key (drawn as 3 shades of the instrument's colour in the design). Signed,
// not unsigned: a Drop2 voicing (InstrumentPages.cpp's applyVoicing) moves a note below the root,
// a genuinely negative offset. 5, not 4: a step's own Shape (above) can ask for a 9th on top of a
// seventh (InstrumentPages.cpp's buildShapedChord), one more note than this table's own default
// (Seven) ever needed.
enum class ChordJob : uint8_t { Home, Away, Tension };
struct ChordDef
{
    int8_t tones[5] = { 0, 0, 0, 0, 0 };
    uint8_t count = 0;
    ChordJob job = ChordJob::Home;
};
constexpr int kChordSlots = 8; // the 7 diatonic chords of a key plus one borrowed/extra

struct Instrument
{
    Machine machine = Machine::Empty;
    char name[16] = {};
    uint8_t hue = 0; // which of the 8 instrument colours (HK in the design source)
    int16_t levelDb10 = 0; // the Mixer's fader (design M1), in tenths of a dB, -240 to 0 - applied to every note/hit as it triggers. Tenths, not whole dB, so the design's "Jog: Level. Shift + jog: 0.1 dB" has real fine precision to give, the same shape as the old Mixer's own TrackCfg::levelDb10.
    // The Mixer's pan (design M1), -100 left to +100 right. Drum kit already has its own per-voice
    // pan (the Sound page's VoiceCfg::pan) - this stacks additively on top of that, the same
    // relationship Transpose/Mutes already have between a pattern/instrument's own value and a
    // song row's. Chord and Mono synth have no voice-level pan of their own, so for them this is
    // simply the instrument's whole pan.
    int8_t pan = 0;
    // The Mixer's own Reverb/Delay sends (design M1), 0 to 100 - how much of this instrument's
    // sound feeds the shared SendFx unit, on top of (not instead of) the dry signal.
    uint8_t sendReverb = 0, sendDelay = 0;
    bool muted = false; // Shift + a key mutes an instrument (design H1/H2, M1); silences it outright
    // Solo is drawn on Home and the Mixer (an "S" button beside Mute's "M") but the design source
    // never documents a gesture for it, unlike every other control - Copy + a key is the pick here
    // (free on both screens, unlike Shift which Mute already owns). Immediate, not queued to the
    // next bar like Mute (H2's queuing is specified for Mute specifically; nothing calls for it
    // here, and a soloed instrument changing who else is heard is less disruptive mid-bar than a
    // note starting or stopping would be).
    bool solo = false;

    // Drum kit: the existing 16-voice drum pattern, unchanged.
    Pattern drum;

    // Chord synth / Mono synth / Sampler: one lane.
    LanePattern lane;

    // Chord synth and Mono synth share Key and Scale (design A9/A10's Harmony page) - Mono synth's
    // own monoNoteFor reads them too, borrowing Key instead when it Follows a Chord synth.
    uint8_t key = 0;   // 0-11, semitone of the key's root
    uint8_t scale = 0; // 0 major, 1 minor, ... (meaning owned by the chord-theory code, not here)
    ChordDef chords[kChordSlots];
    uint8_t chordCount = 0;
    uint8_t voicing = 0; // Chord synth only - 0 Close, 1 Open, 2 Drop2; see ft::Voicing/Chords::voicingName

    // Mono synth only.
    int8_t follows = -1; // index (0 to kInstruments-1) of a Chord synth instrument to follow, or -1

    // Sampler only.
    uint8_t sampleSlot = 255; // which loaded sample (255: none)
    uint8_t sliceCount = 8;   // 4, 8, 16 or 32

    bool empty() const { return machine == Machine::Empty; }

    static const char* machineName(Machine m)
    {
        switch (m)
        {
            case Machine::Drum: return "Drums";
            case Machine::Chord: return "Chords";
            case Machine::Mono: return "Mono";
            case Machine::Sampler: return "Sampler";
            default: return "";
        }
    }

    // Resets the slot to a freshly-chosen machine with sane defaults, clearing whatever the slot
    // held before (a slot only ever holds one machine's worth of pattern data at a time, but both
    // `drum` and `lane` are real members, not a union, so switching machines leaves the other one
    // as it was - callers only ever read the one `machine` names).
    void setMachine(Machine m)
    {
        machine = m;
        drum.clear();
        lane.clear();
        key = 0; scale = 0; chordCount = 0; voicing = 0;
        for (auto& c : chords) c = ChordDef();
        follows = -1;
        sampleSlot = 255; sliceCount = 8;
        const char* n = machineName(m);
        int i = 0; for (; i < (int)sizeof(name) - 1 && n[i]; i++) name[i] = n[i]; name[i] = 0;
        if (m != Machine::Empty)
        {
            // 32 steps either way, matching the sequencer screen's grid (and the design's own examples)
            if (m == Machine::Drum) drum.part[Main].bars = 2;
            else lane.part[Main].bars = 2;
        }
        if (m == Machine::Chord)
        {
            // a plain major triad on the root, so there is a real chord to toggle onto steps right away
            chords[0] = ChordDef{ { 0, 4, 7, 0 }, 3, ChordJob::Home };
            chordCount = 1;
        }
    }
};

struct InstrumentBank
{
    Instrument ins[kInstruments];
};
} // namespace seq
} // namespace ft

#endif /* FT_SEQ_INSTRUMENT_H_ */
