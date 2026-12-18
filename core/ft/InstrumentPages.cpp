// The Instrument Sequencer rebuild's own screens, drawn from the live Claude Design canvas
// (https://claude.ai/code/artifact/05dae240-01e1-4bf4-9024-8a9cb3d80e68, "Instrument Sequencer.dc.html",
// frame H1/H2). Stage 1 of the plan: only the empty-bank state is real yet - no machine has been
// picked for any of the 8 slots, since that flow (frame I1) and the machines' own sequencers are
// later stages. Reached for now from Main with the otherwise-unused Song key (App::key()).
#include "App.h"
#include "Pen.h"

namespace ft
{
const seq::Instrument& App::instrumentAt(int slot) const
{
    static const seq::Instrument kEmpty; // Hal has no storage for this slot (yet, or on this build): read as empty
    seq::Instrument* p = hal.instrument(slot);
    return p != nullptr ? *p : kEmpty;
}

void App::drawInstrumentHome(Pen& p) const
{
    const Palette& c = pal;
    p.text(16, 9, "Instrument Sequencer", F17B, c.text);

    for (int i = 0; i < seq::kInstruments; i++)
    {
        const seq::Instrument& ins = instrumentAt(i);
        const int x = i * 100 + 4;
        // Stage 1: every slot is empty (picking a machine is a later stage), so only that state is real.
        (void)ins;
        char n[8]; fmt(n, sizeof n, "%d", i + 1);
        p.round(x, 44, 92, 342, mixColor(c.bg, c.text, 4), 16);
        p.dot(x + 22, 66, 12, mixColor(c.bg, c.text, 20));
        p.textMid(x + 10, 24, 50, n, F14B, c.text);
        p.text(x + 40, 50, "Empty", F14B, c.dim);
        char press[16]; fmt(press, sizeof press, "Press %s", n);
        p.text(x + 10, 159, press, F14B, c.text);
        p.text(x + 10, 179, "to pick a", F12, c.dim);
        p.text(x + 10, 195, "machine", F12, c.dim);
        // the faint 4x8 step-grid texture an empty slot still shows, matching the design
        for (int j = 0; j < 32; j++)
            p.rect(x + 6 + (j & 7) * 10 + ((j & 7) >= 4 ? 2 : 0), 116 + (j >> 3) * 10, 8, 8, mixColor(c.bg, c.text, 8));
    }

    p.text(16, 396, "Instrument Sequencer preview, stage 1 of the rebuild - the 8 slots are real.", F14B, c.text);
    p.text(16, 418, "Picking a machine for a slot (B1 to B8) comes in the next stage.", F12, c.dim);

    const char* labels[8] = { "Empty", "Empty", "Empty", "Empty", "Empty", "Empty", "Empty", "Empty" };
    p.buttons(labels);
}
} // namespace ft
