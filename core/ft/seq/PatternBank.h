#ifndef FT_SEQ_PATTERNBANK_H_
#define FT_SEQ_PATTERNBANK_H_

#include "Instrument.h"

// The Instrument Sequencer's pattern bank (design N1-N2): a slot bank where switching changes
// what every instrument plays at once. Deliberately NOT built from `Instrument`/`Pattern`/
// `LanePattern` (SeqTypes.h, Instrument.h) - those were sized for Drums' own single, standalone
// pattern (4 parts, up to 64 steps, full per-voice config and locks), and multiplying that by 8
// instruments and 32 bank slots would be ~4.8 MB, nowhere near the real firmware's remaining
// external RAM. `BankTrack` instead holds only what the Instrument Sequencer actually uses today -
// one 32-step part's worth of step/note data per instrument - at about 2.2 KB per instrument per
// slot, so the full 32-slot bank the design calls for costs about 560 KB, comfortably within
// budget. An instrument's identity (machine, name, colour, key, chords, kit, sample) stays on the
// `Instrument` itself and is not duplicated per pattern - only its step data is pattern-specific,
// the same way a Digitakt's patterns don't change which machine a track uses.
namespace ft
{
namespace seq
{
constexpr int kPatternSlots = 32;

struct BankTrack
{
    Step drumSteps[kVoices][32]; // meaningful only while that instrument is a Drum kit
    Step laneSteps[32];          // meaningful only while that instrument is Chord, Mono or Sampler
    StepNote laneNote[32];
    uint8_t bars = 2; // steps / 16, same meaning as PartData::bars and LanePart::bars
};

struct BankPattern
{
    char name[16] = {};
    uint16_t bpm = 120;
    uint8_t swing = 50;
    uint8_t scaleIdx = 1; // design N2's "Scale": step size - see seq::Pattern::scaleIdx's own comment
    int8_t transpose = 0; // design N2's "Transpose" (B6) - see seq::LanePattern::transpose's own comment
    // design N2's "which pattern plays on fills" (B4) - a bank slot (0-31), or 255 for none. This
    // is a per-PATTERN default, distinct from a Song row's own fillPattern (design G2's B8): it's
    // read once, as the starting value, whenever a new row pointing at this pattern is created
    // (Song's own Insert and the live Rec-in-Pattern-view arranger both read it) - after that, a
    // row's own fill can be changed independently without touching this default.
    uint8_t fillPattern = 255;
    bool used = false; // false: nothing has ever been saved into this slot
    BankTrack track[kInstruments];
};

// The song arranger (design G1): a row just points at a pattern bank slot and says how many times
// to repeat it - tiny on purpose, since the actual content lives in the pattern it points to.
// 64 rows (design G4's own "a long song: rows 33 to 64"), shown through a 32-pad window that
// pages between the first half (0-31) and the second (32-63) - see songWindowStart in App.h. The
// whole array is a few hundred bytes, nowhere near a memory concern the way BankPattern itself is.
constexpr int kMaxSongRows = 64;
// A row's own Label (design G2) - a quick section type rather than free text for every row, since
// typing a name for each one would be slow to use live; index kRowLabelCount - 1 is "Custom",
// which reads `customLabel` instead. The 7 presets are a reasonable, revisable guess at the most
// common section names, not something the design itself specifies a fixed list for.
constexpr int kRowLabelCount = 8;
inline const char* rowLabelName(int i) { static const char* const n[kRowLabelCount] = { "-", "Intro", "Verse", "Chorus", "Bridge", "Break", "Outro", "Custom" }; return n[i >= 0 && i < kRowLabelCount ? i : 0]; }

struct SongRow
{
    uint8_t pattern = 0;
    uint8_t repeats = 1;
    uint8_t label = 0;  // index into rowLabelName(); kRowLabelCount - 1 ("Custom") uses customLabel instead
    uint8_t mutes = 0;  // bit i: instrument i is silenced just for this row (design G2's Mutes)
    int8_t transpose = 0;  // design G2's per-row Transpose: added on top of (not instead of) the pattern's own Transpose, same shape as Mutes stacking on top of an instrument's own mute
    uint8_t fillPattern = 255;  // design G2's fill-on-last-bar: a bank slot (0-31) that plays, in full, in place of this row's own pattern for its last repeat only; 255 means no fill is set, so the row's last repeat plays the same as every other one
    bool rampTempo = false;  // design G2's "tempo with a ramp to the next row": during this row's last repeat, the governing instrument's own tempo glides from this row's bpm to the next row's, landing exactly as the row ends - Shift + B7 toggles it (B7 plain is Transpose's own focus key)
    char customLabel[12] = {};
};
} // namespace seq
} // namespace ft

#endif /* FT_SEQ_PATTERNBANK_H_ */
