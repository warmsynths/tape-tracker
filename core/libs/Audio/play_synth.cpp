#include "play_synth.h"

#include "Audio.h"

void AudioPlaySynth::begin(float sampleRate)
{
    AudioNoInterrupts();
    synth.init(sampleRate);
    synth.setPreset(0);
    started = true;
    synth.setVoiceLimit(limitNow);
    AudioInterrupts();
}

void AudioPlaySynth::setPatch(const ft::SynthPatch& patch)
{
    AudioNoInterrupts();
    synth.setPatch(patch);
    AudioInterrupts();
}

void AudioPlaySynth::noteOn(int note, int velocity, const float* cutoff, const float* resonance, float pan, float sendReverb, float sendDelay)
{
    AudioNoInterrupts();
    if (started) synth.noteOn(note, velocity, cutoff, resonance, pan, sendReverb, sendDelay);
    AudioInterrupts();
}

void AudioPlaySynth::noteOff(int note)
{
    AudioNoInterrupts();
    if (started) synth.noteOff(note);
    AudioInterrupts();
}

void AudioPlaySynth::allNotesOff()
{
    AudioNoInterrupts();
    if (started) synth.allNotesOff();
    AudioInterrupts();
}

void AudioPlaySynth::drum(int voice, int velocity, const ft::DrumKit::Opt* opt)
{
    AudioNoInterrupts();
    if (started) synth.drums.trigger(voice, velocity, opt);
    AudioInterrupts();
}

void AudioPlaySynth::setMod(float bend, float vibrato)
{
    AudioNoInterrupts();
    synth.setMod(bend, vibrato);
    AudioInterrupts();
}

void AudioPlaySynth::seqSelect(int slot)
{
    AudioNoInterrupts();
    ft::seq::Pattern* p = seqPattern(slot);
    if (started && p != nullptr) synth.sequencer.queuePattern(p);
    AudioInterrupts();
}

void AudioPlaySynth::seqStart(uint32_t delayFrames, int part)
{
    AudioNoInterrupts();
    if (started) synth.sequencer.start(delayFrames, (ft::seq::PartId)part);
    AudioInterrupts();
}

void AudioPlaySynth::seqStop()
{
    AudioNoInterrupts();
    synth.sequencer.stop();
    AudioInterrupts();
}

void AudioPlaySynth::seqBarFrames(uint32_t frames)
{
    AudioNoInterrupts();
    synth.sequencer.setBarFrames(frames);
    AudioInterrupts();
}

void AudioPlaySynth::seqQueuePart(int part)
{
    AudioNoInterrupts();
    synth.sequencer.queuePart((ft::seq::PartId)part);
    AudioInterrupts();
}

void AudioPlaySynth::seqFillNext()
{
    AudioNoInterrupts();
    synth.sequencer.fillNextBar();
    AudioInterrupts();
}

void AudioPlaySynth::seqFillHeld(bool held)
{
    AudioNoInterrupts();
    synth.sequencer.setFillHeld(held);
    AudioInterrupts();
}

void AudioPlaySynth::seqSolo(uint16_t mask)
{
    AudioNoInterrupts();
    synth.sequencer.setSolo(mask);
    AudioInterrupts();
}

void AudioPlaySynth::seqClearDropped()
{
    AudioNoInterrupts();
    synth.clearDropped();
    AudioInterrupts();
}

void AudioPlaySynth::seqView(bool& running, int& part, int& bar, int& step, int& phase, uint32_t& barsPlayed, int& toFill, int& toVar, int& queued, int& shed, uint32_t& dropped)
{
    const ft::seq::Engine& e = synth.sequencer;
    running = e.running();
    part = (int)e.part();
    bar = e.bar();
    step = e.step();
    phase = e.phase();
    barsPlayed = e.barsPlayed();
    toFill = e.barsToFill();
    toVar = e.barsToVar();
    queued = e.hasQueuedPart() ? (int)e.queuedPart() : -1;
    shed = synth.shedLevel();
    dropped = synth.dropped();
}

void AudioPlaySynth::setKit(int kit)
{
    AudioNoInterrupts();
    synth.drums.setKit(kit);
    AudioInterrupts();
}

// How long a block takes, in processor cycles (the Tracker's cycle counter), so the load can be read off
static inline uint32_t cycleCount()
{
    volatile uint32_t* demcr = (volatile uint32_t*)0xE000EDFC;
    volatile uint32_t* ctrl = (volatile uint32_t*)0xE0001000;
    if ((*demcr & (1u << 24)) == 0) *demcr |= (1u << 24);
    if ((*ctrl & 1u) == 0) *ctrl |= 1u;
    return *(volatile uint32_t*)0xE0001004;
}

int AudioPlaySynth::loadPercent()
{
    const uint32_t peak = peakCycles;
    peakCycles = 0;
    return (int)((uint64_t)peak * 100 / 522000u); // one block is 128 frames: about 522,000 cycles at 180 MHz
}

void AudioPlaySynth::update(void)
{
    if (!started || !synth.active()) return;
    const uint32_t t0 = cycleCount();

    audio_block_t* left = allocate();
    audio_block_t* right = allocate();
    if (left == nullptr || right == nullptr)
    {
        if (left != nullptr) release(left);
        if (right != nullptr) release(right);
        return;
    }
    float l[AUDIO_BLOCK_SAMPLES], r[AUDIO_BLOCK_SAMPLES];
    synth.render(l, r, AUDIO_BLOCK_SAMPLES);
    ft::liveFilterProcess(ft::liveFilter(), liveState, l, r, AUDIO_BLOCK_SAMPLES);
    const float amp = levelAmp;
    for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++)
    {
        float a = l[i] * amp * 32767.0f, b = r[i] * amp * 32767.0f;
        if (a > 32767.0f) a = 32767.0f;
        if (a < -32768.0f) a = -32768.0f;
        if (b > 32767.0f) b = 32767.0f;
        if (b < -32768.0f) b = -32768.0f;
        left->data[i] = (int16_t)a;
        right->data[i] = (int16_t)b;
    }
    transmit(left, 0);
    transmit(right, 1);
    release(left);
    release(right);
    const uint32_t spent = cycleCount() - t0;
    if (spent > peakCycles) peakCycles = spent;
    if (spent > 480000u) overruns = overruns + 1; // about 92% of the block: the next block may start late
    // Short of time (more than about half a block): allow fewer voices at once. Plenty of time for a while: allow more.
    // (a single slow block is not enough: the card or the display can steal a block now and then)
    // Short of time: first fewer pad voices, then (drums win over chords) leave out the least important drum hits.
    // Plenty of time for a while: bring the hits back, then the voices.
    auto lessLoad = [&]() {
        if (limitNow > 2) { limitNow--; synth.setVoiceLimit(limitNow); }
        else if (synth.shedLevel() < 3) synth.setShedLevel(synth.shedLevel() + 1);
    };
    auto moreRoom = [&]() {
        if (synth.shedLevel() > 0) synth.setShedLevel(synth.shedLevel() - 1);
        else if (limitNow < ft::Synth::kVoices) { limitNow++; synth.setVoiceLimit(limitNow); }
    };
    // The whole chain (playback, mixer, effects and the synth) is what has to fit in a block: when it is nearly full,
    // the synth gives way even if its own share looks small. (The previous block's time: this one is not finished.)
    const uint32_t chain = AudioStream::chainCycles;
    if (spent > 450000u) { calm = 0; over = 0; if (limitNow > 2) { limitNow = 2; synth.setVoiceLimit(2); } else lessLoad(); } // nearly out of time
    else if (spent > 330000u) { calm = 0; if (++over >= 3) { lessLoad(); over = 0; } }
    else if (chain > 440000u) { calm = 0; if (++over >= 2) { lessLoad(); over = 0; } } // the chain is nearly full though the synth's share is not
    else if (spent < 180000u && chain < 330000u) { over = 0; if (++calm > 600) { moreRoom(); calm = 0; } }
    else { calm = 0; over = 0; }
}
