#ifndef FT_SYNTH_H_
#define FT_SYNTH_H_

#include <stdint.h>

#include "Fast.h"

#include "Drums.h"
#include "seq/Sequencer.h"
#include "SynthPatch.h"
#include "SendFx.h"
#include "PerformFx.h"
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
    // `pan` (-1 left to +1 right) is the Instrument Sequencer's Mixer (design M1) - every melodic
    // voice was mixed dead centre before this (render() just copied left into right), so unlike
    // cutoff/resonance this has no "shared patch default" to fall back to: 0.0f (centre) is simply
    // what a note gets when its instrument's own Mixer pan is centre too.
    // `sendReverb`/`sendDelay` (0 to 1) are the Mixer's own send amounts into the shared SendFx
    // unit set by setSendFx() below - 0.0f (dry) for any caller that doesn't pass them.
    void noteOn(int note, int velocity, const float* cutoff = nullptr, const float* resonance = nullptr, float pan = 0.0f, float sendReverb = 0.0f, float sendDelay = 0.0f); // velocity 1 to 127
    // The shared reverb/delay unit (design M1's Rev/Dly sends) - a single SendFx instance, not one
    // per instrument: every voice (melodic or drum) sends into the same two buses by its own
    // amount, same as a real mixer's aux sends. `memory` must outlive every call to render()
    // afterward - the caller owns it (AudioPlaySynth, in its own external-RAM allocation, the same
    // pattern the old Four-Track role's own FourTrackHal::fxMemory already uses, just a second,
    // independent instance rather than sharing that one: the two engines' SendFx instances could
    // genuinely be live at the same time, and sharing one memory block between two independently
    // ticking delay lines/reverb tanks would corrupt both.
    void setSendFx(SendFx* fx) { sendFx = fx; }
    // The Perform screen's live, hold-to-trigger effects (design: a Glitch-style performance
    // layer for the Instrument Sequencer). `fx` is owned by the caller and outlives every render()
    // call, exactly like sendFx above - but unlike sendFx, nothing here ever writes through this
    // pointer: the main loop (App::instrumentPerformKey/Jog) writes `fx`'s own fields directly,
    // the same lock-free arrangement the old Glitch screen's TrackCfg::held/slot already use
    // between App::key() and TrackBank::render() - render() below only ever reads it.
    void setPerformFx(const PerformFxState* fx) { performFx = fx; }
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
        // The Mixer's own pan (design M1) - stored on the voice the same way as the filter
        // override just above, read by render() to split this voice's output across left/right
        // instead of the old flat mono-to-both-channels copy.
        float ovPan = 0.0f;
        float pendOvPan = 0.0f;
        // The Mixer's own Reverb/Delay sends (design M1) - same shape as ovPan, read by render()
        // to feed the shared SendFx unit by each voice's own amount.
        float ovSendRev = 0.0f, ovSendDel = 0.0f;
        float pendOvSendRev = 0.0f, pendOvSendDel = 0.0f;
        uint32_t age = 0;
        bool busy() const { return amp.stage != 0; }
    };

    void startVoice(Voice& v, int note, int velocity, bool fltOverride = false, float ovCutoff = 0.5f, float ovReso = 0.0f, float pan = 0.0f, float sendReverb = 0.0f, float sendDelay = 0.0f);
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
    float mixA[kMaxBlock], mixB[kMaxBlock];
    // Two buffers, not one: every voice now pans (design M1's Mixer), so left and right can differ
    // from the very first mix step - sumR reuses what used to be an unused `outR` field.
    float sumL[kMaxBlock], sumR[kMaxBlock];
    // The shared SendFx unit's own two mono send buses (design M1's Rev/Dly sliders) - every
    // melodic voice (and, via drumHit's own opt, every drum voice too) adds its own amount into
    // these before render() hands them to sendFx->process(), which mixes the wet return into
    // left/right. Owned by the caller (AudioPlaySynth) - see setSendFx()'s own comment for why.
    float sendRev[kMaxBlock], sendDel[kMaxBlock];
    SendFx* sendFx = nullptr;
    const PerformFxState* performFx = nullptr;
    // Per-channel state the Perform effects carry between render() calls (a one-pole filter and a
    // sample-and-hold crush each need to remember where they were) - exactly the per-track lp/hp/
    // crushCount/crushHold arrays the old Glitch screen's own TrackBank::render() keeps, just two
    // channels (the Instrument Sequencer's single stereo mix) instead of per-track.
    float perfLp[2] = {};
    float perfCrushHold[2] = {};
    uint8_t perfCrushCount[2] = {};
    static constexpr int kKsLen = 800;                // longest string loop: about 55 Hz
    int16_t ks[kVoices][kKsLen] = {};                 // the plucked strings, one loop each (16-bit, scaled by 16384)
    void initModal(Voice& v, int note, float vel);
    void renderPerformFx(float* left, float* right, int n); // the Perform screen's live effects - see its own comment in Synth.cpp
    void initString(Voice& v, int note, float vel);
};
} // namespace ft

#endif /* FT_SYNTH_H_ */
