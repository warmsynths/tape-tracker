// The Instrument Sequencer's project model: 8 instrument slots, each one machine, each with its
// own pattern data. Pure data, so this is tested without any sound or screen.
#include "Instrument.h"

#include <cstdio>
#include <cstring>

using namespace ft::seq;

static int failures = 0;
#define CHECK(cond, msg)                                                                   \
    do                                                                                     \
    {                                                                                      \
        if (!(cond)) { std::printf("FAIL: %s (line %d)\n", msg, __LINE__); failures++; }   \
    } while (0)

int main()
{
    InstrumentBank bank;
    CHECK(kInstruments == 8, "8 instrument slots");
    for (int i = 0; i < kInstruments; i++)
        CHECK(bank.ins[i].empty(), "a fresh bank's slots are all empty");

    Instrument& a = bank.ins[0];
    a.setMachine(Machine::Drum);
    CHECK(!a.empty() && a.machine == Machine::Drum, "setMachine(Drum) leaves the slot non-empty");
    CHECK(a.drum.part[Main].bars == 2, "a fresh drum pattern starts with a 2-bar (32-step) Main part, matching the sequencer screen's grid");

    Instrument& b = bank.ins[1];
    b.setMachine(Machine::Chord);
    CHECK(b.machine == Machine::Chord, "setMachine(Chord) sets the machine");
    CHECK(b.lane.part[Main].bars == 2, "a fresh lane pattern starts with a 2-bar (32-step) Main part");
    CHECK(b.follows == -1, "a fresh instrument follows nothing");
    CHECK(strcmp(b.name, "Chords") == 0, "a fresh Chord synth is named after its machine");
    CHECK(b.chordCount == 1 && b.chords[0].count == 3 && b.chords[0].tones[1] == 4 && b.chords[0].tones[2] == 7,
          "a fresh Chord synth starts with a real major triad to toggle onto steps");

    // Slots are independent: changing one doesn't disturb another.
    a.lane.part[Main].steps[3].setStrength(Accent);
    b.drum.part[Main].bars = 4;
    CHECK(bank.ins[0].machine == Machine::Drum && bank.ins[1].machine == Machine::Chord, "machines stay independent per slot");

    // A single-lane step can carry a payload beyond its Step (strength/ratchet/condition/micro),
    // the same bit-packing a drum step already uses, reused as-is.
    LanePart& p = b.lane.part[Main];
    p.steps[5].setStrength(HitStep);
    p.note[5] = StepNote{ 3, 1 }; // Mono: scale degree 3, one octave up
    CHECK(p.steps[5].strength() == HitStep, "a lane step's strength uses Step's existing accessors");
    CHECK(p.note[5].value == 3 && p.note[5].octave == 1, "a lane step carries its own note payload");

    // Re-picking a machine for a slot resets it cleanly (no stale data from the previous machine).
    Instrument& c = bank.ins[2];
    c.setMachine(Machine::Mono);
    c.follows = 1;
    c.lane.part[Main].steps[0].setStrength(Accent);
    c.setMachine(Machine::Sampler);
    CHECK(c.machine == Machine::Sampler, "the slot now holds the newly chosen machine");
    CHECK(c.follows == -1, "switching machines clears Mono-only settings like follows");
    CHECK(c.lane.part[Main].steps[0].strength() == Rest, "switching machines clears the old lane data");
    CHECK(c.sampleSlot == 255 && c.sliceCount == 8, "a fresh Sampler starts with no sample and 8 slices");

    Instrument& e = bank.ins[3];
    CHECK(e.empty() && e.machine == Machine::Empty, "an untouched slot stays Empty");
    e.setMachine(Machine::Empty);
    CHECK(e.empty(), "setMachine(Empty) keeps a slot empty");

    if (failures == 0) std::printf("all passed\n");
    return failures ? 1 : 0;
}
