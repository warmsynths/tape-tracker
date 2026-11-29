#ifndef FT_SEQ_BEATLIBRARY_H_
#define FT_SEQ_BEATLIBRARY_H_

#include "SeqTypes.h"

// The 135 beats of the owner's Beat Mapper library (docs/design/round-8-export), as flash data.
namespace ft
{
namespace seq
{
constexpr int kBeatCount = 135;
constexpr int kGenres = 23;
constexpr int kLanes = 11; // k s h o c r t b w z y: kick, snare, hat, open hat, clap, rim, tom, bongo, cowbell, shaker, crash

struct BeatInfo
{
    const char* name;
    const char* artist;
    const char* gear;   // the drummer or machine
    const char* tip;
    uint8_t genre;      // index into kGenreNames
    uint16_t bpm;
    uint8_t swing;      // percent, 50 straight
    uint8_t level;      // 0 beginner, 1 intermediate, 2 advanced
    uint8_t bars[4];    // bars in intro, main, variation, fill (0: none)
    uint16_t firstBar;  // where its bars start in kBars (intro, main, variation, fill in that order)
};

extern const char* const kGenreNames[kGenres];
extern const uint32_t kBars[][kLanes]; // 16 steps a lane, 2 bits each: 0 rest, 1 ghost, 2 hit, 3 accent
extern const BeatInfo kBeats[kBeatCount];

// Which of the sequencer's voices a library lane plays: crash is the open alt, bongo the conga, cowbell the bell
extern const uint8_t kLaneVoice[kLanes];

// Fills `p` with beat `index` (its parts, tempo, swing and a name) and the voices' humanise defaults
void loadBeat(int index, Pattern& p);
// The strength of one step of one lane of one bar of a part of a beat, without loading it (for the preview)
Strength beatStep(int index, PartId part, int bar, int lane, int step);
} // namespace seq
} // namespace ft

#endif /* FT_SEQ_BEATLIBRARY_H_ */
