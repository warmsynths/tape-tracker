#ifndef FT_APP_H_
#define FT_APP_H_

#include "Canvas.h"
#include "FourTrackSession.h"
#include "Gfx.h"
#include "Hal.h"
#include "Mask.h"
#include "Chords.h"
#include "Roles.h"
#include "Latency.h"
#include "View.h"
#include "loop_bars.h"
#include "seq/Instrument.h"

namespace ft
{
// What the firmware is called on its own screens (Config, About). Change it here.
constexpr const char* kProductName = "Four-Track Recorder";
// The longest first take (and so the longest loop) in seconds. The memory behind each track is 2 s more.
constexpr uint32_t kMaxTakeSeconds = 20;
// Buttons and keys of the Tracker that the application reacts to. The eight buttons under the
// screen are B1 to B8. Shift is held, not pressed: see App::setShift.
enum Key
{
    kB1, kB2, kB3, kB4, kB5, kB6, kB7, kB8,
    kUp, kDown, kLeft, kRight,
    kRec, kPlay, kStop,
    kJogPress,
    kSampleEdit,   // opens the Part Editor
    kPerformance,  // opens Glitch and live effects
    kMaster,       // opens the lo-fi master
    kFile,         // opens Project
    kSong,         // never actually reaches here on real hardware - the physical Song button is
                   // spent one level up, switching into this app in the first place (see
                   // fFourTrack.cpp); the click is Shift + Play
    kPattern,      // back to the main screen from any page
    kParams,       // the track mixer
    kSamplePlay,   // settings of the pad sample
    kSampleLoad,   // load samples from the SD card
    kSampleRec,    // resample the mix into a pad slot
    kConfig,       // device settings
    kCopy,         // copy a Part to another track
    kDelete,       // clear a Part (Shift: all)
    kNote,         // chords and scale notes on the pads
    kInstr,        // the sound of the chord pads: patches and tweaks
    kFx1,          // reverb and delay sends
    kFx2,          // live filter
    kKeyCount
};

enum class Screen : uint8_t
{
    Main, Tempo, Editor, Glitch, Master, Input, Project, NameEntry, Settings, Export, Pads, Memory, Mixer, PadSample, Load, Resample, Device, Chords, Sound, SoundAdv, Calibrate, Sets, Play, Fx, Filter, Role, RoleSound, ArmLevel, Seq, SeqStep, SeqLib, SeqInfo, SeqVoice, SeqHuman, SeqMidi, SeqPat, SeqChain, SeqPrint, RecReady, LoopEdit, Harmony,
    InstrumentHome, // the Instrument Sequencer rebuild's Home screen (design H1/H2), reached for now from Main with Shift + Instr - a staged preview, not yet the real entry point
    InstrumentPick, // choosing a machine for an empty slot (design I1)
    BeatLibrary,    // Drum kit's own next step after I1 - pick a built-in beat to start from, or Empty (design I2)
    InstrumentSeq,  // one instrument's own sequencer - all four machines are real (design A1 to A7): Drum kit, Chord synth, Mono synth, Sampler (design A6 - slices are this instrument's own loaded pad-sample slot, start/end narrowed per slice at trigger time, no new audio data or Hal method)
    PatternBank,    // the pattern bank (design N1/N2) - reached with Pattern from anywhere in the Instrument Sequencer
    InstrumentMix,  // the mixer (design M1) - reached with Master from anywhere in the Instrument Sequencer
    Song,           // the song arranger (design G1) - reached with File from anywhere in the Instrument Sequencer.
                    // Real for: a list of rows (pattern + repeats + label + mutes + transpose +
                    // fill + a tempo ramp into the next row), moving the cursor, tapping a pattern
                    // pad to cue the cursor row, Insert/Delete, G3's range select/loop, G4's
                    // windowing past 32 rows, and real auto-advance during playback (songCueRow/
                    // songAdvanceRow - see their own comments for "how long is a row").
    InstrumentExport // design X1-X3: render the song or the current pattern to a real WAV file on
                     // the SD card, captured live through Hal's existing mixRecStart/mixRecRead
                     // (the same tap the old Four-Track role's own export already used, now
                     // reached while the Instrument Sequencer plays instead) - a second, separate
                     // screen from the old Screen::Export, same reasoning as Song/PatternBank/
                     // InstrumentMix each being their own screen rather than reusing the old
                     // same-named one. Reached with Sample Rec (kSampleRec) - free within
                     // inInstrumentWorld(), same kind of pragmatic pick as Instr/Pattern/Master/
                     // File each were; design X1 says "File opens this" in its own idealized
                     // key map, but File is already spent on Song here. Mix is real; design X1's
                     // own per-instrument stems are a known, deliberate gap this pass - they'd
                     // need N additional full-length real-time passes (one per instrument, each
                     // muting every other one), and the scope here is already large enough
                     // without that.
    ,
    InstrumentPerform // a Glitch-style live performance layer for the Instrument Sequencer: hold a
                      // key to apply a real effect (Filter, Crush, Drive, Volume) to the whole mix
                      // while it plays, the same idea as the old Four-Track role's own Glitch
                      // screen (reused math, see Synth::renderPerformFx) - just one fixed effect
                      // per key instead of per-track assignable slots, since there's one live mix
                      // here, not four tracks. Reached with Perform (kPerformance), free within
                      // inInstrumentWorld() the same pragmatic way Instr/Pattern/Master/File/Sample
                      // Rec each were. Only B1-B4 hold-trigger (B5-B8 don't report key release on
                      // real hardware - confirmed against fFourTrack.cpp's own button registration
                      // before relying on it, same check this session already did once for Instr).
};

enum class Popup : uint8_t
{
    None, Replace, NoSound, NotArmed, SdMissing, Unsaved, Message, ReplaceSlot, Copy, Clear, Busy, Bounce
};

struct Settings
{
    bool loopOnce = false;     // project: Loop Mode
    bool click = false;        // project: click while playing
    uint8_t windowIdx = 2;     // device: alignment window 0, 30, 60, 100, 150 ms
    uint8_t preRollIdx = 2;    // device: pre-roll 0, 60, 120, 250, 500 ms
    uint8_t roundIdx = 0;      // device: tempo rounding off, 0.1, 1
    uint16_t tempoTenths = 0;  // starting tempo in tenths of a BPM, 0: Free
    uint8_t countIdx = 3;      // count-in: 0 Off, 1 beat, 2 beats, 4 beats, 8 beats
    uint8_t bars = 0;          // project: bars of the first take at a set tempo, 0: asked afterwards
    bool tailWrap = true;      // device: a note's tail past the loop end is folded onto the start
    bool roleFlow = false;     // Rec on an empty track asks what to record (Chords, Bass, Melody, Drums, Audio); real machines only
    bool layer = true;         // device: a later take on a track that has a Part is laid over it (false: replaces it)
    uint8_t fadePct = 100;     // device: how much of the older layers stays under a new pass, 40 to 100
    bool waitSound = false;    // project: the first take waits for the input to get loud
    int8_t waitDb = -36;       // device: how loud, in dB
    int countBeats() const { static const int b[5] = { 0, 1, 2, 4, 8 }; return b[countIdx > 4 ? 4 : countIdx]; }
    bool monitorLine = true;   // device: monitoring default for line
    bool monitorMic = false;   // device: monitoring default for the mics
    uint8_t gridIdx = 4;       // project: move and snap grid: 0 Off (1 ms), 1 Bar, 2 1/4, 3 1/8, 4 1/16
    bool snapZero = true;      // project: cut points land on a zero crossing
    bool waveBitmap = false;   // device: waveforms as bitmaps in the display chip (plan D); false: columns (plan A)
    uint8_t homeGrid = 2;      // device: lines over the lanes: 0 off, 1 bars, 2 bars and beats, 3 also sixteenths
    uint8_t theme = 0;         // device: the colour theme (Gfx.h), kept in FourTrack/theme.cfg
    bool readyScreen = false;  // device: Rec first opens the ready screen (Shift + Rec skips it); on for real machines
};

// The Four-Track application: every screen and everything behind them. No hardware in here: it
// talks to the machine only through Hal and draws only through Gfx. The Tracker firmware and
// the web emulator both run exactly this code.
class App
{
  public:
    App(Hal& hal, const Palette& palette);

    // The screen was opened or closed.
    void enter();
    void leave();

    // Input
    void key(int key);
    void keyUp(int key); // releases matter for the held effect buttons on the Glitch screen
    void jog(int delta);
    void setShift(bool held) { shift = held; }
    const ChordCfg& chordSettings() const { return chords.cfg; }
    int32_t inputLatencyFrames() const { return latencyFrames; }
    void pad(int pad, bool down, int velocity = 0); // velocity 1 to 127 if the pads send one, 0 if not

    // One pass of the main loop.
    void tick();

    // Drawing. Layers 0 to 3 are the main screen (View.h); layer 4 is the page of any other
    // screen, layer 5 a popup. A layer is drawn in stages. takeRedraw returns true if the layer
    // has to be redrawn since the last call and clears the flag.
    bool takeRedraw(int layer);
    bool layerVisible(int layer) const;
    int stagesOf(int layer) const;
    void draw(int layer, int stage, Gfx& gfx) const;
    void setMeasure(Gfx* g) { page.setMeasure(g); popupPage.setMeasure(g); }
    const View& view() const { return model; }
    void setPalette(const Palette& palette) { pal = palette; dirtyAll(); }
    void setTheme(int id, bool save = true);   // choose a colour theme and keep the choice
    int theme() const { return set.theme; }

    const FourTrackSession& state() const { return session; }
    Screen screen() const { return current; }
    Popup popup() const { return popupKind; }
    const Settings& settings() const { return set; }
    Settings& settingsForTest() { return set; }
    int instSelectedForTest() const { return instSelected; } // which instrument's sequencer is open (design H3's jump target)
    bool instrHeldForTest() const { return instrHeld; }
    int chordEventCount() const { return chordEvCount; }
    uint32_t chordEventFrame(int i) const { return chordEv[i].frame; }
    bool waiting() const { return waitingSound; }
    bool pageOverflowed() const { return page.overflowed() || popupPage.overflowed(); }
    int pageStages() const { return page.stageCount(); }
    void midiNote(int pitch, int velocity, bool on);   // a note from the MIDI input

  private:
    // ---- main screen
    void pressRecord();
    void startRecording(); // after the replace question and the count-in
    void pressStop();
    void pressPlay();
    void togglePlay();
    void selectTrack(int track);
    void moveSelection(int delta);
    void promptMove(int delta);
    void promptConfirm();
    void promptCancel();
    void togglePadMode();
    void muteTrack(int track);
    void undoTake();
    void applySource(Source source);
    bool monitorFor(Source source) const { return source == Source::Line ? set.monitorLine : (source == Source::Pads ? false : set.monitorMic); }
    void startPlayer();
    void syncPlayer();
    void onFirstTakeFinished();
    void serviceFirstTake();
    void serviceArmed();
    void servicePartRecording();
    void finishPart(int track, uint32_t firstSample, bool early);
    void cancelRecording();
    void serviceClick();
    void serviceCountIn();
    bool updateTrackMeters();
    void computeWave(int track);
    void fillView();
    void refresh(bool force);
    void applyAlignment(int track, uint32_t firstSample);
    void pushBank();
    void syncTrackCfg(int track);
    uint32_t windowFrames() const;
    uint32_t preRollFrames() const;
    static const char* sourceName(Source source);

    // ---- other screens
    void open(Screen s);
    void back();
    void keyScreen(int k);
    void jogScreen(int delta);
    void buildPage();
    void drawTempo(class Pen& p);
    void drawEditor(class Pen& p);
    void drawGlitch(class Pen& p);
    void drawMaster(class Pen& p);
    void drawInput(class Pen& p);
    void drawProject(class Pen& p);
    void drawNameEntry(class Pen& p);
    void drawSettings(class Pen& p);
    void drawExport(class Pen& p);
    void drawPads(class Pen& p);
    void drawMemory(class Pen& p);
    void drawMixer(class Pen& p);
    void drawPadSample(class Pen& p);
    // Chords page and chord pads
    void drawChords(class Pen& p);
    void drawPlayView(class Pen& p);
    // Track roles (Roles.h): what you record decides what the pads are
    TrackRole trackRole[4] = {};
    bool roleChosen[4] = {};
    TrackRole lastRole = TrackRole::Chords;
    uint8_t roleSound[kRoleCount] = { 0, 8, 10, 0, 0 }; // the patch of Chords, Bass and Melody and the kit of Drums
    int roleList = 0;                    // the row in focus on the sound list
    int roleOct[kRoleCount] = {};        // Oct - and Oct + for Bass and Melody, in octaves
    uint8_t roleMode = 0;                // Melody: 0 scale, 1 pentatonic, 2 blues
    bool roleGlide = false, roleMono = true, roleHold = false, roleChordLock = false, roleRepeat = false;
    uint8_t roleMods = 0;                // held: bit 0 Accent, 1 Ghost, 2 Short, 3 Soft
    int8_t roleSounding[48] = {};        // the note a role pad is sounding, 0 none
    uint32_t roleOffAt[48] = {};         // Short: when a note ends by itself
    bool roleLatched[48] = {};
    int drumRate = -1, drumRateHeld = -1; // note repeat rate of the drum pads: latched, or held now
    bool drumLatch = false, drumSoft = false;
    uint8_t drumSwing = 50;              // percent, 50 is straight
    int repPad = -1, repStep = 0;        // the pad that is repeating
    uint32_t repNext = 0;
    void applyRole(int track, TrackRole role);
    void roleSoundApply(TrackRole role);
    int roleSoundCount(TrackRole role) const;
    int roleSoundId(TrackRole role, int listIndex) const;
    const char* roleSoundName(TrackRole role, int id) const;
    void roleKey(int k);
    void roleSoundKey(int k);
    void roleSoundJog(int delta);
    void rolePadPress(int p, bool down, int velocity);
    void roleAllOff();
    void serviceRoleRepeat(uint32_t now);
    int roleLight(int p) const;
    // The chord changes recorded with a Chords take (the chord track): Bass and Melody follow them
    static constexpr int kMaxChordEvents = 64;
    // `pad` is the chord pad that was played (Chords::info/label/family all key off it), so the
    // strip can show the same name and family the live engine would have shown at the time.
    struct ChordEv { uint32_t frame; uint8_t count; uint8_t notes[kMaxChordNotes]; uint8_t pad; };
    ChordEv chordEv[kMaxChordEvents] = {};
    int chordEvCount = 0;
    int roleCurrentChord(uint8_t* out) const;
    void chordEventsWrite(const char* name);
    void chordEventsRead(const char* name);
    int chordEvAt(uint32_t frame) const; // the event sounding at `frame`, or -1 if none has been recorded yet
    void drawChordStrip(class Pen& p, int x, int y, int w, int h, uint32_t nowFrame); // the recorded progression, as coloured blocks
    void drawRole(class Pen& p);
    void drawRoleSound(class Pen& p);
    void drawRolePad(class Pen& p, int pad, int px, int py, int pw, int ph);
    TrackRole selectedRole() const { return trackRole[session.selected()]; }
    void drawArmLevel(class Pen& p);
    void armLevelOpen();
    void drawFx(class Pen& p);
    void drawFilter(class Pen& p);
    void fxKey(int k);
    void fxJog(int delta);
    void filterKey(int k);
    void filterJog(int delta);
    void fxPush();                // the delay time from the tempo, and the settings to the audio side
    int fxBlock = 0, fxRow = 0;   // FX1 page: 0 reverb, 1 delay; the row in the block (4 settings, then the 4 sends)
    // New projects start at 80 BPM, 4 bars and a count-in of one bar (the owner's default); Free stays one button away
    void newProjectDefaults();
    uint32_t autoFrames() const;          // length of a first take with the bars set up front, 0 when it is open
    void finishTail(bool all);            // stop recording the tail past the loop end and fold it onto the start
    void serviceTail();
    void scrub(int steps, bool bars);   // move the playhead: a sixteenth a step, or a bar
    void stepBeat(int dir);
    uint32_t scrubPos = 0;              // the playhead while stopped
    // Punch: only part of the loop is re-recorded (set in move mode, B5 and B6), and "Double" repeats the loop
    uint32_t punchIn = 0, punchOut = 0;
    bool punchOn() const { return punchOut > punchIn; }
    bool autoMuteOn[4] = {}, autoMuteWas[4] = {};
    void doubleLoop();
    bool barsMode = false;      // changing how many bars the loop is
    int barsPending = 0;
    void barsKey(int k);
    void setLoopBars(int bars);
    void punchSet(bool in);
    void endAutoMute();
    uint32_t sixteenth() const { return session.bars() > 0 ? session.loopFrames() / ((uint32_t)session.bars() * 16) : 1; }
    void finishLayer(int track, uint32_t firstSample);
    void mixLayer(int track, uint32_t firstSample, uint32_t recorded);
    int layerScratchTrack(int track) const;
    int layerScratch[4] = { -1, -1, -1, -1 }; // the empty track whose memory a layer is recorded into
    uint32_t layerMixed = 0;                  // frames of the take already added to the Part
    void loopCfgSave();
    void loopCfgLoad();
    bool layerPass[4] = {};     // the take being recorded is laid over the Part that was there
    int barsFit(int tempoTenths) const;   // the most bars that fit one Part at this tempo
    int barsStep(int from, int dir) const;

    bool onHome() const { return current == Screen::Main || current == Screen::Play; }
    void chordsKey(int k);
    void chordsJog(int delta);
    void chordPad(int p, bool down, int velocity = 0);
    void chordSteer(int p);     // Shift + a chord pad on Bass or Melody: pick the chord they follow, silently
    void chordsOff();
    void chordsReleaseAll();
    void chordNote(int pad, int index, int note, int velocity, bool on);
    Chords chords;
    bool padsChords = false;      // the pads play chords and scale notes
    int chField = 0;              // chords page: 0 key, 1 scale, 2 style, 3 sound, 4 voicing, 5 octave
    int chSound = 0;              // 0 .. kSynthPresets - 1 the patches, then kSynthPresets: the pad sample
    // Sound page (Instr): a patch, eight tweak knobs on top, and every raw setting on the Advanced page
    // Input latency: how late line and mic recordings arrive, measured with a cable from the output to the line input
    void drawCalibrate(class Pen& p);
    void calibrateOpen();
    void calibrateKey(int k);
    void calibrateStart();
    void calibrateAbort();
    void calibrateRestore();
    void serviceCalibrate();
    bool calibrateAllowed() const;
    void latencySave();
    void latencyLoad();
    void latencyMark() { latencyDirty = true; latencyDirtyAt = hal.millis(); }
    enum class CalState : uint8_t { Ready, Running, Done, Failed };
    CalState calState = CalState::Ready;
    int calWhy = 0;
    uint32_t calStart = 0, calDrawAt = 0;
    int calPercent = 0;
    LatencyResult calResult;
    TrackCfg calSaveCfg;
    bool calSaveBypass = false;
    int32_t latencyFrames = 0;    // line and mic Parts are moved this much earlier
    bool latencyDirty = false;
    uint32_t latencyDirtyAt = 0;
    void drawSound(class Pen& p);
    // The drum sequencer (design round 8, section 7). Everything for it is in SeqPages.cpp.
    struct SeqUi
    {
        int slot = 0;            // the pattern slot being edited (7 is the library's preview slot)
        int lane = 0;            // the focused lane: 0 to 3 are the pinned ones, 4 and up the extra voices
        int step = 0;            // the focused step of the shown part
        int ff = -1;             // the focused field of the fields band, or -1 for the grid
        bool extras = false;     // the strip of extra voices is open
        int exTop = 0;
        int viewPart = 1;        // the part shown when the sequencer is stopped (design: Intro, Main, Var, Fill)
        int latchedBar = -1;     // a bar held on the step pads, or -1 to follow the playhead
        bool held[4] = {};       // Accent, Ghost, Ratchet, Chance held on the pads
        bool soloHeld = false, clearHeld = false;
        uint16_t muteMask = 0;
        uint16_t soloMask = 0;
        int stepCol = 0;         // step detail: the focused column
        int stepLayer = 0;       // step detail: 0 is layer 1, 1 is layer 2
        // the library
        int libFocus = 0, libTop = 0, libGenre = -1, libLevel = -1, libTempo = 0, libFeel = 0;
        bool libHear = true, genrePanel = false, genrePage2 = false;
        int libHeard = -1;       // the beat now playing in the preview slot
        int libBack = 0;         // where the library goes back to: 0 main, 1 info
        int infoBeat = -1;
        int copyBar = -1;        // a bar copied for pasting (-1: none)
        uint8_t order[135] = {};
        int orderCount = 0;
        int rows[135] = {};           // the beats the filters let through, in A to Z order
        int rowCount = 0;
        int lastDrop = 0;
        uint32_t lastDropBar = 0;
        uint32_t lastDropped = 0;
        char hint[140] = {}; // long enough for the Record page's full hint (113 chars); was 100 and cut it mid-word
        // voice, human, MIDI, patterns, chain, print
        int voiceRow = 0, voiceCol = 0;
        bool audition = true;
        int humanRow = 0;
        int slotFocus = 0, cardFocus = -1, cardCount = 0;
        char cards[16][24] = {};
        uint16_t dirty = 0;      // slots with changes not yet saved
        uint8_t chain[16][2] = {};    // slot and part
        int chainLen = 0, chainFocus = 0;
        bool chainRepeat = true;
        int chainPos = 0, chainBarIn = 0;
        uint32_t chainSeen = 0;
        int printTrack = 1, printBars = 0, printMode = 0;
        bool printPending = false, printStarted = false;
        uint8_t midiNote[16] = {};    // the note of each voice, in the design's voice order; 255 none
        bool midiLearn = false, midiRec = false, midiMapEdited = false;
        int midiRow = 0, midiCol = 0, midiQuant = 75, midiKeep = 1, midiLast = -1;
        char search[20] = {};
        uint32_t snapAt = 0;
    } sq;
    Hal::SeqView seqv;
    uint32_t seqPollAt = 0;
    int synthNow = 0;
    void seqOpen();
    void seqPoll();
    void seqKey(int k);
    void seqJog(int delta);
    void seqPad(int pad, bool down, int velocity);
    void seqLights();
    void seqTransport(bool play);
    void seqSyncBar();
    void seqSetHint(const char* s);
    seq::Pattern* seqPat() { return hal.seqPattern(sq.slot); }
    void seqCycleStrength();
    void seqFocusVoice(int voice);
    int seqLaneVoice(int lane) const;
    void seqBuildExtras();
    void seqBuildRows();
    void seqHear(int beat);
    void seqLoadBeat(int beat);
    void seqStepKey(int k);
    void seqStepJog(int delta);
    void seqLibKey(int k);
    void seqLibJog(int delta);
    void seqInfoKey(int k);
    void drawSeq(class Pen& p);
    void drawSeqStep(class Pen& p);
    void drawSeqImpl(class Pen& p, int mode);
    void drawSeqStepPanel(class Pen& p);
    void seqVoiceKey(int k); void seqVoiceJog(int d); void drawSeqVoice(class Pen& p);
    void seqHumanKey(int k); void seqHumanJog(int d); void drawSeqHuman(class Pen& p);
    void seqMidiKey(int k); void seqMidiJog(int d); void drawSeqMidi(class Pen& p);
    void seqPatKey(int k); void seqPatJog(int d); void drawSeqPat(class Pen& p);
    void seqChainKey(int k); void seqChainJog(int d); void drawSeqChain(class Pen& p);
    void seqPrintKey(int k); void seqPrintJog(int d); void drawSeqPrint(class Pen& p);
    void seqMidiNote(int pitch, int velocity, bool on);
    void seqMidiDefault();
    void seqTouch();            // a change was made: keep the undo copy and mark the slot unsaved
    void seqUndo();
    bool seqSaveSlot(int slot, const char* name);
    bool seqLoadFile(int slot, const char* name);
    void seqScanCards();
    void seqChainBar();         // a bar started: queue what the chain plays next
    // ---- Instrument Sequencer (InstrumentPages.cpp): the rebuild's project model and screens.
    // The 8 slots live behind Hal, like the drum sequencer's Pattern already does (hal.seqPattern)
    // - too big for App's own reserved memory on the real firmware, and read in the real-time
    // render path once a machine plays.
    const seq::Instrument& instrumentAt(int slot) const;
    seq::Instrument* instrumentSlot(int slot) { return hal.instrument(slot); } // nullptr if Hal has no storage for it
    int instSelected = 0; // which slot Home opened into the picker or a sequencer for
    int pickFocus = 0;    // which of the 4 machine cards is focused on the picker (design I1)
    int seqVoiceSel = seq::Kick; // Drum kit sequencer: the voice in view (design S1)
    int chordFocus = 0;      // Chord synth sequencer: which of the instrument's chords a pad places (0 to 6)
    int monoDegreeFocus = 0; // Mono synth sequencer: which scale degree a pad places (0 to 7, 7 is the root an octave up)
    int monoOctFocus = 0;    // Mono synth sequencer: the octave shift a pad places along with the degree (-2 to 2)
    int samplerSliceFocus = 0; // Sampler sequencer: which slice (0 to sliceCount - 1) a pad places
    // Chord synth and Mono synth's Key page (design A9's "the machine's own page"): Key and Scale -
    // every chord (Chord synth) or note (Mono synth) is drawn from these; Mono synth adds Follows,
    // which borrows another instrument's Key outright (monoNoteFor) but leaves Scale alone, since
    // the two are independent (design: "Chord tones still come first on the jog" of a borrowed key,
    // in whatever scale this instrument is itself set to). Reached the same way as Drum kit's Sound
    // page - Left/Right, seqPage 1 - except Mono synth's own Left/Right was already spent on octave
    // shift, moved to Shift + Left/Right here so every machine's plain Left/Right means the same
    // thing (a real, deliberate change from how it shipped a moment ago, while nothing yet depends
    // on the old binding).
    int keyFocus = 0;
    int nextFollowTarget(int slot, int current, int dir) const; // the next Chord synth slot to follow, or -1 (off)
    // Holding a step (design A2): the keys and jog switch to that one step's own values instead of
    // choosing what a pad places. Scoped to the Step fields that already exist for every machine
    // (SeqTypes.h) - velocity, length, micro timing, condition and ratchet (retrig) - the Trig page.
    // Drum kit also has a real Sound page (design A5): Tune, Decay, Tone, Level and Pan, the same
    // five fields SeqTypes.h's Lock already carries and the old Drums role's sequencer (Sequencer.cpp)
    // already applies during playback - reused here rather than reinvented. Held, they lock to that
    // one step; not held, they edit the current voice's own VoiceCfg. Left/Right switch between the
    // two pages (Up/Down is already spent on Drum kit's own voice selection, unlike the design's
    // generic Up/Down - a known, deliberate deviation until the right-hand pads take over voice
    // selection, matching the design, in a later pass). Voicing/Filter/Amp/FX/Mod, and a Sound page
    // for Chord/Mono/Sampler, are a later increment - those machines have no VoiceCfg-like
    // per-instrument setting yet, so there is nothing real yet to build a page on.
    int seqPage = 0;        // 0 Trig, 1 the machine's second page: Sound (Drum kit) or Key (Chord/Mono synth)
    // Design H3: holding Instr anywhere inside the Instrument Sequencer turns B1-B8 into direct
    // jumps to that instrument's own screen (Instr + Shift + key mutes it instead). Armed only
    // while inInstrumentWorld() is already true, so a plain Instr press elsewhere keeps its old
    // four-track meaning (the Sound role) - this never changes what Instr does outside that world.
    bool instrHeld = false;
    int heldStep = -1;     // the step currently held on an instrument's own sequencer, or -1
    int heldTileFocus = 0; // which of the current page's 5 tiles the jog edits while a step is held, or a range is selected
    int soundFocus = 0;    // which of the Sound page's 5 tiles the jog edits when no step is held
    seq::Step* heldStepPtr(seq::Instrument* ins, int voice) const; // the right Step for the held step, by machine
    seq::Step* stepPtrAt(seq::Instrument* ins, int voice, int step) const; // the same, for any step index - heldStepPtr is this at heldStep
    seq::Lock* drumLockFor(seq::Instrument* ins, int voice) const; // the held step's lock, allocating one if it has none yet
    seq::Lock* drumLockForStep(seq::Instrument* ins, int voice, int step) const; // same, for an arbitrary step (range editing)
    seq::FilterLock* monoFilterLockFor(seq::Instrument* ins) const; // same idea, for Mono synth's Filter page (design A4)
    seq::FilterLock* monoFilterLockForStep(seq::Instrument* ins, int step) const;
    // A range of steps selected on the Trig page (design A8): Shift + a step starts it, Shift +
    // another extends it, Shift + the only selected step lets go. B1 to B5 focus one of the same
    // five Trig tiles the single-step editor uses (heldTileFocus, shared); the jog reads the
    // range's lowest step as the value to nudge, then writes the result to every step in the range -
    // converging them, rather than nudging each one independently, since "varies" is otherwise
    // permanent. Scoped to Trig's five plain fields, the same across every machine; a range of
    // locks (Drum kit's Sound page) is a later increment - Shift + a key clearing just the range's
    // locks (A8's own "Shift + key") needs it and isn't built either.
    int rangeStart = -1, rangeEnd = -1; // step indices, inclusive; -1 -1 when nothing is selected
    void rangeApply(int field, int dir);
    // A quick press toggles a step; a genuine hold (pendingHoldPad still down past the threshold,
    // caught by instrumentSeqHoldTick from tick()) instead opens it for editing without toggling -
    // only one pad's hold is tracked at a time, a reasonable simplification for a single-hand gesture.
    int pendingHoldPad = -1;
    uint32_t pendingHoldAt = 0;
    // Leaving a held step doesn't act on the releasing "up" event directly - real pad hardware was
    // found (on actual Trackers, not the emulator, which only ever sees one clean up per press) to
    // sometimes report a burst of brief up/down pulses around the moment a hold is promoted, which
    // used to end the hold instantly even while a finger was still down the whole time. Instead, an
    // "up" on the held step starts a short settle window (instrumentSeqHoldTick, alongside the
    // press -> hold promotion it already does); any further down on that same step before the
    // window closes cancels it (it was noise), and only a release the hardware stays quiet about for
    // the whole window actually ends the hold.
    int pendingExitStep = -1;
    uint32_t pendingExitAt = 0;
    void instrumentSeqHoldTick();
    // All 8 instruments play together, each on its own clock, driven by the main loop (tick()) -
    // not the audio-interrupt engine the old Drums role uses. That's a real step down in timing
    // precision for Drum kit specifically (a few ms of main-loop jitter instead of sample-accurate),
    // but it is the only practical way to run every machine type at once: the audio-interrupt path
    // is one shared Engine/DrumKit, built for a single drum part, not eight independent machines of
    // mixed kinds. One instrument alone still sounds right; this is the honest cost of "all eight
    // play together" over "the one you're looking at plays perfectly."
    struct InstPlayState
    {
        uint32_t stepMs = 0, lastStepAt = 0;
        int lastStep = -1;
        bool noteOn = false; // Chord/Mono only: something from the last step still needs releasing
        int8_t muteQueuedTo = -1; // design H2: -1 nothing queued, 0 unmute, 1 mute - applied at the next bar
    };
    bool instAllPlaying = false; // the shared Play/Stop transport: every instrument runs together
    InstPlayState instPlay[seq::kInstruments];
    void instrumentHomeKey(int k);
    void instrumentHomeJog(int delta); // plain: the project's tempo; Shift held: its swing (design H1/H2)
    void instrumentPickKey(int k);
    void instrumentSeqKey(int k);
    void instrumentSeqJog(int delta); // adjusts the held step's focused Trig tile
    void instrumentSeqPad(int pad, bool down, int velocity);
    void instrumentPlayAll();
    void instrumentStopAll();
    void instrumentTickAll();            // called from tick(): advances every playing instrument
    void instrumentAdvanceOne(int slot); // one instrument's own step boundary: release, then trigger
    void instrumentReleaseOne(int slot); // release whatever `slot` currently has sounding (Chord/Mono)
    void instrumentStartClock(int slot); // (re)starts one slot's own instPlay[] clock from its pattern's bpm
    // Follow (set from Mono synth's own Key page) transposes by the followed Chord instrument's key
    // instead of this one's own.
    int monoNoteFor(const seq::Instrument& ins, int degree, int octaveShift) const;
    void instrumentLights(); // the physical pads' own backlight (design O1-O3) - called from serviceLights()
    int monoNote(const seq::Instrument& ins) const { return monoNoteFor(ins, 0, 0); } // the plain root, for display defaults
    static const char* seqVoiceName(int voice);
    void drawInstrumentHome(class Pen& p) const;
    void drawInstrumentPick(class Pen& p) const;
    void drawInstrumentSeq(class Pen& p) const;
    // ---- Beat library (InstrumentPages.cpp, design I2/I3): Drum kit's "Next" on the machine
    // picker lands here instead of straight on the sequencer, so a fresh drum instrument can start
    // from a real groove. Scoped down hard from the full design: one genre (Breakbeat) with one
    // real, fully-specified beat (Amen, Brother) rather than fabricated pattern data attributed to
    // songs this codebase has no authoritative source for; the others are shown, named, but marked
    // as not added yet rather than invented. No "Load new" (always loads into the instrument just
    // picked), no Genre/Tempo/Feel filters, no waveform/lane preview (text only - a 4-lane, 32-step
    // grid here would be the same per-cell byte trap the round-8 brief warned about for Drums,
    // worse since the Home screen already avoids it with a single fill bar per instrument).
    bool libHearing = false;       // Hear toggled on: a real preview plays via the synth, not a placeholder
    uint32_t libPreviewAt = 0;
    int libPreviewStep = -1;
    void instrumentLibraryKey(int k);
    void instrumentLibraryTick(); // called from tick(): advances the Hear preview
    void drawInstrumentLibrary(class Pen& p) const;
    void libraryLoad(int slot);  // writes the one built-in beat's steps into that instrument's Drum data
    // ---- Pattern bank (InstrumentPages.cpp, design N1/N2): a bank of saved step-data snapshots,
    // switching all 8 instruments' steps together. An instrument's own identity (machine, name,
    // colour, key, chords, kit, sample) is not part of a pattern - only step data is. Scoped down
    // from the full N1-N4 design for this first pass: switching is immediate (no cue-at-the-bar),
    // live arranging (N4) doesn't exist, and naming a slot isn't wired up. Copy/paste (N3) is real,
    // including its "the one place the screen asks twice" overwrite confirmation - just without
    // the design's Shift + Delete undo afterwards, which would need its own ~18 KB scratch slot of
    // Hal-backed storage for one pattern's worth of undo history; not worth it for a first pass.
    int currentPatternSlot = 0;
    int patternCopySource = -1;  // a slot copied, waiting for a destination pad
    int patternPasteConfirm = -1; // a destination that already has steps - needs a second press to overwrite it
    void patternSaveCurrent(int slot); // copies every instrument's live step data into that slot
    void patternLoad(int slot);        // copies that slot's step data into every instrument - blank if it was never saved
    void patternSwitch(int slot);      // saves the slot being left, then loads the one chosen
    void patternPaste(int src, int dst); // overwrites dst's saved data with src's, live-reloading dst if it's the current slot
    void patternBankKey(int k);
    void patternBankPad(int pad, bool down);
    void drawPatternBank(class Pen& p) const;
    // Holding a slot (design N2) opens its settings: B1 Name, B3 Lengths, B5 Scale, B6 Transpose,
    // B7 In song (read-only - which Song rows use this slot, from Song's own row data) are real.
    // Fill pattern, N2's one remaining setting, is a different idea from Song's own row-level
    // fill-on-last-bar (G2) - it needs a live fill-trigger mechanism this pattern bank doesn't have
    // at all, and still isn't built. Same hold/tap mechanism as instrumentSeqPad/
    // instrumentSeqHoldTick, kept separate since this is a different screen with its own slots,
    // not steps.
    int patternHeldSlot = -1;
    int pendingHoldPatternPad = -1;
    uint32_t pendingHoldPatternAt = 0;
    // Same real-hardware-noise defence as instrumentSeqPad's pendingExitStep (see its comment in
    // App.h) - a release of the held slot doesn't end it until the pad's stayed quiet a moment.
    int pendingExitSlot = -1;
    uint32_t pendingExitSlotAt = 0;
    int patternLengthsInst = 0; // which of the 8 instruments Up/Down has focused in the Lengths editor
    int patternHeldFocus = 0; // which of the held slot's own tiles the jog edits: 0 Lengths (B3), 1 Scale (B5), 2 Transpose (B6), 3 In song (B7), 4 Fill (B4)
    void patternBankHoldTick();
    void patternLengthsJog(int dir); // toggles the focused instrument's bars between 1 and 2
    void patternScaleJog(int dir); // cycles the held slot's own step size: design N2's "Scale"
    void patternTransposeJog(int dir); // design N2's "Transpose" (B6): the held slot's own semitone shift
    void patternFillJog(int dir); // design N2's "Fill" (B4): the held slot's own default fillPattern
    // Design N4's "Arranging live - Rec in Pattern view": Rec, pressed on this screen (not
    // holding a slot), starts recording every pattern you cue as a growing set of Song rows -
    // each tap becomes the next row, its own Repeats counted from how many full loops you stayed
    // on it before cueing the next one. Writes directly into songRows/songRowCount (below) -
    // this is a second way to build that same data, not a separate store of its own.
    bool patRecActive = false;
    int patRecGoverningSlot = -1; // recomputed each time a new row starts - see currentGoverningSlot()
    void patRecToggle(); // the Rec key, on this screen, not holding a slot
    void patRecCloseRow(); // floors the row being built at Repeats 1 if no full loop of it ever completed
    void patRecAppendRow(int pattern); // closes out the row being built and starts a new one for `pattern`
    int currentGoverningSlot() const; // pure: the longest-configured instrument among all 8 right now - songResyncClocks' own search, without its clock-restart side effect, since this is read outside any Song-driven playback
    // ---- Song (InstrumentPages.cpp, design G1/G2): the Pattern bank is one undifferentiated pool
    // of 32 slots; Song is the separate section where you pick slots from that pool one at a time
    // (Insert) and arrange them in order (a real row list: pattern, repeats, a quick Label, and
    // per-row Mutes). Pressing Play here actually plays that arranged order, not just the pool -
    // it walks row to row on its own, holding each one for its own Repeats count before moving on,
    // and loops back to the first row at the end rather than stopping. Reached with File from
    // anywhere in the Instrument Sequencer (the physical Song key is already spent one level up,
    // same situation as Instr - see the note where File is bound in App::key()).
    // "How long is a row" (the thing that was blocking auto-advance, since a row's instruments can
    // already have different lengths from each other via N2's polymeter): a row lasts as long as
    // its own longest-configured instrument's pattern, repeated Repeats times - every shorter
    // instrument in the row just keeps looping at its own length underneath that, same as it
    // already does outside Song. See songGoverningSlot/songCueRow/songAdvanceRow below.
    seq::SongRow songRows[seq::kMaxSongRows];
    uint8_t songRowCount = 0;
    int songCursor = 0; // which row Up/Down/Insert/Delete and a pattern-pad tap act on
    // Design G4: past 32 rows, the 32 pads become a window onto a longer song - songWindowStart is
    // the first row currently showing (always 0 or 32, a block the size of the pad grid itself,
    // not the design's own finer 8-row scroll, since that assumes a free "jog with nothing held"
    // gesture this B-key architecture doesn't have). songFollowRow keeps whichever row actually
    // matters (the cursor; the active row too, while playing) inside the visible block, called
    // from every place that moves either one, so the window always follows without a separate
    // manual scroll/follow gesture to operate.
    int songWindowStart = 0;
    void songFollowRow(int row);
    int songFocus = 0; // which of the cursor row's own fields the jog edits: 0 Pattern (B3), 1 Repeats (B4), 2 Label (B5), 3 Mutes (B6), 4 Transpose (B7), 5 Fill (B8)
    // Which row is actually "live" right now - instrumentAdvanceOne reads this row's own Mutes.
    // Set when a row's pattern is genuinely cued (songPad's tap, Play cueing row 0, or auto-advance
    // moving on); cleared to -1 by an ordinary Pattern-bank switch (patternBankPad), since picking
    // a pattern directly there means you're no longer following the song's row structure.
    int songActiveRow = -1;
    // Auto-advance: true only while Play was pressed from inside Song (or a row was tapped while
    // already playing) - Home's own Play never sets this, so playing a single instrument/pattern
    // directly never tries to walk a song. instrumentStopAll() clears it on every Stop, from any
    // screen, so a later unrelated Play never inherits a stale "was following the song" state.
    bool songPlaying = false;
    int songRepeatsLeft = 0; // how many more loops of the active row's own governing instrument remain before advancing
    int songGoverningSlot = -1; // which configured instrument's wrap-to-0 counts as "the row completed one loop" - the longest one, so every shorter instrument gets to finish its own bar first
    void songCueRow(int row); // loads a row's pattern, resets its repeat count and governing instrument - shared by Play, a row tap, and auto-advance itself
    void songAdvanceRow(); // called from instrumentAdvanceOne when the governing instrument wraps and repeats run out: moves to the next row, looping back to the first at the end
    void songResyncClocks(); // shared by songCueRow/songEnterFinalRepeat: restart every instrument's clock and re-pick the governing one after switching which pattern slot is actually playing
    bool songEnterFinalRepeat(); // design G2's fill-on-last-bar: swaps in the active row's Fill pattern (if it has one) for its last repeat; returns whether it actually did, so callers know whether this slot's clock was just reset out from under them
    int songNextRow(int from) const; // pure: which row comes after `from`, honouring the loop range (G3) - shared by songAdvanceRow and the tempo ramp's own peek at the upcoming row's bpm
    // Design G2's "tempo with a ramp to the next row": only the governing instrument's own tempo
    // ramps (not every instrument independently - a defensible, bounded scope given the real risk
    // in getting several instruments' clocks drifting against each other mid-ramp), linearly, over
    // the row's last repeat, landing exactly on the next row's own bpm as it ends. Set up once, in
    // songEnterFinalRepeat, when the active row's own rampTempo is on; read every tick in
    // instrumentTickAll (only for i == songGoverningSlot) to override that one instrument's stepMs
    // for the wait computation; songRampStepsDone advances in instrumentAdvanceOne, in the same
    // place the governing instrument's own step-completion is already tracked.
    bool songRamping = false;
    int songRampFromBpm = 120, songRampToBpm = 120, songRampStepsTotal = 0, songRampStepsDone = 0;
    // Design G3's range select/loop: the same gesture the Trig page's own range select uses
    // (Shift + a row starts it, Shift + another extends it, Shift + the only selected row again
    // lets go - songPad). When set, songAdvanceRow wraps within [songLoopStart, songLoopEnd]
    // instead of the whole song, and Play starts at songLoopStart instead of row 0 - the point of
    // looping a range is to iterate it, so there's no reason to walk through the rows before it
    // first. -1, -1 (the default) means no range: the whole song plays and loops, same as before
    // this existed.
    int songLoopStart = -1, songLoopEnd = -1;
    void songKey(int k);
    void songPad(int pad, bool down);
    void songJog(int delta); // edits the cursor row's focused field: Pattern, Repeats or Label (Mutes is Shift + B1 to B8, not the jog)
    void drawSong(class Pen& p) const;
    // ---- Export (InstrumentPages.cpp, design X1-X3): renders Song or the current Pattern to a
    // real WAV file on the SD card, captured live through Hal's existing mixRecStart/mixRecRead
    // while the Instrument Sequencer actually plays it - there's no offline/faster-than-real-time
    // render path, so this takes exactly as long as the thing being exported does. The mix is
    // real; design X1's own per-instrument stems are a known gap this pass (see the comment on
    // Screen::InstrumentExport for why).
    enum class ExportWhat : uint8_t { Pattern, Song, Range }; // design X1's "the song, a selected range of rows, or one pattern" - Range reuses Song's own loop range (songLoopStart/songLoopEnd, design G3), not a separate selection of its own
    ExportWhat exportWhat = ExportWhat::Pattern; // B1 on X1
    bool exportTails = false; // B5 on X1: a few extra seconds of capture past the natural end, to let reverb/delay ring out
    enum class ExportState : uint8_t { Idle, Rendering, Done };
    ExportState exportState = ExportState::Idle;
    uint32_t exportElapsedMs = 0, exportTotalMs = 0; // X2's progress bar
    uint32_t exportLastTickMs = 0; // for the tail countdown's own delta-time
    int exportTailMsLeft = 0;
    bool exportTailsPending = false;
    char exportPath[48] = {};
    uint32_t exportFrames = 0; // frames actually written so far - the WAV header's own byte counts were computed from exportTotalMs up front, this is just for X3's file-size display
    bool exportHearing = false; // B1 on X3: previewing the rendered file back
    // The natural-end detector: Pattern watches its own governing instrument's step wrap once;
    // Song watches songActiveRow reaching the last row, then wrapping back to row 0 - both read
    // fresh each tick rather than hooking instrumentAdvanceOne, since this doesn't need to affect
    // playback itself, only observe it.
    int exportGoverningSlot = -1;
    int exportLastSeenStep = -1;
    bool exportSawLastRow = false;
    uint32_t patternDurationMs(int slot) const; // one loop of that bank slot's own longest-configured instrument, at its own tempo/scale - peeks the bank for any slot but the current one, which reads live data instead (the bank's own copy of it is only as fresh as the last save)
    void instrumentExportKey(int k);
    void drawInstrumentExport(class Pen& p) const;
    void drawInstrHeldOverlay(class Pen& p) const; // design H3: the B1-B8-as-instruments strip while Instr is held
    void exportStart(); // B8 on X1
    void exportCancel(); // B8 on X2: stop and delete the half-written file
    void exportFinish(); // called by exportTick once the natural end (plus any tail) is reached
    void exportTick(); // called every App::tick() while Rendering
    // ---- Perform (InstrumentPages.cpp): a Glitch-style live performance layer. Holding B1-B4
    // toggles Hal::performFx()'s own held[] flags directly (same lock-free arrangement the old
    // Glitch screen's own hal.bank().cfg[t].held[] already uses, see PerformFx.h) - this only
    // tracks which key the jog currently shapes, nothing about the effect's own live state.
    int performFocus = 0; // which effect (PerformFxState::Effect) B1-B4 last focused, for the jog
    void instrumentPerformKey(int k);
    void instrumentPerformJog(int delta);
    void drawInstrumentPerform(class Pen& p) const;
    // ---- Mixer (InstrumentPages.cpp, design M1): level, pan, the reverb/delay sends, mute and
    // solo are all real - level scales the velocity of every note or hit as it triggers
    // (instrumentAdvanceOne), pan splits a melodic voice's output across left/right at the synth
    // itself (Synth::render, design M1's first real DSP routing beyond Mono's own Filter page) or,
    // for Drum kit, stacks on top of each voice's own Sound-page pan; the sends feed a second,
    // independent SendFx unit (FourTrackHal::connectRecorder's own comment explains why it isn't
    // the old Four-Track role's) the same way, mute silences an instrument outright and cuts
    // anything already sounding immediately, solo silences everyone else the same way (Copy + a
    // key - see seq::Instrument::solo for why).
    int mixFocus = 0; // which instrument's key is lit / which the jog changes
    int mixField = 0; // 0: Level, 1: Pan, 2: Reverb send, 3: Delay send - Left/Right cycle which one the jog edits, same shape as every other screen's page-switch
    void instrumentToggleMute(int slot); // Shift + a key, on Home and the Mixer
    void instrumentToggleSolo(int slot); // Copy, then a key, on Home and the Mixer (see its own comment for why Copy)
    bool soloArmed = false; // Copy was just pressed - the next key toggles that instrument's solo
    void instrumentMixKey(int k);
    void instrumentMixJog(int delta);
    void drawInstrumentMix(class Pen& p) const;
    bool inInstrumentWorld() const { return current == Screen::InstrumentHome || current == Screen::InstrumentPick || current == Screen::BeatLibrary || current == Screen::InstrumentSeq || current == Screen::PatternBank || current == Screen::InstrumentMix || current == Screen::Song || current == Screen::InstrumentExport || current == Screen::InstrumentPerform; }
    // ---- Recording: the ready screen, what is heard while recording, the loop region (RecPages.cpp)
    struct RecUi
    {
        uint8_t phase = 0;      // 0 ready, 1 recording, 2 take kept
        uint8_t hear = 0;       // bits 0 to 3: a track is heard; bit 4 the sequencer
        uint8_t track = 0;      // the track this is for
        bool hearFocus = false;
        int8_t hearIdx = 0;
    };
    RecUi rd;
    bool regionWasIdle = true;
    bool readyGo = false;       // Rec was pressed on the ready screen: do not open it again
    uint8_t hearMuted = 0;      // tracks muted for the take only
    bool hearSeqWait = false, hearSeqOn = false;
    uint32_t loopA = 0, loopB = 0; // the loop region in frames; equal: the whole loop
    int8_t loopHandle = 0;
    int harmRow = 0;
    void harmonyKey(int k);
    void harmonyJog(int delta);
    void drawHarmony(class Pen& p);
    void trackLabel(int t, char* out, int size) const; // the role's name once chosen, else Track N
    void readyReset(int t, bool withSeq);
    void readyOpen();
    bool readyHearAvailable(int idx) const;
    void readyToggleHear(int idx);
    void readyApplyHear();
    void readyEndHear();
    void readyPoll();
    void readyKey(int k);
    void readyJog(int delta);
    void readyCyclePunch();
    void pressRecordFromReady();
    void seqHearPoll();
    void drawReady(class Pen& p);
    void applyRegion();
    void loopEditOpen();
    void loopMove(int handle, int dir);
    void loopEditKey(int k);
    void loopEditJog(int delta);
    void drawLoopEdit(class Pen& p);
    bool seqTransportKey(int k); // Stop, Play and Rec on any sequencer page
    bool seqPatternUsed();      // is there a beat to record
    void seqPrintGo();          // start printing the drums to a track
    void seqPrintPoll();
    int seqNameFor = 0;         // 1: the name entry is a library search, 2: it is the pattern's save name
    void drawSeqLib(class Pen& p);
    void drawSeqInfo(class Pen& p);
    void drawSoundAdv(class Pen& p);
    void soundArtSync();          // uploads the Sound screen's pictures to the display chip when they are out of date
    bool artStatic = false;       // dial ring and patch shapes are in the chip
    uint32_t artSig = 0;          // which patch the note picture shows
    void soundKey(int k);
    void soundJog(int delta);
    void soundAdvKey(int k);
    void soundAdvJog(int delta);
    void soundApply();
    void synthLevelStep(int d);   // the synth level from Left and Right on the home screen, and the Chords page
    int synthDb10 = 0;            // sends the patch with the knobs applied to the synth
    void soundPick(int preset);
    void soundHear(bool on);
    bool soundEdited() const;     // the raw settings differ from the patch
    void soundMark();             // something changed that is worth saving
    // Chord sets: 8 slots on the card
    void drawSets(class Pen& p);
    void drawChordPad(class Pen& p, int pad, int px, int py, int pw, int ph);
    void setsKey(int k);
    void setsJog(int delta);
    void setsFileRead();
    void setsFileWrite();
    void setsSummary(const uint8_t* blob, char* out, int size) const;
    int setSel = 0;
    int setLoaded = -1;
    bool setUsed[8] = {};
    char setNames[8][14] = {};
    uint8_t setData[8][138] = {};
    char lastChordName[16] = {};
    int lastFamily = -1;
    int packSet(uint8_t* b) const;
    void unpackSet(const uint8_t* b);
    void setsOpen();
    void projectChordsWrite(const char* name);
    void projectChordsRead(const char* name);
    void soundSave();
    void soundLoad();
    int sndPreset = 0;
    SynthPatch sndBase;
    SynthMacros sndMacros;
    int sndField = 0;             // 0 the patch list, 1 to 8 the knobs
    int advField = 0;             // the raw setting in focus
    int hearPad = -1;
    bool soundDirty = false;
    uint32_t soundDirtyAt = 0;
    void serviceLights();
    int beatIndex();
    uint8_t lightSent[48];        // what each pad's light was last set to (255: not yet)
    uint32_t lightTimer = 0;
    uint32_t hitAt[48] = {};      // when each chord pad was let go, for the fade
    uint32_t beatAt = 0;          // when the last beat started, for the pulse
    int lightBeat = -1;
    bool lightsOn = false;
    // Playing the chords: block, strum and arpeggio, with humanise (see Chords.h)
    void serviceChordNotes();
    void startNote(int p, int index, int note, int velocity, uint32_t delayMs);
    void startArp(int p, const uint8_t* chord, int count, int velocity);
    void stopArp();
    void stepArp(uint32_t now);
    double currentBpm();
    int humanVelocity(int base);
    int rnd(int n);
    struct Pending { uint32_t at; uint8_t pad, index, note, velocity; };
    Pending pend[64];
    int pendCount = 0;
    uint8_t soundMask[48] = {};   // bit i: note i of the pad's chord is sounding
    uint32_t rng = 2463534242u;
    int arpPad = -1;              // the pad whose chord is arpeggiating, -1: none
    uint8_t arpSeq[24] = {};
    int arpLen = 0, arpStep = 0, arpVoice = 0, arpNote = -1, arpVel = 100;
    double arpDue = 0, arpPeriod = 0;
    uint32_t arpOffAt = 0;
    void releasePad(int p);
    void releaseLatched();
    bool chHold = false;          // the Hold pad: chords keep sounding until the next one
    uint8_t latchedMods = 0; // which Mod pads are on; a tap toggles one, the same as Style, Oct - / +, and Hold
    void updateMods();
    void refreshHeldChord(); // a performance pad changed while a chord is still sounding: carry it into that chord, live
    bool latched[48] = {};
    uint8_t heldCount[48] = {};
    int8_t tapeSpeed = 0;         // varispeed in percent, -20 to +20 (Config > Four-Track)
    uint8_t liveWave[120] = {};   // the level heard so far in this take, by place in the loop (Play view)
    uint64_t usedPads[4] = {};   // per track: the pads played while that track was recording (shown as dots)
    void markUsed(int pad)
    {
        const FourTrackSession::Mode m = session.mode();
        if (m == FourTrackSession::Mode::RecordingFirst || m == FourTrackSession::Mode::RecordingPart) usedPads[session.selected() & 3] |= 1ull << pad;
    }
    uint8_t heldNote[48][kMaxChordNotes] = {};
    int psField = 0;              // pad sample page: 0 volume, 1 tune, 2 pan, 3 start, 4 end, 5 loop
    bool psAuditioning = false;
    void psChange(int delta);
    // C2 Load samples: the SD card's folders and WAV files, a preview, a destination slot
    static constexpr int kLdMax = 48;
    static constexpr int kLdRows = 9;
    void drawLoad(class Pen& p);
    void loadOpen();
    void loadList();
    void loadSelect(int i);
    void loadKey(int k);
    void loadJog(int delta);
    void loadMeta(int i);
    void loadPath(int i, char* out, int size) const;
    void loadDo(bool advance);
    void loadStopPreview();
    BrowseEntry ldEntry[kLdMax];
    uint32_t ldMs[kLdMax] = {};
    uint8_t ldChannels[kLdMax] = {};
    bool ldHasMeta[kLdMax] = {};
    int ldCount = 0, ldSel = 0, ldTop = 0, ldSlot = 0;
    char ldDir[96] = "/Samples";
    bool ldPreviewing = false, ldCard = true;
    uint8_t ldWave[58] = {};
    bool ldWaveOk = false;
    uint32_t ldPreviewAt = 0;
    bool ldConfirmed = false;
    int ldAdvance = 0;
    // C4 Resample: the finished mix, rendered like an export, into a pad slot
    enum class Rs : uint8_t { Ready, Recording, Saved, Full };
    void drawResample(class Pen& p);
    void resampleOpen();
    void resampleKey(int k);
    void resampleJog(int delta);
    void resampleStart();
    void resampleFinish();
    void resamplePickName();
    void resampleStopPreview();
    uint32_t rsFreeBytes() const;
    Rs rsState = Rs::Ready;
    int rsLoops = 1, rsSlot = 0;
    bool rsJogSlot = false, rsNameAuto = true, nameForResample = false, rsPreviewing = false;
    int nameForSet = -1; // >= 0: the name entry screen is renaming that chord set slot
    bool nameForPattern = false; // the name entry screen is renaming the Pattern bank's held slot (design N2)
    bool nameForSongLabel = false; // the name entry screen is setting the cursor song row's own Custom label (design G2)
    char rsName[17] = "Resample 01";
    char rsPath[64] = {};
    int rsLevelL = -60, rsLevelR = -60;
    uint32_t rsBytesSaved = 0;
    // C5 Device settings: groups on the left, the rows of the chosen group on the right
    void drawDevice(class Pen& p);
    void drawFirmwareUpdate(class Pen& p);
    void deviceOpen();
    void deviceKey(int k);
    void deviceJog(int delta);
    int deviceRowCount(int group) const;
    void deviceRow(int group, int row, char* name, char* value, char* help, int size);
    void deviceChange(int group, int row, int delta);
    void firmwareGo();
    void serviceFirmware();
    int synthOver = 0;
    int synthPeak = 0;            // the synth load shown in About
    int dvGroup = 0, dvRow = 0;
    bool dvRows = true;           // focus is on the rows (false: on the list of groups)
    char fwNames[8][48] = {};
    int fwCount = 0, fwSel = 0;
    bool fwUpdating = false, fwInstalled = false, fwSavedFirst = false;
    uint32_t fwStartMs = 0;
    int mxView = 0;               // mixer: 0 level, pan and the sends; 1 level, tone and the two shelves
    int mxTrack = 0, mxField = 0; // mixer: the column and the control in focus (0 level, 1 pan, 2 tone)
    void drawPopup(class Pen& p);
    void showPopup(Popup kind, int arg = 0);
    void popupKey(int k);
    void dirtyAll();

    // Moving a Part on the main screen (Shift + Insert) and the beat grid
    uint32_t gridFrames() const;
    static const char* gridName(int idx);
    int32_t noteFrame(int track);             // where the first note sits in the Part, -1 if none
    void shiftTrack(int track, int32_t delta, bool all);
    void moveStep(int track, int dir, bool fine);
    void moveTo(int track, bool toStart);
    void moveKey(int k);
    void enterMove();
    void actionKey(int k);
    bool moveMode = false, moveAll = false;
    bool actionMenu = false; // Insert on a selected track: Move, Edit, Glitch, Mute, Source, Undo
    int32_t moveEntry[FourTrackSession::kTracks]{};
    int32_t noteAt[FourTrackSession::kTracks] = { -2, -2, -2, -2 }; // -2: not worked out yet

    // Part Editor
    int editZoom = 0; // 0 whole loop, 1 a quarter, 2 a sixteenth, 3 a sixty-fourth
    void editTrim();
    uint32_t zoomStart() const;
    uint32_t zoomSpan() const;
    struct EditParams
    {
        uint32_t trimStart, trimEnd, fadeIn, fadeOut;
        float gain;
        int32_t userOffset;
    };
    void editEnter();
    void editApply(const EditParams& e);
    void editPush();
    EditParams editNow() const;
    void editField(int delta);
    int editTrack = 0, editFieldIdx = 0, editHist = 0, editHistLen = 0;
    EditParams editStack[16];
    EditParams editEntry{};
    bool auditioning = false;
    uint8_t editWave[760];
    uint8_t padWave[760];
    int padWaveFor = -1;          // the pad slot whose picture is in the page bitmap, -1 none
    void uploadPageMask(const uint8_t* peaks, int maxHalf);
    bool editWaveDirty = true;
    void computeEditWave();

    // Glitch
    void glitchKey(int k);
    int gTrack = 0, gSlot = 0;
    bool shiftChoosesEffect = false;

    // Master
    void masterKey(int k);
    void masterJog(int delta);
    int mRow = 0, mSub = 0;

    // Settings
    int sRow = 0;
    void settingsJog(int delta);

    // Project
    void projectKey(int k);
    void refreshProjectList();
    void newProject(bool everything = false);
    void startSave();
    void startLoad(const char* name);
    void startExport();
    void serviceJob();
    uint32_t partOffset(int track) const;
    void nameKey(int k);
    void nameJog(int delta);
    void nameEntryPad(int pad); // the on-screen 48-pad keyboard on the name entry screen
    bool loadHeader(const char* path);
    char list[16][24] = {};
    int listCount = 0, listSel = 0;
    uint8_t listBars[16] = {};
    uint16_t listTempo[16] = {};
    int inputPeakDb = -48;
    uint16_t tempoEntry = 0;
    uint8_t countEntry = 3;
    bool waitEntry = false;
    int8_t waitDbEntry = -36;
    char projectName[20] = "Untitled";
    bool unsaved = false;
    char nameEdit[17] = {};
    int nameCursor = 0, nameChar = 0;
    bool nameForSaveAs = false;
    int pendingAction = 0; // what to do after the "Save your changes?" question
    char pendingName[24] = {};

    // jobs: saving and loading a project, writing a WAV
    enum class Job : uint8_t { None, Save, Load, Export, Done, Resample, Backup, MixRec, MixFinish };
    // Record mix: the live output goes to the card as it plays (a raw file first, then wrapped as a stereo WAV)
    uint32_t mixFrames = 0, mixCopied = 0;
    char mixWav[56] = {};
    void startMixRec();
    void stopMixRec();
    Job job = Job::None;
    char jobPath[48] = {};
    uint32_t jobDone = 0, jobTotal = 0, jobStage = 0;
    int jobTrack = 0;
    int exportRepeats = 1;
    char exportFile[40] = {};
    char exportName[17] = {}; // the WAV's base name; starts out as the project name, Name (B2) can change it
    bool nameForExport = false;
    int exportPercent = 0;
    TrackBank exportBank;
    Lofi exportLofi;

    // Pads
    int padsSel = 0;
    // Input
    int inputRow = 0;

    Hal& hal;
    Palette pal;
    FourTrackSession session;
    View model{};
    Settings set;
    Screen current = Screen::Main;
    Popup popupKind = Popup::None;
    int popupArg = 0;
    uint32_t popupAt = 0; // when a Message popup was shown; it closes itself after 2 s
    bool shift = false;

    Source trackSource[FourTrackSession::kTracks] = { Source::Line, Source::Line, Source::Line, Source::Line };
    const int16_t* partData[FourTrackSession::kTracks]{};
    int32_t alignShift[FourTrackSession::kTracks]{};
    int32_t userOffset[FourTrackSession::kTracks]{};
    bool hasUndoTake[FourTrackSession::kTracks]{};
    bool glitchLatched[FourTrackSession::kTracks]{};
    int appliedSource = -1;
    bool focusUser = false;       // the selected track is open in focus (pressed twice)
    uint8_t live600[600] = {};
    int liveDone = 0;             // columns of the take being recorded that are final
    int liveMaskDone = 0;         // columns already written to the live display-chip bitmap (plan D), throttled separately from liveDone
    uint32_t liveBitmapAt = 0;    // millis of the last live-bitmap rewrite
    // Copy and Clear (C8, C9), with one undo step for the last of either (Shift + Copy)
    struct LastOp
    {
        uint8_t kind = 0;      // 0 none, 1 copy, 2 clear, 3 clear all
        uint8_t mask = 0;      // tracks it changed
        uint8_t prevHad = 0;   // which of them had a Part before
        uint8_t fromFile = 0;  // which of those were kept on the card (a copy over a Part); a clear leaves the audio where it is
        TrackCfg cfg[4];
        int32_t align[4] = {}, user[4] = {};
    } lastOp;
    int copyTarget = 0;
    bool clearAll = false;
    char noteHint[72] = {};
    // Bounce: mix several tracks onto an empty one (level, mute, trims, fades and Offset baked in), as on a four-track
    uint8_t bounceSel = 0;
    bool bounceClear = true;
    int bounceTarget = -1;
    void bounceOpen();
    void doBounce();
    void copyOpen();
    void clearOpen(bool all);
    void doCopy();
    void doClear();
    void undoOp();
    void snapshotForUndo(int track);
    void finishCopy();
    void resetAll();
    int bkDst = 0;
    uint32_t bkDone = 0;
    void computeLive(int track);
    void uploadMasks(int track);
    uint8_t wave600[4][600] = {};
    bool maskOk[4] = {};
    uint32_t blinkAt = 0;
    bool blinkOn = false;
    bool padsKeysMode = true;
    bool padModeKeys[48];

    bool promptShown = false;
    int promptBars[kBarChoiceMax]{};
    int promptCount = 0;
    int promptSelected = 0;

    // count-in before a first take at a set tempo
    // Waiting for sound: the take records from the start, and begins (less the pre-roll) at the first
    // sound above the level. takeOffset is how much of the recording to leave out at its start.
    bool waitingSound = false;
    uint32_t takeOffset = 0, waitScanned = 0;
    int waitLevelDb = -60;
    int waitPeakDb = -60;
    uint32_t waitPeakAt = 0;
    bool levelCheck = false;       // waiting for sound, but only showing the level: nothing starts until Rec is pressed
    void serviceWait();
    void cancelWait();
    bool countingIn = false;
    int tailTrack = -1;          // a first take whose tail is still being recorded
    uint32_t tailAt = 0;         // frame where the loop ends, counted from the loop start
    uint32_t tailBase = 0;       // where the loop starts in the take
    bool tailAwait = false;      // the first take was stopped by hand: the tail waits for the loop length
    uint32_t tailScanned = 0, tailQuiet = 0, tailUsable = 0xFFFFFFFFu; // looking for the silence after the loop end
    bool autoSnapped = false;    // the start of the first take has been moved onto its first sound
    uint32_t tailWant = 0;       // how many frames of tail to record
    uint32_t countInStart = 0;
    int countInBeats = 0;
    uint32_t countInFlashAt = 0; // millis of the last count-in beat, for the lane card's beat pulse
    bool replaceConfirmed = false;
    int lastClickBeat = -1;

    uint32_t staticSignature = 0;
    uint32_t pageSignature = 0;
    bool waveDirty[FourTrackSession::kTracks] = { true, true, true, true };
    uint8_t waveVersion[FourTrackSession::kTracks]{};
    uint32_t meterTimer = 0;
    uint32_t pageTimer = 0;
    int trackDb[FourTrackSession::kTracks] = { -60, -60, -60, -60 };
    bool redraw[6] = { true, true, true, false, false, false };
    bool visibleNow = false;

    Canvas page, popupPage;
};
} // namespace ft

#endif /* FT_APP_H_ */
