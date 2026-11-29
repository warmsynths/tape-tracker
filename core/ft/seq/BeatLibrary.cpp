#include "BeatLibrary.h"

namespace ft
{
namespace seq
{
const uint8_t kLaneVoice[kLanes] = { Kick, Snare, Hat, Open, Clap, Rim, Tom1, Conga, Bell, Shaker, OpenAlt };

void Pattern::clear()
{
    *this = Pattern();
    // a kit voice that sits a touch ahead or behind, the way a real player does
    voice[Hat].push = -3; voice[HatAlt].push = -3; voice[Open].push = -2;
    voice[Snare].push = 4; voice[SnareAlt].push = 4; voice[Clap].push = 3;
    voice[Kick].push = 0;
    part[Main].bars = 1;
}

static int barOffset(const BeatInfo& b, PartId part)
{
    int off = b.firstBar;
    for (int i = 0; i < (int)part; i++) off += b.bars[i];
    return off;
}

Strength beatStep(int index, PartId part, int bar, int lane, int step)
{
    if (index < 0 || index >= kBeatCount || lane < 0 || lane >= kLanes || step < 0 || step > 15) return Rest;
    const BeatInfo& b = kBeats[index];
    if (bar < 0 || bar >= b.bars[part]) return Rest;
    return (Strength)((kBars[barOffset(b, part) + bar][lane] >> (2 * step)) & 3);
}

void loadBeat(int index, Pattern& p)
{
    p.clear();
    if (index < 0 || index >= kBeatCount) return;
    const BeatInfo& b = kBeats[index];
    int n = 0;
    for (; n < 23 && b.name[n] != 0; n++) p.name[n] = b.name[n];
    p.name[n] = 0;
    p.bpm = b.bpm;
    p.swing = b.swing < 50 ? 50 : b.swing;
    p.beat = (uint8_t)index;
    p.fillEvery = 0;
    for (int part = 0; part < kParts; part++)
    {
        PartData& d = p.part[part];
        d.bars = b.bars[part];
        for (int bar = 0; bar < b.bars[part]; bar++)
            for (int lane = 0; lane < kLanes; lane++)
            {
                const uint32_t w = kBars[barOffset(b, (PartId)part) + bar][lane];
                for (int s = 0; s < 16; s++)
                {
                    const int st = (int)((w >> (2 * s)) & 3);
                    if (st != 0) d.steps[kLaneVoice[lane]][bar * 16 + s].setStrength((Strength)st);
                }
            }
    }
}
} // namespace seq
} // namespace ft
