// SF6 OVERDRIVE MANAGER -- the Help section's pictures: not in the exe, downloaded on demand from the guide's website and cached.
// guide_pics.cpp. Each picture is <base>/img/<id>.jpg (the files of guide\site\img as they are); the pack in the exe says the sha256 and the
// size of each (guide.hpp PictureInfo). A downloaded or cached file is used only when its size and sha256 match, otherwise it is discarded and
// never decoded. HTTPS only, the updater's own HTTP code (update_net), at most 2 downloads at once on worker threads, a failed picture is
// tried once more at most (5 s later) in a session. The Manager's "Disable Online" is read from the game folder's online.json: on = no request.
#pragma once

#include <functional>
#include <string>

#include "guide.hpp"

namespace guide {

// The website of the guide. Cloudflare Pages, not created yet: set for real before the release (the only place the address is written).
constexpr const char* kPictureBase = "https://overdrive-guide.pages.dev";

enum class PicState { Ready, Loading, Failed, Refused };   // Refused: Disable Online is on (nothing was sent)

// cache_dir: the Manager's own data folder's subfolder for these files (named <sha256>.jpg); files that are not in the pack's list are
// deleted. online_allowed: asked (at most once a second) before a download starts; false = no request at all.
void pics_init(const std::wstring& cache_dir, std::function<bool()> online_allowed);

// Ready: *jpeg holds the verified bytes (from the cache, whose file is hashed again each time). Else a download is started when it may and the
// state says where it is. Never blocks.
PicState picture_get(const std::string& id, std::string* jpeg);

// Whether `data` is the file the pack describes: its size and its sha256
bool picture_verify(const std::string& data, const PictureInfo& info);

// reframework\data\sf6core\online.json of the game folder: {"disable_online": true}. Missing / unreadable = not disabled (the suite's rule).
bool online_disabled(const std::wstring& game_dir);

// --guide-selftest: the integrity path (a good file, a tampered one, a wrong size, a tampered cache file, the cache cleanup, online.json, the
// pack's list), offline. `say` gets one line per check; returns the number of failures.
int pics_selftest(const std::function<void(const std::string&)>& say);

}  // namespace guide
