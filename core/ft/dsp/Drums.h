#ifndef FT_DRUMS_H_
#define FT_DRUMS_H_

#include <stdint.h>
#include "Fast.h"

#include "plaits/dsp/drums/analog_bass_drum.h"
#include "plaits/dsp/drums/analog_snare_drum.h"
#include "plaits/dsp/drums/hi_hat.h"
#include "plaits/dsp/drums/synthetic_bass_drum.h"
#include "plaits/dsp/drums/synthetic_snare_drum.h"

namespace ft
{
// The drum voices of the Drums role: the kick, snare and hi-hat models of Plaits (MIT, see NOTICE.md) with
// small noise and sine voices of our own for the percussion. 16 voices laid out as the right hand of the pad
// map, and 24 ready-made kits (a kit is a set of tunings). Portable like the synth.
//
// Voices, in pad order (column 9 to 12, row 1 to 4): Shaker Tamb OpenAlt Open / Conga Rim HatAlt Hat /
// Clap Bell SnareAlt Snare / Tom1 Tom2 KickAlt Kick.
class DrumKit
{
  public:
    static constexpr int kVoices = 16;
    static constexpr int kKits = 24;
    static constexpr int kMaxBlock = 128;

    void init(float sampleRate);
    void setKit(int kit);
    int kit() const { return kitIndex; }
    // How one hit differs from the voice's own sound (the sequencer's per-voice settings and per-step locks)
    struct Opt
    {
        int8_t tune = 0;    // semitones
        int8_t decay = 0;   // percent of the kit's decay, -100 to +100
        int8_t tone = 0;    // percent
        float level = 1.0f; // gain
        float pan = 0.0f;   // -1 to +1
        int8_t kit = -1;    // -1: the kit that is set
        // The Mixer's own Reverb/Delay sends (design M1), 0 to 1 - same shape as pan just above.
        float sendReverb = 0.0f, sendDelay = 0.0f;
    };
    void trigger(int voice, int velocity, const Opt* opt = nullptr); // velocity 1 to 127
    void cut(int voice);                    // end a ringing open hat early
    bool active() const { return activeFor > 0; }
    // Adds `n` frames (n <= kMaxBlock) to left and right, and this block's own drum content to the
    // two mono send buses (sendReverb/sendDelay - design M1), by each voice's own send amount.
    FT_FASTRUN void render(float* left, float* right, float* sendReverb, float* sendDelay, int n);
    void reset();

    static const char* kitName(int kit);
    static const char* kitStyle(int kit); // HIP-HOP, DANCE or LIVE (eight kits each)
    static const char* voiceName(int voice);

  private:
    struct Simple
    {
        float env = 0.0f, phase = 0.0f, phase2 = 0.0f, lp = 0.0f, hp = 0.0f, age = 0.0f, gain = 0.0f;
    };

    void renderSimple(int voice, float* out, int n);

    float rate = 44100.0f;
    int kitIndex = 0;
    int activeFor = 0;  // blocks of sound left to render after the last hit
    float accent[kVoices] = {};
    float tuneRatio[kVoices], decayAdd[kVoices] = {}, toneAdd[kVoices] = {}, gainV[kVoices], panL[kVoices], panR[kVoices];
    float sendRevV[kVoices] = {}, sendDelV[kVoices] = {}; // the Mixer's own sends (design M1), one amount per voice, same shape as gainV/panL/panR above
    int8_t voiceKit[kVoices];
    bool pending[kVoices] = {};
    int ringFor[kVoices] = {};   // blocks a voice still has to ring after a hit; a silent voice is not rendered
    float chokeTarget = 1.0f, chokeGain = 1.0f; // the open hats shut when a closed one is played

    plaits::AnalogBassDrum analogKick, analogKickAlt, analogTom1, analogTom2;
    plaits::SyntheticBassDrum syntheticKick, syntheticKickAlt;
    plaits::AnalogSnareDrum analogSnare, analogSnareAlt;
    plaits::SyntheticSnareDrum syntheticSnare, syntheticSnareAlt;
    plaits::HiHat<plaits::SquareNoise, plaits::SwingVCA, true, true> hatA, openA;
    plaits::HiHat<plaits::RingModNoise, plaits::LinearVCA, false, false> hatB, openB;
    Simple simple[kVoices];
    uint32_t noise = 12345;
};
} // namespace ft

#endif /* FT_DRUMS_H_ */
