#ifndef FT_HAL_H_
#define FT_HAL_H_

#include "dsp/Dsp.h"
#include "dsp/SynthPatch.h"
#include "dsp/PerformFx.h"
#include <stdint.h>
#include "seq/SeqTypes.h"
#include "seq/Instrument.h"
#include "seq/PatternBank.h"

namespace ft
{
// Where a track records from. Each track has its own source.
enum class Source : uint8_t
{
    Line,
    MicLow,
    MicHigh,
    Pads
};

// How one pad sample plays (the fields of a stock instrument that a pad needs)
struct PadSample
{
    char name[24];
    uint32_t frames;     // length in sample frames
    uint32_t bytes;      // size in memory
    int8_t tuneSt;       // semitones, -24 to +24
    int8_t tuneCt;       // cents, -100 to +100
    uint8_t volume;      // 0 to 100
    int8_t pan;          // -100 (left) to +100 (right)
    bool loop;           // false: one-shot
    uint16_t start;      // 0 to 65535 along the sample
    uint16_t end;
};

// Device settings that live on the machine, not in a project (Device settings page)
enum class Dev : uint8_t
{
    MidiIn,        // 0 Off, 1 USB, 2 TRS, 3 USB and TRS
    MidiInChannel, // 0 All, 1 to 16
    MidiOut,       // 0 Off, 1 USB, 2 TRS, 3 USB and TRS
    UsbAudio,      // 0 Off, 1 Input, 2 Output, 3 Input and output
    LineInput,     // 0 Stereo, 1 Mono left, 2 Mono right
    Volume,        // 0 to 100
    Brightness     // 0 Low, 1 Medium, 2 High
};

// One line of an SD card folder listing (Load samples)
struct BrowseEntry
{
    char name[48];
    bool dir;
    uint32_t bytes;   // file size (files)
    uint32_t count;   // WAV files inside (folders)
};

// Everything the application needs from the machine. The Tracker firmware implements it with the
// audio engine and the recorder; the web emulator with the browser's audio.
class Hal
{
  public:
    virtual ~Hal() {}

    virtual uint32_t sampleRate() const = 0;
    virtual uint32_t millis() = 0;
    virtual void tick() {} // called every pass of the main loop, for hardware housekeeping

    // Memory of one track: mono 16-bit samples, `regionFrames()` long.
    virtual int16_t* region(int track) = 0;
    virtual uint32_t regionFrames() const = 0;

    // Input
    virtual void applySource(Source source) = 0;
    virtual void inputLevels(float& left, float& right) = 0; // 0 to 1

    // Recording of one take into a track's memory
    virtual void recordStart(int track, Source source) = 0;
    virtual void recordStop() = 0;
    virtual uint32_t recordLength() = 0;      // frames recorded so far
    virtual bool recordActive() = 0;          // false once it has stopped, even by itself
    virtual bool recordFull() = 0;            // stopped because memory ran out
    virtual bool recordStartCaptured() = 0;   // the first block has arrived
    virtual uint32_t recordStartPosition() = 0; // loop position when the first block arrived

    // The looping player (all four tracks share one position). The application sets up the
    // tracks (offsets, trims, glitch effects) and the lo-fi master directly in `bank()` and
    // `lofi()`; the audio side renders from them.
    virtual void playerSetTrack(int track, const int16_t* data) = 0;
    virtual void playerStart(uint32_t frames) = 0;
    virtual void playerStop() = 0;
    // Record mix: what comes out of the Tracker (tracks, synth, effects), read as 16-bit stereo pairs
    // The drum sequencer (core/ft/seq): it runs in the audio, patterns live in memory the audio shares
    struct SeqView
    {
        bool running = false;
        uint8_t part = 1, bar = 0, step = 0, phase = 0; // phase: how far into the step, 0 to 255     // what is sounding (part: 0 intro, 1 main, 2 var, 3 fill)
        uint32_t barsPlayed = 0;
        int8_t barsToFill = -1, barsToVar = -1;  // -1: none planned
        int8_t queued = -1;                      // the part waiting for the next bar, or -1
        uint8_t shed = 0;                        // 0 none; 1 to 3 how much is being left out
        uint32_t dropped = 0;                    // hits left out since the count was cleared
    };
    virtual seq::Pattern* seqPattern(int /*slot*/) { return nullptr; }
    // The Instrument Sequencer rebuild's 8 instrument slots (seq/Instrument.h). Like seqPattern,
    // this lives outside App's own (tightly budgeted) memory - the real firmware backs it with its
    // own reserved storage; the default here (no storage yet) just means every slot reads empty.
    virtual seq::Instrument* instrument(int /*slot*/) { return nullptr; }
    // The Instrument Sequencer's pattern bank (seq/PatternBank.h, design N1-N2) - also outside
    // App's own memory, for the same reason as `instrument()` above.
    virtual seq::BankPattern* patternBank(int /*slot*/) { return nullptr; }
    // The Perform screen's live effects (design: a Glitch-style performance layer for the
    // Instrument Sequencer) - a pointer into whatever the real engine's Synth::setPerformFx() was
    // given at init, so App's key/jog handlers can write its fields directly and the audio engine
    // reads the same memory every block, with no further plumbing - exactly the shape
    // patternBank() above already uses for Hal-owned, App-mutated, engine-read data.
    virtual PerformFxState* performFx() { return nullptr; }
    // Points the (one, shared) drum sequencer engine straight at an Instrument's own Pattern,
    // instead of one of the old per-slot seqPattern storage - seqStart/seqStop/seqBarFrames/seqView
    // all keep working on it exactly as they do for a slot. Stage 3: one instrument plays at a time.
    virtual void seqUseExternal(seq::Pattern* /*pat*/) {}
    virtual void seqLock() {}                    // hold the audio while a pattern is edited
    virtual void seqUnlock() {}
    virtual void seqSelect(int /*slot*/) {}      // play this slot's pattern (from the next bar when running)
    virtual void seqStart(uint32_t /*delayFrames*/, int /*part*/) {}
    virtual void seqStop() {}
    virtual void seqBarFrames(uint32_t /*frames*/) {}
    virtual void seqQueuePart(int /*part*/) {}
    virtual void seqFillNext() {}
    virtual void seqFillHeld(bool /*held*/) {}
    virtual void seqSolo(uint16_t /*voiceMask*/) {}
    virtual SeqView seqView() { return SeqView(); }
    virtual void seqClearDropped() {}
    virtual bool mixRecStart() { return false; }
    virtual int mixRecRead(int16_t* /*stereo*/, int /*maxFrames*/) { return 0; } // frames read; call often
    virtual void mixRecStop() {}
    virtual void playerSpeed(float /*speed*/) {} // tape speed of the loop playback, 1.0 normal
    virtual void playerSeek(uint32_t /*frames*/) {} // move the playhead (scrubbing)
    virtual void playerRegion(uint32_t /*start*/, uint32_t /*end*/) {} // play only this part of the loop, over and over; 0, 0: the whole loop
    virtual bool playerPlaying() = 0;
    virtual uint32_t playerPosition() = 0;
    virtual uint16_t playerTakePeak(int track) = 0; // largest sample since last call, 0 to 32767
    virtual TrackBank& bank() = 0;
    // Where the reverb and delay keep their memory (about 300 KB, external RAM on the Tracker); nullptr: no effects
    virtual SendFxMemory* fxMemory() { return nullptr; }
    virtual Lofi& lofi() = 0;

    // Input gain, 0 to 100 percent, per source; and monitoring of the live input
    virtual int gain(Source source) = 0;
    virtual void setGain(Source source, int percent) = 0;
    virtual void setMonitor(bool on) = 0;
    virtual int monitorReductionDb() = 0; // 0, or negative while feedback protection acts

    // Clicks for the metronome and the count-in
    virtual void click(bool accent) = 0;

    // Waveform bitmaps (Mask.h): `slot` is track * 3 + size. maskDefault is whether to use them unless
    // the user says otherwise (false on the Tracker until it has been tried there).
    virtual bool maskDefault() { return false; }
    // A real machine (firmware, emulator) starts new projects at 80 BPM, 4 bars; the test machines keep Free.
    virtual bool askBeforeRecording() { return false; } // Rec first opens the ready screen (real machines)
    virtual bool startsAtSetTempo() { return false; }
    virtual void maskWrite(int /*slot*/, uint32_t /*byteOffset*/, const uint8_t* /*data*/, uint32_t /*len*/) {}

    // Files (the SD card on the Tracker, browser storage in the emulator). Paths use '/'.
    virtual bool sdPresent() = 0;
    virtual bool fileWrite(const char* path, const void* data, uint32_t len, bool append) = 0;
    virtual uint32_t fileRead(const char* path, uint32_t offset, void* buf, uint32_t len) = 0;
    virtual uint32_t fileSize(const char* path) = 0; // 0 if it does not exist
    virtual bool fileRemove(const char* path) = 0;
    virtual int fileList(const char* dir, char (*names)[24], int maxNames) = 0; // file names only

    // The samples on the pads
    virtual int sampleCount() = 0;                       // loaded samples
    virtual bool sampleName(int slot, char* out, int size) = 0; // false if the slot is empty
    virtual int currentSample() = 0;                     // the sample Keys mode plays, -1 if none
    virtual void setCurrentSample(int slot) = 0;
    virtual void sampleMemory(uint32_t& usedBytes, uint32_t& totalBytes) = 0;

    // One pad sample's settings, its picture, and playing it for a moment
    virtual bool padSample(int slot, PadSample& out) = 0;      // false if the slot is empty
    virtual void setPadSample(int slot, const PadSample& in) = 0;
    virtual int padSampleWave(int slot, uint8_t* out, int columns) = 0; // peaks 0..255, returns columns (0 if empty)
    virtual void padAudition(int slot, bool on) = 0;

    // The SD card's samples. Paths start with '/' and run from the card's root ("/Samples/Drums").
    virtual int browse(const char* dir, BrowseEntry* out, int max) = 0;   // folders first, then .wav files, each sorted by name
    virtual uint32_t rawRead(const char* path, uint32_t offset, void* buf, uint32_t len) = 0;
    virtual bool loadSampleFile(const char* path, int slot) = 0;          // false: not readable or no memory left
    virtual void previewFile(const char* path, bool on) = 0;
    virtual bool previewActive() = 0;

    // Device settings, and the firmware update
    virtual int deviceValue(Dev d) = 0;
    virtual void setDeviceValue(Dev d, int value) = 0;
    virtual void firmwareVersion(char* out, int size) = 0;
    virtual int firmwareFiles(char (*names)[48], int max) = 0;   // update files on the card
    virtual bool firmwareInstall(const char* name) = 0;           // hands over to the updater; on a Tracker it does not come back
    virtual int firmwareProgress() = 0;                           // 0 to 100, or -1 when the updater shows its own progress

    // Pads
    virtual void padOn(int pad, bool keysMode) = 0;
    virtual void padOff(int pad) = 0;
    virtual void padsReleaseAll() = 0;

    // The latency test (Latency.h): a buffer of kLatencyLoopFrames frames for the clicks, and, in the
    // emulator only, a loopback from the output to the input that stands in for the cable.
    virtual int16_t* calibrationBuffer(uint32_t& frames) { frames = 0; return nullptr; }
    virtual void calibrationLoopback(bool /*on*/) {}

    // The light of a pad, 0 (off) to 31 (full). Only the Tracker has lights; the emulator draws them.
    virtual void padLight(int /*pad*/, int /*level*/) {}

    // How one drum hit differs from the voice's own sound: the Instrument Sequencer's Sound page
    // (design A5, Drum kit) and its per-step locks (A2) - the pattern's own per-voice setting and
    // any per-step lock, already added together, so the backend just applies the final numbers.
    // Mirrors ft::DrumKit::Opt (core/ft/dsp/Drums.h) field for field; kept separate so this header
    // doesn't have to include the DSP headers.
    struct SynthOpt
    {
        int8_t tune = 0;    // semitones
        int8_t decay = 0;   // percent of the kit's decay, -100 to +100
        int8_t tone = 0;    // percent, -100 to +100
        float level = 1.0f; // gain multiplier, independent of velocity
        float pan = 0.0f;   // -1 to +1
        // The Mixer's own Reverb/Delay sends (design M1), 0 to 1 - how much of this hit feeds the
        // shared SendFx unit, on top of (not instead of) the dry signal pan already carries.
        float sendReverb = 0.0f, sendDelay = 0.0f;
    };

    // Notes from the chord pads and the synth. `note` is a MIDI note. A sample plays pitched from
    // its original pitch at note 60; `id` tells the note's voice apart so it can be released.
    virtual void synthSetPatch(const SynthPatch& /*patch*/) {}
    // `cutoff`/`resonance` (0-1, same range as SynthPatch's own fields), when given, override just
    // this one note's filter instead of the shared patch's - Mono synth's own Filter page (design
    // A4). Ignored when `on` is false. nullptr (the default): use the shared patch, same as before
    // this existed - every other caller (Chord synth, the old role-based pads) is unaffected.
    // `pan` (-1 left to +1 right) is the Mixer's own pan (design M1) - every melodic voice used to
    // be mixed dead centre; 0.0f (the default) keeps that for any caller that doesn't pass one.
    // `sendReverb`/`sendDelay` (0 to 1) are the Mixer's own send amounts into the shared SendFx
    // unit - 0.0f (the default) keeps a caller that doesn't pass them dry, same as before these
    // existed.
    virtual void synthNote(int /*note*/, int /*velocity*/, bool /*on*/, const float* /*cutoff*/ = nullptr, const float* /*resonance*/ = nullptr, float /*pan*/ = 0.0f, float /*sendReverb*/ = 0.0f, float /*sendDelay*/ = 0.0f) {}
    virtual void synthAllOff() {}
    virtual void synthDrum(int /*voice*/, int /*velocity*/, const SynthOpt* /*opt*/ = nullptr) {}   // a drum hit, voice 0 to 15, velocity 1 to 127
    virtual void synthSetKit(int /*kit*/) {}
    virtual int synthOverruns() { return 0; } // blocks the synth took nearly all its time for, since start
    virtual int audioPeak(bool /*clear*/) { return -1; } // the heaviest block of the whole audio chain since cleared, percent; -1 when not measured
    virtual int audioOver() { return 0; }               // blocks the whole chain took nearly all its time for
    virtual int synthVoices() { return -1; } // how many voices the synth allows at once now
    virtual int synthLoad() { return -1; } // the synth's heaviest block since last asked, percent of its time; -1 when not measured
    virtual void synthMod(float /*bendSemitones*/, float /*vibratoSemitones*/) {} // pitch bend and vibrato depth for the notes sounding                    // which of the 24 drum kits
    virtual void synthSetLevelDb10(int /*db10*/) {}  // how loud the synth is, in tenths of a dB (0 is as the patch says)
    virtual void sampleNote(int /*id*/, int /*note*/, int /*velocity*/, bool /*on*/) {}
};
} // namespace ft

#endif /* FT_HAL_H_ */
