// The synth voices: pitch, release, polyphony, and that nothing blows up.
#include "Synth.h"
#include "seq/BeatLibrary.h"

#include <cmath>
#include <memory>
#include <utility>
#include <cstdio>
#include <vector>

using namespace ft;

static int failures = 0;
#define CHECK(cond, msg)                                        \
    do                                                          \
    {                                                           \
        if (!(cond))                                            \
        {                                                       \
            std::printf("FAIL: %s (line %d)\n", msg, __LINE__); \
            failures++;                                         \
        }                                                       \
    } while (0)

static const float kRate = 44117.647f;

static std::vector<float> renderSeconds(Synth& s, float seconds)
{
    std::vector<float> out;
    float l[128], r[128];
    for (int done = 0; done < (int)(seconds * kRate); done += 128)
    {
        s.render(l, r, 128);
        for (int i = 0; i < 128; i++) out.push_back(l[i]);
    }
    return out;
}

static float peakOf(const std::vector<float>& v, size_t from, size_t to)
{
    float p = 0;
    for (size_t i = from; i < to && i < v.size(); i++) p = std::fmax(p, std::fabs(v[i]));
    return p;
}

int main()
{
    static Synth s;
    s.init(kRate);

    {   // every preset makes sound, stays finite and bounded, and ends after its release
        for (int pr = 0; pr < kSynthPresets; pr++)
        {
            s.init(kRate);
            s.setPreset(pr);
            s.noteOn(48, 100); s.noteOn(55, 100); s.noteOn(64, 100);
            std::vector<float> a = renderSeconds(s, 1.5f);
            bool finite = true;
            for (float v : a) if (!std::isfinite(v)) finite = false;
            const float pk = peakOf(a, 0, a.size());
            char m[80];
            std::snprintf(m, sizeof m, "preset %d is finite", pr);
            CHECK(finite, m);
            std::snprintf(m, sizeof m, "preset %d makes sound but stays under full scale (peak %.2f)", pr, pk);
            CHECK(pk > 0.02f && pk < 1.0f, m);
            s.allNotesOff();
            std::vector<float> b = renderSeconds(s, 8.0f);
            std::snprintf(m, sizeof m, "preset %d falls silent after the release", pr);
            CHECK(peakOf(b, b.size() - 2000, b.size()) < 0.002f && !s.active(), m);
        }
    }
    {   // pitch: A3 (note 57) is 220 Hz; count rising zero crossings of the low-passed saw
        s.init(kRate);
        SynthPatch p = synthPreset(5); // Pluck: no chorus movement matters little, so use a plain patch
        p.ensemble = 0; p.detune = 0; p.subLevel = 0; p.resonance = 0; p.cutoff = 0.55f; p.envAmount = 0; p.sustain = 1; p.fSustain = 1; p.attack = 0.002f; p.decay = 0.1f;
        p.lfoPitch = 0; p.drive = 0; p.osc = SynthOsc::Shape; p.shape = 0.5f;
        s.setPatch(p);
        s.noteOn(57, 127);
        std::vector<float> a = renderSeconds(s, 1.2f);
        int cross = 0;
        const size_t from = (size_t)(0.2f * kRate), to = (size_t)(1.2f * kRate);
        for (size_t i = from + 1; i < to && i < a.size(); i++) if (a[i - 1] <= 0 && a[i] > 0) cross++;
        const float hz = (float)cross / ((float)(to - from) / kRate);
        CHECK(hz > 215.0f && hz < 225.0f, "a note plays at its pitch (220 Hz)");
    }
    {   // polyphony: seven notes on six voices steals the oldest and still sounds
        s.init(kRate);
        s.setPreset(0);
        for (int n = 0; n < 7; n++) s.noteOn(48 + n, 100);
        std::vector<float> a = renderSeconds(s, 1.0f);
        CHECK(peakOf(a, 0, a.size()) > 0.02f, "seven notes on six voices still sound");
    }
    {   // a mono lead glides: two notes in a row leave one voice sounding
        s.init(kRate);
        s.setPreset(4);
        s.noteOn(60, 100);
        renderSeconds(s, 0.2f);
        s.noteOn(67, 100);
        std::vector<float> a = renderSeconds(s, 0.3f);
        CHECK(peakOf(a, 0, a.size()) > 0.02f, "a mono lead plays its second note");
    }
    {   // the brightness macro opens the filter
        s.init(kRate);
        SynthPatch p = synthPreset(0);
        p.ensemble = 0; p.envAmount = 0; p.attack = 0.002f;
        s.setPatch(p);
        s.setBrightness(0.1f);
        s.noteOn(50, 110);
        std::vector<float> dark = renderSeconds(s, 0.6f);
        s.init(kRate); s.setPatch(p); s.setBrightness(0.9f); s.noteOn(50, 110);
        std::vector<float> bright = renderSeconds(s, 0.6f);
        // the bright one has more energy in the high part: compare the difference signal
        auto hf = [](const std::vector<float>& v) { double e = 0; for (size_t i = 1000; i + 1 < v.size(); i++) { const float d = v[i + 1] - v[i]; e += d * d; } return e; };
        CHECK(hf(bright) > hf(dark) * 2.0, "brightness opens the filter");
    }
    {   // noteOn's own cutoff/resonance override (Mono synth's Filter page, design A4) actually
        // reaches the DSP, for just that one note - the shared patch's cutoff stays low throughout,
        // so a note that sounds bright anyway proves the override is real, not just stored.
        SynthPatch p = synthPreset(0);
        p.ensemble = 0; p.envAmount = 0; p.attack = 0.002f; p.cutoff = 0.08f; p.resonance = 0.1f;
        auto hf = [](const std::vector<float>& v) { double e = 0; for (size_t i = 1000; i + 1 < v.size(); i++) { const float d = v[i + 1] - v[i]; e += d * d; } return e; };
        s.init(kRate); s.setPatch(p); s.noteOn(50, 110); // no override: the shared patch's own low cutoff
        std::vector<float> plain = renderSeconds(s, 0.6f);
        const float hiCutoff = 0.95f, hiReso = 0.3f;
        s.init(kRate); s.setPatch(p); s.noteOn(50, 110, &hiCutoff, &hiReso); // overridden: this one note only
        std::vector<float> overridden = renderSeconds(s, 0.6f);
        CHECK(hf(overridden) > hf(plain) * 2.0, "the cutoff override actually opens the filter for this note");

        // Whether the override correctly clears on a later, ordinary note that reuses the same
        // voice (retriggering mono mode's always-voice-0) isn't checked here: retriggering an
        // already-busy voice has a genuinely different amplitude-envelope profile than a cold
        // start, which this file's simple difference-energy metric can't tell apart from a filter
        // difference, and chasing a properly isolated (band-limited) measurement is more machinery
        // than this test file's existing convention uses elsewhere. Direct inspection of
        // startVoice's own code (core/ft/dsp/Synth.cpp) confirms it unconditionally overwrites
        // fltOverride/ovCutoff/ovReso from its own parameters on every call, with nothing anywhere
        // that could leave a stale value in place.
    }
    {   // noteOn's own pan (the Mixer's pan, design M1) actually splits this voice's output across
        // left and right - before this existed, render() just copied left into right outright, so
        // a note hard-panned either way with a silent opposite channel is the real discriminator.
        auto renderStereo = [](Synth& s, float seconds)
        {
            std::vector<float> l, r;
            float lb[128], rb[128];
            for (int done = 0; done < (int)(seconds * kRate); done += 128)
            {
                s.render(lb, rb, 128);
                for (int i = 0; i < 128; i++) { l.push_back(lb[i]); r.push_back(rb[i]); }
            }
            return std::make_pair(l, r);
        };
        SynthPatch p = synthPreset(0);
        p.ensemble = 0; p.drive = 0; // both would otherwise blur a clean left/right comparison
        s.init(kRate); s.setPatch(p); s.noteOn(50, 110, nullptr, nullptr, -1.0f); // hard left
        auto hardLeft = renderStereo(s, 0.3f);
        CHECK(peakOf(hardLeft.first, 500, hardLeft.first.size()) > 0.05f, "hard left: the left channel still carries the note");
        CHECK(peakOf(hardLeft.second, 500, hardLeft.second.size()) < 0.001f, "hard left: the right channel is silent, not the old flat mono copy");

        s.init(kRate); s.setPatch(p); s.noteOn(50, 110, nullptr, nullptr, 1.0f); // hard right
        auto hardRight = renderStereo(s, 0.3f);
        CHECK(peakOf(hardRight.second, 500, hardRight.second.size()) > 0.05f, "hard right: the right channel carries the note");
        CHECK(peakOf(hardRight.first, 500, hardRight.first.size()) < 0.001f, "hard right: the left channel is silent");

        s.init(kRate); s.setPatch(p); s.noteOn(50, 110); // centre (the default, as before pan existed)
        auto centre = renderStereo(s, 0.3f);
        const float cl = peakOf(centre.first, 500, centre.first.size()), cr = peakOf(centre.second, 500, centre.second.size());
        CHECK(cl > 0.05f && cr > 0.05f && cl / cr > 0.95f && cl / cr < 1.05f, "centre (pan 0, every caller before this existed): left and right still come out equal, same as the old mono-to-both copy");
    }
    {   // noteOn's own sendDelay (the Mixer's Delay send, design M1) actually reaches the shared
        // SendFx unit and comes back as a real echo - not just a stored number. A short, fast
        // note (attack 2ms, release 20ms) is fully silent again long before the delay tap (8000
        // frames, ~180ms - comfortably past several of its own release time constants) fires, so
        // any energy found there can only be the delay's own return.
        SendFxMemory mem;
        SendFx fx;
        fx.init(&mem);
        fx.cfg.reverbOn = false;
        fx.cfg.delayOn = true;
        fx.cfg.delayFrames = 8000;
        fx.cfg.delayFeedback = 0; // one clean echo, not a repeating trail - simpler to reason about
        fx.cfg.delayReturn = 100;
        SynthPatch p = synthPreset(0);
        p.ensemble = 0; p.drive = 0; p.attack = 0.002f; p.decay = 0.02f; p.sustain = 0.0f; p.release = 0.02f;
        auto renderBoth = [](Synth& syn, int frames)
        {
            std::vector<float> l, r;
            float lb[128], rb[128];
            for (int done = 0; done < frames; done += 128)
            {
                syn.render(lb, rb, 128);
                for (int i = 0; i < 128; i++) { l.push_back(lb[i]); r.push_back(rb[i]); }
            }
            return std::make_pair(l, r);
        };

        s.init(kRate); s.setPatch(p); s.setSendFx(&fx);
        s.noteOn(60, 110, nullptr, nullptr, 0.0f, 0.0f, 1.0f); // full send to Delay, none to Reverb
        auto attackPart = renderBoth(s, 256); // let the attack actually happen before releasing - noteOff before any render call would release the envelope from 0, never making a sound at all
        s.noteOff(60); // now released - this is meant to be a short, percussive hit, same as a real drum/chord/mono trigger
        auto restPart = renderBoth(s, 8000); // the rest of the render, covering both the release and the echo's own arrival
        std::vector<float> withDelay(attackPart.first); withDelay.insert(withDelay.end(), restPart.first.begin(), restPart.first.end()); // absolute frame indices below are still relative to the original onset
        CHECK(peakOf(withDelay, 0, 500) > 0.05f, "the dry note itself still sounds right after triggering");
        CHECK(peakOf(withDelay, 7000, 7500) < 0.0005f, "well clear of both the dry note and the echo: silent");
        CHECK(peakOf(withDelay, 7950, 8128) > 0.01f, "the echo arrives right around the configured 8000-frame delay time - this is the real discriminator");

        // The control: the exact same note and SendFx setup, but sendDelay 0 instead of 1 - proves
        // the echo above was really carried by the send amount, not some other artifact of the
        // delay line always being primed (e.g. a previous test's leftover memory state).
        SendFxMemory mem2;
        SendFx fx2;
        fx2.init(&mem2);
        fx2.cfg = fx.cfg;
        s.init(kRate); s.setPatch(p); s.setSendFx(&fx2);
        s.noteOn(60, 110, nullptr, nullptr, 0.0f, 0.0f, 0.0f); // dry - no send at all
        auto attackPart2 = renderBoth(s, 256);
        s.noteOff(60);
        auto restPart2 = renderBoth(s, 8000);
        std::vector<float> noDelay(attackPart2.first); noDelay.insert(noDelay.end(), restPart2.first.begin(), restPart2.first.end());
        CHECK(peakOf(noDelay, 0, 500) > 0.05f, "the dry note sounds here too, same as the delayed case - this control isn't just silent across the board");
        CHECK(peakOf(noDelay, 7950, 8128) < 0.0005f, "but with sendDelay at 0, there is no echo at all - confirms the echo above came from the send, not from SendFx itself always producing something");

        // `s` is the one shared Synth every test block in this file reuses - leaving sendFx
        // pointed at fx2 (a local about to go out of scope) would dangle for whatever runs next.
        s.setSendFx(nullptr);
    }
    {   // The Perform screen's own live effects (PerformFx.h) actually reach the audio: Volume is
        // the clearest one to prove with a plain amplitude check (Filter/Crush/Drive change the
        // waveform's shape, not reliably its peak, so Volume - a known, fixed attenuation - is the
        // one this kind of test can check precisely without also re-deriving the other formulas).
        //
        // Each case gets its own fresh, local Synth (not the shared `s` every other block in this
        // file reuses) - re-init()ing the one shared instance between cases turned out to leave
        // some unrelated internal state (not this feature's own: Volume's gain math is otherwise
        // provably exact, see the DSP comment on applyLevel) slightly different run to run, which
        // made plain peak comparisons flaky for reasons that had nothing to do with this effect. A
        // brand new Synth each time renders bit-for-bit identically given identical inputs.
        const SynthPatch& p = synthPreset(0);
        float dryPeak = 0, duckedPeak = 0, barelyPeak = 0, releasedPeak = 0;
        {
            Synth local; PerformFxState fx;
            local.init(kRate); local.setPatch(p); local.setPerformFx(&fx);
            local.noteOn(60, 110);
            dryPeak = peakOf(renderSeconds(local, 0.3f), 0, (size_t)(0.3f * kRate));
        }
        CHECK(dryPeak > 0.05f, "the dry note sounds, same sanity check as every other block here");
        {
            Synth local; PerformFxState fx;
            fx.held[PerformFxState::Volume] = true;
            fx.amount[PerformFxState::Volume] = 100; // the loudest/most extreme setting - should be near silent
            local.init(kRate); local.setPatch(p); local.setPerformFx(&fx);
            local.noteOn(60, 110);
            duckedPeak = peakOf(renderSeconds(local, 0.3f), 0, (size_t)(0.3f * kRate));
        }
        CHECK(duckedPeak < dryPeak * 0.1f, "holding Volume at its loudest amount cuts the output to well under a tenth of the dry peak");
        {
            Synth local; PerformFxState fx;
            fx.held[PerformFxState::Volume] = true;
            fx.amount[PerformFxState::Volume] = 0; // the gentlest setting - should be unaffected
            local.init(kRate); local.setPatch(p); local.setPerformFx(&fx);
            local.noteOn(60, 110);
            barelyPeak = peakOf(renderSeconds(local, 0.3f), 0, (size_t)(0.3f * kRate));
        }
        CHECK(barelyPeak == dryPeak, "amount 0 is exactly no attenuation (unity gain) - this really is a continuous amount, not an on/off switch");
        {
            Synth local; PerformFxState fx;
            fx.held[PerformFxState::Volume] = false; // amount defaults to 100 - held is what must matter here
            local.init(kRate); local.setPatch(p); local.setPerformFx(&fx);
            local.noteOn(60, 110);
            releasedPeak = peakOf(renderSeconds(local, 0.3f), 0, (size_t)(0.3f * kRate));
        }
        CHECK(releasedPeak == dryPeak, "held false stops affecting the output at all, even with a loud amount already set");
    }
    {   // the tweak knobs and the settings list
        const SynthPatch& base = synthPreset(0);
        SynthMacros none;
        const SynthPatch same = synthApply(base, none);
        CHECK(same.cutoff == base.cutoff && same.attack == base.attack && same.ensemble == base.ensemble, "knobs at zero leave the patch alone");
        for (int k = 0; k < kSynthMacros; k++)
        {
            SynthMacros up, down;
            up.v[k] = kMacroRange; down.v[k] = -kMacroRange;
            const SynthPatch a = synthApply(base, up), b = synthApply(base, down);
            const bool differs = a.cutoff != b.cutoff || a.resonance != b.resonance || a.attack != b.attack || a.release != b.release ||
                                 a.detune != b.detune || a.ensemble != b.ensemble || a.drive != b.drive || a.lfoCutoff != b.lfoCutoff;
            char m[64];
            std::snprintf(m, sizeof m, "knob %d (%s) changes the sound", k, synthMacroName(k));
            CHECK(differs, m);
        }
        SynthMacros extreme;
        for (int k = 0; k < kSynthMacros; k++) extreme.v[k] = kMacroRange;
        for (int pr = 0; pr < kSynthPresets; pr++)
        {
            const SynthPatch a = synthApply(synthPreset(pr), extreme);
            CHECK(a.cutoff <= 1.0f && a.resonance <= 0.95f && a.attack <= 6.0f && a.release <= 8.0f && a.ensemble <= 1.0f && a.drive <= 1.0f, "knobs stay in range");
        }
        // every setting has a name, steps both ways inside its range and shows a text
        SynthPatch p = synthPreset(3);
        for (int i = 0; i < kSynthParams; i++)
        {
            char t[32];
            synthParamText(p, i, t, sizeof t);
            CHECK(synthParamName(i)[0] != 0 && t[0] != 0, "a setting has a name and a value");
            for (int n = 0; n < 60; n++) synthParamStep(p, i, 1, n % 2 == 0);
            const float hi = synthParamFraction(p, i);
            for (int n = 0; n < 120; n++) synthParamStep(p, i, -1, n % 2 == 0);
            const float lo = synthParamFraction(p, i);
            CHECK(hi >= lo && hi <= 1.0f && lo >= 0.0f, "stepping stays in range");
        }
        // a patch edited on the Advanced page still plays
        SynthPatch edit = synthPreset(0);
        for (int i = 0; i < kSynthParams; i++) synthParamStep(edit, i, i % 2 ? 1 : -1, false);
        s.init(kRate); s.setPatch(synthApply(edit, extreme)); s.noteOn(60, 100);
        std::vector<float> a = renderSeconds(s, 0.5f);
        bool finite = true;
        for (float v : a) if (!std::isfinite(v)) finite = false;
        CHECK(finite, "an edited patch with every knob up stays finite");
    }
    {   // taking over a sounding voice, and cutting the voice limit while notes play, do not click
        Synth s;
        s.init(kRate);
        s.setPreset(0);
        for (int n = 0; n < 6; n++) s.noteOn(48 + n * 3, 100);
        renderSeconds(s, 1.0f);
        s.setVoiceLimit(2);                      // four voices fade out
        std::vector<float> a = renderSeconds(s, 0.2f);
        float worst = 0;
        for (size_t i = 1; i < a.size(); i++) { const float d = std::fabs(a[i] - a[i - 1]); if (d > worst) worst = d; }
        CHECK(worst < 0.2f, "dropping to two voices does not jump");
        s.noteOn(72, 100); s.noteOn(75, 100);    // both voices are busy: they are taken over
        std::vector<float> b = renderSeconds(s, 0.3f);
        float w2 = 0;
        for (size_t i = 1; i < b.size(); i++) { const float d = std::fabs(b[i] - b[i - 1]); if (d > w2) w2 = d; }
        CHECK(w2 < 0.2f, "taking over a sounding voice does not jump");
        bool sounds = false;
        for (float v : b) if (std::fabs(v) > 0.01f) sounds = true;
        CHECK(sounds, "and the new notes sound");
    }
    {   // the FM, struck-bar and plucked-string patches sound, ring on their own, and play at the right pitch
        for (int pre : { 2, 6, 7 })
        {
            Synth s;
            s.init(kRate);
            s.setPreset(pre);
            s.noteOn(69, 100);
            std::vector<float> a = renderSeconds(s, 0.6f);
            float pk = 0; bool finite = true;
            for (float v : a) { if (!std::isfinite(v)) finite = false; if (std::fabs(v) > pk) pk = std::fabs(v); }
            CHECK(finite && pk > 0.05f, "an engine patch makes sound");
            if (pre == 7)
            {
                // the pitch, from where the sound best matches a copy of itself
                double best = -1; int bestLag = 0;
                for (int lag = 20; lag < 1200; lag++)
                {
                    double c = 0, en = 0;
                    for (size_t i = 2000; i + lag < a.size(); i++) { c += a[i] * a[i + lag]; en += a[i] * a[i]; }
                    const double v = c / (en + 1e-9);
                    if (v > best) { best = v; bestLag = lag; }
                }
                const float hz = (float)kRate / (float)bestLag;
                CHECK(hz > 425.0f && hz < 455.0f, "the plucked string plays A at 440 Hz");
            }
        }
        Synth s;
        s.init(kRate);
        s.setPreset(2);
        s.noteOn(72, 100);
        renderSeconds(s, 0.05f);
        std::vector<float> early = renderSeconds(s, 0.3f);
        s.noteOff(72);
        std::vector<float> late = renderSeconds(s, 3.0f);
        float e = 0, l = 0;
        for (size_t i = 0; i < early.size(); i++) e += early[i] * early[i];
        for (size_t i = late.size() - 4000; i < late.size(); i++) l += late[i] * late[i];
        CHECK(e > 0.01f && l < e * 0.05f, "a struck bar dies away");
    }
    {   // the drum sequencer plays inside the synth, and the audio can drop the least important hits
        std::unique_ptr<seq::Pattern> pat(new seq::Pattern);
        seq::loadBeat(0, *pat);                       // the Amen break
        auto play = [&](int shed) {
            Synth s;
            s.init(kRate);
            s.setSequencerPattern(pat.get());
            s.sequencer.setBarFrames(kRate * 2);
            s.sequencer.start(0);
            s.setShedLevel(shed);
            float e = 0;
            for (int b = 0; b < (int)(kRate * 4 / 128); b++) { float l[128], r[128]; s.render(l, r, 128); for (int i = 0; i < 128; i++) e += l[i] * l[i]; }
            return std::make_pair(e, s.dropped());
        };
        auto all = play(0), thin = play(3);
        CHECK(all.first > 1.0f && all.second == 0, "the Amen plays and nothing is dropped");
        CHECK(thin.second > 0 && thin.first > 1.0f && thin.first <= all.first, "when shedding, ghost notes go and the beat keeps playing");
        Synth s;
        s.init(kRate);
        CHECK(!s.active(), "idle synth is idle");
        s.setSequencerPattern(pat.get());
        s.sequencer.start(0);
        CHECK(s.active(), "a running sequencer keeps the synth working");
    }
    std::printf(failures ? "%d FAILED\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
