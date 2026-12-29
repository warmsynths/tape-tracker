#ifndef FT_DSP_PERFORMFX_H_
#define FT_DSP_PERFORMFX_H_

#include <stdint.h>

namespace ft
{
// The Instrument Sequencer's own Perform screen: live, hold-to-trigger effects over the whole mix
// while it plays - the same idea as the old Four-Track's own Glitch screen (TrackBank::render,
// Dsp.cpp), reusing its exact Crush/Drive/Filter formulas, just applied to the Instrument
// Sequencer's single combined stereo output instead of per-track to a recorded take, and with no
// per-track slots (there's one live mix, not four tracks) - all four can be held together.
//
// Exactly four effects, one per key (B1-B4), rather than the old screen's four assignable slots:
// B5-B8 don't report key release on real hardware (confirmed against fFourTrack.cpp's own button
// registration, the same check this session already did once for Instr/design H3), so there is no
// fifth or sixth hold-trigger key to give a slot system room to be worth its own complexity.
//
// Shared, lock-free state between the main loop (App::instrumentPerformKey/Jog, which is what a
// key press or jog actually touches) and the audio engine (Synth::render, which reads it every
// block): exactly the same arrangement the old Glitch screen's own TrackCfg::held/slot already
// use (hal.bank().cfg[t] is written by App::key()/keyUp() and read directly by TrackBank::render()
// with no synchronisation) - simple POD fields, no pointers or variable-length data, so a read
// mid-write is never anything worse than one block briefly seeing the effect's old amount.
struct PerformFxState
{
    enum Effect : uint8_t { Filter, Crush, Drive, Volume, kCount }; // B1, B2, B3, B4 respectively
    bool held[kCount] = {};
    // 0-100 - a sensible default per effect so a plain hold already does something obvious, before
    // anyone discovers the jog can dial it in further while holding.
    uint8_t amount[kCount] = { 70, 50, 60, 100 };
};
} // namespace ft

#endif /* FT_DSP_PERFORMFX_H_ */
