// The drum sequencer: library, clock, humanising, swing, conditions, ratchets, polymeter, parts and fills.
#include "BeatLibrary.h"
#include "Sequencer.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

using namespace ft::seq;

static int failures = 0;
#define CHECK(cond, msg)                                         \
    do                                                           \
    {                                                            \
        if (!(cond)) { std::printf("FAIL: %s (line %d)\n", msg, __LINE__); failures++; } \
    } while (0)

struct Rec : Sink
{
    struct Hit { uint64_t at; int voice; int vel; HitInfo info; };
    std::vector<Hit> hits;
    std::vector<std::pair<uint64_t, int>> cuts;
    uint64_t t = 0;
    void hit(int v, int vel, const HitInfo& i) override { hits.push_back({ t, v, vel, i }); }
    void cut(int v) override { cuts.push_back({ t, v }); }
};

// Runs the engine for `frames` in blocks of 128 and records when (block start) each hit came out
static void run(Engine& e, Rec& r, uint32_t frames)
{
    for (uint32_t done = 0; done < frames; done += 128)
    {
        r.t = e.clock();
        e.render(128, r);
    }
}

// Runs whole bars (a hair short of the last bar line, so the next bar's first hit is not counted)
static void runBars(Engine& e, Rec& r, int bars) { run(e, r, (uint32_t)bars * e.barFramesNow() - 256); }

static std::vector<Rec::Hit> forVoice(const Rec& r, int v)
{
    std::vector<Rec::Hit> o;
    for (const auto& h : r.hits) if (h.voice == v) o.push_back(h);
    return o;
}

int main()
{
    std::unique_ptr<Pattern> pp(new Pattern);
    Pattern& p = *pp;
    Engine e;
    e.init(44100);
    e.setPattern(&p);
    e.setBarFrames(44100 * 2); // 120 BPM: a bar is two seconds, a step 5512.5 frames
    Rec r;

    {   // the library
        CHECK(kBeatCount == 135 && kGenres == 23, "135 beats in 23 genres");
        loadBeat(0, p);
        CHECK(std::strcmp(p.name, "Amen Break") == 0 && p.bpm == 136 && p.part[Main].bars == 4, "the Amen is loaded with four bars");
        CHECK(p.part[Main].steps[Kick][0].strength() == Accent && p.part[Main].steps[Kick][2].strength() == HitStep, "its kick has an accent and a hit");
        CHECK(p.part[Main].steps[Snare][7].strength() == Ghost, "and a ghost snare");
        int total = 0;
        for (int b = 0; b < kBeatCount; b++)
        {
            loadBeat(b, p);
            CHECK(p.part[Main].bars >= 1 && p.part[Fill].bars == 1, "every beat has a main part and a fill");
            for (int v = 0; v < kVoices; v++) for (int s = 0; s < kMaxSteps; s++) if (p.part[Main].steps[v][s].strength() != Rest) total++;
        }
        CHECK(total > 1500, "the whole library has plenty of hits");
        CHECK(beatStep(0, Main, 0, 0, 0) == Accent, "a step can be read without loading");
        CHECK(kBeatCount > 0 && kBeats[0].tip[0] != 0 && kBeats[0].artist[0] != 0, "info text is there");
    }

    {   // timing: no humanising, straight: kick on 1 of a 16-step bar
        p.clear();
        p.human = 0; p.swing = 50;
        p.part[Main].steps[Kick][0].setStrength(HitStep);
        p.part[Main].steps[Kick][4].setStrength(Accent);
        p.part[Main].steps[Snare][4].setStrength(Ghost);
        for (auto& v : p.voice) v.push = 0;
        e.init(44100); e.start(1000);
        r = Rec();
        runBars(e, r, 2);
        auto k = forVoice(r, Kick);
        CHECK(k.size() == 4, "two kick steps in two bars is four hits");
        CHECK(std::abs((int64_t)k[0].at - 1000) < 128, "the first kick sounds when it was asked to start");
        const int64_t step = 44100 * 2 / 16;
        CHECK(std::abs((int64_t)k[1].at - (1000 + 4 * step)) < 128, "the second is four steps on");
        CHECK(std::abs((int64_t)k[2].at - (1000 + 88200)) < 128, "the next bar comes round exactly");
        CHECK(k[0].vel == 92 && k[1].vel == 118, "a hit and an accent");
        auto s = forVoice(r, Snare);
        CHECK(s.size() >= 2 && s[0].vel == 38 && s[0].info.ghost, "a ghost is soft and marked");
    }

    {   // swing delays the off steps
        p.clear();
        p.human = 0; p.swing = 66;
        for (auto& v : p.voice) v.push = 0;
        for (int s = 0; s < 16; s++) p.part[Main].steps[Hat][s].setStrength(HitStep);
        e.init(44100); e.start(0);
        r = Rec();
        runBars(e, r, 1);
        auto h = forVoice(r, Hat);
        CHECK(h.size() == 16, "sixteen hats");
        const int64_t step = 44100 * 2 / 16;
        CHECK(std::abs((int64_t)h[1].at - (step + (int64_t)(step * 0.32))) < 200, "an off step is late by about a third of a step at 66%");
        CHECK(std::abs((int64_t)h[2].at - 2 * step) < 128, "an on step is on the grid");
    }

    {   // humanising moves hits, but is the same for the same seed and never loses one
        p.clear();
        p.human = 100;
        for (int s = 0; s < 16; s++) p.part[Main].steps[Hat][s].setStrength(HitStep);
        p.voice[Hat].loose = 12;
        e.setSeed(7); e.init(44100); e.start(20000);
        Rec a;
        runBars(e, a, 1); run(e, a, 20000);
        e.setSeed(7); e.init(44100); e.start(20000);
        Rec b;
        runBars(e, b, 1); run(e, b, 20000);
        for (auto* z : { &a, &b }) { std::vector<Rec::Hit> k; for (auto& h : z->hits) if (h.at < 20000 + 87000) k.push_back(h); z->hits = k; }
        CHECK(a.hits.size() == 16 && b.hits.size() == 16, "humanising keeps every hit");
        bool same = true;
        for (size_t i = 0; i < a.hits.size() && i < b.hits.size(); i++) if (a.hits[i].at != b.hits[i].at || a.hits[i].vel != b.hits[i].vel) same = false;
        CHECK(same, "the same seed gives the same performance");
        bool moved = false, velVaries = false;
        const int64_t step = 44100 * 2 / 16;
        for (size_t i = 1; i < a.hits.size(); i++)
        {
            const int64_t exp = 20000 + (int64_t)i * step;
            if (std::abs((int64_t)a.hits[i].at - exp) > 130) moved = true;
            if (a.hits[i].vel != a.hits[0].vel) velVaries = true;
        }
        CHECK(moved && velVaries, "timing and velocity both wander");
    }

    {   // micro-timing, ratchets, chance, conditions
        p.clear();
        p.human = 0;
        for (auto& v : p.voice) v.push = 0;
        Step& a = p.part[Main].steps[Snare][4];
        a.setStrength(HitStep); a.micro = 25;
        Step& b = p.part[Main].steps[Hat][8];
        b.setStrength(HitStep); b.setRatchet(3); b.setRamp(true);
        Step& c = p.part[Main].steps[Kick][0];
        c.setStrength(HitStep); c.setCondition(Half2);
        Step& d = p.part[Main].steps[Clap][2];
        d.setStrength(HitStep); d.setChance(3); // one in four
        e.setSeed(3); e.init(44100); e.start(0);
        r = Rec();
        runBars(e, r, 8);
        const int64_t step = 44100 * 2 / 16;
        auto sn = forVoice(r, Snare);
        CHECK(std::abs((int64_t)sn[0].at - (4 * step + step / 4)) < 150, "micro-timing +25% moves the snare a quarter step late");
        auto hh = forVoice(r, Hat);
        CHECK(hh.size() == 8 * 3, "a ratchet of three plays three hits a bar");
        CHECK(hh[0].vel < hh[2].vel && hh[1].info.repeat && !hh[0].info.repeat, "the ramp climbs and the repeats are marked");
        CHECK(std::abs((int64_t)hh[1].at - (int64_t)hh[0].at - step / 3) < 150, "ratchet hits are a third of a step apart");
        auto ki = forVoice(r, Kick);
        CHECK(ki.size() == 4, "kick only on the second pass of every two: four of eight bars");
        auto cl = forVoice(r, Clap);
        CHECK(cl.size() >= 1 && cl.size() <= 6, "a one in four chance plays now and then, not always");
    }

    {   // polymeter and speed
        p.clear();
        p.human = 0;
        for (auto& v : p.voice) v.push = 0;
        for (int s = 0; s < 12; s++) p.part[Main].steps[Hat][s].setStrength(s == 0 ? Accent : Rest);
        p.voice[Hat].length = 12;
        p.part[Main].steps[Kick][0].setStrength(Accent);
        e.init(44100); e.start(0);
        r = Rec();
        run(e, r, 44100 * 2 * 3);
        auto hh = forVoice(r, Hat);
        const int64_t step = 44100 * 2 / 16;
        CHECK(hh.size() >= 4 && std::abs((int64_t)(hh[1].at - hh[0].at) - 12 * step) < 200, "a 12-step hat repeats every twelve steps against a 16-step kick");
        p.voice[Hat].length = 0; p.voice[Hat].speed = 2;
        for (int s = 0; s < 16; s++) p.part[Main].steps[Hat][s].setStrength(s == 0 || s == 1 ? HitStep : Rest);
        e.init(44100); e.start(0);
        r = Rec();
        run(e, r, 44100 * 2);
        hh = forVoice(r, Hat);
        CHECK(hh.size() >= 1, "a double speed voice plays");
    }

    {   // parts, fills and queued changes
        p.clear();
        p.human = 0;
        for (auto& v : p.voice) v.push = 0;
        p.part[Main].steps[Kick][0].setStrength(HitStep);
        p.part[Fill].bars = 1;
        p.part[Fill].steps[Snare][0].setStrength(Accent);
        p.part[Var].bars = 1;
        p.part[Var].steps[Clap][0].setStrength(HitStep);
        p.fillEvery = 4;
        e.init(44100); e.start(0);
        r = Rec();
        runBars(e, r, 8);
        CHECK(forVoice(r, Snare).size() == 2, "a fill every 4 bars: two fills in 8 bars");
        CHECK(forVoice(r, Kick).size() == 6, "and the main bar plays in the other six");
        p.fillEvery = 0;
        e.init(44100); e.start(0);
        r = Rec();
        run(e, r, 44100 * 2);  // bar 1 plays
        e.queuePart(Var);
        run(e, r, 44100 * 2 * 3);
        CHECK(forVoice(r, Clap).size() >= 2 && e.part() == Var, "a queued variation takes over at a bar line and stays");
        e.init(44100); e.start(0);
        r = Rec();
        run(e, r, 44100 * 2);
        e.fillNextBar();
        run(e, r, 44100 * 2 * 2);
        CHECK(forVoice(r, Snare).size() == 1, "a one-press fill plays once and goes back");
        CHECK(e.barsToFill() == -1, "no automatic fill planned");
        p.fillEvery = 4;
        e.init(44100); e.start(0);
        run(e, r, 44100 * 2);
        CHECK(e.barsToFill() >= 0 && e.barsToFill() <= 3, "bars to the next fill are counted");
    }

    {   // mute, solo and a shortened open hat
        p.clear();
        p.human = 0;
        for (auto& v : p.voice) v.push = 0;
        p.part[Main].steps[Kick][0].setStrength(HitStep);
        p.part[Main].steps[Snare][0].setStrength(HitStep);
        p.part[Main].steps[Open][4].setStrength(HitStep);
        p.part[Main].steps[Open][4].setLength(2);
        p.voice[Snare].muted = 1;
        e.init(44100); e.start(0);
        r = Rec();
        run(e, r, 44100 * 2);
        CHECK(forVoice(r, Snare).empty() && !forVoice(r, Kick).empty(), "a muted voice is silent");
        CHECK(r.cuts.size() == 1 && r.cuts[0].second == Open, "an open hat held to half a step is cut");
        e.setSolo(1u << Kick);
        e.init(44100); e.start(0);
        r = Rec();
        run(e, r, 44100 * 2);
        CHECK(forVoice(r, Open).empty() && !forVoice(r, Kick).empty(), "solo plays only that voice");
        e.setSolo(0);
    }

    {   // locks and per-voice settings reach the hit
        p.clear();
        p.human = 0;
        for (auto& v : p.voice) v.push = 0;
        p.voice[Snare].level = 50;
        p.voice[Snare].tune = 2;
        p.voice[Snare].kit = 5;
        p.part[Main].steps[Snare][0].setStrength(HitStep);
        Step& st = p.part[Main].steps[Snare][4];
        st.setStrength(HitStep);
        p.locks[0].tune = 3; p.locks[0].level = 100; p.locks[0].set = Lock::kTune | Lock::kLevel;
        p.lockCount = 1;
        st.lock = 0; st.cond |= 0x80;
        e.init(44100); e.start(0);
        r = Rec();
        runBars(e, r, 1);
        auto s = forVoice(r, Snare);
        CHECK(s.size() == 2 && s[0].info.tune == 2 && std::fabs(s[0].info.level - 0.5f) < 0.01f && s[0].info.kit == 5, "voice settings travel with the hit");
        CHECK(s[1].info.tune == 5 && std::fabs(s[1].info.level - 1.0f) < 0.01f, "a lock adds to them");
    }

    {   // the screen can follow the clock; a tempo change lands on the next bar
        p.clear();
        p.human = 0;
        p.part[Main].steps[Kick][0].setStrength(HitStep);
        e.init(44100); e.start(0);
        r = Rec();
        run(e, r, 44100 * 2 + 44100 / 2 + 1000);
        CHECK(e.step() == 4 && e.part() == Main && e.barsPlayed() == 2, "step, part and bar count follow the clock");
        e.setBarFrames(44100);
        run(e, r, 44100 * 2);
        const int64_t k1 = (int64_t)forVoice(r, Kick).size();
        CHECK(k1 >= 3, "a faster bar plays more bars in the same time");
    }

    {   // another pattern takes over at the next bar line
        std::unique_ptr<Pattern> other(new Pattern);
        p.clear(); p.human = 0;
        for (auto& v : p.voice) v.push = 0;
        p.part[Main].steps[Kick][0].setStrength(HitStep);
        other->clear(); other->human = 0;
        for (auto& v : other->voice) v.push = 0;
        other->part[Main].steps[Snare][0].setStrength(HitStep);
        e.setBarFrames(88200);
        e.init(44100); e.start(0);
        r = Rec();
        run(e, r, 44100);          // half way through the first bar
        e.queuePattern(other.get());
        runBars(e, r, 2);
        CHECK(forVoice(r, Kick).size() == 1 && forVoice(r, Snare).size() >= 1, "the kick bar finishes, then the other pattern plays");
        CHECK(forVoice(r, Snare)[0].at >= 88000, "and it starts on the bar line");
        e.stop();
        e.queuePattern(&p);
        CHECK(e.pattern() == &p, "when stopped the pattern changes at once");
    }
    std::printf(failures ? "%d FAILED\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
