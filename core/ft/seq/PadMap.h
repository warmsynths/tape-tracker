#ifndef FT_SEQ_PADMAP_H_
#define FT_SEQ_PADMAP_H_

// The Instrument Sequencer's one pad map (design frame O1), made real: on every sequencer-family
// screen, the 48 physical pads (4 rows of 12, numbered row-major: pad = row * 12 + col, matching
// `App::pad()`'s existing `p / 12` row convention) mean the same thing. The left hand (columns 0
// to 7, all 4 rows = 32 pads) is always the step grid, numbered the way the design's own
// `stepGrid()`/`rhMap()` drawing code numbers them (row * 8 + col). The right hand (columns 8 to
// 11, all 4 rows = 16 pads) is always instrument-select (rows 0-1) and pad mode (rows 2-3). Pure,
// stateless functions - no App, no Hal, so they're trivial to test in isolation.
namespace ft
{
namespace seq
{
constexpr int kPadRows = 4;
constexpr int kPadCols = 12;
constexpr int kPadCount = kPadRows * kPadCols; // 48
constexpr int kLeftCols = 8;                   // columns 0-7: the step grid
constexpr int kRightCols = kPadCols - kLeftCols; // columns 8-11: instrument/mode
constexpr int kStepPads = kPadRows * kLeftCols;    // 32
constexpr int kRightPads = kPadRows * kRightCols;  // 16

inline bool padValid(int pad) { return pad >= 0 && pad < kPadCount; }
inline int padRow(int pad) { return pad / kPadCols; }
inline int padCol(int pad) { return pad % kPadCols; }
inline bool padIsLeftHand(int pad) { return padValid(pad) && padCol(pad) < kLeftCols; }
inline bool padIsRightHand(int pad) { return padValid(pad) && padCol(pad) >= kLeftCols; }

// The step index (0 to 31) a left-hand pad is, read like a page of text (row * 8 + col, matching
// the design's `stepGrid()`). -1 if `pad` isn't in the left hand.
inline int padToStep(int pad) { return padIsLeftHand(pad) ? padRow(pad) * kLeftCols + padCol(pad) : -1; }
// The reverse: which physical pad draws a given step (0 to 31). -1 if out of range.
inline int stepToPad(int step) { if (step < 0 || step >= kStepPads) return -1; return (step / kLeftCols) * kPadCols + (step % kLeftCols); }

// The right hand's own row/col (0 to 3 each), matching the design's `rhMap()`. Only meaningful
// when `padIsRightHand(pad)` is true.
inline int rightHandRow(int pad) { return padRow(pad); }
inline int rightHandCol(int pad) { return padCol(pad) - kLeftCols; }
// The reverse: the physical pad for a right-hand (row, col), each 0 to 3. -1 if out of range.
inline int rightHandToPad(int row, int col) { if (row < 0 || row >= kPadRows || col < 0 || col >= kRightCols) return -1; return row * kPadCols + kLeftCols + col; }

// Rows 0-1 of the right hand pick an instrument 0 to 7 (row * 4 + col); -1 if `pad` isn't one of those 8.
inline int padToInstrument(int pad) { if (!padIsRightHand(pad) || rightHandRow(pad) >= 2) return -1; return rightHandRow(pad) * kRightCols + rightHandCol(pad); }
inline int instrumentToPad(int instrument) { if (instrument < 0 || instrument >= 8) return -1; return rightHandToPad(instrument / kRightCols, instrument % kRightCols); }

// Row 2 of the right hand is the pad mode (Steps, Play, Mute, Pattern); row 3 is Page, Fill, Copy,
// Clear. Both read off as a plain column 0 to 3; -1 if `pad` isn't in that row.
inline int padToModeCol(int pad) { return (padIsRightHand(pad) && rightHandRow(pad) == 2) ? rightHandCol(pad) : -1; }
inline int padToFunctionCol(int pad) { return (padIsRightHand(pad) && rightHandRow(pad) == 3) ? rightHandCol(pad) : -1; }
} // namespace seq
} // namespace ft

#endif /* FT_SEQ_PADMAP_H_ */
