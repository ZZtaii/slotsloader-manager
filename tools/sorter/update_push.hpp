// SF6 OVERDRIVE MANAGER -- updates that arrive by themselves. The community server (Cloudflare Worker) tells every connected Manager
// when a new release is out, over a WebSocket: GET <base>/api/updates/ws sends {"type":"latest","version":"X.Y.Z"} on connect and
// again on each newer release; the Manager sends the text "ping" every 4 minutes and the server answers "pong". While the socket is
// down (offline, server restarting) the Manager reconnects with a growing wait (30 s to 10 min, plus jitter) and, meanwhile, asks
// GET <base>/api/updates/latest -> {"version":"X.Y.Z","published_at":<unix seconds>} (204: none) every 30 minutes.
//
// The thread only reports versions; the window decides (it reads that release's manifest, shows the update, notifies). Nothing is
// sent about the player: no id, no cookie, only the User-Agent. Base address: kUpdatesUrl, or SF6_MANAGER_UPDATES_URL (tests; http://
// or https://). SF6_MANAGER_UPDATES_SCALE=N (tests) divides every wait by N.
#pragma once

#include <memory>
#include <string>

#include <windows.h>

inline constexpr const char* kUpdatesUrl = "https://sf6-community.wael-hadjmouldi.workers.dev";

class UpdatePush {
public:
    // msg: posted to `target`. wParam 0: lParam is a new std::string, a version "X.Y.Z" the server says is the latest; wParam 1:
    // lParam is a new std::string, one line for the update log (the window frees it)
    void start(HWND target, UINT msg);
    void stop();                         // returns at once: the thread ends by itself (it never blocks the window)

    struct Shared;                       // the thread's state (update_push.cpp)

private:
    std::shared_ptr<Shared> s_;
};

// SF6_MANAGER_UPDATES_SCALE (1 when not set): the window divides its own retry wait by it too
double push_time_scale();
// "1.69.0": three numbers with dots, nothing else (what the window accepts from the network)
bool push_version_ok(const std::string& v);
// The "version" of a {"type":"latest","version":"..."} / {"version":...,"published_at":...} body ("" when none, or not a version)
std::string push_parse_version(const std::string& body);
