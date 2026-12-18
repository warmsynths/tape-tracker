// The Instrument Sequencer's one pad map (design O1): left hand = steps, right hand =
// instrument/mode, the same on every sequencer-family screen.
#include "PadMap.h"

#include <cstdio>

using namespace ft::seq;

static int failures = 0;
#define CHECK(cond, msg)                                                                   \
    do                                                                                     \
    {                                                                                      \
        if (!(cond)) { std::printf("FAIL: %s (line %d)\n", msg, __LINE__); failures++; }   \
    } while (0)

int main()
{
    CHECK(kPadCount == 48, "48 pads, 4 rows of 12");
    CHECK(kStepPads == 32 && kRightPads == 16, "32 step pads, 16 right-hand pads");

    // Every one of the 48 pads is left-hand xor right-hand, never both, never neither.
    for (int p = 0; p < 48; p++)
        CHECK(padIsLeftHand(p) != padIsRightHand(p), "every pad is exactly one of left or right hand");

    // Left hand: pad row*12+col (col 0-7) is step row*8+col, round trip, matching the design's
    // stepGrid() math (`r = i >> 3, col = i & 7`).
    for (int step = 0; step < 32; step++)
    {
        int pad = stepToPad(step);
        CHECK(padIsLeftHand(pad), "a step's pad is in the left hand");
        CHECK(padToStep(pad) == step, "step -> pad -> step round-trips");
        CHECK(pad / 12 == step / 8 && pad % 12 == step % 8, "pad row/col match the design's row*8+col");
    }
    CHECK(padToStep(0) == 0, "pad 0 is step 0");
    CHECK(padToStep(7) == 7, "pad 7 (last of row 0's left hand) is step 7");
    CHECK(padToStep(12) == 8, "pad 12 (row 1, col 0) is step 8");
    CHECK(padToStep(8) == -1, "pad 8 (row 0, col 8) is the right hand, not a step");
    CHECK(padToStep(47) == -1, "pad 47 is the right hand's last pad, not a step");

    // Right hand: rows 0-1 are instruments 0-7, row 2 is pad mode, row 3 is functions.
    for (int ins = 0; ins < 8; ins++)
    {
        int pad = instrumentToPad(ins);
        CHECK(padIsRightHand(pad), "an instrument's pad is in the right hand");
        CHECK(padToInstrument(pad) == ins, "instrument -> pad -> instrument round-trips");
    }
    CHECK(instrumentToPad(0) == 8 && instrumentToPad(3) == 11, "row 0 of the right hand is instruments 1-4");
    CHECK(instrumentToPad(4) == 20 && instrumentToPad(7) == 23, "row 1 of the right hand is instruments 5-8");
    CHECK(padToInstrument(32) == -1, "row 2 of the right hand (pad 32) is not an instrument pad");

    for (int col = 0; col < 4; col++)
    {
        CHECK(padToModeCol(rightHandToPad(2, col)) == col, "row 2 of the right hand is the pad-mode row");
        CHECK(padToFunctionCol(rightHandToPad(3, col)) == col, "row 3 of the right hand is the function row");
    }
    CHECK(padToModeCol(instrumentToPad(0)) == -1, "an instrument pad is not a mode pad");
    CHECK(padToFunctionCol(8) == -1, "pad 8 (row 0) is not a function pad");

    CHECK(!padValid(-1) && !padValid(48), "pads outside 0..47 are invalid");
    CHECK(padToStep(-1) == -1 && padToStep(99) == -1, "an out-of-range pad is never a step");
    CHECK(stepToPad(-1) == -1 && stepToPad(32) == -1, "an out-of-range step has no pad");
    CHECK(rightHandToPad(4, 0) == -1 && rightHandToPad(0, 4) == -1, "an out-of-range right-hand cell has no pad");

    if (failures == 0) std::printf("all passed\n");
    return failures ? 1 : 0;
}
