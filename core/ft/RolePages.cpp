// Track roles: the role chooser, the sound list, and the pads of Bass, Melody and Drums.
#include "App.h"
#include "Pen.h"
#include "MiniFmt.h"
#include "dsp/Drums.h"

namespace ft
{
namespace
{
int clampv(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

const uint8_t kBassSounds[] = { 8, 9, 7, 6 };
const uint8_t kMelodySounds[] = { 10, 11, 7, 4, 6, 1 };

void noteLabel(int note, char* out, int size)
{
    static const char* const names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    if (note % 12 == 0) fmt(out, size, "C%d", note / 12 - 1);
    else fmt(out, size, "%s", names[note % 12]);
}
} // namespace

//--------------------------------------------------------------------------------------------
// Sounds of each role

int App::roleSoundCount(TrackRole r) const
{
    switch (r)
    {
        case TrackRole::Bass: return (int)(sizeof kBassSounds);
        case TrackRole::Melody: return (int)(sizeof kMelodySounds);
        case TrackRole::Drums: return DrumKit::kKits;
        default: return kSynthPresets;
    }
}

int App::roleSoundId(TrackRole r, int i) const
{
    switch (r)
    {
        case TrackRole::Bass: return kBassSounds[clampv(i, 0, (int)sizeof kBassSounds - 1)];
        case TrackRole::Melody: return kMelodySounds[clampv(i, 0, (int)sizeof kMelodySounds - 1)];
        default: return clampv(i, 0, roleSoundCount(r) - 1);
    }
}

const char* App::roleSoundName(TrackRole r, int id) const
{
    return r == TrackRole::Drums ? DrumKit::kitName(id) : synthPreset(clampv(id, 0, kSynthPresets - 1)).name;
}

// Loads the role's sound so the pads (and a take) play it
void App::roleSoundApply(TrackRole r)
{
    const int id = roleSound[(int)r];
    if (r == TrackRole::Drums) { hal.synthSetKit(id); return; }
    if (r == TrackRole::Audio) return;
    sndPreset = clampv(id, 0, kSynthPresets - 1);
    sndBase = synthPreset(sndPreset);
    sndMacros = SynthMacros();
    if (r == TrackRole::Chords) chSound = sndPreset;
    // Glide and Mono shape the patch for Bass and Melody
    SynthPatch patch = synthApply(sndBase, sndMacros);
    if (r == TrackRole::Melody && roleMono) patch.mono = true;
    if ((r == TrackRole::Bass || r == TrackRole::Melody) && roleGlide) { patch.mono = true; patch.glide = 0.08f; }
    hal.synthSetPatch(patch);
    hal.synthSetLevelDb10(synthDb10);
}

void App::applyRole(int t, TrackRole r)
{
    trackRole[t] = r;
    roleChosen[t] = true;
    lastRole = r;
    if (r == TrackRole::Audio)
    {
        if (trackSource[t] == Source::Pads) trackSource[t] = Source::Line;
        if (padsChords) chordsOff();
    }
    else
    {
        trackSource[t] = Source::Pads;
        if (!padsChords) { hal.padsReleaseAll(); padsChords = true; }
    }
    roleAllOff();
    if (session.mode() == FourTrackSession::Mode::Idle) applySource(trackSource[t]);
    roleSoundApply(r);
    unsaved = true;
}

//--------------------------------------------------------------------------------------------
// 6.5a Role chooser and 6.5b sound list

void App::roleKey(int k)
{
    if (k >= kB1 && k <= kB5)
    {
        const TrackRole r = (TrackRole)(k - kB1);
        const int t = session.selected();
        if (r == TrackRole::Drums) { back(); seqOpen(); return; } // the drums are a sequencer now, on their own screen
        applyRole(t, r);
        if (r == TrackRole::Audio) { back(); pressRecord(); return; } // a line or mic take: Input setup is Shift + B4
        roleList = 0;
        const int id = roleSound[(int)r];
        for (int i = 0; i < roleSoundCount(r); i++) if (roleSoundId(r, i) == id) roleList = i;
        open(Screen::RoleSound);
        return;
    }
    if (k == kB8) { back(); return; }
    refresh(true);
}

void App::roleSoundJog(int delta)
{
    const TrackRole r = selectedRole();
    roleList = clampv(roleList + (delta > 0 ? 1 : -1), 0, roleSoundCount(r) - 1);
    roleSound[(int)r] = (uint8_t)roleSoundId(r, roleList);
    roleAllOff();
    roleSoundApply(r);
    unsaved = true;
    refresh(true);
}

void App::roleSoundKey(int k)
{
    if (k == kUp) roleSoundJog(-1);
    else if (k == kDown) roleSoundJog(1);
    else if (k == kB7) { open(Screen::Role); return; }
    else if (k == kB8) { roleAllOff(); back(); pressRecord(); return; } // arms the track
}

void App::drawRole(Pen& p)
{
    const Palette& c = pal;
    p.topBar(model, true, "Record");
    char h1[60];
    fmt(h1, sizeof h1, "Track %d is empty. What will you record?", session.selected() + 1);
    p.text(16, 48, h1, F17B, c.text);
    p.text(16, 72, "Pick a role and the pads change to suit it. You can change it later.", F14, c.dim);
    // the role's colour: chords, bass, melody and drums take track colours; audio is plain
    static const int hue[kRoleCount] = { 0, 1, 3, 2, -1 };
    // the design's short "what the pads become" and extra hint line, one per role (rolePick(), Bloom.dc.html)
    static const char* const padsShort[kRoleCount] = { "chords and notes", "follow the chords", "scale + safe row", "a kit to play", "line or mic in" };
    static const char* const extraLine[kRoleCount] = { "Sets the changes", "Follows Track 1", "Follows Track 1", "Or use the sequencer", "Records the input" };
    for (int i = 0; i < kRoleCount; i++)
    {
        const int x = 16 + i * 155, y = 104;
        const bool on = i == (int)lastRole;
        const int hh = hue[i];
        const uint32_t light = hh >= 0 ? c.tL[hh] : mixColor(c.bg, c.text, 10);
        const uint32_t deep = hh >= 0 ? c.tD[hh] : c.text;
        const uint32_t mid = hh >= 0 ? c.t[hh] : c.text;
        p.round(x, y, 148, 220, on ? light : c.panel, 16);
        if (on) { p.ring(x, y, 148, 220, deep); p.ring(x + 1, y + 1, 146, 218, deep); }
        p.round(x + 14, y + 16, 28, 6, mid, 3);
        p.text(x + 14, y + 30, roleName(i), F17B, c.text);
        p.text(x + 14, y + 62, "Pads", F12, c.dim);
        p.text(x + 14, y + 78, padsShort[i], F14B, c.text);
        p.text(x + 14, y + 110, "Sound", F12, c.dim);
        char snd[40], f1[40];
        if (i == (int)TrackRole::Audio) fmt(snd, sizeof snd, "Input");
        else fmt(snd, sizeof snd, "%s", roleSoundName((TrackRole)i, roleSound[i]));
        int sn = 0; while (snd[sn] && sn < 38) { f1[sn] = snd[sn]; sn++; } f1[sn] = 0;
        while (sn > 0 && p.width(f1, F14B) > 120) f1[--sn] = 0;
        p.text(x + 14, y + 126, f1, F14B, c.text);
        p.text(x + 14, y + 162, extraLine[i], F12, on ? c.text : c.dim);
        char kb[6]; fmt(kb, sizeof kb, "B%d", i + 1);
        p.text(x + 14, y + 190, kb, F14B, deep);
    }
    p.text(16, 344, "The pads change to fit the role, and the sound loads with it. Drums open the sequencer.", F14, c.text);
    p.text(16, 368, "Shift + Rec skips this and arms with the last role and sound.", F12, c.dim);
    const char* l[8] = { "Chords", "Bass", "Melody", "Drums", "Audio", "", "", "Cancel" };
    p.buttons(l, (uint8_t)(1u << (int)lastRole));
}

void App::drawRoleSound(Pen& p)
{
    p.topBar(model, true, "Record");
    const TrackRole r = selectedRole();
    char t[40];
    fmt(t, sizeof t, "%s: choose the sound", roleName((int)r));
    p.text(14, 42, t, F17B, pal.text);
    const int count = roleSoundCount(r);
    const int rows = 12;
    int first = roleList - rows / 2;
    if (first < 0) first = 0;
    if (first + rows > count) first = count - rows > 0 ? count - rows : 0;
    for (int i = 0; i < rows && first + i < count; i++)
    {
        const int idx = first + i, id = roleSoundId(r, idx);
        const int y = 76 + i * 26;
        const bool focus = idx == roleList;
        p.card(14, y, 360, 24, focus ? pal.sel : pal.panel);
        p.text(26, y + 4, roleSoundName(r, id), focus ? F14B : F14, pal.text);
        p.textRight(362, y + 6, r == TrackRole::Drums ? DrumKit::kitStyle(id) : synthPreset(id).kind, F12, pal.dim);
    }
    p.text(400, 80, roleBlurb((int)r), F14, pal.text);
    p.text(400, 110, r == TrackRole::Drums ? "Play the right-hand pads to hear the kit." : "Play the pads to hear it.", F14, pal.dim);
    p.text(400, 134, "Jog or Up and Down change the sound.", F14, pal.dim);
    p.text(14, 412, "B8 arms the track. B7 goes back to the roles.", F14, pal.text);
    const char* l[8] = { "", "", "", "", "", "", "Roles", "Arm" };
    p.buttons(l);
}

//--------------------------------------------------------------------------------------------
// The chord track: the chords of a Chords take, with the frame each one began on

int App::roleCurrentChord(uint8_t* out) const
{
    const bool running = session.mode() == FourTrackSession::Mode::RecordingPart || (hal.playerPlaying() && session.loopFrames() > 0);
    if (chordEvCount > 0 && running && session.loopFrames() > 0)
    {
        const uint32_t pos = hal.playerPosition() % session.loopFrames();
        int idx = chordEvCount - 1; // before the first change: the last chord is still ringing from the end of the loop
        for (int i = 0; i < chordEvCount; i++) if (chordEv[i].frame <= pos) idx = i;
        for (int i = 0; i < chordEv[idx].count; i++) out[i] = chordEv[idx].notes[i];
        return chordEv[idx].count;
    }
    return chords.lastChord(out);
}

int App::chordEvAt(uint32_t frame) const
{
    if (chordEvCount == 0) return -1;
    if (session.loopFrames() == 0) return chordEvCount - 1;
    const uint32_t pos = frame % session.loopFrames();
    int idx = chordEvCount - 1; // before the first change: the last chord is still ringing from the end of the loop
    for (int i = 0; i < chordEvCount; i++) if (chordEv[i].frame <= pos) idx = i;
    return idx;
}

// The recorded chord progression (chordEv), as a thin strip of coloured blocks over one loop, with
// a playhead tick. Shares the Home/Harmony hue convention: Home mint, Away sky, Tension orange.
void App::drawChordStrip(Pen& p, int x, int y, int w, int h, uint32_t nowFrame)
{
    static const int famHue[3] = { 2, 3, 0 };
    p.round(x, y, w, h, pal.panel, h / 2 < 8 ? h / 2 : 8);
    const uint32_t loop = session.loopFrames();
    if (chordEvCount == 0 || loop == 0 || w <= 0) return;
    for (int i = 0; i < chordEvCount; i++)
    {
        const uint32_t start = chordEv[i].frame;
        const uint32_t end = (i + 1 < chordEvCount) ? chordEv[i + 1].frame : loop;
        if (end <= start) continue;
        const int sx = x + (int)((uint64_t)start * w / loop);
        const int ex = x + (int)((uint64_t)end * w / loop);
        const int inset = 3; // a visible gap between blocks (the frames' chordRec/roleRec inset theirs 1-2px too, but at this h antialiasing eats a plain 2px gap down to nothing)
        const int bw = (ex - sx - inset * 2) > 1 ? (ex - sx - inset * 2) : 1;
        const int fam = (int)chords.family(chordEv[i].pad);
        char name[16];
        chords.label(chordEv[i].pad, name, sizeof name);
        p.round(sx + inset, y, bw, h, pal.tL[famHue[fam < 0 || fam > 2 ? 0 : fam]], h / 2 < 5 ? h / 2 : 5);
        if (bw > 22) p.text(sx + inset + 4, y + (h - 14) / 2, name, F12, pal.text);
    }
    const uint32_t pos = nowFrame % loop;
    const int hx = x + (int)((uint64_t)pos * w / loop);
    p.rect(hx, y - 2, 2, h + 4, pal.text);
}

void App::chordEventsWrite(const char* name)
{
    char path[64];
    fmt(path, sizeof path, "Projects/%s.crd", name);
    if (chordEvCount == 0) return;
    uint8_t b[8 + kMaxChordEvents * 12];
    b[0] = 'C'; b[1] = 'R'; b[2] = '0'; b[3] = '2'; // v2 adds the pad (for the chord strip's name/family)
    b[4] = (uint8_t)chordEvCount; b[5] = b[6] = b[7] = 0;
    int o = 8;
    for (int i = 0; i < chordEvCount; i++)
    {
        const ChordEv& e = chordEv[i];
        b[o++] = (uint8_t)(e.frame & 255); b[o++] = (uint8_t)((e.frame >> 8) & 255); b[o++] = (uint8_t)((e.frame >> 16) & 255); b[o++] = (uint8_t)((e.frame >> 24) & 255);
        b[o++] = e.count;
        for (int k = 0; k < kMaxChordNotes && k < 6; k++) b[o++] = e.notes[k];
        b[o++] = e.pad;
    }
    hal.fileWrite(path, b, (uint32_t)o, false);
}

void App::chordEventsRead(const char* name)
{
    chordEvCount = 0;
    char path[64];
    fmt(path, sizeof path, "Projects/%s.crd", name);
    uint8_t b[8 + kMaxChordEvents * 12];
    const uint32_t size = hal.fileSize(path);
    if (size < 8 || size > sizeof b || hal.fileRead(path, 0, b, size) != size) return;
    if (b[0] != 'C' || b[1] != 'R' || b[2] != '0' || b[3] != '2') return; // older CR01 files have no pad: dropped rather than mislabelled
    const int n = b[4] > kMaxChordEvents ? kMaxChordEvents : b[4];
    int o = 8;
    for (int i = 0; i < n && o + 12 <= (int)size; i++)
    {
        ChordEv& e = chordEv[i];
        e.frame = (uint32_t)b[o] | ((uint32_t)b[o + 1] << 8) | ((uint32_t)b[o + 2] << 16) | ((uint32_t)b[o + 3] << 24);
        e.count = b[o + 4] > kMaxChordNotes ? (uint8_t)kMaxChordNotes : b[o + 4];
        for (int k = 0; k < 6; k++) e.notes[k] = b[o + 5 + k];
        e.pad = b[o + 11];
        o += 12;
        chordEvCount = i + 1;
    }
}

//--------------------------------------------------------------------------------------------
// The pads

void App::roleAllOff()
{
    repPad = -1;
    for (int p = 0; p < 48; p++)
    {
        if (roleSounding[p] > 0) hal.synthNote(roleSounding[p], 0, false);
        roleSounding[p] = 0;
        roleLatched[p] = false;
        roleOffAt[p] = 0;
        if (selectedRole() != TrackRole::Chords) heldCount[p] = 0;
    }
    roleMods = 0;
    drumRateHeld = -1;
    hal.synthMod(0.0f, 0.0f);
    hal.synthAllOff();
}

int App::roleLight(int p) const
{
    const TrackRole r = selectedRole();
    const RolePad rp = rolePad(r, p);
    if (heldCount[p] != 0) return 31;
    switch (rp.kind)
    {
        case RoleKind::Note:
        {
            uint8_t ch[kMaxChordNotes];
            const int n = roleCurrentChord(ch);
            if (rp.octave == 3) return 22;
            const int note = roleNote(chords.cfg, r, r == TrackRole::Melody ? roleMode : 0, rp.octave, rp.index, roleOct[(int)r]);
            for (int i = 0; i < n; i++) if (ch[i] % 12 == note % 12) return 22;
            return 5;
        }
        case RoleKind::Kit: return rp.index == roleSound[(int)TrackRole::Drums] ? 31 : 8;
        case RoleKind::Rate: return (drumRate == rp.index) ? 31 : 8;
        case RoleKind::Drum: return 14;
        default: return 8;
    }
}

void App::rolePadPress(int p, bool down, int velocity)
{
    const TrackRole r = selectedRole();
    const RolePad rp = rolePad(r, p);
    const uint32_t now = hal.millis();
    if (rp.kind == RoleKind::None) return;
    if (!down)
    {
        if (heldCount[p] == 0) return;
        heldCount[p] = 0;
        hitAt[p] = now;
        if (rp.kind == RoleKind::Rate) { drumRateHeld = -1; return; }
        if (rp.kind == RoleKind::Func)
        {
            if (rp.index == FnAccent) roleMods &= (uint8_t)~1u;
            else if (rp.index == FnGhost) roleMods &= (uint8_t)~2u;
            else if (rp.index == FnShort) roleMods &= (uint8_t)~4u;
            else if (rp.index == FnSoft) roleMods &= (uint8_t)~8u;
            else if (rp.index == FnBendUp || rp.index == FnBendDown || rp.index == FnVib) hal.synthMod(0.0f, 0.0f);
        }
        if (repPad == p) repPad = -1;
        if (roleSounding[p] > 0)
        {
            if (roleHold) roleLatched[p] = true;
            else { hal.synthNote(roleSounding[p], 0, false); roleSounding[p] = 0; }
        }
        return;
    }
    heldCount[p] = 1;
    hitAt[p] = now;
    if (rp.kind == RoleKind::Note || rp.kind == RoleKind::Drum) markUsed(p);
    const bool pitched = r == TrackRole::Bass || r == TrackRole::Melody;
    int base = chords.cfg.padVelocity && velocity >= 1 ? (velocity > 127 ? 127 : velocity) : 100;
    if (roleMods & 1) base = 127;
    if (roleMods & 2) base = 55;
    if (roleMods & 8 || drumSoft) base = 50;
    switch (rp.kind)
    {
        case RoleKind::Kit:
            roleSound[(int)TrackRole::Drums] = rp.index;
            hal.synthSetKit(rp.index);
            unsaved = true;
            return;
        case RoleKind::Rate:
            drumRateHeld = rp.index;
            if (drumLatch) drumRate = (drumRate == rp.index) ? -1 : rp.index;
            return;
        case RoleKind::Drum:
            hal.synthDrum(rp.index, base);
            if (drumRateHeld >= 0 || drumRate >= 0)
            {
                repPad = p;
                repStep = 0;
                const double beat = 60000.0 / currentBpm();
                repNext = now + (uint32_t)(beat * roleRepeatBeats(drumRateHeld >= 0 ? drumRateHeld : drumRate));
            }
            return;
        case RoleKind::Func: break;
        case RoleKind::Note: break;
        default: return;
    }
    if (rp.kind == RoleKind::Func)
    {
        switch (rp.index)
        {
            case FnOctDown: roleOct[(int)r] = clampv(roleOct[(int)r] - 1, -2, 2); return;
            case FnOctUp: roleOct[(int)r] = clampv(roleOct[(int)r] + 1, -2, 2); return;
            case FnGlide: roleGlide = !roleGlide; roleSoundApply(r); return;
            case FnMono: roleMono = !roleMono; roleSoundApply(r); return;
            case FnHold:
                roleHold = !roleHold;
                if (!roleHold)
                    for (int q = 0; q < 48; q++) if (roleLatched[q]) { hal.synthNote(roleSounding[q], 0, false); roleSounding[q] = 0; roleLatched[q] = false; }
                return;
            case FnAccent: roleMods |= 1u; return;
            case FnGhost: roleMods |= 2u; return;
            case FnShort: roleMods |= 4u; return;
            case FnSoft: roleMods |= 8u; return;
            case FnBendUp: hal.synthMod(2.0f, 0.0f); return;
            case FnBendDown: hal.synthMod(-2.0f, 0.0f); return;
            case FnVib: hal.synthMod(0.0f, 0.35f); return;
            case FnScale: roleMode = 0; return;
            case FnPent: roleMode = 1; return;
            case FnBlues: roleMode = 2; return;
            case FnChordLock: roleChordLock = !roleChordLock; return;
            case FnRepeat: case FnArpUp: case FnArpDown: roleRepeat = !roleRepeat; return;
            case FnRest: return;
            case FnSwing: drumSwing = (uint8_t)(drumSwing >= 70 ? 50 : drumSwing + 10); return;
            case FnLatch: drumLatch = !drumLatch; if (!drumLatch) drumRate = -1; return;
            case FnUndo: undoTake(); return;
            default: break;
        }
    }
    if (!pitched) return;
    // a pitched pad: a scale note, or a bass function from the chord that sounds
    uint8_t chord[kMaxChordNotes];
    const int count = roleCurrentChord(chord);
    int note = -1;
    if (rp.kind == RoleKind::Note)
    {
        note = rp.octave == 3 ? roleSafeNote(r, chord, count, rp.index, roleOct[(int)r])
                              : roleNote(chords.cfg, r, r == TrackRole::Melody ? roleMode : 0, rp.octave, rp.index, roleOct[(int)r]);
        if (roleChordLock && r == TrackRole::Melody && rp.octave != 3)
        {
            // keep to the chord: the nearest note of the chord
            int best = note, bestD = 99;
            for (int i = 0; i < count; i++)
                for (int o = -1; o <= 1; o++)
                {
                    const int cand = (note / 12 + o) * 12 + chord[i] % 12;
                    const int d = cand > note ? cand - note : note - cand;
                    if (d < bestD) { bestD = d; best = cand; }
                }
            note = best;
        }
    }
    else note = roleFuncNote(r, rp.index, chord, count, chords.cfg, roleOct[(int)r]);
    if (note < 0 || note > 127) return;
    // a new note ends the ones Hold kept
    for (int q = 0; q < 48; q++) if (roleLatched[q]) { hal.synthNote(roleSounding[q], 0, false); roleSounding[q] = 0; roleLatched[q] = false; }
    if (roleSounding[p] > 0) hal.synthNote(roleSounding[p], 0, false);
    roleSounding[p] = (int8_t)note;
    hal.synthNote(note, base, true);
    if (roleMods & 4u) roleOffAt[p] = now + 120;
    if (roleRepeat && r == TrackRole::Melody)
    {
        repPad = p;
        repStep = 0;
        repNext = now + (uint32_t)(60000.0 / currentBpm() * 0.25);
    }
}

void App::serviceRoleRepeat(uint32_t now)
{
    const TrackRole r = selectedRole();
    for (int p = 0; p < 48; p++)
        if (roleOffAt[p] != 0 && (int32_t)(now - roleOffAt[p]) >= 0)
        {
            roleOffAt[p] = 0;
            if (roleSounding[p] > 0) { hal.synthNote(roleSounding[p], 0, false); roleSounding[p] = 0; }
        }
    if (repPad < 0 || (int32_t)(now - repNext) < 0) return;
    const RolePad rp = rolePad(r, repPad);
    const double beat = 60000.0 / currentBpm();
    int rate = drumRateHeld >= 0 ? drumRateHeld : drumRate;
    if (rp.kind == RoleKind::Drum)
    {
        if (rate < 0) { repPad = -1; return; }
        const bool odd = (repStep & 1) != 0;
        const double step = beat * roleRepeatBeats(rate);
        repStep++;
        // swing delays every other hit; the next hit is measured from the straight grid
        const int base = drumSoft ? 50 : 100;
        hal.synthDrum(rp.index, odd ? base - 15 : base);
        repNext = repNext + (uint32_t)(step * (odd ? (200 - drumSwing) / 100.0 : drumSwing / 100.0) * 1.0);
        return;
    }
    if (rp.kind == RoleKind::Note || rp.kind == RoleKind::Func)
    {
        // melody repeat: the held note again at 1/16, alternating an octave when an Arp pad was chosen
        if (roleSounding[repPad] <= 0) { repPad = -1; return; }
        const int n = roleSounding[repPad];
        hal.synthNote(n, 0, false);
        hal.synthNote(n, 90, true);
        repNext += (uint32_t)(beat * 0.25);
        return;
    }
    repPad = -1;
}

//--------------------------------------------------------------------------------------------
// Drawing the pads of a role (the Play view)

void App::drawRolePad(Pen& p, int pad, int px, int py, int pw, int ph)
{
    const TrackRole r = selectedRole();
    const RolePad rp = rolePad(r, pad);
    const bool held = heldCount[pad] != 0;
    char name[24] = "";
    uint32_t fill = pal.panel, ink = pal.text;
    int font = F14;
    bool stroke = false, chosen = false;
    char caption[12] = "";
    const int hue = r == TrackRole::Bass ? 1 : r == TrackRole::Melody ? 3 : r == TrackRole::Drums ? 2 : 0;
    uint8_t chord[kMaxChordNotes];
    const int count = roleCurrentChord(chord);
    switch (rp.kind)
    {
        case RoleKind::Note:
        {
            int note;
            if (rp.octave == 3) note = roleSafeNote(r, chord, count, rp.index, roleOct[(int)r]);
            else note = roleNote(chords.cfg, r, r == TrackRole::Melody ? roleMode : 0, rp.octave, rp.index, roleOct[(int)r]);
            noteLabel(note, name, sizeof name);
            bool tone = rp.octave == 3;
            for (int i = 0; i < count; i++) if (chord[i] % 12 == note % 12) tone = true;
            font = tone ? F17B : F17;
            ink = tone ? pal.text : pal.dim;
            if (tone) fill = pal.tL[hue];
            if (count > 0 && chord[0] % 12 == note % 12) { fill = pal.t[hue]; ink = pal.bg; }
            if (held) { fill = pal.tD[hue]; ink = pal.bg; }
            break;
        }
        case RoleKind::Kit:
            fmt(name, sizeof name, "%s", DrumKit::kitName(rp.index));
            chosen = rp.index == roleSound[(int)TrackRole::Drums];
            font = chosen ? F14B : F14;
            ink = chosen ? pal.marker : pal.dim;
            if (chosen) fill = pal.tL[hue];
            break;
        case RoleKind::Rate:
        {
            static const char* const rn[4] = { "1/8", "1/16", "1/32", "1/16T" };
            fmt(name, sizeof name, "%s", rn[rp.index & 3]);
            chosen = drumRate == rp.index || drumRateHeld == rp.index;
            font = chosen ? F14B : F14;
            if (chosen) { fill = pal.tL[hue]; ink = pal.text; }
            else ink = pal.dim;
            break;
        }
        case RoleKind::Drum:
            fmt(name, sizeof name, "%s", DrumKit::voiceName(rp.index));
            for (int i = 0; name[i] != 0; i++) if (name[i] == ' ' && name[i + 1] == 'a') { name[i] = 0; fmt(caption, sizeof caption, "alt"); break; } // "Kick alt": the word, and alt under it
            font = F14B;
            fill = held ? pal.t[hue] : pal.tL[hue];
            ink = held ? pal.bg : pal.text;
            break;
        case RoleKind::Func:
        {
            fmt(name, sizeof name, "%s", roleFuncName(rp.index));
            bool on = false;
            switch (rp.index)
            {
                case FnGlide: on = roleGlide; break;
                case FnMono: on = roleMono; break;
                case FnHold: on = roleHold; break;
                case FnScale: on = roleMode == 0; break;
                case FnPent: on = roleMode == 1; break;
                case FnBlues: on = roleMode == 2; break;
                case FnChordLock: on = roleChordLock; break;
                case FnRepeat: case FnArpUp: case FnArpDown: on = roleRepeat; break;
                case FnLatch: on = drumLatch; break;
                case FnSoft: on = drumSoft || (roleMods & 8); break;
                case FnSwing: on = drumSwing > 50; break;
                case FnAccent: on = (roleMods & 1) != 0; break;
                case FnGhost: on = (roleMods & 2) != 0; break;
                case FnShort: on = (roleMods & 4) != 0; break;
                default: break;
            }
            if (rp.index == FnSwing) fmt(caption, sizeof caption, "%d%%", (int)drumSwing);
            // what a bass function plays now
            if (r == TrackRole::Bass && rp.index <= FnRest && rp.index != FnRest && rp.index != FnWalk)
            {
                const int n = roleFuncNote(r, rp.index, chord, count, chords.cfg, roleOct[(int)r]);
                if (n >= 0) { char nm[8]; noteLabel(n, nm, sizeof nm); static const char* const pcs[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; fmt(caption, sizeof caption, "%s", pcs[n % 12]); (void)nm; }
            }
            font = on || held ? F14B : F14;
            fill = mixColor(pal.bg, pal.text, 7);
            if (on || held) { fill = on ? pal.text : mixColor(pal.bg, pal.text, 22); ink = on ? pal.bg : pal.text; }
            break;
        }
        default: break;
    }
    p.card(px, py, pw, ph, fill);
    int ty = py + ph / 2 - 9;
    if (stroke || caption[0] != 0) ty = py + ph / 2 - 14;
    p.textMid(px, pw, ty, name, font, ink);
    if ((usedPads[session.selected() & 3] >> pad) & 1) p.rect(px + pw - 9, py + 4, 5, 5, held ? pal.bg : pal.marker);
    if (caption[0] != 0) p.textMid(px, pw, py + ph - 18, caption, F12, pal.dim);
}
} // namespace ft
