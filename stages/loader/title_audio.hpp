#pragma once
// Title sounds the game cannot play converted to a Wwise media it plays: IMA ADPCM by default, PCM as an option (settings.json
// "title_sound_codec": "pcm"). The game's own bank structure and ids are kept: the pack's bank is rebuilt with the converted
// media under the same ids, and the game's event banks get the sounds' codec and in-memory size (SoundPatch, written in copies
// by the stage loader as for any adapted title bank). Two sources:
//   - a plain audio file (a WAV, an Ogg Vorbis, an MP3 or a FLAC) put in a title bank as a media, like the first "Alpha 3
//     Startup"'s 7.1 WAV (titleslots-17; ADPCM from a title bank played in game on 01/12);
//   - the pack's own title movie's audio track, when the pack's music bank cannot be used as it is (a Wwise media of another
//     size or codec, as our Vorbis re-encode of "Alpha 3 Startup" of 20/11) and the movie carries PCM audio: the track becomes
//     the music bank's longest such media; the other media that cannot be used, the narrator's included, become silence of
//     their own length (titleslots-18).
//
// Decoding and the WEM layouts are the added music's (music_wem.hpp: the layouts the game played in the added-tracks test of
// 28/11); what is title-specific here is telling a plain audio file from a Wwise media inside a bank, a movie's PCM track, and
// the bank rebuilt.
#include <cstdint>
#include <string>
#include <vector>
#include "music_wem.hpp"
#include "title_slots.hpp"

namespace title_audio {

using Codec = music_wem::Codec;
using Pcm = music_wem::Pcm;
using music_wem::kPluginAdpcm;
using music_wem::kPluginPcm;
using music_wem::plugin_of;
using music_wem::codec_label;
using music_wem::wem;                   // the Wwise media (a RIFF/WAVE .wem) of these samples in this codec

// What a media's bytes are: a plain audio file the game cannot play ("WAV", "Ogg Vorbis", "MP3", "FLAC"), or "" (a Wwise media:
// Vorbis 0xFFFF, Wwise PCM 0xFFFE of 0x18 bytes, Wwise ADPCM 0x0002, or something else not handled here).
std::string plain_audio_kind(const uint8_t* p, size_t n);
// Decodes a plain audio file (music_wem::decode) to 16-bit interleaved samples; false with `err` set when it cannot, or when the
// bytes are a Wwise media.
bool decode(const uint8_t* p, size_t n, Pcm& out, std::string* err);
// More than two channels mixed down to stereo (music_wem::to_stereo: front left / right, centre and the surrounds at -3 dB, LFE
// left out, scaled down only if the mix clips). Mono and stereo are left as they are.
void downmix_stereo(Pcm& p);
// A media's length from its header: Wwise Vorbis (its sample count), Wwise / plain PCM, Wwise ADPCM; false when not known.
bool media_length(const uint8_t* w, size_t n, uint64_t& frames, uint32_t& rate);
// Stereo silence of `frames` frames at `rate`.
Pcm silence(uint64_t frames, uint32_t rate);

// The audio track of a title movie (the RE Engine's .mov: a QuickTime / ISO media container). PCM in the container (QuickTime
// lpcm, sowt, twos, in24, in32, fl32, fl64, raw; ISO ipcm, fpcm) is decoded to 16-bit interleaved samples (Pcm). `what` says
// what was found ("PCM 24-bit 8 ch 48000 Hz 30.10 s", the codec of another track, why a track was not read).
enum class Track { None, Pcm, Other };   // None: no audio track (or not such a container); Other: an audio track not read
Track movie_track(const uint8_t* p, size_t n, Pcm& out, std::string* what);

struct Converted {
    bool ok = false;                     // every media to convert was converted (see convert_title_bank)
    std::vector<uint8_t> bank;           // the pack's bank with the converted media, same ids, same chunk order
    std::vector<title_slots::SoundPatch> patches;   // the event banks' sounds that play them: codec and size
    size_t media = 0;                    // media converted (plain audio, the movie's track, silences)
    bool movie_used = false;             // the movie's track is one of them
    size_t silenced = 0;                 // media replaced by silence of their own length
    std::vector<std::string> info;       // one line per media, for the log
    std::string why;                     // when !ok and the bank had something to convert: why it was not converted
};
// The pack's media bank against the game's event banks (`events`, as for check_title_bank): each media some sound plays that
// is plain audio is converted. Without `movie`, a media in a Wwise format must already be what its sounds play (codec and
// size), else the bank is not converted (ok false, why set); not converted either: a bank without plain audio (ok false, why
// empty). With `movie` (the pack's movie's track, stereo or mono, given when the pack's music bank cannot be used): each media
// some sound plays that cannot be played as it is becomes, in the music bank (`music_bank`), the longest of them the movie's
// track, and every other one silence of its own length. Never converted: a media played streamed, or by the pack's own event
// bank.
Converted convert_title_bank(const std::vector<uint8_t>& bank, const std::vector<title_slots::EventBank>& events, Codec c,
                             const Pcm* movie = nullptr, bool music_bank = false);

}  // namespace title_audio
