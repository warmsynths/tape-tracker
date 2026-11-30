# Round 8 export: the drum sequencer

- `sequencer-design-source.txt`: the design tool's own source for sections 7.1 to 7.11 (frames, button maps, notes, and its questions back), extracted from `Four-Track Recorder Design (2).zip` (`Four-Track Recorder v2.dc.html`). Read this for what every button, pad and jog does.
- `beat-library.json`: the 135 beats from the owner's Beat Mapper repo (branch `claude/eager-volta-gj2u76`, `src/cue/data/library.ts`), exported with every part and bar resolved (`tools/gen-seq-library.py` turns it into `core/ft/seq/LibraryData.cpp`). Lanes: k s h o c r t b w z y (kick, snare, hat, open hat, clap, rim, tom, bongo, cowbell, shaker, crash); steps: `X` accent, `x` hit, `g` ghost, `.` rest.
- Patterns are simplified interpretations inspired by the records and artists named (see the Beat Mapper audit reference); they are not affiliated with or endorsed by the original artists or rights holders.
