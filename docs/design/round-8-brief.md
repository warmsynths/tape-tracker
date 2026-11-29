# Round 8 brief for the design tool: the drum sequencer

Paste everything below the line. Same limits and the same style guide as rounds 6 and 7 (your `SCREENS.md` and `STYLEGUIDE.md` are what we build from; `ui-constraints.md` has the hard limits). This round is one new area: a **drum sequencer on its own screen**. The goal the owner gave: **a sequencer that makes humanised, good-sounding drum patterns super simple, and goes as deep as an Elektron machine when you want it to.** The look matters as much as the function: it should be the best-looking screen in the product.

---

## What it is
- A **drum sequencer on its own screen** (not a Play-view role any more: finger drumming on the 48 small pads is awkward and is being removed). It plays our drum kits (24 kits, 16 voices: kick, kick alt, snare, snare alt, closed hat, hat alt, open hat, open alt, clap, rim, tom 1, tom 2, conga, bell, shaker, tambourine) through the synth output, locked to the project tempo and to the loop clock.
- It runs **alongside** the four tracks like a drum machine. Optionally the owner **prints** it to a track: record the pattern as audio onto a chosen track (the normal Rec path), keep it as a pattern, or both.
- **Patterns can come from four places:** (1) a **library of 135 real beats** (Amen, Funky Drummer, When the Levee Breaks, Billie Jean, Apache, Aruarian Dance, boom bap, trap, drill, DnB, lo-fi and more); (2) **step editing** on the pads; (3) **recording from an external MIDI pad controller** (a Synido C16, 16 pads, arriving over TRS MIDI), which records into the sequencer with a quantise strength; (4) a pattern saved earlier. You can edit any of them, and save your own.

## The data a beat has (the library gives us all of this)
- **11 lanes** in the library (kick, snare, hat, open hat, clap, rim, tom, bongo, cowbell, shaker, crash); the sequencer has 16 voices.
- Every step has a **strength: rest, ghost note, normal hit, accent.** (Four states; they must read at a glance. A ghost kick or ghost snare is a soft hit in the kick or snare lane, not a separate voice.)
- **Parts:** an intro, a main bar, a variation, a fill, and extra bars. Patterns are 1, 2 or 4 bars (16, 32, 64 steps).
- **Per beat:** name, artist, genre (23: Breakbeat, Hip-Hop, Lo-Fi, Trap, Drum & Bass, Jungle, House, Techno, Funk, Rock, Jazz & Soul, Afrobeat, Reggae and more), BPM, **swing %** (50 straight, 66 triplet), difficulty (Beginner, Intermediate, Advanced), tags, the drummer or drum machine, and a one-line tip.

## What the owner wants it to do
1. **Humanise, built in and always one control away.** Timing: each voice has its own looseness (hats a touch ahead, snares a touch late, a laid-back feel). Velocity: accents and ghost notes from the data, plus small variation. Swing per pattern and per voice. One **Human** amount (0 to 100) plus the detailed controls behind it.
2. **Fills:** a fill drops in automatically every 4 or 8 bars, plus a one-press fill. Variation switches the same way.
3. **Elektron-level per-step power, discoverable in layers** (an easy surface, more when you dig):
   - Always visible: step on/off, the four strengths, per-voice mute and solo.
   - One press deeper, per step: **micro-timing** (a step early or late), **chance** (play 1 time in 4), **ratchet** (2 to 4 repeats, with a velocity ramp), **note length / choke** (open hat cut by a closed hat).
   - Deeper still: **conditions** (1:2, 3:4, only on a fill, not on a fill), **per-step locks** of tune, decay, tone, level and pan.
   - Per voice: **pattern length** (a hat running 12 steps over a 16-step kick: polymeter), speed (half, double), swing.
   - Pattern **chain** (play A, A, B, then fill).
4. **MIDI pads, set up in seconds.** A **MIDI learn** flow: choose a voice, hit a pad, done. A mapping that can be saved and recalled, with a sensible default for the C16. Pads can also play voices live (and, with record on, write steps with a quantise strength; the player's own timing can be kept as micro-timing).
5. **Browse the library fast:** by genre, by name or artist, by tempo, by feel (straight, swung, half-time, broken), by difficulty. Hear it while you browse, with the pattern ready to load.
6. **Save and load patterns** to the SD card, and keep a few in memory to switch between.
7. **Protect the audio.** The audio chip can run out of time when a chord and a busy break play together. The sequencer drops the least important sounds first (shaker, tambourine, bell, conga, then clap, rim, toms, open hat; ghost notes and ratchets go first of all), and keeps kick, snare and closed hat. A small **load meter and "dropped: N" count** should be visible somewhere quiet, and a clear but non-alarming state when it is shedding.

## Hard limits (see `ui-constraints.md`)
- **800 x 480**, eight 100 px buttons along the bottom, one jog wheel, Left/Right/Up/Down, Shift, and **48 pads in 4 rows of 12**. Five fonts only (14, 17, 14 bold, 17 bold, 12). Flat colours by role, no gradients; see-through fills are allowed.
- **About 7 KB of drawing commands per screen** (rectangle 20 bytes, text 16 plus 4 to 8 per character). A full 16-voice x 16-step grid would be 256 cells, about 5 KB on its own, so **it is not the design**. The owner's own use is the four core lanes: **kick, snare, closed hat, open hat**, with **ghost notes as a strength inside a lane, not as separate rows**. So: **pin those four lanes** (64 cells for one bar, 128 for two, about 1.3 to 2.6 KB) and put the other 12 voices (clap, rim, toms, conga, bell, shaker, tambourine and the alternates) behind a **scroll or an "extra voices" strip**; only a few extra rows draw at a time. Spend the saved budget on what makes it look great: strength shading, the playhead, the beat name, tempo, swing and Human. Give an element count for every frame.
- **Motion:** only the playhead, level meters and small readouts that change by the beat. Nothing that animates across the screen.
- The screen must also work in the Monochrome theme.

## What the pads do on this screen (propose it)
Rows of 12 do not match 16 steps. Propose a pad layout (for example a 4 x 4 block for the 16 steps of a bar, a block for choosing the voice, a block for functions: fill, variation, mute, clear, accent, ghost, Human), and how the 48 pads light up (pad lights show the playing step, lit steps, the current voice). Say what changes between a 1-, 2- and 4-bar pattern.

## Frames we need
For each: a frame per state, what the eight buttons, jog, arrows, Shift and the pads do, colour roles and font slots, and an element count.
1. **Sequencer main**: the grid of the current pattern, the playhead, the voice list with mute and solo, tempo and swing, Human, the part (intro, main, variation, fill), the beat's name. This is the hero screen.
2. **Step detail**: the per-step controls (strength, micro-timing, chance, ratchet, length) for the chosen step, and how you reach the deeper ones (conditions, locks).
3. **Voice page**: kit, voice tune, decay, tone, level, pan, send, choke group, pattern length and swing of one voice.
4. **Library browser**: genre, search, filters, tempo, a list of beats with the lanes drawn small, and a way to hear one.
5. **Beat info sheet**: artist, drummer, gear, tempo, swing, the tip, tags.
6. **Humanise page**: Human amount, per-voice looseness, velocity spread, swing, fills (every N bars, which fill).
7. **MIDI page**: learn flow in 3 states (idle, waiting for a pad, mapped), the mapping list, default C16 map, record on/off, quantise strength, input channel.
8. **Save, load, chain**: pattern slots, save as, chain editor (A A B fill).
9. **Print to track**: choose the track (empty or not), how many bars, replace or layer, progress, done. Plus how a printed pattern is shown on the track and whether the sequencer then mutes.
10. **Load shedding**: the quiet meter and "dropped" count, and the state when it is shedding.
11. **Empty and first-run state**: no pattern yet, how it invites you to pick a beat or tap in steps.
12. **How you reach it from the home screen and back**, and what the track lanes show while it plays.

## Cost guidance for the other screens
- **Library list:** rows are text only (name, artist, genre, tempo, a small difficulty mark), about 8 rows visible. A tiny picture of every beat's lanes in every row would cost over 6 KB, so **draw the lanes picture for the selected beat only** (the preview). Filters are pills drawn once.
- **Beat info sheet, Voice, Humanise, MIDI, Save/Load/Chain, Print:** these are mostly text, numbers and a few bars, so they are cheap; spend the budget on clarity. Chain editor: one row of boxes, not a grid.
- **Every screen:** give an element count, keep a readout's width fixed, and keep the Monochrome theme readable.

## Questions back to us
If a limit makes a frame awkward (the extra-voices scroll above all), say so and offer alternatives with their cost in drawing commands. If a deep feature does not fit the buttons, say what you would cut or move to a page.
