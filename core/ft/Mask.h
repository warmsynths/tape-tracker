#ifndef FT_MASK_H_
#define FT_MASK_H_

// Waveform bitmaps (plan D). Each Part's waveform is drawn once into a one-bit picture per lane
// size and kept in the display chip's graphics memory; the home screen then draws it with one
// command in the track colour. The pictures are 600 px wide (one column per pixel).
namespace ft
{
constexpr int kMaskW = 600;
constexpr int kMaskStride = kMaskW / 8; // bytes per row
constexpr int kMaskSizes = 3;           // 0 overview lane (Bloom row height), 1 focus lane, 2 strip
constexpr int kMaskHeight[kMaskSizes] = { 58, 250, 28 };
constexpr int kMaskBytes[kMaskSizes] = { kMaskStride * 58, 18752, kMaskStride * 28 }; // the focus one is padded to a multiple of 4
constexpr int kMaskOffset[kMaskSizes] = { 0, kMaskStride * 58, kMaskStride * 58 + 18752 };
constexpr int kMaskPerTrack = kMaskStride * 58 + 18752 + kMaskStride * 28; // 25,202 bytes
// Where the bitmaps start in the display chip's graphics memory: above the stock images (they end near
// 128,800) and below the picture viewer's area (350,000). 4 tracks of 25,202 bytes end at 300,808.
constexpr unsigned kMaskBase = 200000;
inline int maskSlot(int track, int size) { return track * kMaskSizes + size; }

// One more picture, shared by the pages that show a big waveform (Part Editor, Pad sample): 760 x 200,
// slot 12, only one page is open at a time. 19,000 bytes after the four tracks, ending at 319,808.
constexpr int kPageMaskSlot = 12;
constexpr int kPageMaskW = 760, kPageMaskH = 200;
constexpr int kPageMaskStride = kPageMaskW / 8;
// The Sound screen's pictures (SoundArt.h), after the page picture: slot 13 the dial ring (64 x 64), slots 14 to 25 the
// one-cycle shapes of the 12 patch tiles (64 x 16), slot 26 the note's waveform and slot 27 its envelope silhouette
// (376 x 48). 6,560 bytes from 319,808, ending at 326,368, below the picture viewer's area.
constexpr int kArtDialSlot = 13, kArtCycleSlot = 14, kArtNoteSlot = 26, kArtSilSlot = 27, kArtLastSlot = 27;
constexpr unsigned kArtBase = kMaskBase + 4u * kMaskPerTrack + 19000u;
inline unsigned maskAddress(int slot)
{
    if (slot < kPageMaskSlot) return kMaskBase + (unsigned)(slot / kMaskSizes) * kMaskPerTrack + (unsigned)kMaskOffset[slot % kMaskSizes];
    if (slot == kPageMaskSlot) return kMaskBase + 4u * kMaskPerTrack;
    if (slot == kArtDialSlot) return kArtBase;
    if (slot < kArtNoteSlot) return kArtBase + 512u + (unsigned)(slot - kArtCycleSlot) * 128u;
    return kArtBase + 2048u + (unsigned)(slot - kArtNoteSlot) * 2256u;
}
inline int maskStride(int slot) { return slot < kPageMaskSlot ? kMaskStride : (slot == kPageMaskSlot ? kPageMaskStride : (slot < kArtNoteSlot ? 8 : 47)); }
} // namespace ft

#endif /* FT_MASK_H_ */
