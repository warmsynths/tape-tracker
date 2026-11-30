# Bloom round 2: the screens Bloom did not cover

Paste everything below the line into the design tool (with the Bloom project open, so it sees its own palettes and helpers).

---

You drew the Bloom direction for Home, Recording, Chords, Drums, Roles, Mixer, Effects, the Part editor and Projects. We have built all of those and they look great on the device's 800 x 480 screen. This round is **every other screen**, in the same Bloom language, so the whole product is one family.

**Keep exactly the same rules as Bloom:** 800 x 480, the five font slots (14R, 17R, 14B, 17B, 12R), flat colours with see-through fills allowed, about 7 KB of drawing per frame, the five palettes (Dusk, Midnight, Ember, Moss, Neon) plus a sixth, "Tracker", which is the flat original look. Big rounded pads (radius 10 to 18), one hue per track and per drum voice in three tints, red only ever means recording, the top bar with the screen name on the left and pills on the right, the key row of eight pads with a light bar at the top and a glyph on Play, Rec and Stop, and **the sentence**: every screen carries one plain line saying what is happening and what the next press does. Show the count of shapes and the KB estimate under each frame as before. Give every frame an id and a controls table (what each of B1 to B8, the arrows, jog and Shift do). Do not change what the screens do; only how they look and read. Where a screen needs a key that is not listed, tell me.

Draw each screen in its normal state, and a second frame where the state differs a lot. Keep the density honest: these are settings and utilities, so calm and clear beats clever.

## The screens

**1. Device settings (9 groups).** A list of groups on the left, the rows of the chosen group on the right, a help sentence under them. Groups and rows: MIDI (MIDI in, In channel, MIDI out); USB audio; Line input (stereo, mono left, mono right); Volume; Display (Brightness, Grid on home, Waveforms bitmaps or columns, Theme, a name from the six palettes shown as small swatches); Four-Track (Alignment window, Pre-roll, Tempo rounding, Wait level with a button to set it against the live input, Input latency with a measure button, Tail wrap, Later parts Layer or Replace, Fade percent, Tape speed, Ready screen on or off); Chords (arpeggio gate and the other chord settings); Firmware (the .ptf files found on the card, newest first, install the chosen one); About (build id, a live line "synth 46%, all 71%, 0 over, 6 voices", and B2 clears the peak). Show the Display group with Theme focused, and Firmware.

**2. Tempo and bars.** Set the starting tempo (Free or 60.0 to 240.0), the count-in (off, 1 beat, 2, 4, 8), the bars of a first take, and "wait for sound" with its threshold in dB. Also the "How many bars?" question that appears after a first take: a few choices with the tempo each would give.

**3. Input.** Source for the track (Line, Mic low gain, Mic high gain, Pads), the input gain, monitoring on or off, live level meters L and R in dB, the feedback protection indicator.

**4. Glitch / performance.** Per track, four momentary effect slots held with the buttons, an indicator for which are latched, per-track mute. A live "what is happening" sentence.

**5. Master (lo-fi master).** Five rows: Glue, Saturation, Wow and flutter, Bit-crush, Master volume. Each has an on or off, an amount bar and a value; a Bypass that plays the dry mix while held.

**6. Live filter.** The sweep bar with the middle marked, "now" and "set" readouts in Hz, four modes (LP-HP, LP, HP, Band), Hold and Latch.

**7. Load samples.** The card browser: folders and WAV files with sizes, a preview with a waveform, the pad slot it will go to, and the memory it needs against what is free.

**8. Pad sample settings.** Per pad: volume, tune in semitones, start, end, loop on or off, and a waveform with start and end handles. Keys audition the pad and switch between keys mode and pad mode.

**9. Resample.** Record what the device is playing into a pad sample: ready, recording with a level meter and time, done with the length and a name.

**10. Pads and Memory.** The pad modes page, and the memory page: how much of the 20 second tracks, the samples and the project is used, as bars with numbers and a plain sentence about what is left.

**11. Export.** Write a WAV of the loop: how many repeats (1 to 16), the destination name, progress while writing, done.

**12. Chord sets, Calibrate, Sound advanced.** Sets: eight saved chord setups to pick or store. Calibrate: the latency measurement with a cable from output to line input, steps shown as a sentence and a progress bar. Sound advanced: the full synth page (oscillators, filter, envelopes, LFO, drive, chorus, drift) as rows of controls.

**13. Name entry and the popups.** The on-screen name entry (letters on the pads, jog to choose, a text field with the cursor, the path it will save to), and the small popups: question with two or three choices, message, "No sound", "SD card missing", "Replace this take?".

**14. The drum pages Bloom did not draw.** The drums are one family, so please draw these next to the Library and Human pages you already did: **Voice** (per drum voice: kit, tune, decay, tone, level, pan, length, speed, swing, mute, push, looseness, a mini grid of that voice), **MIDI pads** (learn a pad per voice, record on or off, quantise percent, channel, the map of 16 voices to notes, save and load the map), **Patterns** (eight memory slots A to H as pads with names and an unsaved dot, the files on the card below, save, save as, load, copy, clear), **Chain** (up to 16 boxes in a row, each a slot and a part, repeat on or off), **Print** (choose the track to print the drums to, bars, replace or layer, what happens after) and **Beat info** (a beat's name, artist, year, genre, gear, level, a sentence about it, a small four-lane drawing of its first bar).

Deliver the frames plus an updated `SCREENS.md` and `STYLEGUIDE.md` for the coding agent, the same way as before.
