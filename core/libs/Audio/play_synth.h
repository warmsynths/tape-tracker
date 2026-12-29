#ifndef play_synth_h_
#define play_synth_h_

#include "AudioStream.h"
#include "dsp/Synth.h"
#include "dsp/SendFx.h"
#include "dsp/PerformFx.h"

// The Four-Track synth as an audio source: the shared synth (core/ft/dsp/Synth.*, Plaits
// oscillators and ensemble) rendered one block at a time. Output 0 is the left channel, output 1
// the right. Notes are set from the main loop, so they are applied with the audio paused.
class AudioPlaySynth : public AudioStream
{
  public:
    AudioPlaySynth()
      : AudioStream(0, NULL)
    {
    }

    void begin(float sampleRate);
    void setPatch(const ft::SynthPatch& patch);
    void setLevelDb10(int db10) { levelAmp = ft::synthLevelAmp(db10); }
    void noteOn(int note, int velocity, const float* cutoff = nullptr, const float* resonance = nullptr, float pan = 0.0f, float sendReverb = 0.0f, float sendDelay = 0.0f);
    // The shared reverb/delay unit (design M1) - see Synth::setSendFx's own comment for why this
    // is its own, independent instance rather than reusing the old Four-Track role's.
    void setSendFx(ft::SendFx* fx) { synth.setSendFx(fx); }
    // The Perform screen's live effects - see Synth::setPerformFx's own comment for the lock-free
    // sharing this relies on.
    void setPerformFx(const ft::PerformFxState* fx) { synth.setPerformFx(fx); }
    void noteOff(int note);
    void allNotesOff();
    void drum(int voice, int velocity, const ft::DrumKit::Opt* opt = nullptr);
    void setMod(float bend, float vibrato);
    int voiceLimit() const { return limitNow; }
    int overrunCount() const { return (int)overruns; }
    int loadPercent(); // the most one block took since the last call, as a percent of a block's time (at 180 MHz)
    void setKit(int kit);
    // The drum sequencer. `store` is the memory of the patterns (main loop edits it between seqLock and seqUnlock).
    void seqSetStore(ft::seq::Pattern* store, int slots) { seqStore = store; seqSlots = slots; }
    ft::seq::Pattern* seqPattern(int slot) { return seqStore != nullptr && slot >= 0 && slot < seqSlots ? &seqStore[slot] : nullptr; }
    void seqSelect(int slot);
    void seqStart(uint32_t delayFrames, int part);
    void seqStop();
    void seqBarFrames(uint32_t frames);
    void seqQueuePart(int part);
    void seqFillNext();
    void seqFillHeld(bool held);
    void seqSolo(uint16_t mask);
    void seqClearDropped();
    void seqView(bool& running, int& part, int& bar, int& step, int& phase, uint32_t& barsPlayed, int& toFill, int& toVar, int& queued, int& shed, uint32_t& dropped);

    virtual void update(void) override;

  private:
    ft::Synth synth;
    ft::LiveFilterState liveState;
    bool started = false;
    volatile float levelAmp = 1.0f;
    volatile uint32_t peakCycles = 0;
    volatile uint32_t overruns = 0; // blocks that took over about 92% of their time, since start
    ft::seq::Pattern* seqStore = nullptr;
    int seqSlots = 0;
    int limitNow = 3;      // voices allowed at once: lowered when the processor is short of time
    uint32_t calm = 0, over = 0;
};

#endif
