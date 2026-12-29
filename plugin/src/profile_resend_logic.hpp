// SF6 Slots -- the fighter profile asked for again between sets. Pure logic, no game access (plugin/tests); the game side is
// costumes.cpp ("the fighter profile asked for again").
//
// The game uploads Battle Settings (which outfit and colour each character wears online) when Battle Settings closes; at the login
// it does not (the user's logs, 30/12/2026: no profile built there). Random draws the next set's outfit when a set begins, so a game outfit the account owns reaches the save
// but not the server before the next opponent is found: the match holds the outfit of the last profile and the opponent sees
// that one (TZ 28/12/2026: sets in one Custom Room). Here:
//   - Ledger: what the last profile that went out held per character, against what the save would send now.
//   - upload_shape: the game's own upload, app.TemporarilyDataManager.UploadData, the one call we make. Until 30/12/2026 this asked
//     app.FighterProfileSyncManager.RequestUpdateFighterProfile, which sends other things (PostFighterProfileParameterSetIn: the
//     avatar's parameters and the play time, no outfit at all): it could not work.
//   - Asker: when to ask. Once a set is over and never while one runs, never with Battle Settings open, one ask at a time, in
//     real time (not frames), and not at all any more once asking did nothing.
// Everything not known means "do nothing". It can only change what the server is told, never what this PC wears: the set still
// wears what random_logic.hpp bind_set decides from what the match holds, so an ask that comes too late leaves the set as it was
// before this existed.
#pragma once

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace slots::resend {

// settings.json "resend_profile". Off (missing, false, any other value): nothing is hooked, learned or asked, the plugin is as it was
// before this existed. Log ("log"): watched and told in the log, never asked. On (true; missing with "online_outfit": "Random", which
// is nothing without it).
enum class Mode : uint8_t { Off, Log, On };
inline Mode mode_of(bool is_bool, bool b, const std::string& text) {
    if (is_bool) return b ? Mode::On : Mode::Off;
    return text == "log" ? Mode::Log : Mode::Off;
}

struct Worn {
    int cos = -1, col = -1;
    bool operator==(const Worn& o) const { return cos == o.cos && col == o.col; }
    bool operator!=(const Worn& o) const { return !(*this == o); }
};
using Save = std::map<int, Worn>;   // per fighter id: what the save sends for it

class Ledger {
public:
    static constexpr uint64_t kPair = 10000;   // ms between a profile built and the call that sends it, at most (either order)
    static constexpr uint64_t kSame = 1000;    // ms after a profile counted: a call seen then is one more part of the same sending
    // The game builds a profile's body: it holds `save`. It counts once a call that sends it is seen; built only, it never left.
    // True: it counts now (that call came first and builds it itself).
    bool built(const Save& save, uint64_t now) {
        m_built = save;
        m_built_at = now;
        m_have = true;
        return m_out_seen && now - m_out_at <= kPair ? commit(now) : false;
    }
    // The game sends (UploadData). True: the profile built a moment ago counts now
    bool going_out(uint64_t now) {
        if (!m_have && m_any && now - m_done_at < kSame) return false;   // (else the next profile built would count before it is sent)
        m_out_seen = true;
        m_out_at = now;
        return m_have && now - m_built_at <= kPair ? commit(now) : false;
    }
    bool any() const { return m_any; }
    // A match holds `w` for the player's `fid`. False: not the outfit the last profile sent (it came too late for that match, or
    // was not taken): what the server holds is not known from here on. The outfit only: a mirror changes the colour.
    bool match(int fid, const Worn& w) {
        auto it = m_sent.find(fid);
        if (!m_any || it == m_sent.end()) return true;
        if (it->second.cos == w.cos) { m_unsure.erase(fid); return true; }
        m_unsure.insert(fid);
        return false;
    }
    // The characters whose save the server does not hold. Before the session's first upload all of them: what it holds is an earlier
    // session's, not known here
    std::vector<int> due(const Save& now) const {
        std::vector<int> v;
        for (auto& [fid, w] : now) {
            auto it = m_sent.find(fid);
            if (it == m_sent.end() || it->second != w || m_unsure.count(fid)) v.push_back(fid);
        }
        return v;
    }
    const Worn* sent(int fid) const { auto it = m_sent.find(fid); return it == m_sent.end() ? nullptr : &it->second; }

private:
    bool commit(uint64_t now) { m_sent = m_built; m_unsure.clear(); m_have = m_out_seen = false; m_any = true; m_done_at = now; return true; }
    Save m_sent, m_built;
    std::set<int> m_unsure;
    uint64_t m_built_at = 0, m_out_at = 0, m_done_at = 0;
    bool m_any = false, m_have = false, m_out_seen = false;
};

// The game's upload, UploadData(success, error, the Custom Room's answer, the Battle Hub's answer): the one shape known. Anything
// else is not called. Once the server took the settings it tells the Custom Room or the Battle Hub the player is in.
inline bool upload_shape(bool is_static, const std::vector<std::string>& params, const std::string& returns) {
    if (is_static || params.size() != 4 || returns != "System.Void") return false;
    for (const std::string& p : params) if (p.rfind("System.Action`1<", 0) != 0) return false;
    return params[0].find("PostFighterBattleSettingsEditOut") != std::string::npos;
}

class Asker {
public:
    static constexpr uint64_t kAfterSet = 500, kAfterTitle = 3000, kAfterSetting = 1000;   // ms from the event to the first try
    static constexpr uint64_t kRetry = 500;          // between two tries while the game's settings are on their way
    static constexpr uint64_t kWindow = 60000;       // the tries end then
    static constexpr uint64_t kGap = 10000;          // between two asks, at least
    static constexpr uint64_t kAnswer = 60000;       // a profile asked for may take that long to go out
    static constexpr int kInARow = 3, kInAll = 6, kAsks = 200;   // failures in a row, in all, and asks: then none any more

    // An online set of the player's own begins (its fighters' files are asked for)
    void set_begins() { m_set = true; m_late = m_waiting; }   // (asked, and the next match is made already: too late for it)
    // The flow of the player's online match ended: the set is over, rematches and all
    void set_over(uint64_t now) { m_set = false; arm(now + kAfterSet, "a set is over"); }
    // The title screen was left. Only the first time in a session is the login (the game destroys it when a battle loads too)
    void title_left(uint64_t now) { if (!m_title) { m_title = true; arm(now + kAfterTitle, "the title screen was left"); } }
    void setting_changed(uint64_t now) { arm(now + kAfterSetting, "what others see changed"); }

    enum class Do { Nothing, Later, Ask };
    // Is there anything for the frame to do? (a set running or Battle Settings open: no, the event that ends it wakes it)
    bool active(bool menu) const { return m_waiting || (m_from && !m_set && !menu && !stopped()); }
    // Nothing asked for is on its way, nothing is left to ask
    bool idle() const { return !m_waiting && (!m_from || stopped()); }
    // Before looking at the save: is it the moment to?
    bool moment(uint64_t now, bool menu) {
        if (!m_from || m_set || menu) return false;
        if (stopped()) { m_from = 0; return false; }
        if (m_waiting || now < m_from || (m_tried && now - m_tried < kRetry) || (m_asked && now - m_asked < kGap)) return false;
        m_tried = now;
        if (!m_since) m_since = now;
        return true;
    }
    // `due`: the save holds something the server does not. `queue`: 1 the game has its settings from the server and none is on the
    // way, 0 not yet, -1 not known. `usable`: a way to ask.
    Do decide(uint64_t now, bool due, int queue, bool usable) {
        if (!due || !usable || queue < 0) { drop(); return Do::Nothing; }
        if (queue == 0) {
            if (now - m_since <= kWindow) return Do::Later;
            drop();
            return Do::Nothing;
        }
        drop();
        m_waiting = true;
        m_asked = now;
        ++m_asks;
        return Do::Ask;
    }
    const char* why() const { return m_why; }
    bool in_set() const { return m_set; }

    bool waiting() const { return m_waiting; }        // asked, no profile gone out since
    // A profile went out: the one asked for, if one was
    bool went_out() {
        if (!m_waiting) return false;
        m_waiting = false;
        if (m_late) failed(); else m_judge = true;
        m_late = false;
        return true;
    }
    // True: nothing went out for the ask in time
    bool too_long(uint64_t now) {
        if (!m_waiting || now - m_asked <= kAnswer) return false;
        m_waiting = m_late = false;
        failed();
        return true;
    }
    // The next match after an ask that went out holds what it sent, or does not
    void match(bool as_sent) {
        if (!m_judge) return;
        m_judge = false;
        if (as_sent) { m_row = 0; ++m_worked; } else failed();
    }
    bool stopped() const { return m_row >= kInARow || m_all >= kInAll || m_asks >= kAsks; }
    int asks() const { return m_asks; }
    int worked() const { return m_worked; }

private:
    void arm(uint64_t from, const char* why) { m_from = from; m_since = 0; m_why = why; }
    void drop() { m_from = 0; m_since = 0; }
    void failed() { ++m_row; ++m_all; }
    uint64_t m_from = 0, m_since = 0, m_tried = 0, m_asked = 0;   // 0: not set
    bool m_set = false, m_title = false, m_waiting = false, m_judge = false, m_late = false;
    int m_row = 0, m_all = 0, m_asks = 0, m_worked = 0;
    const char* m_why = "";
};

}  // namespace slots::resend
