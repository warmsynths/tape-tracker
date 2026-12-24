#ifndef FT_SYNTH_H_
#define FT_SYNTH_H_

#include <stdint.h>

#include "Fast.h"

#include "Drums.h"
#include "seq/Sequencer.h"
#include "SynthPatch.h"
#include "plaits/dsp/fx/ensemble.h"
#include "plaits/dsp/fx/overdrive.h"

namespace ft
{
// A vintage-style polysynth with its own oscillators, and Plaits' ensemble chorus and drums (MIT, see NOTICE.md):
// two oscillators and a sub oscillator, a 24 dB per octave resonant low-pass, two envelopes, one
// low-frequency oscillator, drive and a stereo ensemble chorus. Portable: the web emulator and the
// Tracker run the same code.

class Synth
{
  public:
    static constexpr int kVoices = 6;
    static constexpr int kMaxBlock = 128;

    void init(float sampleRate);
    void setPatch(const SynthPatch& patch);
    void setPreset(int index) { preset = index; setPatch(synthPreset(index)); }
    const SynthPatch& patch() const { return p; }
    int presetIndex() const { return preset; }

    // A user macro on top of the patch, 0 to 1 (0.5: as the patch says)
    void setBrightness(float b) { brightness = b; }

    DrumKit drums;
    // The drum sequencer plays inside render(), so its hits are as steady as the audio. `pattern` is memory owned by the
    // machine (it is edited from the main loop, under the audio lock).
    seq::Engine sequencer;
    void setSequencerPattern(seq::Pattern* p) { sequencer.setPattern(p); }
    // A drum hit, from the sequencer or a pad. When the audio is short of time the least important hits are not played:
    // level 1 drops ghost notes and ratchet repeats, 2 also the small percussion, 3 also the clap, rim, toms and open hat.
    void drumHit(int voice, int velocity, const DrumKit::Opt* opt, bool ghost = false, bool repeat = false);
    void setShedLevel(int level) { shed = level < 0 ? 0 : (level > 3 ? 3 : level); }
    int shedLevel() const { return shed; }
    uint32_t dropped() const { return droppedHits; }
    void clearDropped() { droppedHits = 0; }   // the Drums role plays through the same output

    void setMod(float bend, float vibrato) { bendSemis = bend; vibDepth = vibrato; } // pitch bend and vibrato depth in semitones

    // `cutoff`/`resonance` (0-1, same meaning as SynthPatch's own fields), when given, override
    // just the voice this note starts instead of the shared patch's - the first per-instrument
    // DSP setting (Mono synth's own Filter page, design A4). nullptr (the default): behaves exactly
    // as before this existed.
    void noteOn(int note, int velocity, const float* cutoff = nullptr, const float* resonance = nullptr); // velocity 1 to 127
    void noteOff(int note);
    void allNotesOff();
    bool active() const;
    // How many voices may sound at once (1 to kVoices). The audio side lowers it when the processor is short of time.
    void setVoiceLimit(int n);
    int voiceLimit() const { return limit; }

    // Renders `n` frames (n <= kMaxBlock), overwriting left and right.
    FT_FASTRUN void render(float* left, float* right, int n);

  private:
    struct Env
    {
        float value = 0.0f;
        uint8_t stage = 0; // 0 idle, 1 attack, 2 decay, 3 release
        void trigger() { stage = 1; }
        void release() { if (stage != 0) stage = 3; }
    };
    struct Voice
    {
        float phA = 0.0f, phB = 0.0f; // oscillator phases (0 to 1)
        float g = 0.1f;               // the filter's coefficient
        Env amp, flt;
        float y[4] = {};       // the filter's four stages
        float subPhase = 0.0f;
        float note = 60.0f;    // as played (glide moves `pitch` towards it)
        float pitch = 60.0f;
        float vel = 1.0f;
        float driftV = 0.0f, driftT = 0.0f; // the voice's own slow pitch wander and where it is heading
        int driftN = 0;
        float my1[6] = {}, my2[6] = {}, mc[6] = {}, mr[6] = {}; // the six partials of a Modal voice (a decaying sine each)
        int ksP = 0;                                            // a String voice: write position, length and loss of its loop
        float ksL = 100.0f, ksG = 0.99f, ksPrev = 0.0f;
        int midi = -1;
        bool gate = false;
        int pendNote = -1;        // a note that waits for this voice to fade out (it was stolen), or -2: fade out and stop
        int pendVel = 0;
        bool pendReleased = false; // the pending note's own note-off already arrived: give it a brief, released blip instead of dropping it
        // This voice's own filter override (noteOn's cutoff/resonance), and the same again for a
        // pending note waiting to take over this voice once it fades - startVoice sets the live
        // pair from whichever one is actually starting; render() reads only the live pair.
        bool fltOverride = false;
        float ovCutoff = 0.5f, ovReso = 0.0f;
        bool pendFltOverride = false;
        float pendOvCutoff = 0.5f, pendOvReso = 0.0f;
        uint32_t age = 0;
        bool busy() const { return amp.stage != 0; }
    };

    void startVoice(Voice& v, int note, int velocity, bool fltOverride = false, float ovCutoff = 0.5f, float ovReso = 0.0f);
    void advance(Env& e, float attackRate, float decayK, float sustain, float releaseK, bool gate);

    SynthPatch p{};
    int preset = 0;
    float rate = 44100.0f;
    float brightness = 0.5f;
    Voice voice[kVoices];
    uint32_t clock = 0;
    int limit = kVoices;
    int shed = 0;
    uint32_t droppedHits = 0;
    static constexpr int kNoPending = -1, kDying = -2;
    float lfoPhase = 0.0f;
    float bendSemis = 0.0f, vibDepth = 0.0f, vibPhase = 0.0f;
    uint32_t noiseState = 22222;
    plaits::Overdrive overdrive;
    plaits::Ensemble ensemble;
    float ensembleBuffer[1024] = {};
    float mixA[kMaxBlock], mixB[kMaxBlock], sum[kMaxBlock], outR[kMaxBlock];
    static constexpr int kKsLen = 800;                // longest string loop: about 55 Hz
    int16_t ks[kVoices][kKsLen] = {};                 // the plucked strings, one loop each (16-bit, scaled by 16384)
    void initModal(Voice& v, int note, float vel);
    void initString(Voice& v, int note, float vel);
};
} // namespace ft

#endif /* FT_SYNTH_H_ */
