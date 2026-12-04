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
// The highest sample, in dBFS (-inf for silence)
double peak_db(const Pcm& p);
// A track brought to `target` LUFS (Wael 03/12: added albums much louder than the game's own music): lowered as much as needed;
// raised only as far as its highest sample stays at or under `ceiling` dBFS (no limiter: never a clipped or squeezed sound)
struct Norm {
    bool measured = false;           // false: left as it is (silence)
    bool capped = false;             // raised less than asked: its peak
    double lufs = 0, gain_db = 0;    // its loudness before, the gain applied
};
Norm normalize(Pcm& p, double target, double ceiling = -1.0);
// The game's own music level, integrated LUFS. Measured 03/12 on its 504 tracks (their streamed Vorbis media decoded by vgmstream,
// ffmpeg's ebur128, plus their banks' Volume): median -26.0 (Q1 -26.6, Q3 -25.6, 1.0 LU of spread); the template 70009018,
// whose bank every added track takes (no Volume in it), -26.8. Added albums measured -12.6 to -15.4: 11 to 14 LU louder
constexpr double kGameLufs = -26.0;
// The Wwise media of these samples
std::vector<uint8_t> wem(const Pcm& p, Codec c);
// Bytes of the WEM header (everything before the samples) and of one block (ADPCM) or frame (PCM): the prefetch is cut on them
size_t wem_header_size();
size_t wem_block_bytes(const Pcm& p, Codec c);
size_t wem_block_frames(Codec c);

}  // namespace music_wem
