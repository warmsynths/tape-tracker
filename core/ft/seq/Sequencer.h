#ifndef FT_SEQ_SEQUENCER_H_
#define FT_SEQ_SEQUENCER_H_

#include "SeqTypes.h"

// The drum sequencer's clock and scheduler. It knows nothing about sound: it is told how long a bar is, it plays a
// pattern, and for every hit it says "voice, velocity and the changes for this hit" to a sink. It is meant to run in the
// audio interrupt (the main loop is too uneven for tight drums), one block at a time.
namespace ft
{
namespace seq
{
// What one hit asks of a voice, besides its velocity
struct HitInfo
{
    int8_t tune = 0;       // semitones
    int8_t decay = 0;      // percent of the voice's own
    int8_t tone = 0;
    float level = 1.0f;    // 0 to 1 and a little over
    float pan = 0.0f;      // -1 left, +1 right
    uint8_t kit = 255;     // which kit the voice comes from (255: the pattern's)
    bool ghost = false;    // a ghost note: the first to be dropped when the audio is short of time
    bool repeat = false;   // a ratchet repeat (not the first hit of the step): also dropped early
};

class Sink
{
  public:
    virtual ~Sink() {}
    virtual void hit(int voice, int velocity, const HitInfo& info) = 0;
    virtual void cut(int voice) = 0; // end a ringing voice early (an open hat held to a quarter of a step)
};

class Engine
{
  public:
    static constexpr int kMaxEvents = 192;

    void init(uint32_t sampleRate);
    void setPattern(Pattern* p) { pat = p; nextPat = nullptr; }
    // Swaps to another pattern at the next bar line (at once when stopped).
    void queuePattern(Pattern* p) { if (on) nextPat = p; else pat = p; }
    Pattern* pattern() const { return pat; }
    // Frames in one bar; steps are a sixteenth of it. Changing it takes effect from the next step.
    void setBarFrames(uint32_t frames) { barFrames = frames < 16 ? 16 : frames; }
    uint32_t barFramesNow() const { return barFrames; }

    // Starts playing in `delayFrames` frames from now (for example up to the next bar line of the loop).
    void start(uint32_t delayFrames, PartId part = Main);
    void stop();
    bool running() const { return on; }

    // The part to play from the next bar; the part to return to after a fill
    void queuePart(PartId p) { queued = p; hasQueued = true; }
    void setFillHeld(bool held) { fillHeld = held; }
    void fillNextBar() { fillQueued = true; }
    void setSeed(uint32_t s) { rng = s ? s : 1u; }

    // Moves the clock on by `frames`, saying every hit that falls in them to `sink`.
    void render(uint32_t frames, Sink& sink);

    void setSolo(uint16_t voiceMask) { solo = voiceMask; } // 0: no solo

    // Where it is (for the screen)
    PartId part() const { return curPart; }      // the part whose steps are sounding (Fill during a fill)
    int bar() const { return partBar; }          // the bar of that part
    int step() const { return stepInBar; }       // 0 to 15, the step that started last
    int stepOfPart() const { return partBar * 16 + stepInBar; }
    bool hasQueuedPart() const { return hasQueued || fillQueued; }
    PartId queuedPart() const { return fillQueued ? Fill : queued; }
    uint32_t barsPlayed() const { return barCount; } // bars started since start
    int barsToFill() const;                       // bars until the next automatic fill bar begins; -1 when there is none
    int barsToVar() const;
    uint64_t clock() const { return now; }
    int phase() const; // how far into the step that last started the clock is, 0 to 255

  private:
    struct Event
    {
        uint64_t at;
        int8_t voice;     // for a marker: the step (0 to 15)
        uint8_t kind;     // 0 hit, 1 cut, 2 marker (the step has started)
        uint8_t velocity; // for a marker: the bar of the part
        uint8_t part;     // for a marker: the part
        uint32_t count;   // for a marker: the bars since start
        HitInfo info;
    };

    void planNext();
    void planBar();
    void planVoice(int v, int tick, int sub, uint64_t stepStart, uint32_t stepLen, int stepIdx);
    void push(const Event& e);
    uint32_t rand32();
    float randf(); // -1 to 1
    bool conditionHolds(Cond c) const;
    bool playable(PartId p) const { return pat != nullptr && pat->part[p].bars > 0; }

    Pattern* pat = nullptr;
    Pattern* nextPat = nullptr;
    uint32_t rate = 44100, barFrames = 88200;
    bool on = false, hasQueued = false, fillQueued = false, fillHeld = false;
    PartId queued = Main;
    uint16_t solo = 0;
    uint64_t now = 0;
    // what is being planned (one step ahead of the clock)
    uint64_t planBarStart = 0;
    uint32_t planBarFrames = 88200;
    int planStepIdx = 15;       // the step planned last (15: the next one starts a bar)
    PartId logicalPart = Main;  // intro, main or var: what the owner chose
    PartId playPart = Main;     // where this bar's steps are read from (fill replaces one bar)
    int logicalBar = 0, playBar = 0;
    uint32_t planPass = 0, planBarIdx = 0, gcount = 0;
    bool firstBar = true;
    // what the screen shows (follows the clock)
    PartId curPart = Main;
    int partBar = 0, stepInBar = 0;
    uint32_t barCount = 0;
    uint64_t markerAt = 0;
    uint32_t markerLen = 1;     // the length of that step      // when the marker the screen follows was set (they may come out of order)
    uint32_t rng = 0x1234567u;
    Event ev[kMaxEvents];
    int evCount = 0;
};
} // namespace seq
} // namespace ft

#endif /* FT_SEQ_SEQUENCER_H_ */
