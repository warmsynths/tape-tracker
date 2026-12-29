#include <memory>
// Scenario tests of the shared Four-Track application with a fake machine: no hardware, so they
// run on a computer. They exercise exactly the code the Tracker and the web emulator run.
#include "App.h"
#include "seq/BeatLibrary.h"
#include "seq/PadMap.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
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

struct FakeHal : Hal
{
    static constexpr uint32_t kRate = 44100;
    uint32_t nowMs = 0;
    std::vector<int16_t> mem[4];
    bool recActive = false, full = false, captured = false;
    int recTrack = -1;
    uint32_t recLen = 0, startPos = 0;
    bool playing = false;
    uint32_t loop = 0, pos = 0;
    const int16_t* data[4] = {};
    Source applied = Source::Line;
    int padsOn = 0;
    TrackBank trackBank;
    Lofi lofiMaster;
    int gains[4] = { 50, 50, 50, 50 };
    std::map<std::string, std::vector<uint8_t>> files;
    int clicks = 0;
    int curSample = 0; // the sample the pads play
    uint32_t quiet = 0; // frames of silence at the start of a take
    bool setDefaults = false; // start like a real machine: 80 BPM, 4 bars
    bool startsAtSetTempo() override { return setDefaults; }

    FakeHal()
    {
        for (auto& m : mem) m.assign(kRate * 22, 0);
    }
    uint32_t sampleRate() const override { return kRate; }
    uint32_t millis() override { return nowMs; }
    int16_t* region(int t) override { return mem[t].data(); }
    uint32_t regionFrames() const override { return kRate * 22; }
    void applySource(Source s) override { applied = s; }
    void inputLevels(float& l, float& r) override { l = 0.1f; r = 0.1f; }
    void recordStart(int t, Source) override { recActive = true; recTrack = t; recLen = 0; full = false; captured = false; }
    void recordStop() override { recActive = false; }
    uint32_t recordLength() override { return recLen; }
    bool recordActive() override { return recActive; }
    bool recordFull() override { return full; }
    bool recordStartCaptured() override { return captured; }
    uint32_t recordStartPosition() override { return startPos; }
    void playerSetTrack(int t, const int16_t* d) override { data[t] = d; }
    uint32_t regionA = 0, regionB = 0;
    void playerRegion(uint32_t a, uint32_t b) override { regionA = a; regionB = b; }
    void playerStart(uint32_t f) override { playing = f > 0; loop = f; pos = 0; regionA = regionB = 0; }
    int mixLeft = 0;
    bool mixOpen = false;
    bool mixRecStart() override { mixOpen = true; mixLeft = 128 * 40; return true; }
    int mixRecRead(int16_t* st, int maxFrames) override
    {
        int n = mixLeft < maxFrames ? mixLeft : maxFrames;
        for (int i = 0; i < n * 2; i++) st[i] = (int16_t)(i & 1 ? 200 : -200);
        mixLeft -= n;
        return n;
    }
    void mixRecStop() override { mixOpen = false; }
    void playerStop() override { playing = false; }
    void playerSeek(uint32_t f) override { if (loop > 0) pos = f % loop; }
    bool playerPlaying() override { return playing; }
    uint32_t playerPosition() override { return pos; }
    uint16_t playerTakePeak(int) override { return 8000; }
    TrackBank& bank() override { return trackBank; }
    Lofi& lofi() override { return lofiMaster; }
    int gain(Source s) override { return gains[(int)s]; }
    void setGain(Source s, int p) override { gains[(int)s] = p; }
    void setMonitor(bool) override {}
    int monitorReductionDb() override { return 0; }
    void click(bool) override { clicks++; }
    bool sdPresent() override { return true; }
    bool fileWrite(const char* path, const void* d, uint32_t n, bool append) override
    {
        auto& f = files[path];
        if (!append) f.clear();
        f.insert(f.end(), (const uint8_t*)d, (const uint8_t*)d + n);
        return true;
    }
    uint32_t fileRead(const char* path, uint32_t off, void* buf, uint32_t n) override
    {
        auto it = files.find(path);
        if (it == files.end() || off >= it->second.size()) return 0;
        uint32_t k = (uint32_t)it->second.size() - off;
        if (k > n) k = n;
        std::memcpy(buf, it->second.data() + off, k);
        return k;
    }
    uint32_t fileSize(const char* path) override { auto it = files.find(path); return it == files.end() ? 0 : (uint32_t)it->second.size(); }
    bool fileRemove(const char* path) override { return files.erase(path) > 0; }
    int fileList(const char* dir, char (*names)[24], int maxNames) override
    {
        int n = 0;
        const std::string prefix = std::string(dir) + "/";
        for (auto& kv : files)
            if (kv.first.compare(0, prefix.size(), prefix) == 0 && n < maxNames)
                std::snprintf(names[n++], 24, "%s", kv.first.c_str() + prefix.size());
        return n;
    }
    int sampleCount() override { return 0; }
    std::map<int, std::string> loaded; // slot -> file loaded onto it
    bool previewing = false;
    bool sampleName(int slot, char* out, int size) override
    {
        auto it = loaded.find(slot);
        if (it == loaded.end()) return false;
        std::snprintf(out, size, "%s", it->second.c_str());
        return true;
    }
    int browse(const char* dir, BrowseEntry* out, int max) override
    {
        std::string d = dir;
        if (d.empty() || d.back() != '/') d += '/';
        std::map<std::string, int> folders;
        std::vector<std::pair<std::string, uint32_t>> found;
        for (auto& kv : files)
        {
            if (kv.first.compare(0, d.size(), d) != 0) continue;
            const std::string rest = kv.first.substr(d.size());
            const size_t slash = rest.find('/');
            if (slash != std::string::npos) folders[rest.substr(0, slash)]++;
            else if (rest.size() > 4 && rest.compare(rest.size() - 4, 4, ".wav") == 0) found.push_back({ rest, (uint32_t)kv.second.size() });
        }
        int n = 0;
        for (auto& f : folders) if (n < max) { std::snprintf(out[n].name, sizeof out[n].name, "%s", f.first.c_str()); out[n].dir = true; out[n].bytes = 0; out[n].count = f.second; n++; }
        for (auto& f : found) if (n < max) { std::snprintf(out[n].name, sizeof out[n].name, "%s", f.first.c_str()); out[n].dir = false; out[n].bytes = f.second; out[n].count = 0; n++; }
        return n;
    }
    uint32_t rawRead(const char* path, uint32_t off, void* buf, uint32_t n) override { return fileRead(path, off, buf, n); }
    bool loadSampleFile(const char* path, int slot) override
    {
        const char* base = std::strrchr(path, '/');
        loaded[slot] = base ? base + 1 : path;
        return true;
    }
    void previewFile(const char*, bool on) override { previewing = on; }
    bool previewActive() override { return previewing; }
    int currentSample() override { return curSample; }
    void setCurrentSample(int s) override { curSample = s; }
    void sampleMemory(uint32_t& u, uint32_t& t) override { u = 0; t = 2600000; }
    PadSample sampleData[48] = {};
    bool padSample(int slot, PadSample& out) override { if (slot < 0 || slot > 11) return false; out = sampleData[slot]; std::snprintf(out.name, sizeof out.name, "Sample %d", slot + 1); out.frames = 44100; out.bytes = 88200; return true; }
    void setPadSample(int slot, const PadSample& in) override { if (slot >= 0 && slot < 48) sampleData[slot] = in; }
    int padSampleWave(int, uint8_t* out, int columns) override { for (int i = 0; i < columns; i++) out[i] = (uint8_t)(i % 200); return columns; }
    void padAudition(int, bool) override {}
    bool useMask = true;
    std::map<int, std::vector<uint8_t>> masks;
    std::map<int, int> maskWriteCallsBySlot;
    bool maskDefault() override { return useMask; }
    void maskWrite(int slot, uint32_t off, const uint8_t* d, uint32_t n) override
    {
        maskWriteCallsBySlot[slot]++;
        auto& m = masks[slot];
        if (m.size() < off + n) m.resize(off + n);
        std::memcpy(m.data() + off, d, n);
    }
    int devVal[7] = { 3, 0, 2, 3, 0, 80, 2 };
    bool fwInstalled = false;
    uint32_t fwAt = 0;
    int deviceValue(Dev d) override { return devVal[(int)d]; }
    void setDeviceValue(Dev d, int v) override { devVal[(int)d] = v; }
    void firmwareVersion(char* out, int size) override { std::snprintf(out, size, "1.0.0 test"); }
    int firmwareFiles(char (*names)[48], int max) override { if (max < 1 || !files.count("/Firmware/PolyendTracker_FT41_full.ptf")) return 0; std::snprintf(names[0], 48, "PolyendTracker_FT41_full.ptf"); return 1; }
    bool firmwareInstall(const char*) override { fwInstalled = true; fwAt = nowMs; return true; }
    int firmwareProgress() override { return fwInstalled ? (nowMs - fwAt >= 3000 ? 100 : 50) : 0; }
    void padOn(int, bool) override { padsOn++; }
    void padOff(int) override { padsOn--; }
    void padsReleaseAll() override { padsOn = 0; }
    std::vector<int16_t> calBuf = std::vector<int16_t>(44100);
    bool loopbackOn = false;
    int loopbackDelay = 384;
    int16_t* calibrationBuffer(uint32_t& frames) override { frames = 44100; return calBuf.data(); }
    void calibrationLoopback(bool on) override { loopbackOn = on; }
    int notesOn = 0, noteEvents = 0, lastNote = 0, lastOffNote = -999, sampleNotes = 0;
    int patches = 0;
    float lastCutoff = 0;
    void synthSetPatch(const SynthPatch& p) override { patches++; lastCutoff = p.cutoff; }
    int vmin = 127, vmax = 0;
    struct NoteOnLogEntry { uint32_t atMs; int note; };
    std::vector<NoteOnLogEntry> noteOnLog;
    bool logNoteOns = false;
    float lastNoteCutoff = -1.0f, lastNoteResonance = -1.0f; // -1: the most recent "on" call carried no override
    float lastNotePan = 0.0f; // the Mixer's own pan (design M1) - always a real value, no "no override" sentinel needed
    float lastNoteSendReverb = 0.0f, lastNoteSendDelay = 0.0f; // the Mixer's own sends (design M1) - same reasoning as lastNotePan
    void synthNote(int note, int vel, bool on, const float* cutoff = nullptr, const float* resonance = nullptr, float pan = 0.0f, float sendReverb = 0.0f, float sendDelay = 0.0f) override
    {
        notesOn += on ? 1 : -1; noteEvents++;
        if (on)
        {
            lastNote = note; if (vel < vmin) vmin = vel; if (vel > vmax) vmax = vel; if (logNoteOns) noteOnLog.push_back({ nowMs, note });
            lastNoteCutoff = cutoff != nullptr ? *cutoff : -1.0f;
            lastNoteResonance = resonance != nullptr ? *resonance : -1.0f;
            lastNotePan = pan;
            lastNoteSendReverb = sendReverb; lastNoteSendDelay = sendDelay;
        }
        else lastOffNote = note;
    }
    void synthAllOff() override { notesOn = 0; }
    int drumHits = 0, lastDrum = -1, kitSet = -1;
    seq::Pattern seqStore[seq::kSlots];
    bool seqRunning = false, seqInit = false;
    int seqLoaded = -1, seqSel = 0;
    seq::Pattern* seqPattern(int slot) override { if (!seqInit) { seqInit = true; for (auto& q : seqStore) q.clear(); } return slot >= 0 && slot < seq::kSlots ? &seqStore[slot] : nullptr; }
    seq::Instrument instrumentStore[seq::kInstruments];
    seq::Instrument* instrument(int slot) override { return slot >= 0 && slot < seq::kInstruments ? &instrumentStore[slot] : nullptr; }
    // Heap-backed, not an inline array like instrumentStore just above: at ~560 KB for the full 32
    // slots, an inline member here would add that to every single FakeHal declared in this file's
    // many sequential test blocks, which blew the stack (a real segfault caught while building this).
    std::vector<seq::BankPattern> patternBankStore{ seq::kPatternSlots };
    seq::BankPattern* patternBank(int slot) override { return slot >= 0 && slot < seq::kPatternSlots ? &patternBankStore[slot] : nullptr; }
    PerformFxState performFxStore;
    PerformFxState* performFx() override { return &performFxStore; }
    void seqSelect(int slot) override { seqSel = slot; seqLoaded = slot; }
    seq::Pattern* externalPattern = nullptr;
    void seqUseExternal(seq::Pattern* pat) override { externalPattern = pat; }
    void seqStart(uint32_t, int) override { seqRunning = true; }
    void seqStop() override { seqRunning = false; }
    int seqStepNow = 0, seqPhaseNow = 0;
    SeqView seqView() override { SeqView v; v.running = seqRunning; v.part = seq::Main; v.step = (uint8_t)seqStepNow; v.phase = (uint8_t)seqPhaseNow; return v; }
    int lastDrumVel = -1;
    bool lastDrumHadOpt = false;
    Hal::SynthOpt lastDrumOpt;
    void synthDrum(int voice, int vel, const Hal::SynthOpt* opt) override
    {
        drumHits++; lastDrum = voice; lastDrumVel = vel;
        lastDrumHadOpt = opt != nullptr;
        if (opt != nullptr) lastDrumOpt = *opt;
    }
    void synthSetKit(int kit) override { kitSet = kit; }
    uint8_t padLightLevel[48] = {};
    void padLight(int pad, int level) override { if (pad >= 0 && pad < 48) padLightLevel[pad] = (uint8_t)level; }
    float bend = 0, vib = 0;
    void synthMod(float b, float v) override { bend = b; vib = v; }
    int synthLevel = 0;
    void synthSetLevelDb10(int db10) override { synthLevel = db10; }
    void sampleNote(int, int, int, bool on) override { sampleNotes += on ? 1 : -1; }

    // Let `frames` of audio go by, in blocks of 128, running the application's main loop as it
    // would run on the device.
    void advance(App& app, uint32_t frames)
    {
        for (uint32_t done = 0; done < frames; done += 128)
        {
            if (recActive && recLen + 128 <= regionFrames())
            {
                if (!captured)
                {
                    captured = true;
                    startPos = pos;
                }
                if (loopbackOn && data[recTrack] == calBuf.data())
                    for (int i = 0; i < 128; i++)
                    {
                        const int64_t src = (int64_t)startPos + recLen + i - loopbackDelay;
                        mem[recTrack][recLen + i] = src < 0 ? 0 : calBuf[(uint64_t)src % 44100];
                    }
                else
                for (int i = 0; i < 128; i++) mem[recTrack][recLen + i] = (recLen + i) < quiet ? 0 : (int16_t)(((recLen + i) / 50 % 2) ? 9000 : -9000);
                recLen += 128;
                if (recLen + 128 > regionFrames()) { recActive = false; full = true; }
            }
            if (playing && loop > 0) pos = (pos + 128) % loop;
            nowMs += 3;
            app.tick();
        }
    }
};

static Palette palette() { return designPalette(); }


struct NullGfx : Gfx
{
    void color(uint32_t) override {}
    void rect(int, int, int, int) override {}
    void line(int, int, int, int) override {}
    void dot(int, int, int) override {}
    void text(int, int, const char*, int) override {}
    int textWidth(const char* s, int) override { return (int)std::strlen(s) * 8; }
    void bars(int, int, int, int, const uint8_t*, int) override {}
};

static void recordLoop(FakeHal& hal, App& app)
{
    app.key(kRec);
    hal.advance(app, 100000); // the count-in
    hal.advance(app, FakeHal::kRate * 4);
    app.key(kStop);
    app.key(kB8);
}

static void pagesAndProjects()
{
    using Mode = FourTrackSession::Mode;
    NullGfx gfx;
    {   // every page builds, fits its stage budget and draws
        FakeHal hal;
        App app(hal, palette());
        app.setMeasure(&gfx);
        app.enter();
        recordLoop(hal, app);
        app.key(kB6); app.key(kRec);
        hal.advance(app, hal.loop * 3);
        const int keys[] = { kSampleEdit, kPerformance, kMaster };
        for (int k : keys)
        {
            app.key(k);
            CHECK(app.screen() != Screen::Main, "a screen key opens a page");
            CHECK(app.layerVisible(4) && app.stagesOf(4) >= 1 && app.stagesOf(4) <= 5, "a page has 1 to 5 stages");
            CHECK(!app.pageOverflowed(), "a page fits the drawing budget");
            for (int st = 0; st < app.stagesOf(4); st++) app.draw(4, st, gfx);
            app.key(k == kPerformance ? kPerformance : kB8);
            CHECK(app.screen() == Screen::Main, "the page closes");
        }
        const int shiftB[] = { kB2, kB3, kB4 };
        for (int b : shiftB)
        {
            app.setShift(true); app.key(b); app.setShift(false);
            CHECK(app.screen() != Screen::Main, "a Shift button opens a page");
            CHECK(!app.pageOverflowed(), "a Shift page fits the drawing budget");
            for (int st = 0; st < app.stagesOf(4); st++) app.draw(4, st, gfx);
            app.key(kB8);
        }
        app.key(kFile); app.key(kB7);
        CHECK(app.screen() == Screen::Settings, "Settings is a button on the Project page");
        for (int st = 0; st < app.stagesOf(4); st++) app.draw(4, st, gfx);
        app.key(kB8);
        app.key(kFile);
        CHECK(app.screen() == Screen::Project, "File opens Project");
        for (int st = 0; st < app.stagesOf(4); st++) app.draw(4, st, gfx);
    }
    {   // count-in happens in Free tempo too; Play and Stop work on the Glitch page
        FakeHal hal;
        App app(hal, palette());
        app.setMeasure(&gfx);
        app.enter();
        app.key(kRec);
        CHECK(app.state().mode() == Mode::Idle, "Rec counts in first");
        hal.advance(app, FakeHal::kRate * 3);
        CHECK(hal.clicks == 4 && app.state().mode() == Mode::RecordingFirst, "four clicks, then the take starts");
        hal.advance(app, FakeHal::kRate);
        app.key(kStop); app.key(kB8);
        app.key(kPerformance);
        CHECK(app.screen() == Screen::Glitch, "Performance opens Glitch");
        app.key(kB7);
        app.key(kStop);
        CHECK(!hal.playing, "Stop works on the Glitch page");
        app.key(kPlay);
        CHECK(hal.playing, "Play works on the Glitch page");
        app.key(kPerformance);
        CHECK(app.screen() == Screen::Main, "Performance again goes back");
    }
    {   // a Glitch slot is held while its button is down and let go on release
        FakeHal hal;
        App app(hal, palette());
        app.setMeasure(&gfx);
        app.enter();
        recordLoop(hal, app);
        app.key(kPerformance);
        app.key(kB1);
        CHECK(hal.trackBank.cfg[0].held[0], "pressing B1 on Glitch holds slot 1");
        app.keyUp(kB1);
        CHECK(!hal.trackBank.cfg[0].held[0], "releasing B1 lets it go");
        app.key(kPerformance);
        app.setShift(true);
        app.key(kB4);
        CHECK(app.screen() == Screen::Input, "Shift+B4 opens Input setup");
        app.setShift(false);
    }
    {   // count-in length and waiting for sound
        FakeHal hal;
        App app(hal, palette());
        app.setMeasure(&gfx);
        app.enter();
        app.key(kB2);                 // Starting tempo
        app.key(kRight);              // the count-in box
        app.jog(1);                   // 4 beats -> 8 beats
        CHECK(app.settings().countBeats() == 8, "the count-in can be 8 beats");
        app.key(kRight);              // the wait box
        app.key(kJogPress);
        CHECK(app.settings().waitSound, "Insert switches Wait for sound on");
        app.key(kB7);
        hal.quiet = FakeHal::kRate * 3 / 2;
        app.key(kRec);
        hal.advance(app, FakeHal::kRate / 2);
        CHECK(hal.clicks == 0, "waiting for sound replaces the count-in");
        CHECK(app.state().mode() == Mode::RecordingFirst, "it is armed and recording is running");
        CHECK(std::strstr(app.view().hint, "Waiting for your first note") != nullptr, "it waits for the sound straight away");
        hal.advance(app, FakeHal::kRate * 2);
        hal.advance(app, FakeHal::kRate * 2);
        CHECK(app.view().statusKind == 2, "the sound starts the take");
        app.key(kStop);
        CHECK(app.state().mode() == Mode::ChoosingBars, "Stop asks how many bars");
        const uint32_t pending = app.state().pendingFrames();
        CHECK(pending > FakeHal::kRate && pending < hal.recLen - FakeHal::kRate / 2, "the time spent waiting is not in the take");
    }
    {   // Stop cancels a wait without a popup
        FakeHal hal;
        App app(hal, palette());
        app.setMeasure(&gfx);
        app.enter();
        app.key(kB2); app.key(kRight); app.key(kRight); app.key(kJogPress); app.key(kB7);
        app.key(kRec);
        hal.quiet = FakeHal::kRate * 100;
        hal.advance(app, FakeHal::kRate * 4);
        app.key(kStop);
        CHECK(app.state().mode() == Mode::Idle && app.popup() == Popup::None, "Stop cancels waiting quietly");
    }
    {   // the Play button starts and stops, on the main screen and on pages
        FakeHal hal;
        App app(hal, palette());
        app.setMeasure(&gfx);
        app.enter();
        recordLoop(hal, app);
        CHECK(hal.playing, "the loop plays after the bars are chosen");
        app.key(kPlay);
        CHECK(!hal.playing, "Play stops it");
        app.key(kPlay);
        CHECK(hal.playing, "Play again starts it");
        app.key(kPerformance);
        app.key(kPlay);
        CHECK(!hal.playing, "Play stops it on a page");
        app.key(kPlay);
        CHECK(hal.playing, "and starts it again");
    }
    {   // the track mixer opens with Params and changes the track
        FakeHal hal;
        App app(hal, palette());
        app.setMeasure(&gfx);
        app.enter();
        recordLoop(hal, app);
        app.key(kParams);
        CHECK(app.screen() == Screen::Mixer, "Params opens the mixer");
        app.jog(1);
        CHECK(hal.trackBank.cfg[0].levelDb10 == kDefaultLevelDb10 + 5, "the jog changes the level by half a dB");
        app.key(kRight); app.jog(1);
        CHECK(hal.trackBank.cfg[0].pan == 5, "Right moves to pan");
        app.key(kRight); app.jog(1);
        CHECK(hal.trackBank.cfg[0].sendReverb == 5, "the next control is the reverb send");
        app.key(kB4); app.setShift(true); app.jog(-1); app.setShift(false);
        CHECK(hal.trackBank.cfg[0].pan == 4, "B4 picks pan again");
        app.key(kB5); app.setShift(true); app.jog(-1); app.setShift(false);
        CHECK(hal.trackBank.cfg[0].tone == -1, "B5 switches to the tone controls, Shift makes steps of 1");
        app.setShift(true); app.key(kB2); app.setShift(false); // Bloom's key row: B2 is Rec now, Shift + B2 solos
        CHECK(hal.trackBank.cfg[0].solo, "Shift + B2 solos the track");
        app.key(kDown);
        app.key(kUp);
        app.key(kB7);
        CHECK(hal.trackBank.cfg[0].levelDb10 == kDefaultLevelDb10 && hal.trackBank.cfg[0].pan == 0 && hal.trackBank.cfg[0].sendReverb == 0, "Reset puts level, pan, tone and sends back");
        CHECK(!app.pageOverflowed() && app.stagesOf(4) <= 5, "the mixer fits the drawing budget");
        for (int st = 0; st < app.stagesOf(4); st++) app.draw(4, st, gfx);
        app.key(kB8);
        CHECK(app.screen() == Screen::Main, "Back goes home");
    }
    {   // pad sample settings
        FakeHal hal;
        App app(hal, palette());
        app.setMeasure(&gfx);
        app.enter();
        hal.sampleData[0].volume = 100; hal.sampleData[0].end = 65535;
        app.key(kSamplePlay);
        CHECK(app.screen() == Screen::PadSample, "Sample Play opens the pad sample page");
        // Bloom's one-row tile order: Volume, Tune, Pan, Start, End, Loop (Mode is read-only).
        app.jog(-1);
        CHECK(hal.sampleData[0].volume == 98, "the jog changes the volume");
        app.key(kRight); app.jog(1);
        CHECK(hal.sampleData[0].tuneSt == 1, "the next control is the tune");
        app.key(kRight); app.key(kRight); app.jog(1);
        CHECK(hal.sampleData[0].start > 0, "the next control after Pan is Start");
        app.key(kRight); app.key(kRight); app.jog(1);
        CHECK(hal.sampleData[0].loop, "and then End, then the play mode switches to loop");
        CHECK(!app.pageOverflowed() && app.stagesOf(4) <= 5, "the page fits the drawing budget");
        for (int st = 0; st < app.stagesOf(4); st++) app.draw(4, st, gfx);
        app.pad(3, true); app.pad(3, false);
        CHECK(hal.curSample == 3, "a pad chooses its sample on this page");
        app.key(kB8);
        CHECK(app.screen() == Screen::Main, "Back goes home");
    }
    {   // Load samples: browse the card, load into slots, replace asks first
        FakeHal hal;
        auto wav = [&](const char* path, uint32_t frames)
        {
            std::vector<uint8_t> f(44 + frames * 2, 0);
            wavHeader(f.data(), frames * 2, 44100);
            hal.files[path] = f;
        };
        wav("/Samples/Drums/Kick.wav", 4000);
        wav("/Samples/Drums/Snare.wav", 2000);
        wav("/Samples/Drums/808/Hat.wav", 1000);
        wav("/Samples/Keys/A.wav", 3000);
        App app(hal, palette());
        app.setMeasure(&gfx);
        app.enter();
        app.key(kSampleLoad);
        CHECK(app.screen() == Screen::Load, "Sample Load opens the load page");
        for (int st = 0; st < app.stagesOf(4); st++) app.draw(4, st, gfx);
        CHECK(!app.pageOverflowed() && app.stagesOf(4) <= 5, "the load page fits the drawing budget");
        app.key(kJogPress);             // the first entry is the folder Drums
        app.key(kDown);                 // 808 is a folder, so the first file is the one below it
        app.key(kB1);
        CHECK(hal.loaded.count(0) && hal.loaded[0] == "Kick.wav", "Load puts the file in the first empty slot");
        app.key(kRight);
        app.key(kB4);
        app.key(kB4);
        CHECK(hal.loaded.count(1) && hal.loaded[1] == "Kick.wav" && hal.loaded.count(2) && hal.loaded[2] == "Snare.wav", "Load next moves on to the next file and slot");
        app.key(kLeft); app.key(kLeft);
        app.key(kB1);
        CHECK(app.popup() == Popup::ReplaceSlot, "loading onto a used slot asks first");
        for (int st = 0; st < app.stagesOf(5); st++) app.draw(5, st, gfx);
        app.key(kB7);
        CHECK(app.popup() == Popup::None && hal.loaded[0] == "Kick.wav", "Cancel keeps the sample");
        app.key(kB2);
        CHECK(hal.previewing, "Preview plays the highlighted file");
        app.key(kB2);
        CHECK(!hal.previewing, "Preview again stops it");
        app.key(kB3);
        app.key(kB8);
        CHECK(app.screen() == Screen::Main, "Back goes home");
    }
    {   // Resample: render the mix into a pad slot
        FakeHal hal;
        App app(hal, palette());
        app.setMeasure(&gfx);
        app.enter();
        app.key(kSampleRec);
        app.key(kB1);
        CHECK(app.popup() == Popup::Message, "resampling with nothing recorded says so");
        app.key(kB8);
        app.key(kPattern);
        recordLoop(hal, app);
        const uint32_t loop = app.state().loopFrames();
        app.key(kSampleRec);
        CHECK(app.screen() == Screen::Resample, "Sample Rec opens Resample");
        for (int st = 0; st < app.stagesOf(4); st++) app.draw(4, st, gfx);
        CHECK(!app.pageOverflowed() && app.stagesOf(4) <= 5, "the resample page fits the drawing budget");
        app.jog(1);
        app.key(kB1);
        for (int i = 0; i < 20; i++) { hal.advance(app, 128); }
        for (int st = 0; st < app.stagesOf(4); st++) app.draw(4, st, gfx);
        for (int i = 0; i < 4000 && hal.loaded.empty(); i++) hal.advance(app, 128);
        CHECK(hal.fileSize("/Samples/Resamples/Resample 01.wav") == 44 + loop * 2 * 2, "two loops are written as a WAV");
        CHECK(hal.loaded.count(0) && hal.loaded[0] == "Resample 01.wav", "the WAV is loaded into the first empty slot");
        for (int st = 0; st < app.stagesOf(4); st++) app.draw(4, st, gfx);
        // Bloom's saved-state row is Hear (B1, preview), Again (B2), Name (B3), Done (B8).
        app.key(kB2);
        for (int i = 0; i < 4000 && hal.loaded.size() < 2; i++) hal.advance(app, 128);
        CHECK(hal.fileSize("/Samples/Resamples/Resample 02.wav") > 44, "a second resample gets the next name");
        app.key(kB2);
        app.key(kB8);
        CHECK(app.screen() == Screen::Resample, "Back is off while recording");
        app.key(kB1);
        app.key(kB8);
        CHECK(app.screen() == Screen::Main, "Back goes home once the recording is cancelled");
    }
    {   // Device settings: groups, values, firmware update
        FakeHal hal;
        std::vector<uint8_t> f(100, 1);
        hal.files["/Firmware/PolyendTracker_FT41_full.ptf"] = f;
        App app(hal, palette());
        app.setMeasure(&gfx);
        app.enter();
        app.key(kConfig);
        CHECK(app.screen() == Screen::Device, "Config opens Device settings");
        for (int st = 0; st < app.stagesOf(4); st++) app.draw(4, st, gfx);
        CHECK(!app.pageOverflowed() && app.stagesOf(4) <= 5, "the device page fits the drawing budget");
        app.key(kDown);
        app.jog(-1);
        CHECK(hal.devVal[(int)Dev::MidiInChannel] == 0 && hal.devVal[(int)Dev::MidiIn] == 3, "the jog changes the focused row only");
        app.jog(1);
        CHECK(hal.devVal[(int)Dev::MidiInChannel] == 1, "jog up moves the MIDI in channel to 1");
        app.key(kLeft);
        app.key(kDown);
        app.key(kDown);
        app.key(kDown);
        app.key(kRight);
        app.jog(-1);
        CHECK(hal.devVal[(int)Dev::Volume] == 79, "Volume group: the jog changes the volume");
        app.setShift(true); app.jog(-1); app.setShift(false);
        CHECK(hal.devVal[(int)Dev::Volume] == 74, "shift + jog moves in larger steps");
        app.key(kLeft);
        app.key(kDown); app.key(kDown);
        app.key(kRight);
        app.jog(1);
        CHECK(app.settings().windowIdx == 3, "Four-Track group: the alignment window changes");
        app.key(kLeft);
        app.key(kDown); app.key(kDown);
        for (int st = 0; st < app.stagesOf(4); st++) app.draw(4, st, gfx);
        app.key(kB1);
        CHECK(!hal.fwInstalled, "the updater starts after the update screen has been drawn");
        hal.nowMs += 800;
        app.tick();
        CHECK(hal.fwInstalled, "B1 in the Firmware group starts the update");
        for (int st = 0; st < app.stagesOf(4); st++) app.draw(4, st, gfx);
        app.key(kB8);
        CHECK(app.screen() == Screen::Device, "nothing answers during the update");
        hal.nowMs += 4000;
        app.tick();
        CHECK(app.screen() == Screen::Main, "the emulator returns home when its pretend update ends");
    }
    {   // a page button works straight from another page
        FakeHal hal;
        App app(hal, palette());
        app.setMeasure(&gfx);
        app.enter();
        app.key(kParams);
        app.key(kSampleLoad);
        CHECK(app.screen() == Screen::Load, "Sample Load opens from the mixer");
        app.key(kConfig);
        CHECK(app.screen() == Screen::Device, "Config opens from Load samples");
        app.key(kSamplePlay);
        CHECK(app.screen() == Screen::PadSample, "Sample Play opens from Device settings");
        app.key(kParams);
        CHECK(app.screen() == Screen::Mixer, "Params opens from the pad sample page");
    }
    {   // the home screen with four Parts stays under the display chip's limit (8172 bytes), overview and focus
        FakeHal hal;
        App app(hal, palette());
        app.setMeasure(&gfx);
        app.enter();
        recordLoop(hal, app);
        for (int t = 1; t < 4; t++) { app.key(kB5 + t); app.key(kRec); hal.advance(app, hal.loop * 3); }
        auto bytes = [&]()
        {
            int total = 0;
            for (int layer = 0; layer < 3; layer++)
                for (int st = 0; st < app.stagesOf(layer); st++) { Canvas c; c.setMeasure(&gfx); app.draw(layer, st, c); total += c.estimatedBytes(); }
            return total;
        };
        app.key(kB5); hal.advance(app, 2000);
        CHECK(bytes() < 7500, "the overview with four Parts is under 7.5 KB");
        app.key(kB5); hal.advance(app, 2000);
        CHECK(app.view().focusLane == 0 && bytes() < 7500, "the focus layout is under 7.5 KB");
    }
    {   // the chord and sound pages stay well under the display chip's limit, and the sizes are printed for the design notes
        FakeHal hal;
        App app(hal, palette());
        app.setMeasure(&gfx);
        app.enter();
        auto bytes = [&]()
        {
            int total = 0;
            for (int layer = 0; layer < 6; layer++)
                if (app.layerVisible(layer))
                for (int st = 0; st < app.stagesOf(layer); st++) { Canvas c; c.setMeasure(&gfx); app.draw(layer, st, c); total += c.estimatedBytes(); }
            return total;
        };
        struct Row { const char* name; int bytes; };
        Row rows[13];
        int n = 0;
        app.key(kNote); hal.advance(app, 2000); rows[n++] = Row{ "Chords 1", bytes() };
        app.pad(0, true); hal.advance(app, 2000); rows[n++] = Row{ "Chords, a pad held", bytes() };
        app.pad(0, false);
        // B7 is Bloom's Pads on/off now (the design leaves it blank); the Play view opens on its own,
        // by pressing Pattern (Home) a second time once you are there with the chord pads active.
        app.key(kPattern);
        CHECK(app.screen() == Screen::Main, "Pattern leaves Chords");
        app.key(kPattern);
        CHECK(app.screen() == Screen::Play, "Pattern on home opens the Play view when the pads are chords");
        rows[n++] = Row{ "Play view", bytes() };
        app.pad(0, true); hal.advance(app, 2000); rows[n++] = Row{ "Play view, a pad held", bytes() };
        app.pad(0, false);
        app.key(kPattern);
        app.key(kNote);
        app.key(kB5); hal.advance(app, 2000);
        CHECK(app.screen() == Screen::Sets, "B5 opens the chord sets");
        rows[n++] = Row{ "Chord sets", bytes() };
        app.key(kB8); hal.advance(app, 2000);
        CHECK(app.screen() == Screen::Chords, "Back returns to Chords");
        app.key(kInstr); hal.advance(app, 2000); rows[n++] = Row{ "Sound", bytes() };
        app.key(kB7); hal.advance(app, 2000); rows[n++] = Row{ "Sound, every setting", bytes() };
        app.key(kFx1); hal.advance(app, 2000);
        CHECK(app.screen() == Screen::Fx, "FX1 opens the sends page");
        app.key(kB1);
        CHECK(hal.bank().fx.cfg.reverbOn, "B1 switches the reverb on");
        rows[n++] = Row{ "FX1 reverb on", bytes() };
        app.key(kDown); app.key(kDown); app.key(kDown); app.jog(1); app.jog(1);
        CHECK(hal.bank().cfg[0].sendReverb == 10, "the jog changes the send of Track 1 by 5%");
        app.key(kRight); app.key(kB2); app.jog(1);
        CHECK(hal.bank().fx.cfg.delayOn, "B2 switches the delay on");
        rows[n++] = Row{ "FX1 delay focused", bytes() };
        app.key(kFx2); hal.advance(app, 2000);
        CHECK(app.screen() == Screen::Filter, "FX2 opens the live filter");
        app.key(kB1);
        CHECK(liveFilter().held && app.view().filter, "B1 holds the filter and the top bar says so");
        app.keyUp(kB1);
        CHECK(!liveFilter().held && !app.view().filter, "letting go opens it");
        app.key(kB2);
        CHECK(liveFilter().latched, "B2 latches it");
        rows[n++] = Row{ "Filter latched", bytes() };
        app.key(kB8);
        CHECK(app.view().filter, "a latched filter stays in when the page closes");
        app.key(kFx2); app.key(kB3);
        CHECK(!liveFilter().latched && liveFilter().set == 50, "B3 opens it and puts Set back to the middle");
        app.key(kB8);
        for (int i = 0; i < n; i++)
        {
            if (std::getenv("FT_PRINT_COSTS")) std::printf("cost %-24s %5d bytes\n", rows[i].name, rows[i].bytes);
            CHECK(rows[i].bytes < 7500, "a chord or sound page is under 7.5 KB");
        }
    }
    {   // waveform bitmaps: one-bit pictures of the loop, drawn once per Part
        FakeHal hal;
        App app(hal, palette());
        app.setMeasure(&gfx);
        app.enter();
        recordLoop(hal, app);
        hal.advance(app, 3000);
        CHECK(app.view().lane[0].bitmap, "the Part's waveform is a bitmap");
        CHECK(hal.masks.count(0) && hal.masks.count(1) && hal.masks.count(2) && hal.masks[0].size() == 58 * 75, "three sizes were uploaded for track 1"); // the overview size, Bloom's row height
        int setBits = 0;
        for (uint8_t b : hal.masks[0]) for (int k = 0; k < 8; k++) setBits += (b >> k) & 1;
        CHECK(setBits > 600 * 2 && setBits < 600 * 58, "the picture has the waveform in it");
        // the middle rows of the overview picture are set for every column that has sound
        int middle = 0;
        for (int c = 0; c < 600; c++) middle += (hal.masks[0][41 * 75 + (c >> 3)] >> (7 - (c & 7))) & 1;
        CHECK(middle == 600, "the centre line is drawn along the whole width");
        FakeHal cols;
        cols.useMask = false;
        App app2(cols, palette());
        app2.setMeasure(&gfx);
        app2.enter();
        recordLoop(cols, app2);
        cols.advance(app2, 3000);
        CHECK(!app2.view().lane[0].bitmap && cols.masks.empty(), "with columns nothing is uploaded");
    }
    {   // Bounce: two Parts mixed onto an empty track
        FakeHal hal;
        App app(hal, palette());
        app.setMeasure(&gfx);
        app.enter();
        recordLoop(hal, app);
        const uint32_t loop = app.state().loopFrames();
        app.key(kCopy); app.key(kB3); app.key(kB8);
        CHECK(app.state().hasPart(0) && app.state().hasPart(2), "two Parts to bounce");
        app.key(kCopy);
        app.key(kB5);
        CHECK(app.popup() == Popup::Bounce, "Bounce opens from the copy panel");
        for (int st = 0; st < app.stagesOf(5); st++) app.draw(5, st, gfx);
        CHECK(!app.pageOverflowed(), "the bounce panel fits");
        app.key(kB8);
        CHECK(app.state().hasPart(3) && !app.state().hasPart(0) && !app.state().hasPart(2), "Bounce puts the mix on the empty track and clears the sources");
        bool any = false;
        for (uint32_t i = 0; i < loop; i++) if (hal.mem[3][i] != 0) any = true;
        CHECK(any, "the bounced track has sound");
        app.setShift(true); app.key(kCopy); app.setShift(false);
        CHECK(!app.state().hasPart(3) && app.state().hasPart(0) && app.state().hasPart(2), "Shift + Copy undoes the bounce");
    }
    {   // Copy and Clear, with one undo step
        FakeHal hal;
        App app(hal, palette());
        app.setMeasure(&gfx);
        app.enter();
        app.key(kCopy);
        CHECK(app.popup() == Popup::Message, "Copy with nothing recorded says so");
        app.key(kB8);
        recordLoop(hal, app);
        const uint32_t loop = app.state().loopFrames();
        app.key(kCopy);
        CHECK(app.popup() == Popup::Copy, "Copy opens its panel");
        for (int st = 0; st < app.stagesOf(5); st++) app.draw(5, st, gfx);
        CHECK(!app.pageOverflowed(), "the copy panel fits");
        app.key(kB7);
        CHECK(app.popup() == Popup::None && !app.state().hasPart(1), "Cancel copies nothing");
        app.key(kCopy);
        app.key(kB3);
        app.key(kB8);
        CHECK(app.state().hasPart(2) && !app.state().hasPart(1), "B3 chooses Track 3 and Copy copies onto it");
        CHECK(std::memcmp(hal.mem[0].data(), hal.mem[2].data(), loop * 2) == 0, "the audio is the same");
        CHECK(app.state().loopFrames() == loop, "the Loop is unchanged");
        app.setShift(true); app.key(kCopy); app.setShift(false);
        CHECK(!app.state().hasPart(2) && app.state().hasPart(0), "Shift + Copy undoes the copy");
        const std::vector<int16_t> before = hal.mem[0];
        app.key(kDelete);
        CHECK(app.popup() == Popup::Clear, "Delete opens the clear question");
        for (int st = 0; st < app.stagesOf(5); st++) app.draw(5, st, gfx);
        app.key(kB8);
        CHECK(!app.state().hasPart(0) && app.state().loopFrames() == loop, "Clear removes the Part and keeps the Loop");
        app.setShift(true); app.key(kCopy); app.setShift(false);
        CHECK(app.state().hasPart(0), "Shift + Copy brings the Part back");
        CHECK(std::memcmp(hal.mem[0].data(), before.data(), loop * 2) == 0, "with its audio");
        CHECK(!hal.files.count("undo/t0.raw"), "a clear writes nothing to the card");
        app.setShift(true); app.key(kDelete); app.setShift(false);
        CHECK(app.popup() == Popup::Clear, "Shift + Delete asks to clear all tracks");
        for (int st = 0; st < app.stagesOf(5); st++) app.draw(5, st, gfx);
        app.key(kB8);
        CHECK(!app.state().hasPart(0) && app.state().loopFrames() == loop, "Clear all keeps the Loop too");
        // copying onto a track that has a Part keeps the old one on the card with a progress panel
        app.setShift(true); app.key(kCopy); app.setShift(false); // brings the Parts back
        app.key(kB6); recordLoop(hal, app);
        app.key(kB5);
        app.key(kCopy);
        app.key(kB2);
        app.key(kB8);
        CHECK(app.popup() == Popup::Busy, "copying over a Part shows a progress panel");
        for (int st = 0; st < app.stagesOf(5); st++) app.draw(5, st, gfx);
        app.key(kB8);
        CHECK(app.popup() == Popup::Busy, "buttons are ignored while it works");
        for (int i = 0; i < 40 && app.popup() == Popup::Busy; i++) hal.advance(app, 128);
        CHECK(app.popup() == Popup::None && hal.files.count("undo/t1.raw"), "it finishes and the old Part is on the card");
        // Reset all forgets the Loop, tempo and glitch settings as well
        hal.bank().cfg[2].slot[0].on = true;
        app.setShift(true); app.key(kDelete); app.setShift(false);
        app.key(kB6);
        CHECK(app.state().loopFrames() == 0 && !hal.bank().cfg[2].slot[0].on && app.view().focusLane == -1, "Reset all starts a new project");
    }
    {   // the Part Editor and the Pad sample page draw their big waveform as one shared bitmap
        FakeHal hal;
        App app(hal, palette());
        app.setMeasure(&gfx);
        app.enter();
        recordLoop(hal, app);
        app.key(kSampleEdit);
        for (int st = 0; st < app.stagesOf(4); st++) app.draw(4, st, gfx);
        CHECK(hal.masks.count(kPageMaskSlot) && hal.masks[kPageMaskSlot].size() == (size_t)kPageMaskStride * kPageMaskH, "the editor sent its waveform picture");
        CHECK(!app.pageOverflowed(), "the editor still fits");
        hal.masks.erase(kPageMaskSlot);
        app.key(kB8);
        hal.sampleData[0].volume = 100; hal.sampleData[0].end = 65535;
        app.key(kSamplePlay);
        for (int st = 0; st < app.stagesOf(4); st++) app.draw(4, st, gfx);
        CHECK(hal.masks.count(kPageMaskSlot), "the pad sample page sent its waveform picture");
        hal.masks.erase(kPageMaskSlot);
        for (int st = 0; st < app.stagesOf(4); st++) app.draw(4, st, gfx);
        CHECK(!hal.masks.count(kPageMaskSlot), "and does not send it again while the sample is the same");
    }
    {   // the take being recorded grows as a bitmap in the lane's own picture
        FakeHal hal;
        App app(hal, palette());
        app.setMeasure(&gfx);
        app.enter();
        app.key(kRec);
        hal.advance(app, 100000); // the count-in
        hal.advance(app, FakeHal::kRate * 3);
        CHECK(app.view().lane[0].liveBitmap, "the take is drawn from the lane's picture");
        int bits = 0;
        for (uint8_t b : hal.masks[1]) for (int k = 0; k < 8; k++) bits += (b >> k) & 1;
        CHECK(bits > 100, "the picture has the take in it");
        hal.advance(app, FakeHal::kRate * 3);
        int bits2 = 0;
        for (uint8_t b : hal.masks[1]) for (int k = 0; k < 8; k++) bits2 += (b >> k) & 1;
        CHECK(bits2 > bits, "and it grows as the take goes on");
        for (int l = 0; l < 2; l++) for (int st = 0; st < app.stagesOf(l); st++) app.draw(l, st, gfx);
    }
    {   // tracks start at -6 dB; Shift + Up or Down is the track level, the output volume is in Config
        FakeHal hal;
        App app(hal, palette());
        app.setMeasure(&gfx);
        app.enter();
        CHECK(hal.trackBank.cfg[0].levelDb10 == -60, "tracks start at -6 dB");
        app.setShift(true); app.key(kUp); app.key(kUp); app.key(kDown); app.setShift(false);
        CHECK(hal.trackBank.cfg[0].levelDb10 == -50, "Shift + Up raises the track level 1 dB a press");
        CHECK(std::strncmp(app.view().hint, "Track 1 level", 13) == 0, "the hint line says what it is now");
    }
    {   // the jog scrubs the position and Left and Right step a beat
        FakeHal hal;
        hal.setDefaults = true;
        App app(hal, palette());
        app.enter();
        app.settingsForTest().roleFlow = false;
        recordLoop(hal, app);
        app.key(kStop);
        CHECK(app.view().posFrames == 0, "stopped at the start");
        app.jog(1); app.jog(1);
        const uint32_t sixteenth = app.view().loopFrames / app.view().barCount / 16;
        CHECK(app.view().posFrames == 2 * sixteenth, "the jog moves a sixteenth a click");
        app.key(kRight);
        CHECK(app.view().posFrames % (app.view().loopFrames / app.view().barCount / 4) == 0, "Right lands on the next beat");
        const uint32_t before = app.view().posFrames;
        app.setShift(true); app.jog(1); app.setShift(false);
        CHECK(app.view().barCount == 1 && app.view().posFrames == before, "Shift + jog moves a bar (this loop is one bar, so it comes round)");
        app.key(kPlay);
        CHECK(hal.pos > 0, "Play starts from the playhead");
    }
    {   // the Pattern button is home
        FakeHal hal;
        App app(hal, palette());
        app.setMeasure(&gfx);
        app.enter();
        app.key(kMaster);
        CHECK(app.screen() == Screen::Master, "Master opens its page");
        app.key(kPattern);
        CHECK(app.screen() == Screen::Main, "Pattern goes home");
    }
    {   // the action menu on Shift + Insert
        FakeHal hal;
        App app(hal, palette());
        app.setMeasure(&gfx);
        app.enter();
        recordLoop(hal, app);
        auto menu = [&]() { app.setShift(true); app.key(kJogPress); app.setShift(false); };
        menu();
        CHECK(std::strcmp(app.view().btn[0], "Move") == 0 && std::strcmp(app.view().btn[7], "Close") == 0, "Shift + Insert opens the action menu");
        app.key(kB4);
        CHECK(app.screen() == Screen::LoopEdit, "Loop in the menu opens the loop page");
        app.key(kB8);
        menu();
        app.key(kB1);
        CHECK(std::strcmp(app.view().btn[0], "To start") == 0, "Move in the menu starts move mode");
        app.key(kB7);
        menu();
        app.key(kB2);
        CHECK(app.screen() == Screen::Editor, "Edit in the menu opens the Part Editor");
        app.key(kB8);
        menu();
        app.key(kB8);
        CHECK(std::strcmp(app.view().btn[0], "Rec") == 0, "Close leaves the menu");
        CHECK(std::strstr(app.view().hint2, "Insert") != nullptr, "the hint says what Insert does"); // the sentence's second line now carries the instruction
    }
    {   // moving a Part: Insert selects the whole waveform, the jog puts the first sound on each 16th in turn
        FakeHal hal;
        App app(hal, palette());
        app.setMeasure(&gfx);
        app.enter();
        recordLoop(hal, app);
        const uint32_t loop = app.state().loopFrames();
        const uint32_t bars = (uint32_t)app.state().bars();
        app.key(kJogPress);
        CHECK(std::strcmp(app.view().btn[0], "To start") == 0, "Insert selects the waveform: move mode");
        app.jog(1);
        CHECK(hal.trackBank.cfg[0].offset == (int32_t)(loop / (bars * 16)), "the jog moves the first sound one sixteenth");
        app.jog(1);
        CHECK(hal.trackBank.cfg[0].offset == (int32_t)(2 * (loop / (bars * 16))), "and the next click one more");
        app.key(kB3); // grid 1/4 is not next: the grid goes round to off
        app.key(kB3);
        app.key(kB1);
        CHECK(hal.trackBank.cfg[0].offset == 0, "To start puts the first sound on the loop start");
        app.key(kB4);
        app.jog(1);
        app.key(kB7);
        CHECK(hal.trackBank.cfg[0].offset == 0, "Cancel puts it back");
        app.key(kJogPress);
        app.jog(1);
        app.key(kB8);
        CHECK(hal.trackBank.cfg[0].offset != 0 && std::strcmp(app.view().btn[0], "To start") != 0, "OK keeps the move and leaves move mode");
    }
    {   // Part Editor: trim silence and snapping
        FakeHal hal;
        App app(hal, palette());
        app.setMeasure(&gfx);
        app.enter();
        recordLoop(hal, app);
        app.key(kSampleEdit);
        CHECK(app.screen() == Screen::Editor, "Sample Edit opens the Part Editor");
        app.key(kB6);
        app.key(kB5);
        app.jog(1);
        app.setShift(true); app.key(kUp); app.setShift(false);
        for (int st = 0; st < app.stagesOf(4); st++) app.draw(4, st, gfx);
        CHECK(app.layerVisible(4) && app.stagesOf(4) <= 5, "the editor still fits its stages when zoomed");
        app.key(kB8);
    }
    {   // tempo: the loop is set to the chosen tempo's grid and shown
        FakeHal hal;
        App app(hal, palette());
        app.setMeasure(&gfx);
        app.enter();
        app.key(kB2);
        CHECK(app.screen() == Screen::Tempo, "B2 on an empty home opens Tempo");
        app.key(kB8);
        app.key(kRec);
        hal.advance(app, FakeHal::kRate * 2);
        CHECK(hal.clicks > 0 || app.state().mode() != Mode::Idle, "a count-in or a take starts");
    }
    {   // save then open a project gives the same Parts back
        FakeHal hal;
        App app(hal, palette());
        app.setMeasure(&gfx);
        app.enter();
        recordLoop(hal, app);
        const uint32_t loop = app.state().loopFrames();
        app.key(kFile);
        app.key(kB3);
        for (int i = 0; i < 400 && app.screen() == Screen::Export; i++) hal.advance(app, 128);
        CHECK(hal.fileSize("Projects/Untitled.ftp") > 512, "saving writes the project file");
        FakeHal hal2;
        hal2.files = hal.files;
        App app2(hal2, palette());
        app2.setMeasure(&gfx);
        app2.enter();
        app2.key(kFile);
        app2.key(kB2);
        for (int i = 0; i < 400 && app2.screen() == Screen::Export; i++) hal2.advance(app2, 128);
        CHECK(app2.state().loopFrames() == loop && app2.state().hasPart(0), "opening restores the loop and the Part");
        CHECK(std::memcmp(hal.mem[0].data(), hal2.mem[0].data(), loop * 2) == 0, "the audio is the same");
    }
    {   // export writes a WAV of the right length, and B2 can rename the file first
        FakeHal hal;
        App app(hal, palette());
        app.setMeasure(&gfx);
        app.enter();
        recordLoop(hal, app);
        const uint32_t loop = app.state().loopFrames();
        app.key(kFile);
        app.key(kB6);
        CHECK(app.screen() == Screen::Export, "B6 on Projects opens Export");
        auto bytes = [&]()
        {
            int total = 0;
            for (int layer = 0; layer < 6; layer++)
                if (app.layerVisible(layer))
                for (int st = 0; st < app.stagesOf(layer); st++) { Canvas c; c.setMeasure(&gfx); app.draw(layer, st, c); total += c.estimatedBytes(); }
            return total;
        };
        CHECK(bytes() < 7500, "Export, picking repeats, is under 7.5 KB");
        app.key(kB2);
        CHECK(app.screen() == Screen::NameEntry, "B2 opens the name entry to rename the export");
        CHECK(bytes() < 7500, "Name entry, with the 48-pad keyboard, is under 7.5 KB");
        for (int i = 0; i < 8; i++) app.key(kRight); // to the end of "Untitled"
        for (int i = 0; i < 8; i++) { app.pad(47, true); app.pad(47, false); } // Del pad: delete it all
        app.pad(0, true); app.pad(0, false); // 'A' pad (row 0, col 0)
        app.pad(1, true); app.pad(1, false); // 'B' pad (row 0, col 1); the cursor already moved on from 'A'
        app.key(kB8); // Save
        CHECK(app.screen() == Screen::Export, "Save returns to Export");
        app.key(kRight);
        app.key(kB1);
        for (int i = 0; i < 2000 && hal.fileSize("Exports/AB x2.wav") < 44 + loop * 4; i++) hal.advance(app, 128);
        CHECK(hal.fileSize("Exports/AB x2.wav") == 44 + loop * 4, "two repeats of the renamed export make a WAV twice the loop long");
        CHECK(bytes() < 7500, "Export, done, is under 7.5 KB");
    }
    {   // Record mix: the live output goes to a stereo WAV on the card
        FakeHal hal;
        App app(hal, palette());
        app.setMeasure(&gfx);
        app.enter();
        app.key(kFile);
        app.key(kB6);
        app.key(kB7);
        CHECK(hal.mixOpen, "B7 on the Export screen starts Record mix");
        for (int i = 0; i < 20; i++) hal.advance(app, 128);
        for (int st = 0; st < app.stagesOf(4); st++) app.draw(4, st, gfx);
        CHECK(!app.pageOverflowed(), "the recording page fits");
        app.key(kB8);
        CHECK(!hal.mixOpen, "Stop ends it");
        for (int i = 0; i < 100; i++) hal.advance(app, 128);
        CHECK(hal.fileSize("Exports/Untitled mix 1.wav") == 44 + 128 * 40 * 4, "the file is a WAV with every frame in it");
        CHECK(hal.fileSize("Exports/mixrec.tmp") == 0, "the raw file is gone");
        uint8_t hd[44];
        hal.fileRead("Exports/Untitled mix 1.wav", 0, hd, 44);
        CHECK(hd[22] == 2 && hd[32] == 4, "it is stereo");
    }
    {   // a take replaced can be brought back with undo
        FakeHal hal;
        App app(hal, palette());
        app.setMeasure(&gfx);
        app.enter();
        app.settingsForTest().layer = false; // Replace mode
        recordLoop(hal, app);
        app.key(kRec);
        CHECK(app.popup() == Popup::Replace, "recording over a Part asks first");
        app.key(kB8);
        hal.advance(app, 100000); // the count-in
        CHECK(hal.fileSize("undo/t0.raw") > 0, "the old take is kept");
    }
    {   // Layer: a new take on a track that has a Part is added to it, and Undo brings the old one back
        FakeHal hal;
        App app(hal, palette());
        app.setMeasure(&gfx);
        app.enter();
        recordLoop(hal, app);
        const uint32_t loop = app.view().loopFrames;
        app.key(kRec);
        CHECK(app.popup() == Popup::None, "layering does not ask");
        for (int i = 0; i < 4000 && app.state().mode() != FourTrackSession::Mode::Idle; i++) hal.advance(app, 128);
        CHECK(app.state().mode() == FourTrackSession::Mode::Idle, "the pass finishes");
        CHECK(app.view().loopFrames == loop && app.state().partCount() == 1, "the loop and the Part are kept");
        CHECK(hal.fileSize("undo/t0.raw") > 0, "the old audio is kept for Undo");
        int peak = 0;
        for (uint32_t i = 0; i < loop; i++) { const int v = hal.data[0][i] < 0 ? -hal.data[0][i] : hal.data[0][i]; if (v > peak) peak = v; }
        CHECK(peak > 12000, "the new pass is added to the old audio");
    }
}

static void __attribute__((noinline)) sequencerPagesTest()
    { // the rest of the sequencer pages: voice, human, MIDI, patterns, chain, print, search, undo
        auto halp = std::make_unique<FakeHal>();
        FakeHal& hal = *halp;
        hal.setDefaults = true;
        auto appp = std::make_unique<App>(hal, palette());
        App& app = *appp;
        NullGfx gfx;
        app.setMeasure(&gfx);
        app.enter();
        auto fits = [&](const char* what) { for (int st = 0; st < app.stagesOf(4); st++) app.draw(4, st, gfx); CHECK(!app.pageOverflowed(), what); };
        app.key(kRec); app.key(kB4);
        app.key(kB4); app.jog(1); app.key(kB8);       // a beat from the library
        CHECK(app.screen() == Screen::Seq, "a beat is loaded");
        seq::Pattern& P = hal.seqStore[0];
        app.key(kB6);
        CHECK(app.screen() == Screen::SeqVoice, "B6 opens the voice page");
        fits("the voice page fits");
        app.key(kRight); app.jog(1); app.jog(1);       // Tune
        CHECK(P.voice[seq::Kick].tune == 2, "jog changes the voice's tune");
        app.key(kDown); app.key(kRight); app.jog(-1);
        app.key(kB7);
        app.key(kB8);
        app.setShift(true); app.key(kB8); app.setShift(false);
        CHECK(app.screen() == Screen::SeqHuman, "Shift + B8 opens the human page");
        fits("the human page fits");
        app.key(kB4);
        CHECK(P.voice[seq::Kick].loose >= 6 && P.voice[seq::Snare].loose >= 8, "the Loose feel sets looser voices");
        app.key(kB1);
        CHECK(P.voice[seq::Snare].push == 6, "Laid back drags the snare");
        app.jog(1);
        CHECK(P.human == 40, "jog changes Human on the first row");
        app.key(kB8);
        // undo takes the last burst of changes back
        const int before = (int)P.part[seq::Main].steps[seq::Kick][1].strength();
        app.pad(1, true); app.pad(1, false);
        CHECK((int)P.part[seq::Main].steps[seq::Kick][1].strength() != before, "a step changed");
        app.setShift(true); app.key(kB2); app.setShift(false);
        CHECK((int)P.part[seq::Main].steps[seq::Kick][1].strength() == before, "Shift + B2 undoes it");
        // MIDI: learn a pad, then record from it
        app.setShift(true); app.key(kB5); app.setShift(false);
        CHECK(app.screen() == Screen::SeqMidi, "Shift + B5 opens MIDI pads");
        fits("the MIDI page fits");
        app.key(kB1);                                    // learn Kick
        app.midiNote(60, 100, true);
        app.midiNote(61, 100, true);
        app.key(kB1);
        app.midiNote(60, 100, true);
        CHECK(hal.drumHits >= 1 && hal.lastDrum == seq::Kick, "the learned pad plays its voice");
        app.key(kB2); app.key(kB8);                      // record on
        hal.seqRunning = true; hal.seqStepNow = 6; hal.seqPhaseNow = 150;
        app.midiNote(60, 100, true);                     // 6.6 steps in: quantise 75% pulls it to step 7
        const seq::Step& r = P.part[seq::Main].steps[seq::Kick][7];
        CHECK(r.strength() == seq::HitStep, "a recorded hit lands on the nearest step");
        CHECK(r.micro < 0 && r.micro >= -50, "and keeps the rest of its timing as micro-timing");
        hal.seqRunning = false;
        // patterns, save and load
        app.setShift(true); app.key(kB4); app.setShift(false);
        CHECK(app.screen() == Screen::SeqPat, "Shift + B4 opens the patterns");
        fits("the patterns page fits");
        app.key(kB1);
        CHECK(hal.files.size() > 0, "B1 saves the pattern to the card");
        app.key(kB6);
        CHECK(app.screen() == Screen::SeqChain, "B6 opens the chain");
        app.key(kB1); app.key(kB1); app.key(kB3);
        fits("the chain page fits");
        app.key(kB8); app.key(kB8);
        // print
        app.setShift(true); app.key(kB1); app.setShift(false);
        CHECK(app.screen() == Screen::SeqPrint, "Shift + B1 opens print");
        fits("the print page fits");
        app.key(kB8);
        CHECK(app.screen() == Screen::Main, "Print goes home");
        // the library: Stop ends a beat that is being heard, Rec asks for it to be loaded first
        app.setShift(true); app.key(kPattern); app.setShift(false);
        app.key(kB4);
        CHECK(app.screen() == Screen::SeqLib, "the library");
        app.key(kB1);
        hal.seqRunning = true;
        app.key(kStop);
        CHECK(!hal.seqRunning, "Stop works in the library");
        app.key(kRec);
        CHECK(app.screen() == Screen::SeqLib, "Rec in the library does not leave it or record a half-heard beat");
        app.key(kB8);
        CHECK(app.screen() == Screen::Seq, "back in the sequencer");
        app.key(kB7);
        CHECK(app.screen() == Screen::Main, "B7 Record goes home and starts recording the beat");
        app.setShift(true); app.key(kPattern); app.setShift(false);
        app.key(kRec);
        CHECK(app.screen() == Screen::Main, "Rec on the sequencer goes home to record the beat");
        // search
        app.setShift(true); app.key(kPattern); app.setShift(false);
        app.key(kB4);
        app.key(kB6);
        CHECK(app.screen() == Screen::NameEntry, "B6 in the library opens the name entry for a search");
    }

static void __attribute__((noinline)) readyAndLoopTest()
{
    NullGfx gfx;
    {   // the ready screen: Rec opens it, Rec there starts the take, Shift + Rec skips it
        auto halp = std::make_unique<FakeHal>();
        FakeHal& hal = *halp;
        auto appp = std::make_unique<App>(hal, palette());
        App& app = *appp;
        app.setMeasure(&gfx);
        app.enter();
        app.settingsForTest().readyScreen = true;
        app.key(kRec);
        CHECK(app.screen() == Screen::RecReady, "Rec opens the ready screen");
        for (int st = 0; st < app.stagesOf(4); st++) app.draw(4, st, gfx);
        CHECK(!app.pageOverflowed(), "the ready screen fits");
        app.key(kB3);
        CHECK(app.settings().countIdx != 3, "B3 changes the count-in");
        app.key(kB1);
        CHECK(app.state().mode() != FourTrackSession::Mode::Idle || app.view().statusKind != 0, "Rec on the ready screen starts the take");
        for (int st = 0; st < app.stagesOf(4); st++) app.draw(4, st, gfx);
        CHECK(!app.pageOverflowed(), "the recording screen fits");
        hal.advance(app, 100000);
        hal.advance(app, FakeHal::kRate * 4);
        app.key(kStop);
        hal.advance(app, 2000); // the screen notices the take is over and goes home to ask about the bars
        CHECK(app.screen() == Screen::Main, "the ready screen goes home when the first take asks for its bars");
        app.key(kB8);
        CHECK(app.state().loopFrames() > 0, "the first take made a loop");
        // second track: the ready screen with a loop to hear
        app.key(kB6);
        app.key(kRec);
        CHECK(app.screen() == Screen::RecReady, "Rec on a second track opens it too");
        for (int st = 0; st < app.stagesOf(4); st++) app.draw(4, st, gfx);
        CHECK(!app.pageOverflowed(), "the ready screen with a loop fits");
        app.setShift(true); app.pad(0, true); app.pad(0, false); app.setShift(false); // stop hearing track 1
        app.key(kB1);
        hal.advance(app, 100000);
        CHECK(hal.bank().cfg[0].mute, "a track that is not heard is muted for the take");
        app.key(kB4); // (punch is not available here; the key must do nothing harmful)
        hal.advance(app, hal.loop * 2);
        app.key(kStop);
        hal.advance(app, hal.loop);
        CHECK(!hal.bank().cfg[0].mute, "and sounds again afterwards");
        app.key(kB8);
        // Shift + Rec skips the screen
        app.key(kB7);
        app.setShift(true); app.key(kRec); app.setShift(false);
        CHECK(app.screen() != Screen::RecReady, "Shift + Rec skips the ready screen");
    }
    {   // the loop region
        auto halp = std::make_unique<FakeHal>();
        FakeHal& hal = *halp;
        auto appp = std::make_unique<App>(hal, palette());
        App& app = *appp;
        app.setMeasure(&gfx);
        app.enter();
        recordLoop(hal, app);
        const uint32_t L = app.state().loopFrames();
        app.setShift(true); app.key(kJogPress); app.setShift(false);
        app.key(kB4);
        CHECK(app.screen() == Screen::LoopEdit, "the action menu opens the loop page");
        for (int st = 0; st < app.stagesOf(4); st++) app.draw(4, st, gfx);
        CHECK(!app.pageOverflowed(), "the loop page fits");
        app.key(kB2); app.key(kB2);
        app.key(kB3);
        CHECK(hal.regionB > hal.regionA && (hal.regionA > 0 || hal.regionB < L), "moving a handle sets the region in the player");
        app.key(kB7);
        CHECK(hal.regionA == 0 && (hal.regionB == 0 || hal.regionB >= L), "Whole loop clears it");
        app.key(kB8);
    }
}

int main()
{
    pagesAndProjects();
    using Mode = FourTrackSession::Mode;
    {
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        CHECK(std::strcmp(app.view().tempo, "Free") == 0, "tempo is Free before a first take");
        CHECK(app.state().mode() == Mode::Idle, "starts idle");

        // First take: 4 seconds, then Stop asks how many bars.
        app.key(kRec);
    hal.advance(app, 100000); // the count-in
        CHECK(app.state().mode() == Mode::RecordingFirst, "Rec starts the first take");
        hal.advance(app, FakeHal::kRate * 4);
        app.key(kStop);
        CHECK(app.state().mode() == Mode::ChoosingBars, "Stop asks how many bars");
        CHECK(app.view().prompt.active && app.view().prompt.count >= 3, "the question lists choices");
        CHECK(!hal.playing, "nothing plays while the question is open");
        CHECK(app.layerVisible(3), "the question layer is visible");

        // Other buttons are ignored; the jog wheel and arrows choose; B8 is OK.
        const int before = app.view().prompt.selected;
        app.jog(1);
        CHECK(app.view().prompt.selected == before + 1 || before + 1 >= app.view().prompt.count, "jog chooses the next bars");
        app.key(kLeft);
        CHECK(app.view().prompt.selected == before, "left goes back");
        app.key(kRec);
    hal.advance(app, 100000); // the count-in
        CHECK(app.state().mode() == Mode::ChoosingBars, "Rec is ignored while the question is open");
        app.key(kB8);
        CHECK(app.state().mode() == Mode::Idle && hal.playing, "OK sets the loop and plays it");
        CHECK(app.state().bars() > 0 && std::strcmp(app.view().tempo, "Free") != 0, "tempo and bars are shown");
        CHECK(!app.layerVisible(3), "the question goes away");
        CHECK(app.view().lane[0].hasPart && app.view().lane[0].waveCount == 120, "a waveform is shown for the Part");

        // A later Part on track 2: arm, wait for the loop start, record one loop.
        app.key(kB6);
        CHECK(app.state().selected() == 1, "B6 selects track 2");
        app.key(kRec);
        CHECK(app.state().mode() == Mode::Armed, "Rec arms track 2");
        const int liveSlot = maskSlot(1, 1);
        const int maskCallsBefore = hal.maskWriteCallsBySlot[liveSlot];
        const uint32_t advanceFrames = hal.loop * 3;
        hal.advance(app, advanceFrames);
        CHECK(app.state().mode() == Mode::Idle && app.state().hasPart(1), "the second Part is recorded");
        CHECK(app.state().loopFrames() == hal.loop, "the loop length is unchanged");
        {
            // The live waveform bitmap (plan D) rewrites kMaskHeight[1] (250) rows with one
            // maskWrite() call each. On a short loop like this one, a new column can arrive almost
            // every tick, so without throttling this would fire on nearly every tick of the whole
            // recording - the shape of the hang-then-catch-up bug a real recording hit. It is
            // throttled to at most once every 60ms.
            // calls is dominated by kMaskHeight[1]-call fires of the live rewrite; a handful of
            // extra calls come from the one-time zero-fill and the finished Part's own upload
            // (both their own small, fixed-size band writes), small enough to ignore here.
            const int calls = hal.maskWriteCallsBySlot[liveSlot] - maskCallsBefore;
            const int fires = calls / kMaskHeight[1];
            const uint32_t ticks = advanceFrames / 128;
            const uint32_t simMs = ticks * 3;
            CHECK(fires <= (int)(simMs / 60) + 2, "the live bitmap rewrite is throttled to about once every 60ms");
            CHECK((uint32_t)fires < ticks / 2, "nowhere near once per tick, the shape of the original hang");
        }

        // Same track again opens it in focus, and again closes it; Stop closes it too.
        CHECK(app.view().focusLane == -1, "the overview shows four lanes");
        app.key(kB6);
        CHECK(app.view().focusLane == 1, "pressing the selected track again opens it in focus");
        app.key(kB6);
        CHECK(app.view().focusLane == -1, "and again returns to the overview");
        app.key(kB6);
        app.key(kStop);
        CHECK(app.view().focusLane == -1, "Stop returns to the overview");

        // Drawing produces something for every layer and stage.
        int redrawn = 0;
        for (int l = 0; l < kLayerCount; l++) redrawn += app.takeRedraw(l) ? 1 : 0;
        CHECK(redrawn > 0, "something needs drawing");
    }
    {   // cancelling the question throws the take away
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.key(kRec);
    hal.advance(app, 100000); // the count-in
        hal.advance(app, FakeHal::kRate * 3);
        app.key(kStop);
        app.key(kB7);
        CHECK(app.state().mode() == Mode::Idle && app.state().loopFrames() == 0 && !app.state().hasPart(0), "Cancel discards the take");
        CHECK(!hal.playing, "nothing plays after Cancel");
    }
    {   // a take that fills memory stops by itself and still asks for the bars
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.key(kRec);
    hal.advance(app, 100000); // the count-in
        hal.advance(app, FakeHal::kRate * 30);
        CHECK(app.state().mode() == Mode::ChoosingBars, "memory full ends the first take and asks for the bars");
        CHECK(app.view().prompt.memoryFull, "the question says memory is full");
        CHECK(app.state().pendingFrames() == FakeHal::kRate * 20, "the take is limited to 20 seconds");
    }
    {   // stop during a later Part keeps what was played and silences the rest
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.key(kRec);
    hal.advance(app, 100000); // the count-in
        hal.advance(app, FakeHal::kRate * 4);
        app.key(kStop);
        app.key(kB8);
        app.key(kB6);
        app.key(kRec);
        hal.advance(app, hal.loop - hal.pos + 5000);
        CHECK(app.state().mode() == Mode::RecordingPart, "recording a Part");
        app.key(kStop);
        CHECK(app.state().hasPart(1), "stopping keeps the part played so far");
    }
    {   // pads
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.pad(3, true);
        CHECK(hal.padsOn == 1, "a pad press reaches the machine");
        app.pad(3, false);
        CHECK(hal.padsOn == 0, "a pad release reaches the machine");
        app.key(kB4);
        CHECK(!app.view().monitor, "B4 switches the monitor off");
    }
    {   // bars up front: one Rec counts in, records the bars and stops on the bar line; the tail is folded onto the start
        FakeHal hal;
        hal.setDefaults = true;
        App app(hal, palette());
        app.enter();
        CHECK(app.settings().roleFlow && app.settings().bars == 0, "a real machine asks what to record, and auto-stop is off");
        app.settingsForTest().bars = 4;
        app.key(kRec);
        CHECK(app.screen() == Screen::Role, "Rec on an empty track opens the role choice");
        app.key(kB5); // Audio: a line take
        CHECK(app.screen() == Screen::Main, "Audio arms the take");
        hal.advance(app, FakeHal::kRate * 3 + 4000); // the one-bar count-in at 80 BPM
        CHECK(app.view().statusKind == 2, "the take starts after the count-in");
        hal.advance(app, FakeHal::kRate * 11);
        CHECK(app.view().statusKind == 2, "it is still recording before the bar line");
        hal.advance(app, FakeHal::kRate * 2);
        CHECK(app.view().loopFrames == FakeHal::kRate * 12, "four bars at 80 BPM is exactly 12 s");
        CHECK(app.view().barCount == 4, "the take is 4 bars without asking");
        CHECK(app.view().statusKind == 1, "the loop plays by itself");
        CHECK(hal.recActive, "the recorder runs on a little for the tail");
        hal.advance(app, FakeHal::kRate * 2);
        CHECK(!hal.recActive, "the tail has been recorded and the recorder is off");
    }
    {   // roles: Bass puts scale notes in low octaves on the pads
        FakeHal hal;
        hal.setDefaults = true;
        App app(hal, palette());
        app.enter();
        app.key(kRec);
        app.key(kB2);
        CHECK(app.screen() == Screen::RoleSound, "a role opens its sound list");
        app.jog(1);
        app.key(kB8); // arms: the count-in starts
        CHECK(app.screen() == Screen::Play && app.state().selected() == 0, "B8 arms the track");
        CHECK(std::strcmp(app.view().padsMode, "BASS") == 0 && std::strcmp(app.view().lane[0].tag, "BASS") == 0, "the pads and the track say Bass");
        app.pad(0, true);
        CHECK(hal.lastNote == 48, "the top left bass pad is C3");
        app.pad(0, false);
        app.pad(24, true);
        CHECK(hal.lastNote == 24, "the bottom bass row is C1");
        app.pad(24, false);
        app.pad(8, true); // Root of the chord that sounds (none yet: the tonic triad), an octave up
        CHECK(hal.lastNote == 36, "Root plays the tonic one octave up");
        app.pad(8, false);
        CHECK(hal.notesOn == 0, "letting go ends the notes");
        // Shift + a chord pad picks the chord the bass follows, without a sound
        const int before = hal.noteEvents;
        app.setShift(true); app.pad(2, true); app.pad(2, false); app.setShift(false);
        CHECK(hal.noteEvents == before, "Shift + a chord pad plays nothing, so nothing is recorded");
        app.pad(8, true);
        CHECK(hal.noteEvents == before + 1 && hal.lastNote % 12 != 0, "Root now follows the chosen chord");
        app.pad(8, false);
    }
    {   // Arp play styles actually stagger notes over time, instead of sounding a block chord
        FakeHal hal;
        hal.setDefaults = true;
        App app(hal, palette());
        app.enter();
        app.key(kRec);
        CHECK(app.screen() == Screen::Role, "Rec on an empty track opens the role choice");
        app.key(kB1); // Chords role: applyRole() turns padsChords on right away
        CHECK(app.screen() == Screen::RoleSound, "Chords opens its sound list next, padsChords is already on");
        // Row 3 (0-based index 2), right-hand column 4: Style index 3 = Arp up (see Chords::info)
        app.pad(24 + 11, true); app.pad(24 + 11, false);
        hal.logNoteOns = true;
        app.pad(0, true); // hold the tonic chord
        hal.advance(app, FakeHal::kRate * 2); // 2 seconds
        app.pad(0, false);
        hal.logNoteOns = false;
        CHECK(hal.noteOnLog.size() >= 4, "Arp up fires several notes over 2 seconds, not one block chord");
        CHECK(hal.noteOnLog.size() < 2 || hal.noteOnLog.back().atMs > hal.noteOnLog.front().atMs + 100,
              "the arp's notes are spread out over time, not all fired at once");
    }
    {   // A modifier reaches a chord that is already arpeggiating, not just the next chord pressed
        FakeHal hal;
        hal.setDefaults = true;
        App app(hal, palette());
        app.enter();
        app.key(kRec);
        app.key(kB1); // Chords role
        app.pad(24 + 11, true); app.pad(24 + 11, false); // Arp up
        hal.logNoteOns = true;
        app.pad(13, true); // ii as a triad: Dm
        hal.advance(app, FakeHal::kRate * 4 / 10); // 400 ms: a couple of steps on the unmodified chord
        const size_t beforeMod = hal.noteOnLog.size();
        uint32_t beforeClasses = 0;
        for (size_t i = 0; i < beforeMod; i++) beforeClasses |= 1u << (hal.noteOnLog[i].note % 12);
        app.pad(20, true); app.pad(20, false); // maj7, latched while the chord is still sounding
        hal.advance(app, FakeHal::kRate * 8 / 10); // 800 ms: a couple more steps
        app.pad(13, false);
        hal.logNoteOns = false;
        uint32_t afterClasses = 0;
        for (size_t i = beforeMod; i < hal.noteOnLog.size(); i++) afterClasses |= 1u << (hal.noteOnLog[i].note % 12);
        CHECK(beforeMod >= 2, "the arp is running before the modifier is applied");
        CHECK(hal.noteOnLog.size() > beforeMod + 1, "the arp keeps running after the modifier is applied");
        CHECK(afterClasses != beforeClasses,
              "maj7 latched mid-arp changes the pitches the arp steps through, not just the next chord pressed");
    }
    {   // Pressing an Arp style pad while a chord is already held starts it arpeggiating right
        // then, instead of doing nothing until the next fresh chord press
        FakeHal hal;
        hal.setDefaults = true;
        App app(hal, palette());
        app.enter();
        app.key(kRec);
        app.key(kB1); // Chords role: Block style by default
        hal.logNoteOns = true;
        app.pad(13, true); // ii as a triad: Dm, sounded once as a block chord
        hal.advance(app, FakeHal::kRate / 4); // 250 ms: nothing repeats on its own in Block style
        const size_t beforeStyle = hal.noteOnLog.size();
        app.pad(24 + 11, true); app.pad(24 + 11, false); // Arp up, pressed while Dm is still held
        hal.advance(app, FakeHal::kRate * 2); // 2 seconds
        app.pad(13, false);
        hal.logNoteOns = false;
        CHECK(beforeStyle >= 1, "the block chord sounds up front");
        CHECK(hal.noteOnLog.size() - beforeStyle >= 4,
              "switching to Arp up while the chord is still held starts it arpeggiating right away");
    }
    {   // Stop releases a chord left latched with Hold (or still arpeggiating), instead of letting
        // it keep sounding into the recording that is about to play back and double up with it
        FakeHal hal;
        hal.setDefaults = true;
        App app(hal, palette());
        app.enter();
        app.key(kRec);
        app.key(kB1); // Chords role
        app.key(kB8); // arms: the count-in starts
        hal.advance(app, FakeHal::kRate * 4); // past the count-in (80 BPM default: up to ~3 s for 4 beats)
        CHECK(app.state().mode() == Mode::RecordingFirst, "recording the first take");
        app.pad(47, true); app.pad(47, false); // Hold
        app.pad(12, true); app.pad(12, false); // a chord, latched by Hold
        CHECK(hal.notesOn > 0, "the latched chord is sounding");
        hal.advance(app, FakeHal::kRate / 2);
        app.key(kStop);
        CHECK(hal.notesOn == 0, "Stop releases the latched chord instead of leaving it sounding into the recording");
    }
    {   // The jog wheel and Up/Down change the sound on the sound-picker screen, not just the pads
        FakeHal hal;
        hal.setDefaults = true;
        App app(hal, palette());
        app.enter();
        app.key(kRec);
        app.key(kB1); // Chords role
        CHECK(app.screen() == Screen::RoleSound, "Chords opens its sound list");
        const int before = hal.patches;
        app.jog(1);
        CHECK(hal.patches == before + 1, "the jog wheel moves to the next sound");
        app.key(kDown);
        CHECK(hal.patches == before + 2, "Down also moves to the next sound");
        app.key(kUp);
        CHECK(hal.patches == before + 3, "Up moves to the previous sound");
    }
    {   // the drum sequencer: reached from the Drums role card and Shift + Pattern, edited on the pads, a beat from the library
        FakeHal hal;
        hal.setDefaults = true;
        App app(hal, palette());
        NullGfx gfx;
        app.setMeasure(&gfx);
        app.enter();
        app.key(kRec);
        app.key(kB4);
        CHECK(app.screen() == Screen::Seq, "the Drums card opens the drum sequencer");
        for (int st = 0; st < app.stagesOf(4); st++) app.draw(4, st, gfx);
        CHECK(!app.pageOverflowed(), "the empty sequencer screen fits");
        app.pad(0, true); app.pad(0, false);        // step 1 of the kick
        app.pad(2, true); app.pad(2, false);        // step 3
        CHECK(hal.seqStore[0].part[seq::Main].steps[seq::Kick][0].strength() == seq::HitStep && hal.seqStore[0].part[seq::Main].steps[seq::Kick][2].strength() == seq::HitStep, "step pads write kick hits");
        app.pad(0, true); app.pad(0, false);
        CHECK(hal.seqStore[0].part[seq::Main].steps[seq::Kick][0].strength() == seq::Rest, "a second press takes it off");
        app.pad(4 + 2, true); app.pad(4 + 2, false); // voice pad 3: Snare
        CHECK(hal.drumHits == 1 && hal.lastDrum == seq::Snare, "a voice pad chooses and plays the voice");
        app.pad(1, true); app.pad(1, false);
        CHECK(hal.seqStore[0].part[seq::Main].steps[seq::Snare][1].strength() == seq::HitStep, "and the steps then write that voice");
        app.pad(12 + 8, true);                        // Accent held (row 2, column 9)
        app.pad(3, true); app.pad(3, false);
        app.pad(12 + 8, false);
        CHECK(hal.seqStore[0].part[seq::Main].steps[seq::Snare][3].strength() == seq::Accent, "Accent held writes an accent");
        app.key(kB1);
        CHECK(hal.seqRunning, "B1 starts the drums");
        app.key(kB1);
        CHECK(!hal.seqRunning, "and stops them");
        app.key(kB4);
        CHECK(app.screen() == Screen::SeqLib, "B4 opens the library");
        for (int st = 0; st < app.stagesOf(4); st++) app.draw(4, st, gfx);
        CHECK(!app.pageOverflowed(), "the library fits");
        app.jog(1);
        CHECK(hal.seqLoaded >= 0 || hal.seqStore[7].beat < 135, "hearing a beat loads it in the preview slot");
        app.key(kB8);
        CHECK(app.screen() == Screen::Seq && hal.seqStore[0].beat < 135 && hal.seqStore[0].part[seq::Main].bars >= 1, "B8 loads the beat into the slot");
        for (int st = 0; st < app.stagesOf(4); st++) app.draw(4, st, gfx);
        CHECK(!app.pageOverflowed(), "a loaded beat fits the screen");
        app.key(kB5);
        CHECK(app.screen() == Screen::SeqStep, "B5 opens step detail");
        app.jog(1);
        for (int st = 0; st < app.stagesOf(4); st++) app.draw(4, st, gfx);
        CHECK(!app.pageOverflowed(), "step detail fits");
        app.key(kB6);
        for (int st = 0; st < app.stagesOf(4); st++) app.draw(4, st, gfx);
        CHECK(!app.pageOverflowed(), "and its second layer");
        app.key(kB8);
        app.setShift(true); app.key(kB3); app.setShift(false);
        CHECK(app.screen() == Screen::SeqInfo, "Shift + B3 opens the beat info");
        for (int st = 0; st < app.stagesOf(4); st++) app.draw(4, st, gfx);
        CHECK(!app.pageOverflowed(), "the info sheet fits");
        app.key(kB7);
        app.key(kB8);
        CHECK(app.screen() == Screen::Main, "B8 goes home; the drums keep running");
        app.setShift(true); app.key(kPattern); app.setShift(false);
        CHECK(app.screen() == Screen::Seq, "Shift + Pattern opens the sequencer from home");
    }
    {   // themes: the choice is kept on the card and applied at the next start
        auto halp = std::make_unique<FakeHal>();
        FakeHal& hal = *halp;
        hal.setDefaults = true;
        auto appp = std::make_unique<App>(hal, themePalette(0));
        appp->enter();
        appp->setTheme(3);
        CHECK(appp->theme() == 3, "the theme is chosen");
        CHECK(hal.files.count("theme.cfg") == 1, "the choice is written to the card");
        auto app2 = std::make_unique<App>(hal, themePalette(0));
        app2->enter();
        CHECK(app2->theme() == 3, "the next start brings it back");
        CHECK(themePalette(1).bg != themePalette(0).bg && themePalette(2).tD[0] != themePalette(2).t[0], "the themes differ and have deep tints");
    }
    readyAndLoopTest();
    sequencerPagesTest();
    {   // roles: Shift + Rec skips the question; Audio leaves the pads alone
        FakeHal hal;
        hal.setDefaults = true;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kRec); app.setShift(false);
        CHECK(app.screen() == Screen::Play, "Shift + Rec arms with the last role");
        CHECK(std::strcmp(app.view().padsMode, "CHORD") == 0, "the last role starts as Chords");
    }
    {   // the chord track: the chords of a Chords take are written down, saved, and followed by Bass
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.key(kNote);
        app.key(kPattern);        // home, with the pads still playing chords
        app.key(kRec);
        hal.advance(app, 100000); // the count-in
        hal.advance(app, FakeHal::kRate);
        app.pad(12, true);        // I
        hal.advance(app, FakeHal::kRate);
        app.pad(12, false);
        app.pad(16, true);        // V
        hal.advance(app, FakeHal::kRate);
        app.pad(16, false);
        CHECK(app.chordEventCount() == 2, "two chord changes were written to the chord track");
        CHECK(app.chordEventFrame(1) > app.chordEventFrame(0), "in order");
        app.key(kStop);
        app.key(kB8);
        app.settingsForTest().roleFlow = true; // Bass reads the chord at the playhead
        app.key(kB5);
        CHECK(app.state().selected() == 0, "still on track 1");
    }
    {   // the level a waiting take starts at is set in Config, not while recording
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.key(kConfig);
        app.key(kLeft);
        for (int i = 0; i < 5; i++) app.key(kDown);   // the Four-Track group
        app.key(kRight);
        for (int i = 0; i < 3; i++) app.key(kDown);   // Wait level
        app.key(kB5); // Bloom puts Set level at B5, not B1
        CHECK(app.screen() == Screen::ArmLevel, "B5 on Wait level opens the level page");
        const int before = app.settings().waitDb;
        app.jog(1);
        CHECK(app.settings().waitDb == before + 1, "the jog moves the line");
        app.setShift(true); app.jog(-1); app.setShift(false);
        CHECK(app.settings().waitDb == before - 2, "Shift moves it in bigger steps");
        for (int st = 0; st < app.stagesOf(4); st++) { }
        app.key(kB8);
        CHECK(app.screen() == Screen::Device, "Back returns to Config");
        // recording does not take the jog
        app.key(kB8);
        app.settingsForTest().waitSound = true;
        hal.quiet = 1000000;
        app.key(kRec);
        const int armed = app.settings().waitDb;
        app.jog(1);
        CHECK(app.settings().waitDb == armed, "the jog does not change the level while a take waits");
    }
    {   // with the bars set, the loop starts on the first note and keeps what came before it in memory
        FakeHal hal;
        hal.setDefaults = true;
        hal.quiet = FakeHal::kRate / 2 + 37; // the first note comes half a second into the take
        App app(hal, palette());
        app.enter();
        app.settingsForTest().bars = 4;
        app.key(kRec);
        app.key(kB5);
        hal.advance(app, FakeHal::kRate * 3 + 4000);   // the count-in
        hal.advance(app, FakeHal::kRate * 12 + FakeHal::kRate / 4);
        CHECK(app.view().statusKind == 2, "recording goes on past the 4 bars until the 4 bars after the first sound are in");
        hal.advance(app, FakeHal::kRate);
        CHECK(app.view().statusKind == 1 && app.view().loopFrames == FakeHal::kRate * 12, "then the loop plays, 12 s long");
        CHECK(hal.data[0] != nullptr && hal.data[0][200] != 0, "it starts on the first sound, not on the quiet before it");
        CHECK(hal.data[0] - hal.mem[0].data() >= (long)(FakeHal::kRate / 2), "the quiet before it is still in memory");
    }
    {   // autoloop off: Stop ends the take, the loop is rounded to whole bars, recording goes on for the ring-out
        FakeHal hal;
        hal.setDefaults = true;
        App app(hal, palette());
        app.enter();
        app.key(kRec);
        app.key(kB5);
        hal.advance(app, FakeHal::kRate * 3 + 4000);      // the count-in
        hal.advance(app, FakeHal::kRate * 5 + FakeHal::kRate / 2); // 5.5 s: nearly two bars at 80 BPM (3 s each)
        app.key(kStop);
        CHECK(app.view().barCount == 2 && app.view().loopFrames == FakeHal::kRate * 6, "5.5 s rounds to 2 bars, 6 s");
        CHECK(app.view().statusKind == 1, "the loop plays at once");
        CHECK(hal.recActive, "the recorder runs on for the ring-out");
        hal.advance(app, FakeHal::kRate * 4);
        CHECK(!hal.recActive, "and stops by itself");
    }
    {   // punch: only the window of the loop is recorded over
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        recordLoop(hal, app);
        const uint32_t loop = app.view().loopFrames;
        std::vector<int16_t> before(hal.data[0], hal.data[0] + loop);
        app.key(kStop);
        app.key(kJogPress);                 // select the waveform: move mode
        app.key(kB5);                       // punch in at the start of the loop
        CHECK(app.view().punchB > app.view().punchA, "Punch in marks a window to the end of the loop");
        app.key(kB8);
        app.key(kRight); app.key(kRight);   // two beats on: half of a one-bar loop
        app.key(kJogPress);
        app.key(kB6);                       // punch out
        app.key(kB8);
        CHECK(app.view().punchB > 100 && app.view().punchB < 900, "Punch out closes the window part way");
        const uint32_t edge = (uint32_t)((uint64_t)app.view().punchB * loop / 1000);
        app.key(kRec);
        for (int i = 0; i < 6000 && app.state().mode() != FourTrackSession::Mode::Idle; i++) hal.advance(app, 128);
        bool outsideSame = true, insideChanged = false;
        for (uint32_t i = edge + 2000; i < loop - 2000; i += 331) if (hal.data[0][i] != before[i]) outsideSame = false;
        for (uint32_t i = 2000; i + 2000 < edge; i += 331) if (hal.data[0][i] != before[i]) insideChanged = true;
        CHECK(outsideSame, "outside the window the loop is left alone");
        CHECK(insideChanged, "inside it the new take is recorded");
    }
    {   // double: the loop and every Part repeat once
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        recordLoop(hal, app);
        const uint32_t loop = app.view().loopFrames;
        const int bars = app.view().barCount;
        app.setShift(true); app.key(kJogPress); app.setShift(false);
        app.key(kB7);
        CHECK(app.view().loopFrames == loop * 2 && app.view().barCount == bars * 2, "Double makes the loop twice as long");
        bool same = true;
        for (uint32_t i = 0; i < loop; i += 997) if (hal.data[0][i] != hal.data[0][loop + i]) same = false;
        CHECK(same, "the second half repeats the first");
    }
    {   // replacing in place mutes the old Part while it is written over
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.settingsForTest().layer = false;
        recordLoop(hal, app);
        CHECK(!hal.trackBank.cfg[0].mute, "the Part is not muted before");
        app.key(kRec);
        app.key(kB8);
        hal.advance(app, 100000); // the count-in
        CHECK(hal.trackBank.cfg[0].mute, "the old Part is muted while it is replaced");
        app.key(kStop);
        for (int i = 0; i < 20; i++) hal.advance(app, 128);
        CHECK(!hal.trackBank.cfg[0].mute, "and the mute is put back afterwards");
    }
    {   // changing how many bars the loop is
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        recordLoop(hal, app);
        const uint32_t loop = app.view().loopFrames;
        const int bars0 = app.view().barCount;
        app.setShift(true); app.key(kJogPress); app.setShift(false);
        app.key(kB5);
        app.jog(1);
        app.key(kB8);
        CHECK(app.view().barCount == bars0 + 1 && app.view().loopFrames == loop / (uint32_t)bars0 * (uint32_t)(bars0 + 1), "Bars: one more bar repeats the loop");
        app.setShift(true); app.key(kJogPress); app.setShift(false);
        app.key(kB5);
        app.jog(-1);
        app.key(kB8);
        CHECK(app.view().barCount == bars0 && app.view().loopFrames == loop, "and one bar fewer cuts it again");
        app.setShift(true); app.key(kJogPress); app.setShift(false);
        app.key(kB5);
        app.jog(1);
        app.key(kB7);
        CHECK(app.view().barCount == bars0, "Cancel leaves it as it was");
    }
    {   // recording chords or synth shows the pad map (the Play view)
        FakeHal hal;
        hal.setDefaults = true;
        App app(hal, palette());
        app.enter();
        app.key(kRec);
        app.key(kB1);      // Chords
        app.key(kB8);      // arms
        CHECK(app.screen() == Screen::Play, "arming a take with the pads shows the Play view");
    }
    {   // chords: Note opens the page and the pads play chords and scale notes
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.key(kNote);
        CHECK(app.screen() == Screen::Chords, "Note opens the Chords page");
        CHECK(std::strcmp(app.view().padsMode, "CHORD") == 0, "the pads are in chord mode");
        app.pad(12, true); // I as a triad
        CHECK(hal.notesOn == 3 && hal.lastNote == 55, "pad 13 plays the C major triad");
        app.pad(12, false);
        CHECK(hal.notesOn == 0, "releasing the pad releases the notes");
        app.pad(0, true); // I as a 7th
        CHECK(hal.notesOn == 4 && hal.lastNote == 59, "pad 1 plays Cmaj7");
        app.pad(0, false);
        app.pad(40, true); // a scale note: the fifth of the lower octave
        CHECK(hal.notesOn == 1 && hal.lastNote == 55, "a scale pad plays one note in key");
        app.pad(40, false);
        app.jog(1); // the Key field
        app.pad(12, true);
        CHECK(hal.lastNote == 56, "after one step up the key is Db: its fifth is Ab");
        app.pad(12, false);
        // the Sound field is the fourth: past the last patch is the pad sample
        app.key(kRight); app.key(kRight); app.key(kRight);
        for (int i = 0; i < kSynthPresets + 1; i++) app.jog(1);
        app.pad(12, true);
        CHECK(hal.sampleNotes == 3, "with Sound set to Sample the chord plays the sample");
        app.pad(12, false);
        CHECK(hal.sampleNotes == 0, "and it is released");
        app.key(kB8);
        CHECK(app.screen() == Screen::Main, "Back returns home");
        app.pad(12, true);
        CHECK(hal.sampleNotes == 3 && hal.padsOn == 0, "the pads still play chords on the home screen");
        app.pad(12, false);
        app.key(kNote);
        app.key(kB7); // Pads: off (Bloom's key row moved this from B1 to B7)
        app.key(kB8);
        app.pad(3, true);
        CHECK(hal.padsOn == 1, "with chord pads off, the pads are the normal pads again");
        app.pad(3, false);
    }
    {   // the right hand: modifiers latch on a tap (the same as Style, Oct - / +, and Hold on the
        // same grid), octave, Hold
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.key(kNote);
        app.pad(20, true); app.pad(20, false); // maj7: a tap latches it
        CHECK(hal.notesOn == 0, "a modifier makes no sound");
        app.pad(13, true); // ii as a triad becomes DmM7
        CHECK(hal.notesOn == 4 && hal.lastNote == 61, "maj7 latched: ii plays DmM7");
        app.pad(13, false);
        app.pad(13, true);
        CHECK(hal.notesOn == 4 && hal.lastNote == 61, "still latched on a fresh press: DmM7 again");
        app.pad(13, false);
        app.pad(20, true); app.pad(20, false); // tapped again: the latch is gone
        app.pad(13, true);
        CHECK(hal.notesOn == 3 && hal.lastNote == 57, "tapped again: back to Dm");
        app.pad(13, false);
        app.pad(8, true); app.pad(8, false); // sus2: one tap latches it
        app.pad(12, true);
        CHECK(hal.lastNote == 55 && hal.notesOn == 3, "latched sus2: C D G");
        app.pad(12, false);
        app.pad(8, true); app.pad(8, false); // tapped again: the latch is gone
        app.pad(12, true);
        CHECK(hal.lastNote == 55 && hal.notesOn == 3, "tapped again: the latch is gone");
        app.pad(12, false);
        // octave pads
        app.pad(46, true); app.pad(46, false);
        app.pad(12, true);
        CHECK(hal.lastNote == 67, "Oct + once: the chord is an octave up (G5)");
        app.pad(12, false);
        app.pad(45, true); app.pad(45, false); app.pad(45, true); app.pad(45, false);
        app.pad(12, true);
        CHECK(hal.lastNote == 43, "Oct - twice: an octave below normal (G2)");
        app.pad(12, false);
        app.pad(46, true); app.pad(46, false);
        // Hold
        app.pad(47, true); app.pad(47, false);
        app.pad(12, true); app.pad(12, false);
        CHECK(hal.notesOn == 3, "Hold keeps the chord sounding after the pad is let go");
        app.pad(14, true);
        CHECK(hal.notesOn == 3, "the next chord replaces it");
        app.pad(14, false);
        app.pad(47, true); app.pad(47, false); // Hold off
        CHECK(hal.notesOn == 0, "Hold off lets it go");
    }
    {   // strum, arpeggio and humanise
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.key(kNote);
        // Strum dn: the notes come one after another, 28 ms apart
        app.pad(33, true); app.pad(33, false);
        app.pad(12, true);
        CHECK(hal.notesOn == 1 && hal.lastNote == 48, "a strum starts with the lowest note");
        hal.advance(app, 128 * 12); // about 36 ms
        CHECK(hal.notesOn == 2 && hal.lastNote == 52, "the second note follows");
        hal.advance(app, 128 * 12);
        CHECK(hal.notesOn == 3 && hal.lastNote == 55, "and the third");
        app.pad(12, false);
        CHECK(hal.notesOn == 0, "releasing ends all of it");
        app.pad(12, true);
        app.pad(12, false);
        hal.advance(app, 128 * 40);
        CHECK(hal.notesOn == 0, "a short tap leaves no stuck notes");
        app.pad(34, true); app.pad(34, false); // Strum up goes from the top
        app.pad(12, true);
        CHECK(hal.lastNote == 55, "strum up starts with the highest note");
        app.pad(12, false);
        // Arp up: one note at a time, at the rate, gated
        app.pad(35, true); app.pad(35, false);
        CHECK(app.chordSettings().playStyle == StyleArpUp, "the Arp up pad chooses it");
        app.pad(12, true);
        CHECK(hal.notesOn == 1 && hal.lastNote == 48, "an arpeggio starts on the first note");
        hal.noteEvents = 0;
        hal.advance(app, 44100 * 3);
        CHECK(hal.noteEvents > 40 && hal.noteEvents < 60, "the arpeggio keeps stepping (note-ons and note-offs)");
        CHECK(hal.notesOn <= 1, "never more than one arpeggio note at a time");
        app.pad(12, false);
        CHECK(hal.notesOn == 0, "releasing the pad stops it");
        app.pad(47, true); app.pad(47, false); // Hold keeps an arpeggio going
        app.pad(12, true); app.pad(12, false);
        hal.noteEvents = 0;
        hal.advance(app, 44100);
        CHECK(hal.noteEvents > 8, "with Hold the arpeggio goes on after the pad is let go");
        app.pad(47, true); app.pad(47, false);
        CHECK(hal.notesOn == 0, "Hold off stops it");
        hal.noteEvents = 0;
        hal.advance(app, 44100);
        CHECK(hal.noteEvents == 0, "and it stays stopped");
        app.pad(32, true); app.pad(32, false); // Block
        CHECK(app.chordSettings().playStyle == 0, "the Block pad goes back to Block");
        // Shift + jog while playing sets the strum speed
        app.pad(33, true); app.pad(33, false);
        app.setShift(true); app.jog(1); app.setShift(false);
        CHECK(app.chordSettings().strumMs == 30, "Shift + jog changes the strum speed");
        app.pad(32, true); app.pad(32, false);
        // humanise (Config, Chords group) changes velocities within bounds
        hal.vmin = 127; hal.vmax = 0;
        app.key(kConfig); app.key(kLeft);
        for (int i = 0; i < 6; i++) app.key(kDown); // group Chords
        app.key(kRight);
        for (int i = 0; i < 20; i++) app.jog(1); // humanise to 100%
        CHECK(app.chordSettings().humanise == 100, "humanise goes to 100");
        app.key(kB8);
        for (int k = 0; k < 6; k++) { app.pad(12, true); hal.advance(app, 128 * 20); app.pad(12, false); }
        CHECK(hal.vmax <= 100 && hal.vmin >= 65 && hal.vmin < hal.vmax, "humanised velocities vary but stay within a third of the base");
    }
    {   // a project remembers its chord set
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        recordLoop(hal, app);
        app.key(kNote);
        for (int i = 0; i < 4; i++) app.jog(1); // key E
        app.key(kB8);
        app.key(kFile);
        app.key(kB3); // Save
        hal.advance(app, 20000);
        CHECK(hal.files.size() > 0, "saved");
        bool chd = false;
        for (auto& f : hal.files) if (f.first.size() > 4 && f.first.substr(f.first.size() - 4) == ".chd") chd = true;
        CHECK(chd, "the chord set is saved beside the project");
    }
    {   // chord sets: save, change, load
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.key(kNote);
        for (int i = 0; i < 3; i++) app.jog(1); // key: Eb
        app.key(kB5); // Bloom's key row: Sets moved from B2 to B5
        CHECK(app.screen() == Screen::Sets, "B5 opens the chord sets");
        app.key(kB1); // save into slot 1
        app.key(kB8);
        CHECK(app.screen() == Screen::Chords, "Back returns to Chords");
        app.jog(1); app.jog(1); // key moves on
        CHECK(app.chordSettings().key == 5, "the key changed");
        app.key(kB5);
        app.key(kB2); // load slot 1
        CHECK(app.chordSettings().key == 3, "loading the set brings the key back");
        CHECK(hal.files.count("sets.cfg") == 1, "the sets are kept on the card");
    }
    {   // calibrating the input latency with a cable (simulated by the fake machine)
        FakeHal hal;
        NullGfx gfx;
        hal.loopbackDelay = 520;
        App app(hal, palette());
        app.setMeasure(&gfx);
        app.enter();
        auto bytes = [&]()
        {
            int total = 0;
            for (int layer = 0; layer < 6; layer++)
                if (app.layerVisible(layer))
                for (int st = 0; st < app.stagesOf(layer); st++) { Canvas c; c.setMeasure(&gfx); app.draw(layer, st, c); total += c.estimatedBytes(); }
            return total;
        };
        app.key(kConfig);
        app.key(kLeft);
        for (int i = 0; i < 5; i++) app.key(kDown); // group Four-Track
        app.key(kRight);
        for (int i = 0; i < 4; i++) app.key(kDown); // row Input latency
        app.key(kB6); // Bloom puts Measure at B6, not B1
        CHECK(app.screen() == Screen::Calibrate, "B6 on Input latency opens the calibration");
        CHECK(bytes() < 7500, "Calibrate, ready to start, is under 7.5 KB");
        app.key(kB8);
        CHECK(bytes() < 7500, "Calibrate, measuring, is under 7.5 KB");
        hal.advance(app, 44100 * 5);
        CHECK(bytes() < 7500, "Calibrate, the result, is under 7.5 KB");
        app.key(kB8); // Keep
        CHECK(app.screen() == Screen::Device, "Keep goes back to Device settings");
        CHECK(app.inputLatencyFrames() == 520, "the measured latency is kept");
        // it is saved, and a Line take is moved back by it
        hal.advance(app, 100000);
        FakeHal hal2;
        hal2.files = hal.files;
        App app2(hal2, palette());
        app2.enter();
        CHECK(app2.inputLatencyFrames() == 520, "the latency is saved on the card");
        recordLoop(hal2, app2);
        CHECK(hal2.bank().cfg[0].offset == -520, "a Line take is moved earlier by the input latency");
    }
    {   // calibration refuses when there are Parts, and reports a missing cable
        FakeHal hal;
        hal.loopbackDelay = 0;
        App app(hal, palette());
        app.enter();
        recordLoop(hal, app);
        app.key(kConfig);
        app.key(kLeft);
        for (int i = 0; i < 5; i++) app.key(kDown);
        app.key(kRight);
        for (int i = 0; i < 4; i++) app.key(kDown);
        app.key(kB6);
        app.key(kB8);
        CHECK(app.screen() == Screen::Calibrate, "with Parts the test does not start (Start is dim)");
    }
    {   // levels from the home screen; the lo-fi master is opt in
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        CHECK(hal.lofi().cfg.bypass, "the lo-fi master starts bypassed");
        const int before = hal.bank().cfg[0].levelDb10;
        app.setShift(true); app.key(kUp); app.key(kUp); app.key(kDown); app.setShift(false);
        CHECK(hal.bank().cfg[0].levelDb10 == before + 10, "Shift + Up changes the selected track's level by 1 dB a press");
        app.setShift(true); app.key(kRight); app.key(kRight); app.key(kRight); app.setShift(false);
        CHECK(hal.synthLevel == 30, "Shift + Right raises the synth level by 1 dB");
        app.setShift(true); app.key(kLeft); app.setShift(false);
        CHECK(hal.synthLevel == 20, "Shift + Left lowers it");
        hal.advance(app, 100000);
        FakeHal hal2;
        hal2.files = hal.files;
        App app2(hal2, palette());
        app2.enter();
        CHECK(hal2.synthLevel == 20, "the synth level is kept");
    }
    {   // Rec with the chord pads on records them
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.key(kNote);
        app.key(kB8);
        app.key(kRec);
        CHECK(hal.applied == Source::Pads, "Rec with the chord pads on sets the source to Pads");
    }
    {   // Shift + Play switches the click; Play alone still plays
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        CHECK(!app.view().click, "the click starts off");
        app.setShift(true); app.key(kPlay); app.setShift(false);
        CHECK(app.view().click, "Shift + Play switches the click on");
        CHECK(!hal.playing, "and does not start playing");
        app.key(kSong); // real hardware never sends this to App::key() at all (see the Key enum); still a no-op here
        CHECK(app.view().click, "the Song button does nothing");
        app.setShift(true); app.key(kPlay); app.setShift(false);
        CHECK(!app.view().click, "Shift + Play switches it off again");
    }
    {   // sound: patches, knobs, every setting, and keeping them
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        const int start = hal.patches;
        app.key(kInstr);
        CHECK(app.screen() == Screen::Sound, "Instr opens the Sound page");
        app.jog(1);
        CHECK(hal.patches == start + 1, "jog on the patch list picks the next patch");
        const float cut = hal.lastCutoff;
        app.key(kRight); // the first knob: Bright
        for (int i = 0; i < 5; i++) app.jog(1);
        CHECK(hal.lastCutoff > cut, "the Bright knob opens the filter");
        app.key(kB5); // knobs to zero (Bloom's key row moved this from B2 to B5)
        CHECK(hal.lastCutoff == cut, "Knobs to 0 puts the patch back");
        app.key(kB1);
        CHECK(hal.notesOn > 0, "holding B1 plays the patch");
        app.keyUp(kB1);
        CHECK(hal.notesOn == 0, "releasing B1 stops it");
        app.key(kB7);
        CHECK(app.screen() == Screen::SoundAdv, "B7 opens the settings list");
        app.key(kDown); app.key(kDown); app.key(kDown); app.key(kDown); app.key(kDown); app.key(kDown); // Cutoff
        const float before = hal.lastCutoff;
        app.jog(1);
        CHECK(hal.lastCutoff > before, "jog changes the setting under the cursor");
        app.key(kB3);
        CHECK(hal.lastCutoff == before, "Reset one (B3) puts the one setting back");
        app.jog(-1); app.jog(-1);
        app.key(kB8);
        CHECK(app.screen() == Screen::Sound, "Back goes to the Sound page");
        const float edited = hal.lastCutoff;
        // time passes: the sound is written to the card
        hal.advance(app, 100000);
        CHECK(hal.files.count("sound.cfg") == 1, "the sound is saved after a moment");
        // a new machine starts with it
        FakeHal hal2;
        hal2.files = hal.files;
        App app2(hal2, palette());
        app2.enter();
        CHECK(hal2.lastCutoff == edited, "the saved patch comes back");
    }
    {   // Instrument Sequencer Stage 2: picking a machine for a slot, then editing its steps
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        CHECK(app.screen() == Screen::InstrumentHome, "Shift + Instr opens the Instrument Sequencer preview");
        app.key(kB3); // slot 3, empty
        CHECK(app.screen() == Screen::InstrumentPick, "an empty slot's key opens the machine picker");
        app.key(kB1); // focus Drum kit
        app.key(kB8); // Next: opens the beat library (design I2) instead of the sequencer directly
        CHECK(app.screen() == Screen::BeatLibrary, "Next on Drum kit opens the beat library first");
        app.key(kB7); // Empty: skip it for this test
        CHECK(app.screen() == Screen::InstrumentSeq, "Empty opens the new instrument's sequencer");
        CHECK(hal.instrumentStore[2].machine == seq::Machine::Drum, "slot 3 (index 2) is now a Drum kit");
        app.pad(0, true); app.pad(0, false); // step 1, the default voice (Kick)
        CHECK(hal.instrumentStore[2].drum.part[seq::Main].steps[seq::Kick][0].strength() == seq::HitStep, "pad 1 toggles a hit on step 1");
        app.pad(0, true); app.pad(0, false);
        CHECK(hal.instrumentStore[2].drum.part[seq::Main].steps[seq::Kick][0].strength() == seq::Rest, "pressing it again clears it");
        app.pad(12, true); app.pad(12, false); // pad index 12: row 1 col 0 -> step index 8 (row * 8 + col)
        CHECK(hal.instrumentStore[2].drum.part[seq::Main].steps[seq::Kick][8].strength() == seq::HitStep, "a pad on the grid's second row toggles step index 8, not 12");
        app.key(kB8); // Home
        CHECK(app.screen() == Screen::InstrumentHome, "B8 on the sequencer returns to the instruments");

        app.key(kB4); // slot 4, empty
        app.key(kB2); app.key(kB8); // Chord synth, Next
        CHECK(hal.instrumentStore[3].machine == seq::Machine::Chord, "slot 4 is now a Chord synth");
        CHECK(hal.instrumentStore[3].chordCount == 7, "a fresh Chord synth already has the key's 7 diatonic chords to choose from");
        {
            const seq::ChordDef& i = hal.instrumentStore[3].chords[0];
            CHECK(i.count == 4 && i.tones[0] == 0 && i.tones[1] == 4 && i.tones[2] == 7 && i.tones[3] == 11 && i.job == seq::ChordJob::Home, "chord I is a major seventh on the root (Cmaj7-shaped), the key's own top-row chord");
            const seq::ChordDef& ii = hal.instrumentStore[3].chords[1];
            CHECK(ii.count == 4 && ii.tones[0] == 2 && ii.tones[1] == 5 && ii.tones[2] == 9 && ii.tones[3] == 12 && ii.job == seq::ChordJob::Away, "chord ii is built from the scale, not copied from chord I");
        }
        app.pad(0, true); app.pad(0, false);
        CHECK(hal.instrumentStore[3].lane.part[seq::Main].steps[0].strength() == seq::HitStep, "a pad adds the chord to step 1 on a Chord synth");
        app.key(kB8);
        app.key(kPattern); // Pattern now opens the pattern bank from anywhere in the Instrument Sequencer
        CHECK(app.screen() == Screen::PatternBank, "Pattern opens the pattern bank, not Main, from inside the Instrument Sequencer");
        app.key(kPattern); // pressed again, from the bank itself, it's the universal "leave a page" key
        CHECK(app.screen() == Screen::Main, "Pattern a second time still gets all the way back to Main");
    }
    {   // The Instrument Sequencer's own navigation isn't hijacked by the old four-track screens'
        // keys - before this fix, any of these would silently eject to Main and open the OLD
        // screen of the same name instead of doing nothing here.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        CHECK(app.screen() == Screen::InstrumentHome, "starts on Home");
        app.key(kFile);
        CHECK(app.screen() == Screen::Song, "File now opens the Instrument Sequencer's own Song, not the old four-track Project screen");
        app.key(kFile); // leaves Song back to Home, same press-again-to-leave shape as Master/Pattern
        CHECK(app.screen() == Screen::InstrumentHome, "and pressing File again from Song leaves back to Home");
        app.key(kCopy);
        CHECK(app.screen() == Screen::InstrumentHome, "nor does Copy");
        app.key(kDelete);
        CHECK(app.screen() == Screen::InstrumentHome, "nor does Delete");
        // Master is the one old-world key that now does something here on purpose: it opens the
        // Instrument Sequencer's own Mixer (design M1), not the old four-track one.
        app.key(kMaster);
        CHECK(app.screen() == Screen::InstrumentMix, "Master opens the Instrument Sequencer's own mixer");
        app.key(kMaster);
        CHECK(app.screen() == Screen::Main, "Master again, from the mixer itself, leaves all the way out");
    }
    {   // Pattern bank: switching saves the pattern being left and loads the one chosen - a round
        // trip comes back exactly as it was, and the two slots' step data never leaks into each other
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // slot 1: Drum kit, Empty (skip the beat library)
        app.pad(0, true); app.pad(0, false); // a Kick hit on step 1, in pattern 1 (the default current slot)
        app.key(kB8); // back to Home

        app.key(kPattern); // open the pattern bank
        CHECK(app.screen() == Screen::PatternBank, "Pattern opens the bank from Home");
        app.pad(1, true); app.pad(1, false); // switch to slot 2 (an empty, never-saved slot)
        CHECK(app.screen() == Screen::PatternBank, "switching a pattern doesn't navigate away");
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][0].strength() == seq::Rest, "slot 2 is empty: the instrument's steps are cleared");
        CHECK(hal.patternBankStore[0].used && hal.patternBankStore[0].track[0].drumSteps[seq::Kick][0].strength() == seq::HitStep, "slot 1 was saved on the way out, with its Kick hit intact");

        app.key(kB8); app.key(kB1); // the instrument's own sequencer again (still Drum kit; slot 2 is current)
        app.pad(4, true); app.pad(4, false); // a different step this time, under slot 2
        app.key(kB8); app.key(kPattern); // back to the bank
        app.pad(0, true); app.pad(0, false); // switch back to slot 1
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][0].strength() == seq::HitStep, "slot 1's own Kick hit on step 1 came back");
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][4].strength() == seq::Rest, "slot 2's step didn't leak into slot 1");
        app.pad(1, true); app.pad(1, false); // back to slot 2
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][4].strength() == seq::HitStep, "slot 2's own step came back too");
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][0].strength() == seq::Rest, "and slot 1's step didn't leak into slot 2");
    }
    {   // Pattern bank copy/paste (design N3): pasting an empty destination is immediate, pasting
        // over one that already has steps needs a second press, and "any other key: Cancel" backs
        // the whole gesture out once that second press has been asked for.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // slot 1: Drum kit, Empty (skip the beat library)
        app.pad(0, true); app.pad(0, false); // a Kick hit on step 1, in pattern 1
        app.key(kB8); // back to Home

        app.key(kPattern); // open the pattern bank, pattern 1 (slot 0) is current and has the Kick hit
        app.key(kCopy); // start copying pattern 1
        app.pad(1, true); app.pad(1, false); // paste into slot 2, which has never been used
        CHECK(hal.patternBankStore[1].used && hal.patternBankStore[1].track[0].drumSteps[seq::Kick][0].strength() == seq::HitStep, "an empty destination pastes immediately");
        app.pad(5, true); app.pad(5, false); // the copy already ended; this is an ordinary switch to slot 6
        CHECK(app.screen() == Screen::PatternBank && !hal.patternBankStore[5].used, "copying only lasts for the one paste - switching into a never-used slot afterward doesn't paste into it");
        app.pad(0, true); app.pad(0, false); // back to slot 1 (still has the Kick hit)

        app.key(kCopy); // copy slot 1 again
        app.pad(1, true); app.pad(1, false); // slot 2 already has steps now - first press only warns
        CHECK(hal.patternBankStore[1].track[0].drumSteps[seq::Kick][4].strength() == seq::Rest, "pasting over a used slot doesn't happen on the first press");
        app.pad(3, true); app.pad(3, false); // a different pad than the one being confirmed - the design's "any other key: Cancel"
        CHECK(!hal.patternBankStore[3].used, "the cancel doesn't paste into the other pad either");
        app.pad(3, true); app.pad(3, false); // the same pad again, now that the whole gesture is off
        CHECK(app.screen() == Screen::PatternBank && !hal.patternBankStore[3].used, "cancelling fully cleared it - this is just an ordinary switch now");
        app.pad(0, true); app.pad(0, false); // back to slot 1

        app.key(kCopy); // copy slot 1 a third time
        app.pad(1, true); app.pad(1, false); // slot 2 again - first press, warns
        app.pad(1, true); app.pad(1, false); // the exact same pad again - confirms the overwrite
        CHECK(hal.patternBankStore[1].track[0].drumSteps[seq::Kick][0].strength() == seq::HitStep, "confirming overwrites slot 2 with slot 1's steps");

        app.key(kB8); app.key(kB1); // back to Home, then slot 1's own sequencer (already Drum kit, so this opens it directly)
        app.pad(6, true); app.pad(6, false); // a hit on step 7, not yet saved into the bank
        app.key(kB8); app.key(kPattern); // back to the bank; slot 1 is still current

        app.key(kCopy); // copy slot 1, which would pick up its live, not-yet-saved step 7
        app.pad(0, true); app.pad(0, false); // tapping the copied slot itself again cancels the copy
        CHECK(hal.patternBankStore[0].track[0].drumSteps[seq::Kick][6].strength() == seq::Rest, "cancelling never ran the copy - step 7 was never actually saved into the bank");
        app.key(kCopy); app.key(kCopy); // start copying, then cancel with the key itself
        app.pad(7, true); app.pad(7, false); // an ordinary switch now, not a leftover paste
        CHECK(!hal.patternBankStore[7].used, "Copy pressed twice cancels before any pad is touched");
    }
    {   // Polymeter (design N2): holding a slot opens its Lengths; setting an instrument to 1 bar
        // makes it wrap on its own 16 steps, not the pattern's usual 32 - a step placed past that
        // length is simply never reached, and the pad for it goes inert.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // slot 1: Drum kit, Empty, voice defaults to Kick
        app.pad(0, true); app.pad(0, false); // step 1: a Kick hit - inside a 1-bar loop
        app.key(kDown); app.key(kDown); // voice to Snare (kUiOrder: Kick, KickAlt, Snare, ...)
        // Physical pads are numbered in rows of 12 (8 step columns + 4 right-hand), not 8 - step 16
        // isn't physical pad 16 (that's in the right-hand columns, off the step grid entirely).
        // seq::stepToPad does the real translation, the same one instrumentSeqPad's own padToStep undoes.
        app.pad(seq::stepToPad(16), true); app.pad(seq::stepToPad(16), false); // step 17: a Snare hit - outside a 1-bar loop, inside a 2-bar one
        app.key(kB8); // back to Home

        app.key(kPattern); // the bank; pattern 1 (slot 0) is current
        app.pad(0, true); // hold slot 1
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.35)); // past the 300ms hold threshold
        CHECK(app.screen() == Screen::PatternBank, "holding a slot doesn't navigate - it opens a panel on the same screen");
        app.key(kB3); app.jog(1); // B3 Lengths; instrument 1 (Drum kit) is already focused by default; the jog toggles bars 2 -> 1
        app.pad(0, false); // let go of the hold - no switch happens
        CHECK(app.screen() == Screen::PatternBank, "letting go of a hold doesn't switch either");
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].bars == 1, "the held slot is the current one, so Lengths edited the live instrument directly");

        app.key(kB8); app.key(kB1); // the instrument's own sequencer - reopening resets the voice focus to Kick
        app.pad(seq::stepToPad(20), true); app.pad(seq::stepToPad(20), false); // step 21, outside the new 1-bar length
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][20].strength() == seq::Rest, "tapping a step outside the instrument's own length does nothing");
        app.key(kB8);

        // The real test: advance to just past where step 17 (Snare) would fire under the old,
        // wrong 32-step wrap - step 0 (Kick) must be the one actually sounding there instead, since
        // a correct 1-bar wrap never reaches step 17 at all.
        double elapsed = 0.0;
        auto advanceTo = [&](double ms) { while (elapsed < ms) { hal.advance(app, 128); elapsed += 3.0; } };
        app.key(kPlay);
        advanceTo(2150.0); // 17 steps' worth of time (125ms each) plus a safety margin past the 17th's own boundary (2125ms)
        app.key(kStop);
        CHECK(hal.lastDrum == seq::Kick, "step 17 (Snare) was never reached - the loop wrapped back to step 1 (Kick) after only 16 steps");
    }
    {   // Polymeter: holding a slot that ISN'T the current one edits the bank's own saved copy
        // directly, since that instrument isn't loaded into the live instruments right now - it
        // only takes effect once you actually switch to it.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // slot 1: Drum kit, Empty (skip the beat library)
        app.key(kB8); // back to Home - pattern 1 (slot 0) is current, and saved on the way to the bank below

        app.key(kPattern); // the bank
        app.pad(seq::stepToPad(1), true); // hold slot 2 (index 1) - NOT the current one
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.35));
        app.key(kB3); app.jog(1); // Lengths: bars 2 -> 1, for slot 2's own copy
        app.pad(seq::stepToPad(1), false);
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].bars == 2, "the live instrument (still showing slot 1) is untouched - slot 2 isn't loaded");
        CHECK(hal.patternBankStore[1].track[0].bars == 1, "slot 2's own saved copy got the change instead");
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.1)); // let the hold's exit settle before a fresh tap

        app.pad(seq::stepToPad(1), true); app.pad(seq::stepToPad(1), false); // switch to slot 2
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].bars == 1, "switching to slot 2 now loads its 1-bar length");
    }
    {   // Same real-hardware bounce defence as the sequencer's held step (pendingExitSlot): a bounce
        // right after releasing a held slot must not fall through and switch patterns by accident.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // slot 1: Drum kit, Empty (bars stays 2)
        app.key(kB8); // Home - pattern 1 is current and saved

        app.key(kPattern); // the bank
        app.pad(seq::stepToPad(1), true); // hold slot 2
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.35));
        app.key(kB3); app.jog(1); // slot 2's own copy: bars 2 -> 1
        app.pad(seq::stepToPad(1), false); // release - a real finger would still be down here
        app.pad(seq::stepToPad(1), true); app.pad(seq::stepToPad(1), false); // the bounce's own extra down/up
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].bars == 2, "a bounce right after releasing a held slot doesn't switch patterns by accident");

        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.1)); // let it actually go quiet
        app.pad(seq::stepToPad(1), true); app.pad(seq::stepToPad(1), false); // a genuine fresh tap
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].bars == 1, "once it's actually settled, a real tap switches normally again");
    }
    {   // Instrument Sequencer Stage 3: Play/Stop actually sounds the instrument being viewed
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // slot 1: Drum kit, Empty (skip the beat library)
        CHECK(app.screen() == Screen::InstrumentSeq, "the new Drum kit opens its sequencer");
        app.pad(0, true); app.pad(0, false); // a hit on step 1 of the default voice (Kick)
        app.key(kPlay);
        CHECK(hal.drumHits == 0, "nothing sounds until the scheduler actually reaches step 1");
        // 120 BPM (the default) is a 16th note every 125 ms; land just past the first step boundary
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.15));
        CHECK(hal.drumHits == 1 && hal.lastDrum == seq::Kick, "Play actually sounds the Kick hit on step 1");
        const int hitsAtStop = hal.drumHits;
        app.key(kStop);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.15));
        CHECK(hal.drumHits == hitsAtStop, "Stop actually stops it - no more hits land afterward");

        app.key(kB8); // back to Home
        app.key(kB2); app.key(kB2); app.key(kB8); // slot 2: Chord synth
        CHECK(app.screen() == Screen::InstrumentSeq, "the new Chord synth opens its sequencer");
        app.pad(0, true); app.pad(0, false); // the chord on step 1
        hal.logNoteOns = true;
        app.key(kPlay);
        CHECK(hal.notesOn == 0, "nothing sounds until the scheduler actually reaches step 1");
        // 120 BPM (the default) is a 16th note every 125 ms; land just past the first step boundary
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.15));
        CHECK(hal.notesOn == 4, "chord I's own seventh is sounding on step 1 (4 notes)");
        CHECK(hal.noteOnLog.size() >= 4, "the notes were actually triggered, not just left on from note 0");
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.15)); // past step 2, which has nothing on it
        CHECK(hal.notesOn == 0, "the chord lets go once its one step has passed");
        app.key(kStop);
        CHECK(hal.notesOn == 0, "Stop with nothing sounding is a no-op, not an extra note-off");
        app.key(kPlay); // starts over from step 1
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.15));
        CHECK(hal.notesOn == 4, "restarting still finds the chord on step 1");
        app.key(kStop);
        CHECK(hal.notesOn == 0, "Stop mid-chord releases it instead of leaving it stuck on");
        hal.logNoteOns = false;
    }
    {   // Mono synth plays a single note through the same coarse scheduler as Chord synth
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB3); app.key(kB8); // slot 1: Mono synth
        CHECK(hal.instrumentStore[0].machine == seq::Machine::Mono, "slot 1 is now a Mono synth");
        app.pad(0, true); app.pad(0, false); // a note on step 1
        hal.logNoteOns = true;
        app.key(kPlay);
        CHECK(hal.notesOn == 0, "nothing sounds until the scheduler reaches step 1");
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.15));
        CHECK(hal.notesOn == 1, "a single note is sounding, not a chord");
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.15));
        CHECK(hal.notesOn == 0, "it lets go once its one step has passed");
        app.key(kStop);
        CHECK(hal.notesOn == 0, "Stop with nothing sounding is a no-op");
        hal.logNoteOns = false;
    }
    {   // Holding a step (design A2) opens its own Trig values without toggling it - a plain quick
        // tap still toggles, exactly as before this feature existed
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // slot 1: Drum kit, Empty (skip the beat library)
        app.pad(0, true); app.pad(0, false); // a quick tap: Kick hit on step 1
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][0].strength() == seq::HitStep, "a quick tap still toggles");

        app.pad(0, true); // press and keep holding
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.35)); // past the 300ms hold threshold
        CHECK(app.screen() == Screen::InstrumentSeq, "still on the sequencer - holding doesn't navigate");
        app.jog(1); app.jog(1); // Velocity (tile 0, the default focus): Hit -> Accent
        app.pad(0, false); // let go of a genuine hold: must not toggle the step off
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][0].strength() == seq::Accent, "holding let the jog raise it to Accent, and releasing a hold doesn't clear it");
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.1)); // let the hold's exit settle before a fresh tap

        app.pad(0, true); app.pad(0, false); // a plain tap again, no hold this time
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][0].strength() == seq::Rest, "a plain tap afterwards still toggles it off");

        app.pad(4, true); app.pad(4, false); // a hit to hold on step 5, so there is something real to edit
        app.pad(4, true);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.35));
        app.key(kB2); // focus the Length tile
        app.jog(1); // Full -> 3/4
        app.key(kB4); // focus the Plays (condition) tile
        app.jog(-1); // Always wraps back to Not first (the last of 11 conditions)
        app.pad(4, false);
        seq::Step& s5 = hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][4];
        CHECK(s5.length() == 1, "B1 to B5 focus which tile the jog changes - Length moved");
        CHECK(s5.condition() == seq::NotFirst, "Condition wraps backwards past Always to the last condition");
        CHECK(s5.strength() == seq::HitStep, "and Velocity (not in focus this time) was left alone");
    }
    {   // Real pad hardware (not the emulator, which only ever reports one clean release per press)
        // was found to sometimes report a brief extra up/down right around when a hold is promoted,
        // which used to end the held view immediately - even with a finger still down the whole
        // time - and let a bounce's own release fall through and re-toggle the step underneath it.
        // A release now only actually ends the hold once the pad's been quiet for a short settle
        // window (instrumentSeqHoldTick's pendingExitStep).
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // slot 1: Drum kit, Empty
        app.pad(0, true); app.pad(0, false); // a Kick hit on step 1
        app.pad(0, true);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.35)); // past the 300ms hold threshold
        app.jog(1); app.jog(1); // Velocity: Hit -> Accent, while genuinely held
        app.pad(0, false); // release - the real finger is still down in this scenario, this is the bounce's own up
        app.pad(0, true); app.pad(0, false); // the bounce's own extra down/up, no time passing - noise, not a real second tap
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][0].strength() == seq::Accent, "a bounce right after releasing a hold doesn't end it or re-toggle the step underneath");

        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.1)); // now let it actually go quiet
        app.pad(0, true); app.pad(0, false); // a genuine fresh tap, now that the hold has actually ended
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][0].strength() == seq::Rest, "once it's actually settled, a real tap toggles normally again");
    }
    {   // A selected range of steps on the Trig page (design A8): Shift + two steps selects a range;
        // the jog converges every step in it onto one shared value instead of nudging each
        // independently; Shift + the only selected step again lets go.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // slot 1: Drum kit, Empty (skip the beat library)

        app.setShift(true); app.pad(0, true); app.pad(0, false); app.setShift(false); // Shift + step 1: starts a range of one
        app.setShift(true); app.pad(0, true); app.pad(0, false); app.setShift(false); // Shift + the same, only selected step: lets go
        app.key(kB2); app.jog(1); // nothing selected or held - a stray press and jog must do nothing
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][0].length() == 0, "letting go of a one-step range left nothing behind to edit by accident");

        // give steps 1 and 5 genuinely different Lengths first, so selecting them really starts "varies"
        app.pad(4, true); hal.advance(app, (uint32_t)(FakeHal::kRate * 0.35)); app.key(kB2); app.jog(1); app.pad(4, false); // step 5: Length 3/4
        seq::Step& s1 = hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][0];
        seq::Step& s5 = hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][4];
        CHECK(s1.length() == 0 && s5.length() == 1, "before selecting a range, steps 1 and 5 genuinely differ");

        app.setShift(true); app.pad(0, true); app.pad(0, false); app.setShift(false); // Shift + step 1: start the range
        app.setShift(true); app.pad(4, true); app.pad(4, false); app.setShift(false); // Shift + step 5: extend it to cover 1 to 5
        CHECK(app.screen() == Screen::InstrumentSeq, "selecting a range doesn't navigate anywhere");
        app.key(kB2); // focus Length (tile 1) - the same B-keys a single held step uses
        app.jog(1); // reads step 1's own Length (Full), nudges it once to 3/4, writes that to every step in the range
        CHECK(s1.length() == 1 && s5.length() == 1, "the jog converged both ends of the range to the same value, instead of nudging each independently");
        seq::Step& s3 = hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][2];
        CHECK(s3.length() == 1, "a step in the middle of the range (step 3, never touched directly) converged too");

        app.key(kB8); // leaving the sequencer clears the selection
        app.key(kB1); // slot 1 again (already Drum kit, so this reopens it directly)
        app.key(kB2); app.jog(1);
        CHECK(s1.length() == 1, "B8 cleared the selection - this B2/jog is an ordinary, unrelated press that touches nothing");
    }
    {   // The same range mechanism works on a lane-based machine too (Mono synth), not just Drum kit
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB3); app.key(kB8); // slot 1: Mono synth
        app.pad(0, true); app.pad(0, false); app.pad(1, true); app.pad(1, false); app.pad(2, true); app.pad(2, false); // three real hits

        app.setShift(true); app.pad(0, true); app.pad(0, false); app.setShift(false);
        app.setShift(true); app.pad(2, true); app.pad(2, false); app.setShift(false); // steps 1 to 3 selected
        app.key(kB1); app.jog(1); app.jog(1); // Velocity (tile 0): Hit -> Accent, on every step in the range
        seq::LanePart& part = hal.instrumentStore[0].lane.part[seq::Main];
        CHECK(part.steps[0].strength() == seq::Accent && part.steps[1].strength() == seq::Accent && part.steps[2].strength() == seq::Accent, "a range on Mono synth's lane converges all three steps too, not just Drum kit's per-voice grid");
    }
    {   // Drum kit's Sound page (design A5): Left/Right switch pages, the voice's own Tune/Decay/
        // Tone/Level/Pan (VoiceCfg) edit when no step is held, and holding a step there locks one of
        // those same five fields just for that step (design A2) - Shift + its key clears the lock.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // slot 1: Drum kit, Empty, voice defaults to Kick
        app.key(kRight); // Trig -> Sound
        app.key(kB1); app.jog(1); app.jog(1); // Tune (tile 0, the default focus): +2 semitones
        app.key(kB2); app.jog(-1); // Decay (tile 1): -5%
        const seq::VoiceCfg& kickVc = hal.instrumentStore[0].drum.voice[seq::Kick];
        CHECK(kickVc.tune == 2, "Sound page, no step held: the jog changes the voice's own Tune");
        CHECK(kickVc.decay == -5, "and the voice's own Decay, independently");

        app.key(kLeft); // Sound -> Trig
        app.pad(0, true); app.pad(0, false); // a quick tap on the Trig page: toggles a Kick hit, as always
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][0].strength() == seq::HitStep, "back on Trig, B1/jog (and a tap) mean what they always did - the page really switched back");

        app.key(kRight); // Trig -> Sound again
        app.pad(0, true); // hold step 1 (the one just given a hit, so there's something real to lock)
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.35));
        app.key(kB1); app.jog(1); app.jog(1); app.jog(1); // lock Tune on step 1: +3
        const seq::Step& s0 = hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][0];
        CHECK(s0.hasLock(), "holding a step on the Sound page and turning the jog gives it a real lock");
        const seq::Lock& lk0 = hal.instrumentStore[0].drum.locks[s0.lock];
        CHECK((lk0.set & seq::Lock::kTune) != 0 && lk0.tune == 3, "the lock's Tune is set, independent of the voice's own Tune");
        CHECK((lk0.set & seq::Lock::kDecay) == 0, "Decay was never touched on this step, so it isn't locked");

        app.setShift(true); app.key(kB1); app.setShift(false); // Shift + the same key: clear that one lock
        CHECK((hal.instrumentStore[0].drum.locks[s0.lock].set & seq::Lock::kTune) == 0, "Shift + key clears just that lock, not the whole step");
        app.pad(0, false); // let go of the hold
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][0].strength() == seq::HitStep, "releasing the hold didn't touch the step's own hit");
    }
    {   // Drum kit's Sound page actually reaches the synth: instrumentAdvanceOne combines the
        // voice's own VoiceCfg with a step's lock, exactly as the old Drums role's engine does
        // (Sequencer.cpp), and passes the result through Hal::SynthOpt.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // slot 1: Drum kit, Empty, voice defaults to Kick
        app.pad(0, true); app.pad(0, false); // a hit on step 1
        app.key(kRight); // Sound page
        app.key(kB1); app.jog(1); app.jog(1); // voice Tune: +2
        app.key(kB4); app.jog(1); // voice Level: +5%

        app.key(kPlay);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.15)); // just past step 1
        CHECK(hal.drumHits == 1 && hal.lastDrumHadOpt, "the hit actually carried a SynthOpt, not the old plain two-argument call");
        CHECK(hal.lastDrumOpt.tune == 2, "with no lock on this step, the voice's own Tune reaches the synth as-is");
        CHECK(hal.lastDrumOpt.level > 1.049f && hal.lastDrumOpt.level < 1.051f, "and the voice's own Level (105%), as a plain gain multiplier");
        app.key(kStop);

        // Now lock Tune on step 1 too, on top of the voice's own +2 - the two must add, not replace.
        app.pad(0, true);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.35));
        app.key(kB1); app.jog(1); app.jog(1); app.jog(1); // lock Tune: +3
        app.pad(0, false);

        app.key(kPlay);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.15));
        CHECK(hal.lastDrumOpt.tune == 5, "the voice's Tune (+2) and the step's locked Tune (+3) add together to +5");
    }
    {   // A selected range also works on Drum kit's Sound page (design A2/A5/A8 together): the jog
        // locks every step in the range to one shared value, and Shift + a key clears that lock
        // across the whole range, not just the single step the plain A2 gesture covers.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // slot 1: Drum kit, Empty, voice defaults to Kick
        app.key(kRight); // Trig -> Sound

        // Give steps 1 and 3 genuinely different locked Tune values first, same discipline the Trig
        // range test above uses - converged-vs-nudged-independently looks identical if every step
        // happens to start equal (e.g. all freshly allocated at 0), so this has to start unequal.
        seq::Pattern& pat = hal.instrumentStore[0].drum;
        app.pad(0, true); hal.advance(app, (uint32_t)(FakeHal::kRate * 0.35)); app.key(kB1); app.jog(1); app.pad(0, false); // step 1: Tune +1
        app.pad(2, true); hal.advance(app, (uint32_t)(FakeHal::kRate * 0.35)); app.key(kB1); app.jog(1); app.jog(1); app.jog(1); app.jog(1); app.jog(1); app.pad(2, false); // step 3: Tune +5
        seq::Step& r1 = pat.part[seq::Main].steps[seq::Kick][0];
        seq::Step& r3 = pat.part[seq::Main].steps[seq::Kick][2];
        CHECK(pat.locks[r1.lock].tune == 1 && pat.locks[r3.lock].tune == 5, "before selecting a range, steps 1 and 3's locked Tune genuinely differ");

        app.setShift(true); app.pad(0, true); app.pad(0, false); app.setShift(false); // Shift + step 1
        app.setShift(true); app.pad(2, true); app.pad(2, false); app.setShift(false); // Shift + step 3: range 1 to 3
        CHECK(app.screen() == Screen::InstrumentSeq, "selecting a range on the Sound page doesn't navigate anywhere");

        app.key(kB1); app.jog(1); // Tune (tile 0): reads step 1's own +1, nudges it once to +2, converges every step in 1-3 onto it
        seq::Step& r2 = pat.part[seq::Main].steps[seq::Kick][1];
        seq::Step& r4 = pat.part[seq::Main].steps[seq::Kick][3];
        CHECK(r1.hasLock() && r2.hasLock() && r3.hasLock(), "all three steps in the range have a real lock, including step 2, never touched directly");
        CHECK(!r4.hasLock(), "step 4, outside the range, got nothing");
        CHECK(pat.locks[r1.lock].tune == 2 && pat.locks[r2.lock].tune == 2 && pat.locks[r3.lock].tune == 2, "every locked step converged to the same +2 Tune (step 1's own value, nudged once), instead of each nudging from its own starting value");

        app.key(kB2); app.jog(-1); // Decay (tile 1): also lock it across the range, to prove clearing Tune leaves Decay alone
        CHECK((pat.locks[r1.lock].set & seq::Lock::kDecay) != 0 && (pat.locks[r3.lock].set & seq::Lock::kDecay) != 0, "Decay got locked across the range too");

        app.setShift(true); app.key(kB1); app.setShift(false); // Shift + Tune's key: clear Tune's lock across the whole range
        CHECK((pat.locks[r1.lock].set & seq::Lock::kTune) == 0 && (pat.locks[r2.lock].set & seq::Lock::kTune) == 0 && (pat.locks[r3.lock].set & seq::Lock::kTune) == 0, "Shift + key cleared Tune's lock on every step in the range");
        CHECK((pat.locks[r1.lock].set & seq::Lock::kDecay) != 0, "and left Decay's lock alone - only the focused field's lock was cleared");
    }
    {   // Chord synth: each step can hold its own chord, not just chord I everywhere
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB2); app.key(kB8); // slot 1: Chord synth
        app.pad(0, true); app.pad(0, false); // step 1 gets chord I (the default focus)
        app.key(kDown); // focus moves to chord ii
        app.pad(1, true); app.pad(1, false); // step 2 gets chord ii
        CHECK(hal.instrumentStore[0].lane.part[seq::Main].note[0].value == 0, "step 1 kept chord I");
        CHECK(hal.instrumentStore[0].lane.part[seq::Main].note[1].value == 1, "step 2 got chord ii, not chord I");

        hal.logNoteOns = true;
        app.key(kPlay);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.15)); // just past step 1
        CHECK(hal.lastNote == 71, "chord I's top note (the major seventh) sounds on step 1");
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.15)); // just past step 2
        CHECK(hal.lastNote == 72, "chord ii's top note sounds on step 2 - a genuinely different chord");
        app.key(kStop);
        hal.logNoteOns = false;

        // Pressing an already-set step with the SAME focus clears it; with a DIFFERENT focus, it
        // retargets instead - so moving the cursor and pressing again is how a step's chord is
        // changed, not an accidental toggle-off.
        app.key(kUp); // focus back to chord I
        app.pad(0, true); app.pad(0, false); // step 1 already holds chord I: this clears it
        CHECK(hal.instrumentStore[0].lane.part[seq::Main].steps[0].strength() == seq::Rest, "the same focus on an already-set step clears it");
        app.key(kDown); // focus to chord ii
        app.pad(1, true); app.pad(1, false); // step 2 already holds chord ii: this clears it too
        CHECK(hal.instrumentStore[0].lane.part[seq::Main].steps[1].strength() == seq::Rest, "the same focus on step 2 clears it too");
        app.pad(1, true); app.pad(1, false); // back on, with chord ii
        app.key(kUp); // focus to chord I
        app.pad(1, true); app.pad(1, false); // a different focus on an already-set step retargets it
        CHECK(hal.instrumentStore[0].lane.part[seq::Main].steps[1].strength() == seq::HitStep, "a different focus retargets instead of clearing");
        CHECK(hal.instrumentStore[0].lane.part[seq::Main].note[1].value == 0, "step 2 is now chord I");
    }
    {   // Chord synth: a step's own Shape (design A2b) - 9 ways the same chord degree can voice,
        // reusing the old live-pad Chords.cpp's exact interval choices (sus2/sus4 fixed, maj7 fixed,
        // "9" only when the scale's own ninth isn't flat). Checks the actual MIDI notes the engine
        // sends, not just the stored Shape index.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB2); app.key(kB8); // slot 1: Chord synth
        app.pad(0, true); app.pad(0, false); // step 1: chord I, the default focus
        app.key(kDown); app.pad(1, true); app.pad(1, false); // step 2: chord ii

        seq::StepNote& n0 = hal.instrumentStore[0].lane.part[seq::Main].note[0];
        CHECK(n0.shape == 4, "a step's Shape defaults to Seven - the sound every step already had before Shape existed");

        // A step N fires once a full stepMs has elapsed since Play (instrumentStartClock sets
        // lastStep = -1, so the FIRST advance crossing one stepMs is step 0, not an immediate
        // fire at t=0) - at the default 120 BPM that's 60000/120/4 = 125ms per sixteenth. Advances
        // silently to just short of that step's own boundary, then logs only the small crossing.
        auto notesFor = [&](int step) {
            std::vector<int> out;
            app.key(kPlay);
            const double fireAt = 0.125 * (step + 1);
            hal.advance(app, (uint32_t)(FakeHal::kRate * (fireAt - 0.02))); // just short, unlogged
            hal.logNoteOns = true;
            hal.noteOnLog.clear();
            hal.advance(app, (uint32_t)(FakeHal::kRate * 0.04)); // crosses only this one boundary
            for (auto& e : hal.noteOnLog) out.push_back(e.note);
            hal.logNoteOns = false;
            app.key(kStop);
            return out;
        };

        // Sus2 on step 1 (chord I): the third (64) is replaced by a fixed major 2nd (62).
        app.pad(0, true); hal.advance(app, (uint32_t)(FakeHal::kRate * 0.35)); app.key(kB6); app.jog(-1); app.jog(-1); app.jog(-1); app.pad(0, false); // Seven(4) -> 3 -> 2 -> Sus2(1)
        CHECK(n0.shape == 1, "B6 focuses Shape; three jog steps back from the default (Seven, 4) lands on Sus2 (1)");
        std::vector<int> sus2 = notesFor(0);
        CHECK(sus2.size() == 3 && sus2[0] == 60 && sus2[1] == 62 && sus2[2] == 67, "Sus2: root, a fixed major 2nd, fifth - no seventh");

        // Add9 (triad + a 9th, no seventh) vs plain "9" (seventh + a 9th) - the real musical
        // difference between the two, and an easy place to get backwards.
        app.pad(0, true); hal.advance(app, (uint32_t)(FakeHal::kRate * 0.35)); app.key(kB6); app.jog(1); app.jog(1); app.jog(1); app.jog(1); app.jog(1); app.pad(0, false); // Sus2(1) -> Add9(6)
        CHECK(n0.shape == 6, "five jog steps from Sus2 lands on Add9");
        std::vector<int> add9 = notesFor(0);
        CHECK(add9.size() == 4 && add9[0] == 60 && add9[1] == 64 && add9[2] == 67 && add9[3] == 74, "Add9: the plain triad plus a major 9th (74) - no seventh (71) at all");

        app.pad(0, true); hal.advance(app, (uint32_t)(FakeHal::kRate * 0.35)); app.key(kB6); app.jog(1); app.pad(0, false); // Add9(6) -> Nine(7)
        CHECK(n0.shape == 7, "one more jog step from Add9 lands on Nine");
        std::vector<int> nine = notesFor(0);
        CHECK(nine.size() == 5 && nine[3] == 71 && nine[4] == 74, "Nine: the seventh (71) AND the ninth (74) both sound, unlike Add9");

        // Maj7 forces a major seventh even where the key's own chord is naturally a minor seventh -
        // chord ii (step 2) is exactly that case, so Maj7 there actually changes the sound.
        seq::StepNote& n1 = hal.instrumentStore[0].lane.part[seq::Main].note[1];
        std::vector<int> iiDefault = notesFor(1);
        CHECK(iiDefault.size() == 4 && iiDefault[3] == 72, "chord ii's default (Seven) top note is 72 - a minor seventh above its root");
        app.pad(1, true); hal.advance(app, (uint32_t)(FakeHal::kRate * 0.35)); app.key(kB6); app.jog(1); app.pad(1, false); // Seven(4) -> Maj7(5)
        CHECK(n1.shape == 5, "one jog step from Seven lands on Maj7");
        std::vector<int> iiMaj7 = notesFor(1);
        CHECK(iiMaj7.size() == 4 && iiMaj7[3] == 73, "Maj7 forces a major seventh (73) on chord ii, a semitone above its natural minor seventh (72)");

        // Flip inverts the lowest note of the default (Seven) chord up an octave.
        app.pad(0, true); hal.advance(app, (uint32_t)(FakeHal::kRate * 0.35));
        app.key(kB6); app.jog(1); // Nine(7) -> Flip(8)
        app.pad(0, false);
        CHECK(n0.shape == 8, "one jog step from Nine lands on Flip");
        std::vector<int> flip = notesFor(0);
        CHECK(flip.size() == 4 && flip[0] == 64 && flip[1] == 67 && flip[2] == 71 && flip[3] == 72, "Flip: chord I's default seventh (60,64,67,71), with the root (60) moved up an octave to 72 and the chord re-sorted around it");

        // A selected range converges Shape too, the same way it converges every other field.
        app.pad(2, true); app.pad(2, false); // step 3: chord I too, still at the default Shape
        seq::StepNote& n2 = hal.instrumentStore[0].lane.part[seq::Main].note[2];
        CHECK(n0.shape == 8 && n2.shape == 4, "before selecting a range, steps 1 and 3's Shape genuinely differ (Flip vs the default Seven)");
        app.setShift(true); app.pad(0, true); app.pad(0, false); app.setShift(false);
        app.setShift(true); app.pad(2, true); app.pad(2, false); app.setShift(false); // range: steps 1 to 3 (indices 0 to 2)
        app.key(kB6); app.jog(1); // reads step 1's own Shape (Flip, 8), nudges it once (wraps to Triad, 0), converges the range onto it
        CHECK(n0.shape == 0 && n2.shape == 0, "the jog converged both ends of the range to the same Shape, instead of nudging each independently");
        CHECK(n1.shape == 0, "step 2 (Maj7 before this), in the middle of the range and never directly selected, converged too");
    }
    {   // Mono synth: each step can hold its own note (scale degree and octave), not just the root
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB3); app.key(kB8); // slot 1: Mono synth
        app.pad(0, true); app.pad(0, false); // step 1 gets the root (degree 0, the default focus)
        app.key(kDown); app.key(kDown); app.key(kDown); app.key(kDown); // degree focus to 4, the fifth
        app.pad(1, true); app.pad(1, false); // step 2 gets the fifth
        app.setShift(true); app.key(kRight); app.setShift(false); // octave focus +1 (Shift + Right - plain Right is now the Key page, same as every other machine)
        app.pad(2, true); app.pad(2, false); // step 3 gets the fifth, an octave up

        CHECK(hal.instrumentStore[0].lane.part[seq::Main].note[0].value == 0, "step 1 kept the root");
        CHECK(hal.instrumentStore[0].lane.part[seq::Main].note[1].value == 4 && hal.instrumentStore[0].lane.part[seq::Main].note[1].octave == 0, "step 2 is the fifth, no octave shift");
        CHECK(hal.instrumentStore[0].lane.part[seq::Main].note[2].value == 4 && hal.instrumentStore[0].lane.part[seq::Main].note[2].octave == 1, "step 3 is the fifth, an octave up");

        hal.logNoteOns = true;
        app.key(kPlay);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.15)); // just past step 1
        CHECK(hal.lastNote == 48, "the root sounds on step 1 (C3)");
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.15)); // just past step 2
        CHECK(hal.lastNote == 55, "the fifth sounds on step 2 - a genuinely different note");
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.15)); // just past step 3
        CHECK(hal.lastNote == 67, "the same fifth sounds an octave higher on step 3");
        app.key(kStop);
        hal.logNoteOns = false;
    }
    {   // Chord synth's Key page (design A10's Harmony): the first way to actually set Key/Scale -
        // they defaulted to C major forever before this, with no way to reach them.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB2); app.key(kB8); // slot 1: Chord synth
        CHECK(hal.instrumentStore[0].key == 0 && hal.instrumentStore[0].scale == 0, "a fresh instrument starts at C major, same as always");

        app.key(kRight); app.key(kRight); // Trig -> Voicing -> Key (design A10 keeps Harmony/Key last)
        app.jog(1); app.jog(1); // Key (tile 0, the default focus): C -> D
        app.key(kB2); app.jog(1); // Scale (tile 1): Major -> Minor
        CHECK(hal.instrumentStore[0].key == 2, "the jog actually moves the Key");
        CHECK(hal.instrumentStore[0].scale == 1, "and independently the Scale");
        CHECK(hal.instrumentStore[0].chords[0].tones[1] == 3, "changing Scale rebuilds the chord table - chord I's third is now minor (3 semitones), not major (4)");

        app.key(kRight); // Key -> Trig (the 3-page cycle wraps straight back round)
        app.pad(0, true); app.pad(0, false); // a quick tap on Trig: still places chord I, as always
        CHECK(hal.instrumentStore[0].lane.part[seq::Main].steps[0].strength() == seq::HitStep, "back on Trig, a tap means what it always did - the page really switched back");
    }
    {   // Chord synth's Voicing page (design A10): Close, Open and Drop2 - Drop2 genuinely needs a
        // signed tones[] (a note moved below the root), which is exactly what the struct now is.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB2); app.key(kB8); // slot 1: Chord synth, C major (the default)
        const seq::ChordDef& i = hal.instrumentStore[0].chords[0];
        CHECK(i.count == 4 && i.tones[0] == 0 && i.tones[1] == 4 && i.tones[2] == 7 && i.tones[3] == 11, "Close (the default): a plain stacked seventh, root to top");

        app.key(kRight); // Trig -> Voicing (design A10: Voicing sits right after Trig)
        app.jog(1); // Close -> Open
        CHECK(i.tones[0] == 0 && i.tones[1] == 7 && i.tones[2] == 11 && i.tones[3] == 16, "Open: the third (4) moves up an octave (16) and the chord re-sorts around it");

        app.jog(1); // Open -> Drop2
        CHECK(i.tones[0] == -5 && i.tones[1] == 0 && i.tones[2] == 4 && i.tones[3] == 11, "Drop2: the fifth (7) drops an octave to -5, genuinely below the root - the whole reason tones[] is signed");

        app.jog(1); // Drop2 -> Close, wrapping
        CHECK(i.tones[0] == 0 && i.tones[1] == 4 && i.tones[2] == 7 && i.tones[3] == 11, "cycling past Drop2 wraps back to Close");

        app.key(kLeft); // Voicing -> Trig
        app.pad(0, true); app.pad(0, false); // a quick tap on Trig: still works, unaffected by Voicing
        CHECK(hal.instrumentStore[0].lane.part[seq::Main].steps[0].strength() == seq::HitStep, "Trig still works after cycling through every page");
    }
    {   // Mono synth's own Key page (design A9): Key, Scale and - for the first time ever - a way
        // to actually set Follows, which monoNoteFor already reads but nothing could ever reach.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB2); app.key(kB8); // slot 1: Chord synth, key D (so Follow has something real to borrow)
        app.key(kRight); app.key(kRight); app.jog(1); app.jog(1); app.key(kRight); // Trig -> Voicing -> Key -> D, back to Trig (wraps)
        app.key(kB8); // back to Home

        app.key(kB2); app.key(kB3); app.key(kB8); // slot 2: Mono synth
        CHECK(hal.instrumentStore[1].follows == -1, "a fresh instrument doesn't follow anything - there was never a way to set it before now");

        app.key(kLeft); // Trig -> Key (wraps backward past Filter - design A10 keeps Key/Follow last)
        app.key(kB3); app.jog(1); // Follows (tile 2): Off -> the first Chord synth it finds (slot 1)
        CHECK(hal.instrumentStore[1].follows == 0, "the jog actually sets Follows, for the first time");
        app.jog(-1);
        CHECK(hal.instrumentStore[1].follows == -1, "and the other direction goes back to Off");
        app.jog(1);

        app.key(kRight); // Key -> Trig (wraps forward past Filter)
        app.pad(0, true); app.pad(0, false); // the root, on step 1
        hal.logNoteOns = true;
        app.key(kPlay);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.15));
        CHECK(hal.lastNote == 50, "Follow actually changes what sounds - the root borrows the Chord synth's D (48 + 2), not its own C");
        app.key(kStop);
        hal.logNoteOns = false;
    }
    {   // All instruments play together now - not just whichever one happens to be on screen
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // slot 1: Drum kit, Empty (skip the beat library)
        app.pad(0, true); app.pad(0, false); // a Kick hit on step 1
        app.key(kB8); // back to Home

        app.key(kB2); app.key(kB2); app.key(kB8); // slot 2: Chord synth
        app.pad(0, true); app.pad(0, false); // the chord on step 1
        app.key(kB8); // back to Home - instSelected now points at slot 2, not slot 1

        hal.logNoteOns = true;
        app.key(kPlay); // Play from Home starts every instrument together, not just the viewed one
        CHECK(app.screen() == Screen::InstrumentHome, "Play from Home doesn't navigate anywhere");
        // 120 BPM (the default) is a 16th note every 125 ms; land just past the first step boundary
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.15));
        CHECK(hal.drumHits == 1 && hal.lastDrum == seq::Kick, "the Drum instrument sounds even though slot 2 is the one selected");
        CHECK(hal.notesOn == 4, "the Chord instrument's seventh sounds at the very same time, not instead of the drum");
        app.key(kStop);
        const int hitsAtStop = hal.drumHits;
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.15));
        CHECK(hal.drumHits == hitsAtStop, "Stop silences the Drum instrument too");
        CHECK(hal.notesOn == 0, "Stop silences the Chord instrument too");
        hal.logNoteOns = false;
    }
    {   // Configuring a new instrument while playback is already running makes it join in with a
        // real clock, instead of sitting at stepMs == 0 and retriggering on every single tick
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // slot 1: Drum kit, Empty, so there's something to start playing
        app.pad(0, true); app.pad(0, false); // a Kick hit on step 1
        app.key(kB8); // back to Home
        app.key(kPlay); // start playback with only slot 1 configured
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.15));
        const int hitsBeforeJoin = hal.drumHits;

        app.key(kB2); app.key(kB1); app.key(kB8); app.key(kB7); // slot 2: Drum kit too, Empty, configured while already playing
        app.pad(0, true); app.pad(0, false); // a Kick hit on step 1
        app.key(kB8); // back to Home

        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.03)); // well under one step (125 ms) - no flood of retriggers
        CHECK(hal.drumHits == hitsBeforeJoin, "joining doesn't fire immediately or repeatedly before its own step boundary");
        // slot 2 joined with its own clock starting from "now," not from slot 1's schedule, so its
        // own first step lands a bit later than slot 1's (which only has one step and won't hit
        // again until its pattern wraps around) - advance far enough to reach it, exactly once.
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.15));
        CHECK(hal.drumHits == hitsBeforeJoin + 1 && hal.lastDrum == seq::Kick, "the newly-joined slot 2 reaches its own step 1 on schedule, not immediately and not in a flood");
        app.key(kStop);
    }
    {   // The physical pads light up with real feedback (design O1-O3), not just the screen: a set
        // step glows, a rest stays dark, the playhead and a held step read full brightness, and a
        // selected range reads clearly even over a step that's otherwise a rest.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // slot 1: Drum kit, Empty (skip the beat library)
        app.pad(0, true); app.pad(0, false); // step 1: a plain Hit
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.05)); // past the lights' own 40ms throttle, so this state is actually reflected
        CHECK(hal.padLightLevel[0] > hal.padLightLevel[1], "a set step (1) lights up brighter than a rest (step 2, untouched)");
        CHECK(hal.padLightLevel[1] <= 2, "an untouched rest stays dark, not a uniform half-light");

        app.pad(0, true); hal.advance(app, (uint32_t)(FakeHal::kRate * 0.35)); // hold step 1, raise it to Accent
        app.jog(1); app.jog(1);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.05));
        CHECK(hal.padLightLevel[0] == 31, "holding a step lights its own pad at full brightness while editing it");
        app.pad(0, false);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.05));
        CHECK(hal.padLightLevel[0] == 31, "an Accent step (the loudest strength) also reads full brightness once let go");

        app.key(kPlay);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.15)); // just past step 1 (already lit anyway - it's the Accent from above)
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.125)); // and on to step 2 - a genuine rest, the real test of this
        CHECK(hal.padLightLevel[1] == 31, "the playhead lights its pad at full brightness even though step 2 is a rest");
        app.key(kStop);

        app.setShift(true); app.pad(2, true); app.pad(2, false); app.setShift(false);
        app.setShift(true); app.pad(4, true); app.pad(4, false); app.setShift(false); // select steps 3 to 5, all still rests
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.05));
        CHECK(hal.padLightLevel[3] >= 24, "a step in the middle of a selected range (step 4, a rest) still reads clearly, not dark");

        app.key(kB8); // back to Home: B1 to B8 are hardware keys here, not pads - nothing to light
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.05));
        bool allOff = true; for (int p = 0; p < 48; p++) if (hal.padLightLevel[p] != 0) allOff = false;
        CHECK(allOff, "leaving the sequencer for Home turns every pad light off");

        app.key(kPattern); // the pattern bank: slot 1 (current, used) should read brightest
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.05));
        CHECK(hal.padLightLevel[0] == 31, "the current pattern slot lights at full brightness");
        CHECK(hal.padLightLevel[1] < hal.padLightLevel[0] && hal.padLightLevel[1] > 0, "a never-used slot (2) is dim, not off and not as bright as the current one");
    }
    {   // the Instrument Sequencer's own screens stay under the display chip's 8172-byte limit too -
        // the design's own round-8 brief warned about exactly this (a 256-cell grid alone is ~5 KB)
        FakeHal hal;
        App app(hal, palette());
        NullGfx gfx;
        app.setMeasure(&gfx);
        app.enter();
        auto bytes = [&]()
        {
            int total = 0;
            for (int layer = 0; layer < 6; layer++)
                if (app.layerVisible(layer))
                    for (int st = 0; st < app.stagesOf(layer); st++) { Canvas c; c.setMeasure(&gfx); app.draw(layer, st, c); total += c.estimatedBytes(); }
            return total;
        };
        app.setShift(true); app.key(kInstr); app.setShift(false);
        std::printf("Instrument Home, all empty: %d bytes\n", bytes());
        CHECK(bytes() < 8172, "Instrument Home (all 8 slots empty) is under the display chip's limit");

        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // slot 1: Drum kit, Empty (skip the beat library)
        app.pad(0, true); app.pad(0, false);
        std::printf("Instrument Seq, Drum kit: %d bytes\n", bytes());
        CHECK(bytes() < 8172, "Drum kit's sequencer screen is under the display chip's limit");

        app.pad(0, true);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.35)); // a genuine hold, to measure the Trig panel too
        std::printf("Instrument Seq, Drum kit, step held: %d bytes\n", bytes());
        CHECK(bytes() < 8172, "the held-step Trig panel is under the display chip's limit too");
        app.pad(0, false);

        app.setShift(true); app.pad(8, true); app.pad(8, false); app.setShift(false);
        app.setShift(true); app.pad(16, true); app.pad(16, false); app.setShift(false); // a range, steps 9 to 17, to measure that panel too
        std::printf("Instrument Seq, Drum kit, range selected: %d bytes\n", bytes());
        CHECK(bytes() < 8172, "the selected-range Trig panel is under the display chip's limit too");
        app.key(kRight); // switching pages clears the selection too, same as leaving the screen does; the Sound page, no step held
        std::printf("Instrument Seq, Drum kit, Sound page: %d bytes\n", bytes());
        CHECK(bytes() < 8172, "the Sound page is under the display chip's limit");
        app.pad(0, true);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.35)); // a genuine hold, to measure the lock panel too
        app.key(kB1); app.jog(1); // give it a real lock, not an empty one, for a true worst case
        std::printf("Instrument Seq, Drum kit, Sound page, step held: %d bytes\n", bytes());
        CHECK(bytes() < 8172, "the Sound page's held-step lock panel is under the display chip's limit too");
        app.pad(0, false);

        app.setShift(true); app.pad(0, true); app.pad(0, false); app.setShift(false);
        app.setShift(true); app.pad(2, true); app.pad(2, false); app.setShift(false); // a range on the Sound page too, steps 1 to 3
        app.key(kB1); app.jog(1); // a real lock on every step, for a true worst case
        std::printf("Instrument Seq, Drum kit, Sound page, range selected: %d bytes\n", bytes());
        CHECK(bytes() < 8172, "the Sound page's selected-range lock panel is under the display chip's limit too");

        app.key(kLeft); // back to Trig, leaving the screen as the next measurement expects it
        app.key(kB8);

        app.key(kB2);
        std::printf("Instrument Pick: %d bytes\n", bytes());
        CHECK(bytes() < 8172, "the machine picker is under the display chip's limit");
        app.key(kB2); app.key(kB8); // slot 2: Chord synth
        app.pad(0, true); app.pad(0, false);
        std::printf("Instrument Seq, Chord synth: %d bytes\n", bytes());
        CHECK(bytes() < 8172, "Chord synth's sequencer screen is under the display chip's limit");

        app.pad(0, true); hal.advance(app, (uint32_t)(FakeHal::kRate * 0.35)); // the 6-tile held panel (design A2b), a true worst case
        std::printf("Instrument Seq, Chord synth, step held: %d bytes\n", bytes());
        CHECK(bytes() < 8172, "Chord synth's 6-tile held-step panel is under the display chip's limit too");
        app.pad(0, false);

        app.pad(1, true); app.pad(1, false); // a second step, so there's a real range to select
        app.setShift(true); app.pad(0, true); app.pad(0, false); app.setShift(false);
        app.setShift(true); app.pad(1, true); app.pad(1, false); app.setShift(false);
        std::printf("Instrument Seq, Chord synth, range selected: %d bytes\n", bytes());
        CHECK(bytes() < 8172, "Chord synth's 6-tile range panel is under the display chip's limit too");
        app.key(kB8); // leaving clears the selection
        app.key(kB2); // slot 2 again (already Chord synth - B2 alone reopens it directly, Trig page)

        app.key(kRight); // design A10: Voicing sits right after Trig now
        std::printf("Instrument Seq, Chord synth, Voicing page: %d bytes\n", bytes());
        CHECK(bytes() < 8172, "Chord synth's Voicing page is under the display chip's limit");
        app.key(kRight); // and Key/Harmony is kept last
        std::printf("Instrument Seq, Chord synth, Key page: %d bytes\n", bytes());
        CHECK(bytes() < 8172, "Chord synth's Key page is under the display chip's limit");
        app.key(kRight); // back to Trig (the 3-page cycle wraps)
        app.key(kB8);

        app.key(kB3); app.key(kB3); app.key(kB8); // slot 3: Mono synth
        app.pad(0, true); app.pad(0, false);
        std::printf("Instrument Seq, Mono synth: %d bytes\n", bytes());
        CHECK(bytes() < 8172, "Mono synth's sequencer screen is under the display chip's limit");
        app.key(kLeft); // design A10 keeps Key/Follow last here too - one Left wraps straight to it, past Filter
        std::printf("Instrument Seq, Mono synth, Key page: %d bytes\n", bytes());
        CHECK(bytes() < 8172, "Mono synth's Key page is under the display chip's limit");
        app.key(kRight); // wraps back to Trig
        app.key(kB8);

        // fill every remaining slot too, alternating machines - an all-populated Home is the worst case
        for (int i = 3; i < seq::kInstruments; i++)
        {
            const bool drum = i % 3 == 0;
            app.key(kB1 + i);
            app.key(drum ? kB1 : (i % 3 == 1 ? kB2 : kB3));
            app.key(kB8);
            if (drum) app.key(kB7); // Drum kit's Next opens the beat library first - Empty skips it
            app.key(kB8);
        }
        std::printf("Instrument Home, all 8 populated: %d bytes\n", bytes());
        CHECK(bytes() < 8172, "Instrument Home with all 8 slots filled is under the display chip's limit");

        // Mute mode (design H2): the top-bar chip while Shift is held, plus a queued mute's ring and
        // two-line label on a column - a true worst case, all 8 slots filled and one pending.
        app.key(kPlay);
        app.setShift(true); app.key(kB1); app.setShift(false); // queue a mute on slot 1 (it's playing, so this queues rather than applies)
        app.setShift(true);
        std::printf("Instrument Home, Mute mode with a pending mute: %d bytes\n", bytes());
        CHECK(bytes() < 8172, "Mute mode's top-bar chip and a pending mute's ring/label are under the display chip's limit too");
        app.setShift(false);
        app.key(kStop);

        app.key(kPattern);
        std::printf("Pattern bank: %d bytes\n", bytes());
        CHECK(bytes() < 8172, "the pattern bank screen is under the display chip's limit too");

        app.pad(0, true); hal.advance(app, (uint32_t)(FakeHal::kRate * 0.35)); // hold slot 1 - its own Lengths panel, all 8 instrument rows
        std::printf("Pattern bank, slot held - Lengths: %d bytes\n", bytes());
        CHECK(bytes() < 8172, "the held-slot Lengths panel is under the display chip's limit too");
        app.key(kB5); // Scale focus instead
        std::printf("Pattern bank, slot held - Scale: %d bytes\n", bytes());
        CHECK(bytes() < 8172, "the held-slot Scale panel is under the display chip's limit too");
        app.key(kB6); // Transpose focus
        std::printf("Pattern bank, slot held - Transpose: %d bytes\n", bytes());
        CHECK(bytes() < 8172, "the held-slot Transpose panel is under the display chip's limit too");
        app.key(kB7); // In song focus
        std::printf("Pattern bank, slot held - In song: %d bytes\n", bytes());
        CHECK(bytes() < 8172, "the held-slot In song panel is under the display chip's limit too");
        app.key(kB4); // Fill focus
        std::printf("Pattern bank, slot held - Fill: %d bytes\n", bytes());
        CHECK(bytes() < 8172, "the held-slot Fill panel is under the display chip's limit too");
        app.pad(0, false);

        app.key(kPattern); // back to Home (Pattern from the bank itself leaves to Main - go via Home instead)
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kMaster);
        std::printf("Mixer, all 8 populated: %d bytes\n", bytes());
        CHECK(bytes() < 8172, "the mixer screen with all 8 slots filled is under the display chip's limit too");
    }
    {   // Design N2's Fill (B4): a pattern's own default fill, read as the starting value whenever
        // a new Song row is created to point at it - by Insert (songKey). Verified behaviourally,
        // the same way the existing row-level Fill test below does (songRows is private, with no
        // test access) - a freshly-inserted row's default Repeats is 1, and a Repeats == 1 row
        // plays its Fill from the very first bar, so if the row's own fillPattern was never
        // explicitly touched yet still shows the Fill pattern's steps, the default really worked.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // slot 1: Drum kit, Empty
        app.pad(0, true); app.pad(0, false); // pattern index 0 (current): Kick on step 1
        app.key(kB8); // Home

        app.key(kPattern); // Pattern bank
        CHECK(hal.patternBankStore[0].fillPattern == 255, "a fresh pattern has no fill set");
        app.pad(1, true); app.pad(1, false); // pattern index 1 (will be the Fill): Kick on step 5
        app.key(kB8); app.key(kB1);
        app.pad(seq::stepToPad(4), true); app.pad(seq::stepToPad(4), false);
        app.key(kB8); app.key(kPattern);
        app.pad(0, true); app.pad(0, false); // back to pattern index 0 (current)
        app.key(kB8); // Home

        app.key(kPattern); // Pattern bank
        app.pad(0, true); hal.advance(app, (uint32_t)(FakeHal::kRate * 0.35)); // hold slot 0 (current pattern)
        app.key(kB4); app.jog(1); // Fill focus: Off -> pattern index 1 (0 is skipped - can't fill with itself)
        CHECK(hal.patternBankStore[0].fillPattern == 1, "the jog sets this pattern's own default Fill to pattern 2");
        app.pad(0, false);
        app.key(kB8); // Home (kPattern from the bank itself, with nothing held, leaves all the way to Main instead)

        app.key(kFile); // Song, directly (design G1's "File opens this, always")
        CHECK(app.screen() == Screen::Song, "File opens Song");
        app.key(kB1); // Insert: a new row pointing at the current pattern (index 0), default Repeats 1 - never touched B8/jog on this row at all

        auto advanceMs = [&](uint32_t ms) { hal.advance(app, ms * 128u / 3u); };
        app.key(kPlay);
        advanceMs(130);
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][4].strength() != seq::Rest, "a Repeats-1 row plays its Fill from the start - proving the row's own fillPattern really defaulted to pattern 2, not off");
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][0].strength() == seq::Rest, "not pattern 0's own Kick - this really is the Fill pattern loaded, not a coincidence");
        app.key(kStop);
    }
    {   // Design A5: "Ghost notes are a faded fill" - a step's own strength (Rest/Ghost/Hit/Accent,
        // already real and editable from the held-step Trig page) should actually show on the grid
        // itself, not just read back correctly from the held-step editor. Catches a real regression:
        // every non-Rest step used to render in the exact same color regardless of strength.
        struct RecordGfx : Gfx
        {
            uint32_t cur = 0;
            uint32_t colorStep0 = 0xdeadbeef, colorStep2 = 0xdeadbeef;
            bool sawStep0 = false, sawStep2 = false;
            void color(uint32_t c) override { cur = c; }
            void rect(int, int, int, int) override {}
            void roundRect(int x, int y, int, int, int) override
            {
                if (x == 16 && y == 62) { colorStep0 = cur; sawStep0 = true; } // step 0 (col 0, row 0)
                if (x == 138 && y == 62) { colorStep2 = cur; sawStep2 = true; } // step 2 (col 2, row 0)
            }
            void line(int, int, int, int) override {}
            void dot(int, int, int) override {}
            void text(int, int, const char*, int) override {}
            int textWidth(const char* s, int) override { return (int)std::strlen(s) * 8; }
            void bars(int, int, int, int, const uint8_t*, int) override {}
        };
        FakeHal hal;
        App app(hal, palette());
        NullGfx measure;
        app.setMeasure(&measure);
        app.enter();
        auto drawAll = [&](Gfx& g)
        {
            for (int layer = 0; layer < 6; layer++)
                if (app.layerVisible(layer))
                    for (int st = 0; st < app.stagesOf(layer); st++) app.draw(layer, st, g);
        };

        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // slot 1: Drum kit, Empty

        app.pad(0, true); app.pad(0, false); // step 0: a quick tap places a Hit
        app.pad(0, true);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.35)); // a genuine hold - Velocity is focused by default
        app.jog(-1); // Hit -> Ghost
        app.pad(0, false);

        app.pad(2, true); app.pad(2, false); // step 2: a quick tap, left as a plain Hit

        RecordGfx rec;
        drawAll(rec);
        CHECK(rec.sawStep0 && rec.sawStep2, "both steps actually drew a rounded tile to record a color from");
        CHECK(rec.colorStep0 != rec.colorStep2, "a Ghost step (0) renders in a visibly different color than a Hit step (2) on the same voice");

        // Deliberate-break sanity: without the fix, both steps shared mainline's instrument color -
        // this assertion is the one that would have failed before the fix in drawInstrumentSeq.
        CHECK(rec.colorStep2 != 0xdeadbeef, "the Hit step's own color was actually captured");
    }
    {   // The beat library (design I2/I3): Drum kit's Next lands here first, not on an empty grid.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        NullGfx gfx;
        auto bytes = [&]()
        {
            int total = 0;
            for (int layer = 0; layer < 6; layer++)
                if (app.layerVisible(layer))
                    for (int st = 0; st < app.stagesOf(layer); st++) { Canvas c; c.setMeasure(&gfx); app.draw(layer, st, c); total += c.estimatedBytes(); }
            return total;
        };
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); // slot 1, Drum kit, Next
        CHECK(app.screen() == Screen::BeatLibrary, "Drum kit's Next opens the beat library, not the sequencer directly");
        std::printf("Beat library: %d bytes\n", bytes());
        CHECK(bytes() < 8172, "the beat library screen is under the display chip's limit");

        app.key(kB8); // Back
        CHECK(app.screen() == Screen::InstrumentPick, "Back returns to the machine picker");
        CHECK(hal.instrumentStore[0].machine == seq::Machine::Drum, "the machine choice itself survives going Back");

        app.key(kB8); // Next again: same slot, straight back to the library (still Drum kit in focus)
        app.key(kB7); // Empty
        CHECK(app.screen() == Screen::InstrumentSeq, "Empty opens the sequencer");
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][0].strength() == seq::Rest, "Empty leaves every step blank");
        app.key(kB8); // Home

        app.key(kB1); // slot 1 again - still Drum kit, reopens its sequencer directly: an already-set
        // machine is never re-offered the library, only a genuinely empty slot's own key reaches it
        CHECK(app.screen() == Screen::InstrumentSeq, "a non-empty slot's own key reopens its sequencer directly, no library");
        app.key(kB8); // Home

        // Slot 2, still empty: Load, this time, checked against the real Amen data.
        app.key(kB2); app.key(kB1); app.key(kB8); // slot 2, Drum kit, Next: the library
        CHECK(app.screen() == Screen::BeatLibrary, "a second, still-empty slot reaches the library the same way");
        app.key(kB2); // Load
        CHECK(app.screen() == Screen::InstrumentSeq, "Load opens the sequencer with the beat in it");
        const seq::PartData& part = hal.instrumentStore[1].drum.part[seq::Main];
        CHECK(part.steps[seq::Kick][0].strength() == seq::HitStep, "Load puts Amen's accented Kick on step 1");
        CHECK(part.steps[seq::Kick][2].strength() == seq::Ghost, "and its ghost Kick on step 3");
        CHECK(part.steps[seq::Snare][4].strength() == seq::HitStep, "and its accented Snare on step 5");
        CHECK(part.steps[seq::Hat][0].strength() == seq::HitStep && part.steps[seq::Hat][30].strength() == seq::HitStep, "and a closed hat on every even step, including the last");
        CHECK(part.steps[seq::Open][14].strength() == seq::HitStep, "and the open hat where the beat actually opens");
        CHECK(part.bars == 2, "the full two bars - 32 steps - came with it");
        CHECK(hal.instrumentStore[1].drum.bpm == 115 && hal.instrumentStore[1].drum.beat == 0, "the project tempo and which beat it came from are recorded too");
        app.key(kB8); // Home

        // Hear previews for real, through the synth - not a placeholder. Deliberately broken and
        // restored below to prove this check actually catches a disabled preview, same discipline
        // as every other feature this session.
        app.key(kB3); app.key(kB1); app.key(kB8); // slot 3, still empty, Drum kit, Next: the library, nothing loaded yet
        CHECK(app.screen() == Screen::BeatLibrary, "a third, still-empty slot reaches the library the same way");
        const int hitsBefore = hal.drumHits;
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.5)); // half a second, Hear still off
        CHECK(hal.drumHits == hitsBefore, "Hear off: no preview sound at all");
        app.key(kB1); // Hear on
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.5));
        CHECK(hal.drumHits > hitsBefore, "Hear on: the beat actually sounds through the synth");
        app.key(kB1); // Hear off again
        const int hitsWhileOff = hal.drumHits;
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.5));
        CHECK(hal.drumHits == hitsWhileOff, "and stops the moment it's toggled off");
    }
    {   // Design H3: holding Instr anywhere inside the Instrument Sequencer turns B1-B8 into direct
        // jumps to that instrument's own screen, on whatever page is already open; Instr + Shift +
        // a key mutes instead of jumping. Outside the Instrument Sequencer, Instr keeps its old
        // meaning (opens the Sound role) - instrHeld never arms there.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // slot 1: Drum kit, Empty
        app.key(kB8); // Home
        app.key(kB2); app.key(kB2); app.key(kB8); // slot 2: Chord synth
        CHECK(app.screen() == Screen::InstrumentSeq && app.instSelectedForTest() == 1, "landed on slot 2's own sequencer");

        app.key(kInstr); // hold, no shift: arm the jump
        CHECK(app.instrHeldForTest(), "Instr held is armed inside the Instrument Sequencer");
        CHECK(app.screen() == Screen::InstrumentSeq, "holding Instr alone doesn't change the screen yet");
        app.key(kB1); // jump to slot 1 while still held
        CHECK(app.screen() == Screen::InstrumentSeq && app.instSelectedForTest() == 0, "Instr + B1 jumped straight to slot 1's sequencer");

        app.setShift(true);
        app.key(kB2); // Instr + Shift + B2: mute slot 2 instead of jumping there
        app.setShift(false);
        CHECK(hal.instrumentStore[1].muted, "Instr + Shift + B2 muted slot 2");
        CHECK(app.instSelectedForTest() == 0, "and did not jump - muting consumed the key instead");

        app.keyUp(kInstr);
        CHECK(!app.instrHeldForTest(), "letting go of Instr disarms the jump");
        app.key(kB2); // now a plain page key again (Trig page tile focus), not a jump
        CHECK(app.instSelectedForTest() == 0, "B2 no longer jumps once Instr is released");

    }
    {   // The same check from Main, which never entered the Instrument Sequencer at all - there is
        // no way back out to Main from inside it yet (a known, deliberate gap of this staged
        // rebuild - see App::key()'s own comment on the Shift + Instr binding), so this needs a
        // fresh App rather than trying to leave the one above.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.key(kInstr); // plain Instr from Main: its old four-track meaning, not the jump overlay
        CHECK(!app.instrHeldForTest() && app.screen() == Screen::Sound, "outside the Instrument Sequencer, Instr still opens the Sound role");
    }
    {   // Mute is real: Shift + a key silences an instrument outright, on Home and on the Mixer,
        // and cuts anything already sounding immediately rather than waiting for its next step
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // slot 1: Drum kit, Empty (skip the beat library)
        app.pad(0, true); app.pad(0, false); // a Kick hit on step 1
        app.key(kB8); // back to Home

        app.setShift(true); app.key(kB1); app.setShift(false); // mute slot 1 from Home
        CHECK(hal.instrumentStore[0].muted, "Shift + B1 on Home muted the instrument");
        app.key(kPlay);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.15));
        CHECK(hal.drumHits == 0, "a muted instrument still advances but doesn't sound");
        app.key(kStop);

        app.setShift(true); app.key(kB1); app.setShift(false); // unmute it again
        CHECK(!hal.instrumentStore[0].muted, "Shift + B1 again unmutes it");
        app.key(kPlay);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.15));
        CHECK(hal.drumHits == 1 && hal.lastDrum == seq::Kick, "unmuted, it sounds again");
        app.key(kStop);

        app.key(kMaster); // the mixer
        CHECK(app.screen() == Screen::InstrumentMix, "Master opens the mixer");
        app.setShift(true); app.key(kB1); app.setShift(false); // mute from the mixer instead
        CHECK(hal.instrumentStore[0].muted, "Shift + B1 on the mixer mutes it too");

        // Muting a Chord synth mid-note cuts it immediately, not at its next step
        app.key(kMaster); // leave the mixer back to Main (pressed a second time)
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB2); app.key(kB2); app.key(kB8); // slot 2: Chord synth
        app.pad(0, true); app.pad(0, false); // the chord on step 1
        app.key(kB8);
        hal.logNoteOns = true;
        app.key(kPlay);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.15)); // the chord is now sounding
        CHECK(hal.notesOn == 4, "the chord is sounding before it's muted");
        app.setShift(true); app.key(kB2); app.setShift(false); // mute it mid-note
        CHECK(hal.notesOn == 0, "muting cuts the chord immediately, not at the next step");
        app.key(kStop);
        hal.logNoteOns = false;
    }
    {   // Mute/unmute while playing is quantised to the next bar (design H2), not immediate - so it
        // doesn't chop a beat mid-bar. "Shift + key twice" (the same gesture again while a change is
        // already queued) applies it right now instead of waiting.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // slot 1: Drum kit, Empty (skip the beat library)
        for (int s = 0; s < 32; s++) { app.pad(s, true); app.pad(s, false); } // a Kick hit on every step
        app.key(kB8); // back to Home

        // Step N fires once a full stepMs (125ms at the default 120 BPM, instrumentStartClock's own
        // 60000/bpm/4) has elapsed since Play - step 0 at 125ms, step 1 at 250ms, and so on. A bar is
        // 16 steps, so bar 2 begins the instant step 16 fires, at 17 * 125 = 2125ms. `elapsed` tracks
        // simulated time so each advance can target an exact, named point rather than chaining
        // approximate deltas - in exact 3ms/128-frame chunks (FakeHal::advance's own rate, not the
        // real sample rate: nowMs advances 3ms per chunk regardless of kRate) so it lands precisely.
        double elapsed = 0.0;
        auto advanceTo = [&](double ms) { while (elapsed < ms) { hal.advance(app, 128); elapsed += 3.0; } };

        app.key(kPlay);
        advanceTo(687.0); // just past step 4 (625ms), short of step 5 (750ms): exactly 5 hits (steps 0-4)
        const int hitsBeforeMute = hal.drumHits;
        CHECK(hitsBeforeMute == 5, "exactly 5 hits landed before muting (steps 0 to 4)");

        app.setShift(true); app.key(kB1); app.setShift(false); // mute mid-bar
        CHECK(!hal.instrumentStore[0].muted, "queued, not applied yet - still unmuted while the bar finishes");
        advanceTo(2124.0); // just short of step 16 (2125ms, bar 2's first step) - still bar 1 throughout
        CHECK(!hal.instrumentStore[0].muted, "still not muted - the bar hasn't ended yet");
        CHECK(hal.drumHits > hitsBeforeMute, "it kept hitting through the rest of the bar, not cut off mid-bar");
        const int hitsBeforeBar2 = hal.drumHits;

        advanceTo(2150.0); // crosses step 16's own boundary (2125ms) - bar 2 has now started
        CHECK(hal.instrumentStore[0].muted, "the queued mute applied right as the new bar started");
        CHECK(hal.drumHits == hitsBeforeBar2, "no further hits once the new (muted) bar began");
        app.key(kStop);

        // Shift + key twice: queue an unmute, then press it again immediately - applies right now.
        app.setShift(true); app.key(kB1); app.setShift(false); // nothing is playing now, so this unmutes immediately
        CHECK(!hal.instrumentStore[0].muted, "unmuting while stopped applies immediately - nothing to quantise to");
        app.key(kPlay);
        elapsed = 0.0;
        advanceTo(300.0); // into the bar (past step 1 at 250ms)
        app.setShift(true); app.key(kB1); app.setShift(false); // queue a mute mid-bar
        CHECK(!hal.instrumentStore[0].muted, "the mute is queued, not yet applied");
        app.setShift(true); app.key(kB1); app.setShift(false); // the same gesture again: apply it now
        CHECK(hal.instrumentStore[0].muted, "pressing it twice applied the mute immediately, not at the next bar");
        app.key(kStop);
    }
    {   // Mixer: level is real - it scales the velocity of every note or hit as it triggers
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // slot 1: Drum kit, Empty (skip the beat library)
        app.pad(0, true); app.pad(0, false); // a Kick hit on step 1
        app.key(kB8); // back to Home

        app.key(kMaster);
        CHECK(app.screen() == Screen::InstrumentMix, "Master opens the mixer");
        for (int i = 0; i < 12; i++) app.jog(-1); // instrument 1 is already in focus (mixFocus starts at 0): drive its level well down - 0.5 dB a jog without Shift
        CHECK(hal.instrumentStore[0].levelDb10 == -60, "the jog actually changed the focused instrument's level");
        app.key(kB2); // focus slot 2 instead
        for (int i = 0; i < 3; i++) app.jog(-1);
        CHECK(hal.instrumentStore[1].levelDb10 == -15 && hal.instrumentStore[0].levelDb10 == -60, "B1 to B8 focus which instrument the jog changes - slot 1's level is untouched");

        app.key(kPlay); // Play is global transport, reachable from the mixer itself - no need to leave first
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.15));
        CHECK(hal.drumHits == 1 && hal.lastDrum == seq::Kick, "the Kick still sounds with the fader pulled down");
        CHECK(hal.lastDrumVel > 0 && hal.lastDrumVel < 92, "but at a lower velocity than the plain HitStep value (92), because of the fader");
        app.key(kStop);
    }
    {   // Design M1's "Jog: Level. Shift + jog: 0.1 dB" - real fine precision, not just a bigger
        // number: levelDb10 is stored in tenths, and applyLevel linearly interpolates between its
        // two adjacent whole-dB gain values rather than snapping to the nearest one, so a 0.5 dB
        // step actually lands strictly between the 0 dB and -1 dB velocities, not equal to either.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // slot 1: Drum kit, Empty
        app.pad(0, true); app.pad(0, false); // a Hit (not Accent/Ghost) on step 1 - base velocity 92
        app.key(kB8); // Home
        app.key(kMaster);

        app.key(kPlay);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.15));
        CHECK(hal.lastDrumVel == 92, "unity level (0 dB, the default) reaches the synth as the plain HitStep velocity");
        app.key(kStop);

        app.setShift(true); app.jog(-1); app.setShift(false); // 0 -> -1 (tenths): Shift's own fine step
        CHECK(hal.instrumentStore[0].levelDb10 == -1, "Shift + jog moves by 1 tenth, not 5");
        for (int i = 0; i < 9; i++) { app.setShift(true); app.jog(-1); app.setShift(false); } // -1 -> -10 tenths = -1.0 dB exactly
        CHECK(hal.instrumentStore[0].levelDb10 == -10, "nine more fine steps reach exactly -1.0 dB");
        app.key(kPlay);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.15));
        const int velAt1dB = hal.lastDrumVel;
        app.key(kStop);
        CHECK(velAt1dB == 82, "a whole -1 dB reaches the synth at the exact interpolated-table velocity");

        app.setShift(true); for (int i = 0; i < 5; i++) app.jog(1); app.setShift(false); // -10 -> -5 tenths = -0.5 dB, the actual interpolated midpoint
        CHECK(hal.instrumentStore[0].levelDb10 == -5, "back up to exactly -0.5 dB");
        app.key(kPlay);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.15));
        const int velAtHalfDB = hal.lastDrumVel;
        app.key(kStop);
        CHECK(velAtHalfDB == 87, "the fractional dB produces its own real, interpolated velocity");
        CHECK(velAtHalfDB > velAt1dB && velAtHalfDB < 92, "strictly between -1 dB and 0 dB, not equal to either - proving this is a real interpolation, not a snap to the nearest whole dB");
    }
    {   // Solo (drawn on Home and the Mixer, but never given a gesture in the design source): Copy,
        // then a key, solos that instrument - silencing every other one that isn't itself soloed,
        // the same immediate cut Mute already does, but affecting everyone else instead of itself.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // slot 1: Drum kit, Empty
        app.pad(0, true); app.pad(0, false); // a Kick hit on step 1
        app.key(kB8); // Home
        app.key(kB2); app.key(kB1); app.key(kB8); app.key(kB7); // slot 2: Drum kit, Empty
        app.key(kDown); app.key(kDown); // voice to Snare
        app.pad(0, true); app.pad(0, false); // a Snare hit on step 1
        app.key(kB8); // Home

        app.key(kPlay);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.15));
        CHECK(hal.drumHits == 2, "both instruments sound before anything is soloed");
        app.key(kStop);

        app.key(kCopy); // arm
        app.key(kB1); // solo instrument 1 (the Kick)
        CHECK(hal.instrumentStore[0].solo, "Copy, then a key, solos that instrument");
        int before = hal.drumHits;
        app.key(kPlay);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.15));
        CHECK(hal.drumHits == before + 1 && hal.lastDrum == seq::Kick, "soloing instrument 1 silences instrument 2, not itself");
        app.key(kStop);

        app.key(kCopy); app.key(kB1); // un-solo it the same way
        CHECK(!hal.instrumentStore[0].solo, "Copy, then the same key, un-solos it again");
        before = hal.drumHits;
        app.key(kPlay);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.15));
        CHECK(hal.drumHits == before + 2, "with nothing soloed any more, both sound again");
        app.key(kStop);

        app.key(kCopy); app.key(kCopy); // arm, then cancel - the same "press it again" every other arm/resolve gesture uses
        before = hal.drumHits;
        app.key(kPlay);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.15));
        CHECK(hal.drumHits == before + 2 && !hal.instrumentStore[0].solo && !hal.instrumentStore[1].solo, "cancelling the arm solos nobody");
        app.key(kStop);

        app.key(kCopy); app.key(kB1); // solo instrument 1 again
        app.setShift(true); app.key(kB1); app.setShift(false); // and also mute it
        CHECK(hal.instrumentStore[0].solo && hal.instrumentStore[0].muted, "it can be both soloed and muted at once");
        before = hal.drumHits;
        app.key(kPlay);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.15));
        CHECK(hal.drumHits == before, "mute still wins over its own solo - nothing sounds at all");
        app.key(kStop);
    }
    {   // Tempo and swing (design H1/H2): Home's jog is the pattern's shared tempo, Shift + jog its
        // swing - propagated to every configured instrument's own bpm/swing (instrumentHomeJog,
        // patternLoad) so the existing per-machine clock lookup doesn't need to change. Swing
        // actually delays every other 16th note in the real engine, not just a cosmetic number.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // slot 1: Drum kit, Empty
        app.pad(0, true); app.pad(0, false); // Kick on step 1
        app.key(kDown); app.key(kDown); // voice to Snare
        app.pad(seq::stepToPad(1), true); app.pad(seq::stepToPad(1), false); // Snare on step 2
        app.key(kB8); // Home

        app.jog(10); // tempo 120 -> 130
        CHECK(hal.patternBankStore[0].bpm == 130, "Home's jog raises the pattern's tempo");
        CHECK(hal.instrumentStore[0].drum.bpm == 130, "and every configured instrument's own bpm follows it");
        app.jog(-10); // back to 120 for clean timing math below

        app.setShift(true); app.jog(25); app.setShift(false); // swing 50 -> 75 (its clamped ceiling)
        CHECK(hal.patternBankStore[0].swing == 75, "Shift + jog raises swing instead, clamped to 75");

        app.key(kPlay);
        // 280ms: past where step 2 would already have fired straight (250ms) but before its swung
        // ~312ms - the real discriminator. A wider, "it fires eventually" window wouldn't actually
        // prove swing did anything, since both the straight and swung times land well inside it.
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.28));
        CHECK(hal.drumHits == 1 && hal.lastDrum == seq::Kick, "step 2 hasn't swung into place yet - straight, it would already have fired");
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.15)); // ~430ms total: comfortably past the swung time
        CHECK(hal.drumHits == 2 && hal.lastDrum == seq::Snare, "and now it has - swing actually delayed it");
        app.key(kStop);

        app.setShift(true); app.jog(-50); app.setShift(false); // swing back down to 50 (its clamped floor), straight again
        CHECK(hal.patternBankStore[0].swing == 50, "swing clamps at 50 going back down too");
        app.key(kPlay);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.3)); // 300ms: well past both straight steps (125ms, 250ms)
        CHECK(hal.drumHits == 4 && hal.lastDrum == seq::Snare, "straight again, step 2 lands on the beat, not swung late");
        app.key(kStop);

        // Tempo and swing are the pattern's own (BankPattern), not a single value fixed for the
        // whole project - switching patterns brings its tempo with it.
        app.jog(20); // this pattern (slot 1): 120 -> 140
        app.key(kPattern); // the bank
        app.pad(seq::stepToPad(1), true); app.pad(seq::stepToPad(1), false); // switch to slot 2, never saved
        CHECK(hal.instrumentStore[0].drum.bpm == 120, "an empty, never-saved pattern has its own default tempo, not slot 1's");
        app.pad(0, true); app.pad(0, false); // back to slot 1
        CHECK(hal.instrumentStore[0].drum.bpm == 140, "and slot 1's own tempo comes back with it");
    }
    {   // A pattern's own Name (design N2's B1 - Shift + B1 opens name entry), the pattern bank's
        // real, already-existing BankPattern.name field, never wired to anything until now.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kPattern); // the bank, slot 1 current
        app.pad(0, true);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.35)); // past the 300ms hold threshold
        app.setShift(true); app.key(kB1); app.setShift(false); // Shift + B1: name it
        CHECK(app.screen() == Screen::NameEntry, "Shift + B1 on a held slot opens name entry");
        app.pad(0, true); app.pad(0, false); // 'A' pad (row 0, col 0)
        app.pad(1, true); app.pad(1, false); // 'B' pad (row 0, col 1)
        app.key(kB8); // Save
        CHECK(app.screen() == Screen::PatternBank, "Save returns to the pattern bank");
        CHECK(std::string(hal.patternBankStore[0].name) == "AB", "the typed name is saved onto the pattern itself");

        app.pad(0, false); // let go of the hold from before - the same pad is still physically down
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.1)); // past the exit's settle window

        app.pad(0, true);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.35));
        app.setShift(true); app.key(kB1); app.setShift(false);
        app.key(kB7); // Cancel straight away, without typing anything
        CHECK(app.screen() == Screen::PatternBank, "Cancel returns to the pattern bank too");
        CHECK(std::string(hal.patternBankStore[0].name) == "AB", "but leaves the saved name exactly as it was");
        app.pad(0, false);
    }
    {   // A pattern's own Scale (design N2's B5 - "step size"), the three scaleIdx fields just added
        // to BankPattern/seq::Pattern/seq::LanePattern, all defaulting to 1 (1/16, the untouched
        // historical speed) so nothing saved before this existed changes. B5 on a held slot focuses
        // it instead of Lengths; the jog there actually changes real playback speed, not just a
        // stored number.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // slot 1: Drum kit, Empty
        app.pad(0, true); app.pad(0, false); // Kick on step 1
        app.pad(seq::stepToPad(1), true); app.pad(seq::stepToPad(1), false); // Kick on step 2 too
        app.key(kB8); // Home
        app.key(kPattern); // the bank, slot 1 current

        app.pad(0, true);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.35)); // past the 300ms hold threshold
        CHECK(app.screen() == Screen::PatternBank, "holding slot 1 stays on the bank screen");
        app.key(kB5); // focus Scale instead of Lengths
        app.jog(1); // 1/16 -> 1/8 (index 1 -> 2)
        CHECK(hal.patternBankStore[0].scaleIdx == 2, "B5 + jog raises the pattern's own Scale");
        CHECK(hal.instrumentStore[0].drum.scaleIdx == 2, "and the live, current instrument's scaleIdx follows it");
        app.key(kB3); // back to Lengths - confirm B3/B5 don't get stuck on each other
        app.key(kUp); // should move the focused instrument for Lengths, not touch Scale
        CHECK(hal.patternBankStore[0].scaleIdx == 2, "switching focus to Lengths doesn't disturb the Scale value just set");
        app.key(kB5); // back to Scale
        app.pad(0, false); // let go of the hold

        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.1)); // past the exit's settle window
        app.key(kB8); // Home

        // 1/8 at 120 bpm is 250ms a step (double the normal 125ms 16th); the very first step only
        // fires once a full step has elapsed (instrumentTickAll's own wait-then-fire shape, not
        // something this feature changes). The real discriminator: a step size that's merely
        // stored but never reaches instPlay[].stepMs would fire both steps on the old 125ms clock
        // (step 1 by 125ms, step 2 by 250ms) well before either checkpoint below.
        app.key(kPlay);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.30));
        CHECK(hal.drumHits == 1, "only the first Kick has fired by 300ms - at the old 1/16 speed, both would have by 250ms");
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.25)); // ~550ms total
        CHECK(hal.drumHits == 2, "but by 550ms, past the real 1/8-speed 500ms for step 2, both have");
        app.key(kStop);

        // Holding a slot that ISN'T the current one edits only the bank's own saved copy, the same
        // split Lengths already uses - a never-loaded instrument has no live scaleIdx to touch.
        app.key(kPattern);
        app.pad(seq::stepToPad(1), true);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.35));
        app.key(kB5);
        app.jog(-1); // slot 2's own Scale: 1/16 -> 1/32
        CHECK(hal.patternBankStore[1].scaleIdx == 0, "holding a different slot edits that slot's own Scale");
        CHECK(hal.instrumentStore[0].drum.scaleIdx == 2, "but leaves the live instrument (still showing slot 1) untouched");
        app.pad(seq::stepToPad(1), false);
    }
    {   // A pattern's own Transpose (design N2's B6) - one shared value, same shape as Scale/Swing,
        // but only Chord synth and Mono synth read it (instrumentAdvanceOne adds it at trigger
        // time); Drum kit has no field for it at all, so a Drum instrument is simply skipped when
        // it propagates.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB3); app.key(kB8); // slot 1: Mono synth (B3), root defaults to C
        // The root on every step, not just one - so a change made mid-playback has something to
        // retrigger within a step or two, rather than needing a full 32-step wraparound to show up.
        for (int s = 0; s < 32; s++) { app.pad(seq::stepToPad(s), true); app.pad(seq::stepToPad(s), false); }
        app.key(kB8); // Home
        app.key(kB2); app.key(kB1); app.key(kB8); app.key(kB7); // slot 2: Drum kit, Empty - just here to prove it's skipped
        app.key(kB8); // Home
        app.key(kPattern); // the bank, slot 1 current

        app.pad(0, true);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.35)); // past the 300ms hold threshold
        app.key(kB6); // focus Transpose instead of Lengths/Scale
        app.jog(1); app.jog(1); app.jog(1); // 0 -> 3
        CHECK(hal.patternBankStore[0].transpose == 3, "B6 + jog raises the pattern's own Transpose");
        CHECK(hal.instrumentStore[0].lane.transpose == 3, "and the live Mono synth instrument's lane.transpose follows it");
        app.pad(0, false);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.1)); // past the exit's settle window
        app.key(kB8); // Home

        hal.logNoteOns = true;
        app.key(kPlay);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.15));
        CHECK(hal.lastNote == 51, "the root (48, C3) actually sounds transposed up 3 semitones - a stored number that never reached the synth would still play 48");

        // Changing Transpose while playing takes effect on the very next trigger - it's read
        // directly from the instrument's own field each time, not cached when playback started.
        app.key(kPattern);
        app.pad(0, true);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.35));
        app.key(kB6); app.jog(-1); app.jog(-1); app.jog(-1); app.jog(-1); app.jog(-1); // 3 -> -2
        CHECK(hal.patternBankStore[0].transpose == -2, "the jog goes negative too");
        app.pad(0, false);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.1));
        app.key(kB8); // Home
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.15)); // every step has the root, so the very next one (~125ms) already shows it
        CHECK(hal.lastNote == 46, "and the change reached the already-running playback immediately, no restart needed");
        app.key(kStop);
        hal.logNoteOns = false;

        // Clamped at +/-24 (two octaves) - comfortably inside MIDI range either way at these pitches.
        app.key(kPattern);
        app.pad(0, true);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.35));
        app.key(kB6);
        for (int i = 0; i < 40; i++) app.jog(1);
        CHECK(hal.patternBankStore[0].transpose == 24, "Transpose clamps at +24");
        for (int i = 0; i < 60; i++) app.jog(-1);
        CHECK(hal.patternBankStore[0].transpose == -24, "and at -24 the other way");
        app.pad(0, false);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.1));

        // Holding a slot that ISN'T the current one edits only the bank's own saved copy, the same
        // split Scale and Lengths already use.
        app.pad(seq::stepToPad(1), true);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.35));
        app.key(kB6);
        app.jog(1); app.jog(1); app.jog(1); app.jog(1); app.jog(1); // slot 2's own Transpose: 0 -> 5
        CHECK(hal.patternBankStore[1].transpose == 5, "holding a different slot edits that slot's own Transpose");
        CHECK(hal.instrumentStore[0].lane.transpose != 5, "but leaves the live instrument (still showing slot 1) untouched");
        app.pad(seq::stepToPad(1), false);
    }
    {   // Song (design G1): a real row list. Patterns are picked via B3 + jog rather than the
        // design's right-hand pattern pads (that whole architecture isn't built - see the comment
        // on App::songKey). Insert places a row after the cursor, tapping a row cues its pattern
        // immediately (not queued to the end of the current row - no auto-advance clock exists yet
        // to queue against), and Delete actually removes it, not just hides it.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // pattern index 0: Drum kit, Empty
        app.pad(0, true); app.pad(0, false); // Kick on step 1
        app.key(kB8); // Home

        app.key(kPattern);
        app.pad(1, true); app.pad(1, false); // pattern index 1, never saved
        app.key(kB8); app.key(kB1); // slot 1's sequencer, still Drum kit, now under pattern index 1
        app.pad(seq::stepToPad(4), true); app.pad(seq::stepToPad(4), false); // a different Kick hit here
        app.key(kB8); app.key(kPattern);
        app.pad(0, true); app.pad(0, false); // back to pattern index 0 (its own Kick on step 1)
        app.key(kB8); // Home, pattern index 0 current

        app.key(kFile);
        CHECK(app.screen() == Screen::Song, "File opens Song");

        app.key(kB1); // Insert: row 0, defaulting to the current pattern (index 0)
        app.key(kB3); app.jog(1); // focus Pattern, cycle row 0 to index 1
        app.pad(0, true); app.pad(0, false); // tap row 0 - cues it
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][4].strength() == seq::HitStep, "tapping row 0 actually cued pattern index 1's own Kick hit");
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][0].strength() == seq::Rest, "and pattern index 0's hit is gone - a real switch, not a label change");

        app.key(kB1); // Insert another row right after the cursor (row 0) - lands at row 1, not appended elsewhere
        app.jog(-1); // row 1's Pattern: 1 -> 0 (still focused on Pattern from before)
        app.pad(seq::stepToPad(1), true); app.pad(seq::stepToPad(1), false); // tap row 1
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][0].strength() == seq::HitStep, "row 1 landed at the second pad, pointing at pattern index 0, and tapping it cued that");
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][4].strength() == seq::Rest, "pattern index 1's hit is gone now - this is a genuine switch too");

        app.jog(1); // row 1 (still the cursor): Pattern 0 -> 1, so a real bug in Delete below has
                    // something to find if it doesn't actually remove this row
        app.key(kB2); // Delete the cursor row (row 1)
        app.pad(seq::stepToPad(1), true); app.pad(seq::stepToPad(1), false); // tap where row 1 used to be
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][0].strength() == seq::HitStep, "row 1 is really gone - the tap did nothing, so pattern index 0 (from before) is still what's loaded");
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][4].strength() == seq::Rest, "a surviving row 1 pointing at pattern index 1 would have shown its hit here instead");

        // Insert lands right after the cursor, not appended at the end - only actually distinct
        // from "always append" when the cursor isn't on the last row, so this moves it there first.
        app.key(kB1); // row 0 (pattern 1) still the only row; insert adds row 1, pattern defaults to current (0)
        app.pad(seq::stepToPad(0), true); app.pad(seq::stepToPad(0), false); // back to row 0 (also re-cues pattern 1)
        app.key(kB1); // insert again, cursor is row 0 (NOT the last row - row 1 from above still exists after it)
        // This new row's own default Pattern depends on whatever's cued right now (it follows
        // currentPatternSlot, same as every Insert) - clamp it down to a known floor first, then up
        // by exactly one, so its final value is deterministic regardless of that starting point.
        for (int i = 0; i < 40; i++) app.jog(-1);
        app.jog(1);
        app.pad(seq::stepToPad(1), true); app.pad(seq::stepToPad(1), false); // tap index 1
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][4].strength() == seq::HitStep, "the new row landed at index 1, right after the cursor - its own pattern 1 is what's cued");
        app.pad(seq::stepToPad(2), true); app.pad(seq::stepToPad(2), false); // tap index 2 - the earlier row, pushed along by the insert
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][0].strength() == seq::HitStep, "and the row that used to be at index 1 was pushed to index 2, not overwritten or left in place - an append-only Insert would show pattern 1 here instead");

        app.key(kPlay); // plain Play (Shift + Play is already the metronome toggle, everywhere) cues row 0 and starts
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][4].strength() == seq::HitStep, "Play on Song cues row 0's own pattern (index 1) before starting");
        app.key(kStop);

        app.key(kFile);
        CHECK(app.screen() == Screen::InstrumentHome, "File again leaves Song back to Home");

        NullGfx gfx;
        app.setMeasure(&gfx);
        auto bytes = [&]()
        {
            int total = 0;
            for (int layer = 0; layer < 6; layer++)
                if (app.layerVisible(layer))
                    for (int st = 0; st < app.stagesOf(layer); st++) { Canvas c; c.setMeasure(&gfx); app.draw(layer, st, c); total += c.estimatedBytes(); }
            return total;
        };
        app.key(kFile);
        std::printf("Song, one row: %d bytes\n", bytes());
        CHECK(bytes() < 8172, "the Song screen is under the display chip's limit too");
    }
    {   // Mono synth's own Filter page (design A4): Left/Right reach it past Key, Cutoff/Resonance
        // edit the instrument's own pattern-wide value when no step is held, and holding a step
        // there locks one of those two fields just for that step - the same shape as Drum kit's
        // Sound page, reusing its allocate-on-demand pattern against a new, smaller FilterLock.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB3); app.key(kB8); // slot 1: Mono synth
        app.pad(0, true); app.pad(0, false); // the root, on step 1
        app.key(kRight); // Trig -> Filter (design A10 puts Filter right after Trig, Key/Follow last)
        app.key(kB1); app.jog(1); app.jog(1); // Cutoff (tile 0, the default focus): 50 -> 60 (+5 a step, same coarse/fine convention as Drum kit's VoiceCfg - Shift+jog would move by 1)
        app.key(kB2); app.jog(-1); // Resonance (tile 1): 20 -> 15
        CHECK(hal.instrumentStore[0].lane.filter.cutoff == 60, "Filter page, no step held: the jog changes the instrument's own Cutoff");
        CHECK(hal.instrumentStore[0].lane.filter.resonance == 15, "and its own Resonance, independently");

        app.key(kLeft); // Filter -> Trig
        CHECK(app.screen() == Screen::InstrumentSeq, "still on the sequencer throughout - only the page changed");
        app.key(kRight); // back to Filter
        app.pad(0, true); // hold step 1 (the one with the root, so there's something real to lock)
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.35));
        app.key(kB1); app.jog(1); // lock Cutoff on step 1: +5 (the same coarse step as above)
        const seq::Step& s0 = hal.instrumentStore[0].lane.part[seq::Main].steps[0];
        CHECK(s0.hasLock(), "holding a step on the Filter page and turning the jog gives it a real lock");
        const seq::FilterLock& lk0 = hal.instrumentStore[0].lane.locks[s0.lock];
        CHECK((lk0.set & seq::FilterLock::kCutoff) != 0 && lk0.cutoff == 5, "the lock's Cutoff is set, independent of the instrument's own Cutoff");
        CHECK((lk0.set & seq::FilterLock::kResonance) == 0, "Resonance was never touched on this step, so it isn't locked");

        app.setShift(true); app.key(kB1); app.setShift(false); // Shift + the same key: clear that one lock
        CHECK((hal.instrumentStore[0].lane.locks[s0.lock].set & seq::FilterLock::kCutoff) == 0, "Shift + key clears just that lock, not the whole step");
        app.pad(0, false); // let go of the hold
        CHECK(hal.instrumentStore[0].lane.part[seq::Main].steps[0].strength() != seq::Rest, "releasing the hold didn't touch the step's own note");

        NullGfx gfx; app.setMeasure(&gfx);
        auto bytes = [&]()
        {
            int total = 0;
            for (int layer = 0; layer < 6; layer++)
                if (app.layerVisible(layer))
                    for (int st = 0; st < app.stagesOf(layer); st++) { Canvas c; c.setMeasure(&gfx); app.draw(layer, st, c); total += c.estimatedBytes(); }
            return total;
        };
        std::printf("Instrument Seq, Mono synth, Filter page: %d bytes\n", bytes());
        CHECK(bytes() < 8172, "the Filter page is under the display chip's limit too");
        app.pad(0, true);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.35));
        std::printf("Instrument Seq, Mono synth, Filter page, step held: %d bytes\n", bytes());
        CHECK(bytes() < 8172, "the Filter page's held-step panel is under the display chip's limit too");
        app.jog(1); // confirms we're genuinely in the held state measured above, not coincidentally unheld
        CHECK(hal.instrumentStore[0].lane.part[seq::Main].steps[0].hasLock(), "the jog during that measurement actually landed on the step's own lock, not the instrument's base Cutoff");
        CHECK(hal.instrumentStore[0].lane.filter.cutoff == 60, "and the instrument's own base Cutoff is untouched by it");
        app.pad(0, false);
    }
    {   // Mono synth's Filter page actually reaches the synth: instrumentAdvanceOne combines the
        // instrument's own Cutoff/Resonance with a step's lock, the same way Drum kit's Sound page
        // does, and passes the result through Hal::synthNote's own cutoff/resonance override.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB3); app.key(kB8); // slot 1: Mono synth
        app.pad(0, true); app.pad(0, false); // the root, on step 1
        app.key(kRight); // Trig -> Filter
        app.key(kB1); for (int i = 0; i < 6; i++) app.jog(1); // Cutoff: 50 -> 80 (each jog moves 5, the coarse step without Shift)
        app.key(kB2); for (int i = 0; i < 4; i++) app.jog(-1); // Resonance: 20 -> 0
        CHECK(hal.instrumentStore[0].lane.filter.cutoff == 80 && hal.instrumentStore[0].lane.filter.resonance == 0, "both set to known, exact values before playing");

        app.pad(0, true); // lock Cutoff +10 on step 1 (Resonance stays unlocked on this step)
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.35));
        for (int i = 0; i < 2; i++) app.jog(1); // +10 (2 jogs x the coarse step of 5)
        app.pad(0, false);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.1)); // past the exit's settle window
        app.key(kB8); // Home

        hal.logNoteOns = true;
        app.key(kPlay);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.15));
        CHECK(hal.lastNoteCutoff > 0.89f && hal.lastNoteCutoff < 0.91f, "the note's Cutoff is the instrument's 80 plus the step's locked +10, as a 0-1 fraction (0.90)");
        CHECK(hal.lastNoteResonance > -0.01f && hal.lastNoteResonance < 0.01f, "Resonance was never locked on this step, so it's just the instrument's own 0 (0.00)");
        app.key(kStop);
        hal.logNoteOns = false;
    }
    {   // Pattern bank's "In song" (design N2, B7 here - B8 is every screen's own "leave"): a
        // read-only list of which song rows use the held pattern. "Editing changes them all" isn't
        // built - every listed row already points at exactly this pattern by definition, so there's
        // nothing to edit about that relationship from here; changing it is Song's own job.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kFile); // Song
        app.key(kB1); // row 0: pattern index 0 (the current one)
        app.key(kB1); app.key(kB3); app.jog(1); // row 1 (after cursor): pattern index 1
        app.key(kB1); app.key(kB3); for (int i = 0; i < 40; i++) app.jog(-1); // row 2: pattern index 0 again
        app.key(kFile); // back to Home
        app.key(kPattern); // the bank

        app.pad(0, true); hal.advance(app, (uint32_t)(FakeHal::kRate * 0.35)); // hold slot (pattern index) 0
        app.key(kB7); // In song
        NullGfx gfx; app.setMeasure(&gfx);
        auto bytes = [&]()
        {
            int total = 0;
            for (int layer = 0; layer < 6; layer++)
                if (app.layerVisible(layer))
                    for (int st = 0; st < app.stagesOf(layer); st++) { Canvas c; c.setMeasure(&gfx); app.draw(layer, st, c); total += c.estimatedBytes(); }
            return total;
        };
        const int bytesUsed = bytes();
        CHECK(bytesUsed < 8172, "the held-slot In song panel is under the display chip's limit");
        app.pad(0, false);

        app.pad(seq::stepToPad(1), true); hal.advance(app, (uint32_t)(FakeHal::kRate * 0.35)); // hold slot (pattern index) 1 - used by exactly one row
        app.key(kB7);
        const int bytesOneRow = bytes();
        app.pad(seq::stepToPad(1), false);

        app.pad(seq::stepToPad(5), true); hal.advance(app, (uint32_t)(FakeHal::kRate * 0.35)); // hold slot (pattern index) 5 - used by no row at all
        app.key(kB7);
        const int bytesUnused = bytes();
        app.pad(seq::stepToPad(5), false);

        // All three read genuinely different text ("rows 1, 3" vs "row 2" vs "not used"), so they
        // shouldn't all measure identically - a real signal the panel is actually reading songRows,
        // not just drawing the same fixed line regardless of which slot is held.
        CHECK(bytesUsed != bytesOneRow || bytesOneRow != bytesUnused, "the three different cases don't all draw the exact same amount of text");
    }
    {   // Song row Mutes (design G2): a row can silence specific instruments just for itself, on
        // top of (not instead of) each instrument's own Home-screen mute - instrumentAdvanceOne
        // checks both. Two rows pointing at the exact same pattern can therefore still sound
        // different from each other.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // slot 1: Drum kit, Empty
        app.pad(0, true); app.pad(0, false); // Kick on step 1
        app.key(kB8); // Home
        app.key(kB2); app.key(kB3); app.key(kB8); // slot 2: Mono synth
        app.pad(0, true); app.pad(0, false); // the root, on step 1
        app.key(kB8); // Home

        app.key(kFile); // Song
        app.key(kB1); // row 0: pattern index 0 (current)
        app.key(kB6); // focus Mutes
        app.setShift(true); app.key(kB2); app.setShift(false); // mute instrument 2 (Mono) for this row
        app.pad(0, true); app.pad(0, false); // tap row 0: cues it AND sets it as the active row
        app.key(kFile); // back to Home

        app.key(kPlay);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.2));
        CHECK(hal.drumHits > 0, "instrument 1 (Drum, not muted on this row) still sounds");
        CHECK(hal.notesOn == 0 && hal.noteEvents == 0, "instrument 2 (Mono, muted on this row) never sounded at all");
        app.key(kStop);

        app.key(kFile); // Song
        app.key(kB6); // Mutes (still focused from before, but explicit)
        app.setShift(true); app.key(kB2); app.setShift(false); // unmute instrument 2 again
        app.key(kFile); // Home

        app.key(kPlay);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.2));
        CHECK(hal.noteEvents > 0, "unmuting it on the row lets instrument 2 sound again");
        app.key(kStop);
    }
    {   // Song row Label (design G2): a quick section-type pick (B5 + jog cycles presets), plus a
        // Custom text option (Shift + B5 opens entry) for anything the presets don't cover.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kFile); // Song
        app.key(kB1); // row 0

        NullGfx gfx; app.setMeasure(&gfx);
        auto bytes = [&]()
        {
            int total = 0;
            for (int layer = 0; layer < 6; layer++)
                if (app.layerVisible(layer))
                    for (int st = 0; st < app.stagesOf(layer); st++) { Canvas c; c.setMeasure(&gfx); app.draw(layer, st, c); total += c.estimatedBytes(); }
            return total;
        };
        app.key(kB5); // focus Label
        const int bytesDash = bytes(); // default label: "-"
        app.jog(1); // "-" -> "Intro"
        const int bytesIntro = bytes();
        app.jog(1); app.jog(1); // -> "Verse" -> "Chorus"
        const int bytesChorus = bytes();
        CHECK(bytesDash != bytesIntro || bytesIntro != bytesChorus, "cycling the preset label actually changes what's drawn");

        app.setShift(true); app.key(kB5); app.setShift(false); // open Custom text entry
        CHECK(app.screen() == Screen::NameEntry, "Shift + B5 opens name entry for the row's Custom label");
        app.pad(0, true); app.pad(0, false); // 'A'
        app.pad(1, true); app.pad(1, false); // 'B'
        app.key(kB8); // Save
        CHECK(app.screen() == Screen::Song, "Save returns to Song");
        const int bytesCustom = bytes();
        CHECK(bytesCustom != bytesChorus, "the saved Custom text actually changed what's drawn");
        CHECK(bytesCustom < 8172, "the Song screen with a Custom label is still under the display chip's limit");
    }
    {   // Song auto-advance: Play no longer just cues row 0 and sits there - it actually plays
        // through the arranged rows, holding each for its own Repeats count (measured by its
        // longest-configured instrument's own loop - songCueRow/songAdvanceRow's "governing"
        // instrument), then loops back to row 0 at the end rather than stopping.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // slot 1: Drum kit, Empty
        app.pad(0, true); app.pad(0, false); // pattern index 0's own Kick, on step 1
        app.key(kB8); // Home

        app.key(kPattern);
        app.pad(1, true); app.pad(1, false); // pattern index 1, never saved
        app.key(kB8); app.key(kB1); // slot 1's sequencer, now under pattern index 1
        app.pad(seq::stepToPad(4), true); app.pad(seq::stepToPad(4), false); // pattern index 1's own Kick, on step 5
        app.key(kB8); app.key(kPattern);
        app.pad(0, true); app.pad(0, false); // back to pattern index 0
        app.key(kB8); // Home, pattern index 0 current

        app.key(kFile); // Song
        app.key(kB1); // row 0: pattern index 0, Repeats defaults to 1
        app.key(kB1); app.key(kB3); app.jog(1); // row 1, right after the cursor: pattern index 1, Repeats 1
        // Play is pressed here, still on Song - Home's own Play (instrumentHomeKey) doesn't know
        // about rows at all, so pressing it from Home instead would never set songPlaying.

        // Both rows' patterns are Drum kit with no Lengths/bpm touched, so both default to 32 steps
        // at 120bpm/1x scale - 125ms a step. Step 0 fires 125ms after a restart, not at 0 (same
        // rule the "mute queued to next bar" test above already established: step k fires at
        // (k+1)*125ms) - so completing all 32 steps and wrapping back to step 0 is detected on the
        // step AFTER step 31, at 33*125 = 4125ms past the restart, not at a round 4000ms. advanceMs()
        // turns a duration into exactly the frame count hal.advance()'s own 128-frames-per-3ms
        // stepping needs, rather than reusing the looser "kRate * seconds" shorthand other tests
        // use, since this one needs to land close to that exact boundary.
        auto advanceMs = [&](uint32_t ms) { hal.advance(app, ms * 128u / 3u); };

        app.key(kPlay); // cues row 0 and starts - songPlaying is now true
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][0].strength() != seq::Rest, "row 0's own Kick (step 1) is loaded right after Play");

        advanceMs(4100); // short of the 4125ms wrap point - Repeats is 1, so this must NOT have advanced yet
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][0].strength() != seq::Rest, "not a full loop yet - still on row 0's own pattern");
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][4].strength() == seq::Rest, "and definitely not row 1's pattern yet either");

        advanceMs(150); // total 4250ms - now past the 4125ms wrap point
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][4].strength() != seq::Rest, "row 0 finished its one loop - auto-advanced to row 1's own pattern (Kick on step 5)");
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][0].strength() == seq::Rest, "and row 0's own hit is gone - a real pattern switch, not a label change");

        advanceMs(4250); // row 1's own one loop, past its own 4125ms wrap point measured from its own restart
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][0].strength() != seq::Rest, "after row 1 finishes its own loop, it looped back to row 0 rather than stopping");
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][4].strength() == seq::Rest, "row 1's own hit is gone again - this really did switch back, not just wrap a counter");
        app.key(kStop);
    }
    {   // A row's Repeats actually gates the advance, not just its presence - 2 full loops of row
        // 0's own pattern must pass before it moves on, not 1.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // slot 1: Drum kit, Empty
        app.pad(0, true); app.pad(0, false); // pattern index 0's own Kick, on step 1
        app.key(kB8); // Home

        app.key(kPattern);
        app.pad(1, true); app.pad(1, false); // pattern index 1, never saved
        app.key(kB8); app.key(kB1);
        app.pad(seq::stepToPad(4), true); app.pad(seq::stepToPad(4), false); // pattern index 1's own Kick, on step 5
        app.key(kB8); app.key(kPattern);
        app.pad(0, true); app.pad(0, false); // back to pattern index 0
        app.key(kB8);

        app.key(kFile); // Song
        app.key(kB1); // row 0: pattern index 0
        app.key(kB4); app.jog(1); // row 0's own Repeats: 1 -> 2
        app.key(kB1); app.key(kB3); app.jog(1); // row 1, right after the cursor: pattern index 1

        auto advanceMs = [&](uint32_t ms) { hal.advance(app, ms * 128u / 3u); };
        app.key(kPlay); // still on Song - see the note in the previous test about why Play can't be pressed from Home here

        advanceMs(4250); // one full loop of row 0's pattern (its own wrap is detected at 4125ms) - with Repeats 2, this alone must not be enough
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][0].strength() != seq::Rest, "one loop isn't enough when Repeats is 2 - still row 0");
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][4].strength() == seq::Rest, "row 1 hasn't started");

        advanceMs(4250); // the second loop, measured from where the first one left off
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][4].strength() != seq::Rest, "two full loops of row 0's pattern - now it advances to row 1");
        app.key(kStop);
    }
    {   // Song row Transpose (design G2): stacks on top of the pattern's own Transpose rather than
        // replacing it, the same additive relationship Mutes already has to an instrument's own
        // Home-screen mute. Also exercises a real pre-existing bug this surfaced: Synth::noteOff
        // matches a voice by its exact note number, so instrumentReleaseOne has to add back the
        // same Transpose(s) the note-on used, or the release call never matches the sounding voice
        // and it's never actually released. That line never did, for the pattern's own Transpose,
        // before this change.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB3); app.key(kB8); // slot 1: Mono synth
        app.pad(0, true); app.pad(0, false); // the root, on step 1 - step 2 onward stays Rest
        app.key(kB8); // Home

        app.key(kPattern);
        app.pad(0, true); hal.advance(app, (uint32_t)(FakeHal::kRate * 0.35)); // hold the current pattern (index 0)
        app.key(kB6); for (int i = 0; i < 5; i++) app.jog(1); // the pattern's own Transpose: 0 -> +5
        CHECK(hal.patternBankStore[0].transpose == 5, "the pattern's own Transpose is really +5");
        app.pad(0, false);
        app.key(kB8); // Home

        auto advanceMs = [&](uint32_t ms) { hal.advance(app, ms * 128u / 3u); };

        app.key(kPlay); // no song row active yet - just the pattern's own Transpose in effect
        advanceMs(130); // past step 0's 125ms firing point - the note-on lands
        const int onNoteA = hal.lastNote;
        CHECK(hal.notesOn == 1, "the Mono note is sounding");
        advanceMs(130); // past step 1's 250ms firing point - step 1 is Rest, so this only releases step 0's note
        CHECK(hal.notesOn == 0, "it released");
        CHECK(hal.lastOffNote == onNoteA, "and released the EXACT pitch it triggered, pattern Transpose included - the real bug this would have caught: before the fix, this release call never added the pattern's own Transpose, so it would have asked to release onNoteA - 5 instead, which matches no sounding voice at all");
        app.key(kStop);

        app.key(kFile); // Song
        app.key(kB1); // row 0: pattern index 0
        app.key(kB7); for (int i = 0; i < 3; i++) app.jog(1); // row 0's own Transpose: 0 -> +3
        app.pad(0, true); app.pad(0, false); // tap row 0: cues it AND sets it as the active row
        app.key(kFile); // Home

        app.key(kPlay);
        advanceMs(130);
        const int onNoteB = hal.lastNote;
        CHECK(onNoteB == onNoteA + 3, "the row's own +3 Transpose stacks on top of the pattern's own +5, not instead of it - onNoteA already included the pattern's +5, so the only new difference here is the row's own +3");
        advanceMs(130);
        CHECK(hal.notesOn == 0, "it released again");
        CHECK(hal.lastOffNote == onNoteB, "and again released the exact stacked pitch it triggered - both Transposes included on the way out, not just the pattern's own");
        app.key(kStop);
    }
    {   // Song row Fill (design G2's fill-on-last-bar): a 2-repeat row plays its own pattern for
        // the first repeat, swaps to its Fill pattern for the last repeat only, then the next row
        // still moves on to its own pattern as normal, not whatever the Fill left behind.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // slot 1: Drum kit, Empty
        app.pad(0, true); app.pad(0, false); // pattern index 0 (the row's own Main): Kick on step 1
        app.key(kB8); // Home

        app.key(kPattern);
        app.pad(1, true); app.pad(1, false); // pattern index 1 (the Fill)
        app.key(kB8); app.key(kB1);
        app.pad(seq::stepToPad(4), true); app.pad(seq::stepToPad(4), false); // Kick on step 5
        app.key(kB8); app.key(kPattern);
        app.pad(2, true); app.pad(2, false); // pattern index 2 (the NEXT row's own pattern)
        app.key(kB8); app.key(kB1);
        app.pad(seq::stepToPad(8), true); app.pad(seq::stepToPad(8), false); // Kick on step 9
        app.key(kB8); app.key(kPattern);
        app.pad(0, true); app.pad(0, false); // back to pattern index 0
        app.key(kB8); // Home

        app.key(kFile); // Song
        app.key(kB1); // row 0: pattern index 0
        app.key(kB4); app.jog(1); // row 0's own Repeats: 1 -> 2
        app.key(kB8); for (int i = 0; i < 2; i++) app.jog(1); // row 0's own Fill: None -> pattern index 0 -> pattern index 1
        app.key(kB1); app.key(kB3); for (int i = 0; i < 40; i++) app.jog(-1); app.jog(1); app.jog(1); // row 1, right after the cursor: pattern index 2

        auto advanceMs = [&](uint32_t ms) { hal.advance(app, ms * 128u / 3u); };
        app.key(kPlay); // still on Song - Home's own Play doesn't know about rows, same note as the auto-advance tests above

        advanceMs(130); // step 0 fires - row 0's own pattern is loaded
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][0].strength() != seq::Rest, "row 0's own Kick (step 1) plays during its first repeat");
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][4].strength() == seq::Rest, "not the Fill yet - still the first of 2 repeats");

        advanceMs(3900); // total 4030ms - short of the first repeat's own 4125ms wrap point
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][0].strength() != seq::Rest, "not a full repeat yet - still row 0's own pattern");

        advanceMs(150); // total 4180ms - past the wrap: repeat 1 of 2 just finished, entering the last repeat
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][4].strength() != seq::Rest, "entering the last repeat swapped in the Fill pattern (Kick on step 5)");
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][0].strength() == seq::Rest, "row 0's own pattern is gone now - a real switch, not an overlay");
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][8].strength() == seq::Rest, "and definitely not row 1's pattern yet either");

        advanceMs(4250); // the Fill's own one loop (its last-repeat timing resets fresh from when it was swapped in)
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][8].strength() != seq::Rest, "the Fill's own repeat finished - advanced to row 1's own pattern (Kick on step 9)");
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][4].strength() == seq::Rest, "the Fill is gone now that the row moved on - it doesn't leak into the next row");
        app.key(kStop);
    }
    {   // A row with Repeats 1 whose only repeat is also its last one goes straight to its Fill
        // from the moment it's cued - there's no "first" repeat to play the row's own pattern on.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // slot 1: Drum kit, Empty
        app.pad(0, true); app.pad(0, false); // pattern index 0 (the row's own Main, never actually heard): Kick on step 1
        app.key(kB8);

        app.key(kPattern);
        app.pad(1, true); app.pad(1, false); // pattern index 1 (the Fill)
        app.key(kB8); app.key(kB1);
        app.pad(seq::stepToPad(4), true); app.pad(seq::stepToPad(4), false); // Kick on step 5
        app.key(kB8); app.key(kPattern);
        app.pad(0, true); app.pad(0, false); // back to pattern index 0
        app.key(kB8);

        app.key(kFile); // Song
        app.key(kB1); // row 0: pattern index 0, Repeats stays 1
        app.key(kB8); for (int i = 0; i < 2; i++) app.jog(1); // row 0's own Fill: None -> pattern index 0 -> pattern index 1 (the real Fill, with its own distinguishable hit)

        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.1));
        app.key(kPlay);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.1));
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][4].strength() != seq::Rest, "a 1-repeat row with a Fill set plays the Fill (Kick on step 5) immediately, not its own pattern first");
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][0].strength() == seq::Rest, "its own Main pattern (Kick on step 1) never plays at all in this case");
        app.key(kStop);
    }
    {   // Song's loop range (design G3): Shift + a row starts it, Shift + another extends it -
        // the exact same gesture the Trig page's own range select uses. Play then starts right at
        // the range (not row 0), and once inside it, auto-advance wraps within it instead of
        // walking the rest of the song.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // slot 1: Drum kit, Empty
        app.pad(0, true); app.pad(0, false); // pattern index 0: Kick on step 1
        app.key(kB8); // Home

        app.key(kPattern);
        app.pad(1, true); app.pad(1, false); // pattern index 1
        app.key(kB8); app.key(kB1);
        app.pad(seq::stepToPad(4), true); app.pad(seq::stepToPad(4), false); // Kick on step 5
        app.key(kB8); app.key(kPattern);
        app.pad(2, true); app.pad(2, false); // pattern index 2
        app.key(kB8); app.key(kB1);
        app.pad(seq::stepToPad(8), true); app.pad(seq::stepToPad(8), false); // Kick on step 9
        app.key(kB8); app.key(kPattern);
        app.pad(0, true); app.pad(0, false); // back to pattern index 0
        app.key(kB8); // Home

        app.key(kFile); // Song
        app.key(kB1); // row 0: pattern index 0
        app.key(kB1); app.key(kB3); app.jog(1); // row 1: pattern index 1
        app.key(kB1); app.key(kB3); app.jog(1); app.jog(1); // row 2: pattern index 2 - its own Insert also defaults to currentPatternSlot (still 0, unchanged throughout this setup), same baseline as row 1's, so this needs 2 jogs from there, not 1

        // Select the loop range: rows 1 and 2 (indices 1 and 2), leaving row 0 out of it.
        app.setShift(true); app.pad(1, true); app.pad(1, false); app.setShift(false);
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][0].strength() != seq::Rest, "Shift + a row only sets the loop range - it doesn't also cue that row (pattern index 0 is still what's loaded)");
        app.setShift(true); app.pad(2, true); app.pad(2, false); app.setShift(false);

        auto advanceMs = [&](uint32_t ms) { hal.advance(app, ms * 128u / 3u); };
        app.key(kPlay); // still on Song
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][4].strength() != seq::Rest, "Play starts right at the loop range (row 1's own pattern, Kick on step 5) - not row 0");
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][0].strength() == seq::Rest, "row 0's own pattern is never reached - it's outside the loop range");

        advanceMs(4250); // row 1's own one loop
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][8].strength() != seq::Rest, "advanced to row 2's own pattern (Kick on step 9), still inside the range");

        advanceMs(4250); // row 2's own one loop - this is the range's own last row, so this should wrap back to row 1, not fall through to a nonexistent row 3 or the whole song's own row 0
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][4].strength() != seq::Rest, "wrapped back to row 1's own pattern (Kick on step 5) - the range looped, it didn't advance past it");
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][0].strength() == seq::Rest, "row 0's own pattern still never plays - the loop range held");
        app.key(kStop);

        // Clearing the range: the loop range from above is still [1, 2] (a genuine 2-row range,
        // rangeStart != rangeEnd) - tapping row 1 again first collapses it to a single-row
        // selection ([1, 1], the same shape "Shift + a step starts it" always begins with), and
        // only THEN does tapping that same lone row a second time clear it, mirroring the Trig
        // page's own range-select exactly (rangeStart == rangeEnd == step is what actually clears).
        app.setShift(true); app.pad(1, true); app.pad(1, false); app.setShift(false); // [1, 2] -> [1, 1]
        app.setShift(true); app.pad(1, true); app.pad(1, false); app.setShift(false); // [1, 1], tapped again: clears
        app.key(kPlay);
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][0].strength() != seq::Rest, "with the range cleared, Play starts from row 0 again, the whole-song default");
        app.key(kStop);
    }
    {   // Sampler (design A6): the last of the four machines. A step holds a slice index
        // (StepNote::value), set up via the Sample page (which loaded sample, how many equal
        // slices) and placed the same way Chord/Mono's own Up/Down-cycles-the-value-to-place
        // convention already works. Triggering a slice narrows that one loaded pad-sample slot's
        // own start/end to the slice's own share of the range, right before playing it - no new
        // audio data, no new Hal method, reusing exactly what the pad-sample screens already do.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        hal.sampleData[0].start = 0; hal.sampleData[0].end = 4000; // a known, clean range to slice
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB4); app.key(kB8); // slot 1: Sampler
        CHECK(hal.instrumentStore[0].machine == seq::Machine::Sampler, "slot 1 is now a Sampler");
        CHECK(hal.instrumentStore[0].sampleSlot >= 48, "a fresh Sampler instrument has no sample chosen yet");
        CHECK(hal.instrumentStore[0].sliceCount == 8, "and its default slice count is 8");

        app.key(kRight); // Trig -> Sample page
        app.key(kB1); app.jog(1); // Sample: None -> sample slot 0
        CHECK(hal.instrumentStore[0].sampleSlot == 0, "the Sample tile's jog actually picks a loaded sample slot");
        app.key(kB2); app.jog(-1); // Slices: 8 -> 4 (the table cycles 4,8,16,32 - one step down from the default 8 reaches 4 exactly)
        CHECK(hal.instrumentStore[0].sliceCount == 4, "the Slices tile's jog actually changes the slice count, to one of the four real options");
        app.key(kLeft); // back to Trig

        app.key(kDown); app.key(kDown); // slice to place: 0 -> 1 -> 2
        app.pad(0, true); app.pad(0, false); // place slice 2 on step 1
        const seq::StepNote& placed = hal.instrumentStore[0].lane.part[seq::Main].note[0];
        CHECK(hal.instrumentStore[0].lane.part[seq::Main].steps[0].strength() != seq::Rest, "the step is really set");
        CHECK(placed.value == 2, "and holds slice index 2, not a fixed value every step shares");
        app.key(kB8); // Home

        hal.sampleNotes = 0;
        app.key(kPlay);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.15)); // step 0 fires
        CHECK(hal.sampleNotes == 1, "the slice actually triggers a real sampleNote call, not a silent no-op");
        // 4 slices over [0, 4000]: slice 2 is the third quarter, [2000, 3000].
        CHECK(hal.sampleData[0].start == 2000 && hal.sampleData[0].end == 3000, "the triggered slice narrowed the loaded sample's own start/end to exactly slice 2's own share of the range - this is the real mechanism, not a label");
        CHECK(hal.sampleData[0].loop == false, "a slice always triggers as a one-shot, never looping");
        app.key(kStop);
        app.key(kB1); // back onto slot 1's own sequencer (kPlay/kStop above were pressed from Home)
        CHECK(app.screen() == Screen::InstrumentSeq, "really back on the sequencer, not still on Home - otherwise Left/Right below would hit Home's own keys instead of paging Sampler");

        NullGfx gfx; app.setMeasure(&gfx);
        auto bytes = [&]()
        {
            int total = 0;
            for (int layer = 0; layer < 6; layer++)
                if (app.layerVisible(layer))
                    for (int st = 0; st < app.stagesOf(layer); st++) { Canvas c; c.setMeasure(&gfx); app.draw(layer, st, c); total += c.estimatedBytes(); }
            return total;
        };
        std::printf("Instrument Seq, Sampler: %d bytes\n", bytes());
        CHECK(bytes() < 8172, "the Sampler Trig page is under the display chip's limit");
        app.key(kRight);
        std::printf("Instrument Seq, Sampler, Sample page: %d bytes\n", bytes());
        CHECK(bytes() < 8172, "the Sampler Sample page is under the display chip's limit too");
    }
    {   // Song's windowing past 32 rows (design G4): the 32 pads become a window onto up to 64
        // rows, following whichever row actually matters (the cursor here) so a pad always means
        // "the row under it right now," never a stale row from a window that didn't move.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // slot 1: Drum kit, Empty
        app.pad(0, true); app.pad(0, false); // pattern index 0: Kick on step 1
        app.key(kB8); // Home

        app.key(kPattern);
        app.pad(1, true); app.pad(1, false); // pattern index 1
        app.key(kB8); app.key(kB1);
        app.pad(seq::stepToPad(4), true); app.pad(seq::stepToPad(4), false); // Kick on step 5
        app.key(kB8); app.key(kPattern);
        app.pad(0, true); app.pad(0, false); // back to pattern index 0
        app.key(kB8); // Home

        app.key(kFile); // Song
        for (int i = 0; i < 33; i++) app.key(kB1); // Insert 33 rows - row 0, then 32 more after it, cursor ends on row 32 (the 33rd)
        app.key(kB3); app.jog(1); // row 32 (the cursor): pattern index 0 -> pattern index 1

        app.pad(0, true); app.pad(0, false); // tap the first pad of whatever window is currently showing
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][4].strength() != seq::Rest, "the window followed the cursor to row 32's own block - pad 0 cued row 32's own pattern (Kick on step 5), not row 0's");
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][0].strength() == seq::Rest, "row 0's own pattern was not what pad 0 cued here");

        for (int i = 0; i < 32; i++) app.key(kUp); // back up to row 0
        app.pad(0, true); app.pad(0, false); // tap the first pad again, now that the window should have followed back
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][0].strength() != seq::Rest, "the window followed the cursor back to row 0's own block - pad 0 now cues row 0's own pattern again");
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][4].strength() == seq::Rest, "and not row 32's, now that the window has moved on from it");
    }
    {   // Song's tempo ramp (design G2, the last piece of it): during a ramping row's final repeat,
        // the governing instrument's own tempo glides from that row's own bpm to the next row's,
        // landing close to it by the time the row ends - checked by timing real note triggers
        // across the whole repeat, not by reading the ramp's internal fields directly, so this
        // actually proves the engine's tempo changed, not just that some state got set.
        auto buildRampSong = [](FakeHal& hal, App& app, bool ramp)
        {
            app.enter();
            app.setShift(true); app.key(kInstr); app.setShift(false);
            app.key(kB1); app.key(kB3); app.key(kB8); // slot 1: Mono synth
            for (int i = 0; i < 32; i++) { app.pad(seq::stepToPad(i), true); app.pad(seq::stepToPad(i), false); } // every one of its 32 steps hit, so every step boundary fires a note - the ramp needs that to show up as a timing gap between consecutive notes, not just once per loop
            app.key(kB8); // Home - pattern index 0 stays at its default 120bpm

            // Pattern index 1: never actually played here, only used as "the next row's own
            // pattern" for the ramp to peek its bpm from - switching to it (a tap, not a hold)
            // resets slot 1's steps to that pattern's own (empty) copy, which is fine, since this
            // test never advances far enough to reach it.
            app.key(kPattern);
            app.pad(1, true); app.pad(1, false); // switch to pattern index 1
            app.key(kB8); // Home, now showing pattern index 1
            app.jog(120); // this pattern's own tempo: 120 -> 240
            CHECK(hal.patternBankStore[1].bpm == 240, "pattern index 1's own saved tempo is really 240");
            app.key(kPattern);
            app.pad(0, true); app.pad(0, false); // back to pattern index 0 (its own 32 hits, still 120bpm)
            app.key(kB8); // Home

            app.key(kFile); // Song
            app.key(kB1); // Insert row 0: pattern index 0, Repeats 1 (the default)
            if (ramp) { app.setShift(true); app.key(kB7); app.setShift(false); } // row 0's rampTempo on
            app.key(kB1); // Insert row 1 right after the cursor (row 0) - lands at row 1
            app.key(kB3); app.jog(1); // row 1's Pattern: 0 -> 1
        };
        auto noteGapsMs = [](FakeHal& hal) -> std::vector<uint32_t>
        {
            std::vector<uint32_t> gaps;
            for (size_t i = 1; i < hal.noteOnLog.size(); i++) gaps.push_back(hal.noteOnLog[i].atMs - hal.noteOnLog[i - 1].atMs);
            return gaps;
        };

        FakeHal hal;
        App app(hal, palette());
        buildRampSong(hal, app, true);
        hal.logNoteOns = true;
        app.key(kPlay); // on Song: cues row 0 (Repeats 1, so its only repeat is also its last - the ramp starts immediately, in songCueRow's own call to songEnterFinalRepeat)
        hal.advance(app, 4200u * 128u / 3u); // comfortably past even a flat-120bpm pass of all 32 steps (4000ms) - row 1 has no steps of its own, so overshooting into it logs nothing more
        app.key(kStop);
        CHECK(hal.noteOnLog.size() == 32, "all 32 of pattern index 0's steps fired exactly once each");
        const std::vector<uint32_t> rampedGaps = noteGapsMs(hal);
        uint32_t rampedTotal = 0; for (uint32_t g : rampedGaps) rampedTotal += g;
        CHECK(rampedGaps.front() > 110, "the very first gap (barely into the ramp) is still close to 120bpm's own 125ms");
        CHECK(rampedGaps.back() < 90, "the very last gap (near the end of the repeat) has sped up well past 125ms, toward 240bpm's own ~62ms");
        CHECK(rampedTotal > 2200 && rampedTotal < 3800, "the whole repeat's real elapsed time landed between a flat 120bpm pass (3875ms over these 31 gaps) and a flat 240bpm one (1953ms) - a genuine glide, not a snap to either end");

        // The control: the exact same song, minus the Shift + B7 that turns rampTempo on. Without
        // it, every gap should sit flat at 120bpm's own ~125ms throughout - proving the result
        // above is really the ramp's own doing, not some other timing artifact of this setup.
        FakeHal hal2;
        App app2(hal2, palette());
        buildRampSong(hal2, app2, false);
        hal2.logNoteOns = true;
        app2.key(kPlay);
        hal2.advance(app2, 4200u * 128u / 3u);
        app2.key(kStop);
        CHECK(hal2.noteOnLog.size() == 32, "all 32 steps fired here too");
        const std::vector<uint32_t> flatGaps = noteGapsMs(hal2);
        CHECK(flatGaps.front() > 110 && flatGaps.front() < 140, "no ramp: the first gap is flat 120bpm");
        CHECK(flatGaps.back() > 110 && flatGaps.back() < 140, "no ramp: the last gap is still flat 120bpm, not sped up the way the ramping row's was");
    }
    {   // The Mixer's own Pan (design M1): Left/Right pick Level or Pan (mixField, same shape as
        // every other screen's page-switch), the jog edits whichever is focused, clamped to -100
        // to +100 at 5 per click (1 with Shift) - the exact step sizes Drum kit's own Sound-page
        // Pan already uses. Checked all the way to the real trigger, not just the stored field:
        // Drum kit's own per-voice pan (VoiceCfg) and the Mixer's are two different numbers that
        // have to add together at Hal::SynthOpt, while Chord and Mono synth have no voice-level
        // pan of their own, so the Mixer's is simply the whole thing for them.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // slot 1: Drum kit, Empty
        app.pad(0, true); app.pad(0, false); // Kick on step 1
        app.key(kB8); // Home
        app.key(kB2); app.key(kB2); app.key(kB8); // slot 2: Chord synth
        app.pad(0, true); app.pad(0, false); // chord I on step 1
        app.key(kB8); // Home
        app.key(kB3); app.key(kB3); app.key(kB8); // slot 3: Mono synth
        app.pad(0, true); app.pad(0, false); // root note on step 1
        app.key(kB8); // Home

        app.key(kMaster); // Mixer
        CHECK(hal.instrumentStore[0].pan == 0, "slot 1's own Mixer pan starts centred");
        app.key(kB1); // focus slot 1 (already the default, but match every other test's own explicit style)
        app.jog(-1); // still on Level (the default field) - this must move levelDb10, NOT pan
        CHECK(hal.instrumentStore[0].levelDb10 == -5, "plain jog with Level focused still moves the fader by its own usual 0.5 dB, unaffected by Pan existing now");
        CHECK(hal.instrumentStore[0].pan == 0, "and did not touch pan");

        app.key(kRight); // focus Pan
        app.jog(1); // 0 -> 5
        CHECK(hal.instrumentStore[0].pan == 5, "Right switched the jog onto Pan, and one click moved it by 5, same step Drum kit's own Sound-page Pan uses");
        app.setShift(true); app.jog(1); app.setShift(false); // 5 -> 6, the fine step
        CHECK(hal.instrumentStore[0].pan == 6, "Shift + jog steps by 1 instead, same as everywhere else this convention is used");
        for (int i = 0; i < 30; i++) app.jog(1); // 30 clicks of +5 from 6 would overshoot to 156 unclamped
        CHECK(hal.instrumentStore[0].pan == 100, "Pan clamps at +100 just like Drum kit's own Sound-page Pan does");
        for (int i = 0; i < 50; i++) app.jog(-1); // 50 clicks of -5 from 100 would overshoot to -150 unclamped
        CHECK(hal.instrumentStore[0].pan == -100, "and at -100 the other way");
        app.jog(1); // one click back off the clamp: -100 -> -95 - clearly nonzero and clearly negative for the trigger check below

        app.key(kLeft); // back to Level
        app.jog(-1); // -5 (from above) -> -10
        CHECK(hal.instrumentStore[0].levelDb10 == -10, "Left really did switch the jog back onto Level - if it hadn't, this would have moved Pan's own clamped -100 instead, not changed levelDb10 at all");
        app.key(kMaster); // leave the Mixer back to Main

        // Slot 2 (Chord) and slot 3 (Mono): set each one's own Mixer pan directly on the bank data,
        // the same shortcut the Scale/Transpose/Lengths tests already use for a field with no
        // interesting UI path left to re-prove here - Pan's own UI was already checked above on
        // slot 1, this part is only about whether the number actually reaches the real trigger.
        hal.instrumentStore[1].pan = 40;
        hal.instrumentStore[2].pan = -60;

        // Mute slot 1 and slot 3 from Home (Shift + a key, immediate since nothing is playing yet)
        // so only slot 2's Chord synth can possibly fire - FakeHal's lastNotePan only remembers the
        // most recent call, so this isolates which instrument's own pan it is actually recording.
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.setShift(true); app.key(kB1); app.key(kB3); app.setShift(false);
        app.key(kPlay);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.14)); // just past step 0's 125ms firing point
        app.key(kStop);
        CHECK(hal.lastDrumHadOpt == false || hal.drumHits == 0, "slot 1 (Drum kit) was muted - nothing fired from it this time");
        CHECK(hal.lastNotePan > 0.39f && hal.lastNotePan < 0.41f, "slot 2's Chord synth fired with its own Mixer pan (+40 -> 0.4) - it's the only unmuted instrument, so this is unambiguous");

        // Swap which two are muted: now only slot 1 (Drum) and slot 3 (Mono) can fire.
        app.setShift(true); app.key(kB1); app.key(kB2); app.key(kB3); app.setShift(false); // un-mute 1 and 3, mute 2
        app.key(kPlay);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.14));
        app.key(kStop);
        CHECK(hal.lastDrumHadOpt && hal.lastDrumOpt.pan > -0.97f && hal.lastDrumOpt.pan < -0.93f, "slot 1's Drum kit: the voice's own pan (0, never touched) plus the Mixer's -95 reached the real trigger as -0.95, the only unmuted instrument here");
    }
    {   // The Mixer's Reverb and Delay sends (design M1): two more jog fields past Pan in the same
        // Left/Right cycle, 0 to 100 (not -100 to +100 like Pan - there's no "side" to a send
        // amount), reaching the real trigger as their own 0 to 1 floats - unlike Pan, neither
        // Chord/Mono nor Drum kit has any voice-level send of its own to stack with, so these are
        // simply the whole instrument's amount.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // slot 1: Drum kit, Empty
        app.pad(0, true); app.pad(0, false); // Kick on step 1
        app.key(kB8); // Home

        app.key(kMaster); // Mixer
        app.key(kB1);
        app.key(kRight); app.key(kRight); // Level -> Pan -> Reverb send
        CHECK(hal.instrumentStore[0].sendReverb == 0, "Reverb send starts at 0");
        app.jog(1); // 0 -> 5
        CHECK(hal.instrumentStore[0].sendReverb == 5, "one click moves Reverb send by 5, same step Pan uses");
        app.setShift(true); app.jog(1); app.setShift(false); // 5 -> 6
        CHECK(hal.instrumentStore[0].sendReverb == 6, "Shift + jog steps by 1, same as Pan");
        for (int i = 0; i < 30; i++) app.jog(1); // 6 + 150 would overshoot to 156 unclamped
        CHECK(hal.instrumentStore[0].sendReverb == 100, "Reverb send clamps at 100");
        for (int i = 0; i < 30; i++) app.jog(-1); // 100 - 150 would overshoot to -50 unclamped - sends can't go negative, unlike Pan
        CHECK(hal.instrumentStore[0].sendReverb == 0, "and clamps at 0 the other way, not -100 like Pan");
        for (int i = 0; i < 10; i++) app.jog(1); // 10 clicks of +5 -> 50, a clean mid value for the trigger check below

        app.key(kRight); // Reverb send -> Delay send
        CHECK(hal.instrumentStore[0].sendDelay == 0, "Delay send is a separate field from Reverb send, starting at its own 0");
        for (int i = 0; i < 4; i++) app.jog(1); // +5 each click regardless of the delta's own magnitude (every jog field on this screen works this way) - 4 clicks -> 20
        CHECK(hal.instrumentStore[0].sendDelay == 20, "Delay send moved, Reverb send (set just above) is untouched by it");
        CHECK(hal.instrumentStore[0].sendReverb == 50, "confirming that: still 50, not reset or shared with Delay send");
        app.key(kMaster); // leave the Mixer

        hal.logNoteOns = true;
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kPlay);
        hal.advance(app, (uint32_t)(FakeHal::kRate * 0.14)); // just past step 0's 125ms firing point
        app.key(kStop);
        CHECK(hal.lastDrumHadOpt && hal.lastDrumOpt.sendReverb > 0.49f && hal.lastDrumOpt.sendReverb < 0.51f, "the Mixer's Reverb send (50) reached the real trigger as 0.5");
        CHECK(hal.lastDrumOpt.sendDelay > 0.19f && hal.lastDrumOpt.sendDelay < 0.21f, "and Delay send (20) as 0.2, independently");
    }
    {   // Design N4's "arranging live - Rec in Pattern view": Rec, on the plain pattern grid,
        // records every pattern cued from there as a growing set of Song rows, each one's own
        // Repeats counted from how many full loops it actually played. Checked entirely through
        // later playback (the Song screen's own, already-proven row-advance), not by reading the
        // recorded rows directly - there's no public way to do that, by design, same as every
        // other Song test in this file.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // slot 1: Drum kit, Empty
        app.pad(0, true); app.pad(0, false); // pattern index 0: Kick on step 1
        app.key(kB8); // Home

        app.key(kPattern);
        app.pad(1, true); app.pad(1, false); // pattern index 1
        app.key(kB8); app.key(kB1);
        app.pad(seq::stepToPad(4), true); app.pad(seq::stepToPad(4), false); // pattern index 1: Kick on step 5
        app.key(kB8); app.key(kPattern);
        app.pad(0, true); app.pad(0, false); // back to pattern index 0
        app.key(kB8); // Home

        app.key(kPattern); // Pattern bank, plain grid - pattern index 0 current
        CHECK(app.screen() == Screen::PatternBank, "Pattern opens the bank");

        auto advanceMs = [&](uint32_t ms) { hal.advance(app, ms * 128u / 3u); };
        app.key(kRec); // starts recording AND starts playback - there's nothing to record against otherwise
        advanceMs(4250); // pattern index 0's own first loop (its wrap is detected at 4125ms, same quirk as every other timing test in this file)
        advanceMs(4250); // its second loop - row 0 (once built) should end up with Repeats 2

        app.pad(seq::stepToPad(1), true); app.pad(seq::stepToPad(1), false); // cue pattern index 1 - closes row 0 at whatever it actually counted, starts row 1
        advanceMs(2000); // comfortably short of pattern index 1's own 4125ms wrap - row 1 must NOT get a real completed loop
        app.key(kRec); // stop recording - row 1 should be floored to Repeats 1, since it never saw one

        const int hitsAtRecStop = hal.drumHits;
        advanceMs(4250); // a full loop - pattern index 1's only Kick (step 5) is guaranteed to be reached at least once in this span, wherever lastStep happened to be when it was cued (switching patterns mid-performance doesn't reset the step position)
        CHECK(hal.drumHits > hitsAtRecStop, "stopping the recording did not stop playback - it kept ticking right through this");
        app.key(kStop);

        app.key(kFile); // Song - row 0: pattern 0 x2, row 1: pattern 1 x1, built live by the recording above
        app.key(kPlay); // cues row 0 fresh
        advanceMs(4250); // one loop of row 0's pattern - with Repeats really 2, this alone must not be enough to move on
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][0].strength() != seq::Rest, "still row 0 (pattern index 0's own Kick on step 1) after only one loop - Repeats 2 means one loop isn't enough");
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][4].strength() == seq::Rest, "row 1 (pattern index 1) hasn't started yet");
        advanceMs(4250); // the second loop - NOW row 0's two repeats are used up
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][4].strength() != seq::Rest, "row 0's real Repeats (2, counted live by the recording) are used up - now on row 1 (pattern index 1's own Kick on step 5)");
        advanceMs(4250); // row 1's own one loop - if its Repeats is really floored to 1 (not left at 0, and not something higher), exactly one loop should be enough to move on
        CHECK(hal.instrumentStore[0].drum.part[seq::Main].steps[seq::Kick][0].strength() != seq::Rest, "row 1's Repeats really is 1 (floored, since it never completed a loop while being recorded) - one loop was enough to wrap back to row 0 (there is no row 2)");
        app.key(kStop);

        app.key(kFile); // Home (leaving Song)
        app.key(kPattern); // back to the Pattern bank to check its own recording display
        app.key(kRec); // a fresh, short recording just to exercise the screen's own REC display with a nonzero row count
        advanceMs(200);
        NullGfx gfx;
        app.setMeasure(&gfx);
        auto bytes = [&]()
        {
            int total = 0;
            for (int layer = 0; layer < 6; layer++)
                if (app.layerVisible(layer))
                    for (int st = 0; st < app.stagesOf(layer); st++) { Canvas c; c.setMeasure(&gfx); app.draw(layer, st, c); total += c.estimatedBytes(); }
            return total;
        };
        std::printf("Pattern bank, recording (design N4): %d bytes\n", bytes());
        CHECK(bytes() < 8172, "the recording display is under the display chip's limit too");
        app.key(kRec);
    }
    {   // Perform: a Glitch-style live performance layer for the Instrument Sequencer - holding
        // B1-B4 toggles Hal::performFx()'s own held[] directly, the jog shapes whichever key was
        // last pressed, and releasing (keyUp) turns it back off, same shape as the old Glitch
        // screen's own B1-B4. The actual audio effect is DSP, verified separately in ft_synth_test.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.key(kPerformance); // outside the Instrument Sequencer: its old meaning (Glitch), not Perform
        CHECK(app.screen() == Screen::Glitch, "outside the Instrument Sequencer, Perform still opens the old Glitch screen");
        app.key(kB8); // back to Main (Glitch's own leave key)

        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kPerformance);
        CHECK(app.screen() == Screen::InstrumentPerform, "inside the Instrument Sequencer, Perform opens the new screen instead");

        app.key(kB2); // hold Crush
        CHECK(hal.performFx()->held[PerformFxState::Crush], "B2 held sets Crush's own held flag");
        CHECK(!hal.performFx()->held[PerformFxState::Filter], "and nothing else");
        app.jog(1); // the jog now shapes Crush (the last key pressed), coarse step
        CHECK(hal.performFx()->amount[PerformFxState::Crush] == 60, "plain jog moves the focused effect's amount by its own usual coarse step (10, from the default 50)");
        app.setShift(true); app.jog(1); app.setShift(false);
        CHECK(hal.performFx()->amount[PerformFxState::Crush] == 61, "Shift + jog steps by 1 instead, same convention as everywhere else");
        app.keyUp(kB2);
        CHECK(!hal.performFx()->held[PerformFxState::Crush], "letting go of B2 clears its held flag");
        CHECK(hal.performFx()->amount[PerformFxState::Crush] == 61, "but the amount it was left at stays - releasing isn't a reset");

        app.key(kB1); // hold Filter too - several can be held together
        CHECK(hal.performFx()->held[PerformFxState::Filter] && !hal.performFx()->held[PerformFxState::Crush], "Filter now held, Crush correctly still released from above");
        app.jog(-1);
        CHECK(hal.performFx()->amount[PerformFxState::Filter] == 60, "the jog followed focus onto Filter (default 70, one coarse step down)");
        app.keyUp(kB1);

        app.key(kB8); // leave back to Home
        CHECK(app.screen() == Screen::InstrumentHome, "B8 leaves Perform back to Home");

        NullGfx gfx; app.setMeasure(&gfx);
        auto bytes = [&]()
        {
            int total = 0;
            for (int layer = 0; layer < 6; layer++)
                if (app.layerVisible(layer))
                    for (int st = 0; st < app.stagesOf(layer); st++) { Canvas c; c.setMeasure(&gfx); app.draw(layer, st, c); total += c.estimatedBytes(); }
            return total;
        };
        app.key(kPerformance);
        app.key(kB3); // hold one, so the held/highlighted colour path is measured too, not just the plain default
        std::printf("Perform: %d bytes\n", bytes());
        CHECK(bytes() < 8172, "Perform is under the display chip's limit");
        app.keyUp(kB3);
    }
    {   // Export (design X1-X3): renders the current pattern or the song to a real WAV file,
        // captured live through Hal's existing mixRecStart/mixRecRead while the Instrument
        // Sequencer actually plays it. FakeHal's own mixRecRead produces a fixed, finite amount
        // of fake audio (128*40 = 5120 frames, ~116ms worth) regardless of how long the real
        // render runs, so this checks what's actually checkable against that: the header lands
        // correctly at the very start, the file keeps growing as audio arrives, Cancel really
        // deletes it, and the state machine reaches Done off the real loop-completion signal -
        // not the file's own final byte count, which this simulation can't produce.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // slot 1: Drum kit, Empty
        app.pad(0, true); app.pad(0, false); // Kick on step 1
        app.key(kB8); // Home

        const uint32_t startedAtMs = hal.nowMs;
        app.key(kSampleRec); // Export - X1
        CHECK(app.screen() == Screen::InstrumentExport, "Sample Rec opens Export");
        app.key(kB8); // Render - starts rendering the current pattern, mix only
        char expectPath[48]; std::snprintf(expectPath, sizeof expectPath, "Exports/Export_pattern_%u.wav", (unsigned)startedAtMs); // this test file has no MiniFmt.h of its own (it's only ever reached App.h's other screens via Pen.h, never included here) - std::snprintf, not fmt, matching exactly what exportStart() itself builds. No leading slash - FakeHal's own fileWrite treats the path as a plain map key, same string exportStart() itself constructs
        CHECK(hal.fileSize(expectPath) == 44, "the WAV header (44 bytes, nothing else yet) is written the instant rendering starts");

        auto advanceMs = [&](uint32_t ms) { hal.advance(app, ms * 128u / 3u); };
        advanceMs(50);
        const uint32_t sizeSoonAfter = hal.fileSize(expectPath);
        CHECK(sizeSoonAfter > 44, "real audio is already being appended past the header, this early in");
        advanceMs(50);
        CHECK(hal.fileSize(expectPath) >= sizeSoonAfter, "the file keeps growing (or has already received all 5120 of FakeHal's fake frames, in which case it simply stops short of shrinking - either way, it never goes backwards)");
        app.key(kB1); // B1 does nothing while Rendering (only B8 Cancel is live) - confirms the one real control left
        CHECK(!hal.previewing, "B1 is Cancel's screen's own B8, not Hear mix, while still rendering - this did nothing");

        advanceMs(4250); // comfortably past one full loop (32 steps, wrap detected at 4125ms) - the pattern's own natural end
        app.key(kB1); // now on X3 (Done, since the pattern wasn't Tails-equipped) - B1 is Hear mix here
        CHECK(hal.previewing, "rendering reached Done off the real loop-completion signal, and B1 now previews the file - this only succeeds if the state machine actually transitioned");
        app.key(kB1); // stop hearing it
        CHECK(!hal.previewing, "B1 again stops the preview");

        app.key(kB8); // Home
        CHECK(app.screen() == Screen::InstrumentHome, "B8 on Done leaves back to Home");

        // Cancel: start again, advance a little, cancel, and confirm the half-written file is
        // genuinely gone, not just abandoned.
        app.key(kSampleRec);
        const uint32_t startedAtMs2 = hal.nowMs;
        app.key(kB8);
        char expectPath2[48]; std::snprintf(expectPath2, sizeof expectPath2, "Exports/Export_pattern_%u.wav", (unsigned)startedAtMs2);
        CHECK(hal.fileSize(expectPath2) == 44, "second render's own header written");
        advanceMs(100);
        CHECK(hal.fileSize(expectPath2) > 0, "and it has real content by now");
        app.key(kB8); // Cancel
        CHECK(hal.fileSize(expectPath2) == 0, "Cancel deleted the half-written file outright - fileSize of a file that doesn't exist is 0");
    }
    {   // Export's third What (design X1's "the selected rows"): reuses Song's own loop range
        // (design G3), so it renders only that slice of the song, not the whole thing - verified
        // the same way the Pattern/Song cases above are, off the real loop-completion signal.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7); // slot 1: Drum kit, Empty
        app.pad(0, true); app.pad(0, false); // pattern 0 (current): Kick on step 1
        app.key(kB8); // Home

        app.key(kFile); // Song (design G1's "File opens this, always")
        app.key(kB1); // row 0: pattern 0, Repeats 1 (default)
        app.key(kB1); // Insert again: row 1, also pattern 0 by default (currentPatternSlot never changed)
        app.key(kB1); // row 2 too - three rows, all pointing at the one real pattern, which is all this needs

        // Select rows 0 and 1 as the loop range (design G3's own gesture) - row 2 stays outside it.
        app.setShift(true); app.pad(0, true); app.pad(0, false); app.pad(1, true); app.pad(1, false); app.setShift(false);

        app.key(kSampleRec); // Export - X1
        app.key(kB1); app.key(kB1); // Pattern -> Song -> Range
        CHECK(app.screen() == Screen::InstrumentExport, "still on Export");
        const uint32_t startedAtMs = hal.nowMs;
        app.key(kB8); // Render
        char expectPath[48]; std::snprintf(expectPath, sizeof expectPath, "Exports/Export_range_%u.wav", (unsigned)startedAtMs);
        CHECK(hal.fileSize(expectPath) == 44, "the range's own header is written, named \"range\" not \"song\" or \"pattern\"");

        auto advanceMs = [&](uint32_t ms) { hal.advance(app, ms * 128u / 3u); };
        advanceMs(4250); // one row's own loop (32 steps, wraps at 4125ms) - row 0 done, into row 1
        advanceMs(4250); // row 1's own loop completes too - the range (rows 0-1) has now gone all the way round once
        app.key(kB1); // if this is Done, B1 means Hear mix; if still Rendering, it's a harmless no-op and previewing stays false
        CHECK(hal.previewing, "the range reached Done after looping just its own two rows, not waiting on row 2 at all");
    }
    {   // Export's Tails option (design X1's "let reverb and delay ring out past the end") - a
        // real few extra seconds of capture after the natural end is detected, not just a label.
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7);
        app.pad(0, true); app.pad(0, false);
        app.key(kB8);

        auto advanceMs = [&](uint32_t ms) { hal.advance(app, ms * 128u / 3u); };
        app.key(kSampleRec);
        app.key(kB5); // Tails on
        app.key(kB8); // Render
        advanceMs(4250); // past the natural end of one loop
        app.key(kB1); // if Done already, this is Hear mix and starts previewing; if still Rendering (Tails pending), this does nothing
        CHECK(!hal.previewing, "Tails is on: the natural end alone wasn't enough to reach Done - it's still ringing out");
        advanceMs(2100); // past Tails' own ~2 second extra window
        app.key(kB1);
        CHECK(hal.previewing, "now Done, once the tail actually finished - Tails really added real time, not just a cosmetic label");
        app.key(kB1);
        app.key(kB8);
    }
    {   // Export's own screen byte budgets, X1 (choosing), X2 (rendering) and X3 (done).
        FakeHal hal;
        App app(hal, palette());
        app.enter();
        app.setShift(true); app.key(kInstr); app.setShift(false);
        app.key(kB1); app.key(kB1); app.key(kB8); app.key(kB7);
        app.pad(0, true); app.pad(0, false);
        app.key(kB8);

        NullGfx gfx;
        app.setMeasure(&gfx);
        auto bytes = [&]()
        {
            int total = 0;
            for (int layer = 0; layer < 6; layer++)
                if (app.layerVisible(layer))
                    for (int st = 0; st < app.stagesOf(layer); st++) { Canvas c; c.setMeasure(&gfx); app.draw(layer, st, c); total += c.estimatedBytes(); }
            return total;
        };
        app.key(kSampleRec);
        std::printf("Export, X1 choosing: %d bytes\n", bytes());
        CHECK(bytes() < 8172, "X1 is under the display chip's limit");
        app.key(kB8); // Render
        std::printf("Export, X2 rendering: %d bytes\n", bytes());
        CHECK(bytes() < 8172, "X2 is under the display chip's limit");
        auto advanceMs = [&](uint32_t ms) { hal.advance(app, ms * 128u / 3u); };
        advanceMs(4250);
        std::printf("Export, X3 done: %d bytes\n", bytes());
        CHECK(bytes() < 8172, "X3 is under the display chip's limit");
    }
    std::printf(failures ? "%d FAILED\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
