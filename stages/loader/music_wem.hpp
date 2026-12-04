#pragma once
// Audio files (MP3, Ogg Vorbis, WAV, FLAC) to Wwise media the game plays: decoded (dr_mp3, stb_vorbis, dr_wav, dr_flac: public
// domain / MIT-0, common/third_party), mixed down to stereo, resampled to 48 kHz, written as a Wwise IMA ADPCM .wem (or PCM).
//
// The WEM layouts are the ones the game played in the added-tracks tests (28/11, Music Player, streamed from a package):
//   ADPCM: RIFF/WAVE, fmt 0x0002 of 0x18 bytes, 4 bits, cbSize 6, 64 samples per block, the packed channel config at fmt+0x14;
//          a block is 0x24 bytes per channel, the channels one after the other; a channel's block = the header sample (s16),
//          the step index (u8), 0, then 63 nibbles (low nibble first) and one unused nibble. vgmstream decodes it as
//          "Audiokinetic Wwise 4-bit IMA ADPCM".
//   PCM:   fmt 0xFFFE of 0x18 bytes, 16-bit, cbSize 6, the packed channel config at fmt+0x14 (vgmstream: bit-identical).
#include <cstdint>
#include <string>
#include <vector>

namespace music_wem {

enum class Codec { Adpcm, Pcm };
constexpr uint32_t kPluginPcm = 0x00010001, kPluginAdpcm = 0x00020001;
inline uint32_t plugin_of(Codec c) { return c == Codec::Pcm ? kPluginPcm : kPluginAdpcm; }
inline const char* codec_label(Codec c) { return c == Codec::Pcm ? "PCM" : "ADPCM"; }

struct Pcm {
    uint32_t rate = 0;
    uint32_t channels = 0;
    std::vector<int16_t> s;              // interleaved
    size_t frames() const { return channels ? s.size() / channels : 0; }
};

// "MP3", "Ogg Vorbis", "WAV", "FLAC" from the first bytes, or "" (not one of them)
std::string audio_kind(const uint8_t* p, size_t n);
// By extension (lower case, with the dot): one of the four formats the loader takes as a track
bool audio_extension(const std::wstring& ext);
// Decodes any of the four to 16-bit interleaved samples; false (err set) when it cannot
bool decode(const uint8_t* p, size_t n, Pcm& out, std::string* err);
// More than two channels mixed down to stereo (front left / right, centre and the surrounds at -3 dB, LFE left out), mono made
// stereo; the whole track scaled down only if the mix clips
void to_stereo(Pcm& p);
// Resampled to `rate` (cubic interpolation); nothing when it is already at that rate
void resample(Pcm& p, uint32_t rate);
// Integrated loudness, ITU-R BS.1770-4 / EBU R128 (the measure of ffmpeg's ebur128 and libebur128): K-weighted (both filters
// from their analogue prototypes, any rate), 400 ms blocks every 100 ms, gated at -70 LUFS then 10 LU under the gated mean,
// the first two channels weighted 1 (more: weighted 1 too). False: every block under the gate (silence, under 400 ms)
bool loudness(const Pcm& p, double& lufs);
// Both levels in one pass: the integrated loudness (above) and the typical level, the median of the 3 s short-term loudness
// taken every 100 ms (gated at -70 LUFS and 20 LU under the integrated value). The level heard most of the time: for a steady
// track both are equal; for a dynamic one (classical music) the typical level is lower, its loud passages lifting the integrated
// value (Wael's classical album 04/12: up to 6 LU lower). False: as loudness()
struct Levels { double integrated = 0, typical = 0; };
bool levels(const Pcm& p, Levels& out);
// The highest sample, in dBFS (-inf for silence)
double peak_db(const Pcm& p);
// A track's typical level brought to `target` LUFS (Wael 03/12: added albums much louder than the game's own music; 04/12: matched
// on the level heard most of the time): lowered as much as needed; raised only as far as its highest sample stays at or under
// `ceiling` dBFS (no limiter: never a clipped or squeezed sound)
struct Norm {
    bool measured = false;           // false: left as it is (silence)
    bool capped = false;             // raised less than asked: its peak
    double lufs = 0, typical = 0;    // its integrated loudness and typical level before
    double gain_db = 0;              // the gain applied
};
Norm normalize(Pcm& p, double target, double ceiling = -1.0);
// The level of SF6's character themes, the reference Wael chose 04/12: the Music Player rows of the 32 playable characters
// (70012100 to 70012121, 70012169, 170, 175, 178, 182, 183, 188, 189, 191, 194). Their streamed media decoded by vgmstream,
// ffmpeg's ebur128, plus their banks' Volume: integrated median -24.9 (-26.9 to -22.7); their typical level equals it (median gap
// 0.0 LU: steady tracks, loudness range 2 to 8 LU). The game's 504 tracks: median -26.0. The template 70009018, whose bank every
// added track takes, has no Volume
constexpr double kThemesLevel = -24.9;
// The Wwise media of these samples
std::vector<uint8_t> wem(const Pcm& p, Codec c);
// Bytes of the WEM header (everything before the samples) and of one block (ADPCM) or frame (PCM): the prefetch is cut on them
size_t wem_header_size();
size_t wem_block_bytes(const Pcm& p, Codec c);
size_t wem_block_frames(Codec c);

}  // namespace music_wem
