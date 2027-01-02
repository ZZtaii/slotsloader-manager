// SF6 OVERDRIVE MANAGER -- the window (Direct2D + DirectWrite, frameless, per-monitor DPI aware) and its offscreen render (--shot).
#pragma once

#include <string>
#include <vector>

struct UiOptions {
    std::wstring game_dir;             // "" when none was found
    std::wstring work_dir;             // the sorter's scratch folder
    std::vector<std::wstring> items;   // added at start (--items)
    std::wstring shot;                 // --shot <png>: render offscreen and exit, no window
    int select = -1;                   // --select N: the item selected (0 first; -1: the first)
    bool install = false;              // --install: place every ready item before the shot (tests: an installed row)
    std::vector<int> nsfw_yes;         // --nsfw N: NSFW Yes on item N (tests)
    std::vector<int> replace;          // --replace N: Replace on item N (tests)
    float width = 1180, height = 720;  // the window's size in DIPs (--size WxH)
    int lang_step = 0;                 // --lang-step N (tests): the Options tab's Language row pressed N times before the render
    int page = -1;                     // --page: 0 To install (sort), 1 Installed, 2 Options, 3 Crash report, 4 Home; -1: the
                                       // Home, or To install when files were given (--items, dropped on the exe's icon)
    bool home_list = false;            // --home choose (tests): the Home's list of mods open
    std::wstring choose;               // --choose all|<id>,<id>... (tests): the Home list's choice ("" : all of it)
    bool wait_game = false;
    bool tray = false;                 // --tray (Start with Windows): the window starts hidden, its icon near the clock            // --wait-game (tests): the Home's install asked while the game runs, waiting for it
    int category = 0;                  // --category N: the category selected there
    int running = -1;                  // --running 0|1|2: as if the game were not running / running / being started (tests); -1: look
    bool move = false;                 // --move (tests): N pressed on the Installed tab's selected picture before the render
    int tour = -1;                     // --tour N (tests): the tutorial at its step N (0..3)
    bool first_run = false;            // no settings.ini yet: this Manager's first start, the tutorial is shown
    bool maximized = false;            // --maximized (tests): the header's buttons as in a maximised window
    int update = 0;                    // --update check|checking|installing|install|downloading|self-downloading (tests): the
                                       // Options tab's updates rows after the check (1), as if looking up (2), as if installing
                                       // (3), after the suite's install (4), 42 % into the suite's download (5), the sorter's (6)
    std::wstring manifest;             // --manifest <file> (tests): the release's manifest read from a file, never installed
    std::wstring assets;               // --assets <folder> (tests, with --manifest): the sorter's own zip read there, which
                                       // is the one thing a manifest from a file installs (the exe that runs replaces itself)
    std::wstring crop;                 // --crop <series> (tests): the crop tool open on that series of music_mods
    std::wstring edit;                 // --edit <name> (tests): a new series' name being typed in the footer
    std::vector<std::wstring> series;  // --series N <name> (tests): music track N goes into that series
    bool send_after = false;           // --send (tests, with --make-report): the report sent once made (SF6CR_API / SF6CR_TOKEN)
    std::wstring report_out;           // --make-report <folder> (tests): the Crash report tab makes its zip there at start (no Explorer)
    bool drop_demo = false;            // --drop-demo (tests, with --items): the items placed and the Home's drop result shown
    bool home_news = false;            // --home news (tests): the Home's What's new screen
    std::wstring inst_demo;            // --inst-demo (tests, --shot): the Installed page's states, see ui.cpp
    int more_msg = 0;                  // --more-msg ok|fail (tests): the More page's answer to Check for updates
    std::wstring help_page, help_chapter;   // --help-page <id> / --help-chapter <id> (tests, --page help): the guide at that page / chapter's pages
    int help_ps = -1;                  // --help-pad xbox|ps (tests): the controller names; -1: the remembered one
    float help_scroll = 0;             // --help-scroll N (tests): the page scrolled by N
    int help_focus = -1, help_zoom = -1;   // --help-focus N (tests): the N-th link has the keys; --help-zoom N: the N-th picture full size
    float help_wait = 0;               // --help-wait S (tests, --shot): the guide's pictures waited for up to S seconds (downloaded from the site) before the shot
    std::wstring hint_layout;          // --hint-layout <KLID> (tests): the key hints drawn with that keyboard layout (00000409, 0000040C)
    double marquee = 0;                // --marquee S (tests, --shot): drawn S seconds after the cursor came (long names scrolled)
    int un_step = 0;                   // --uninstall-step N (tests, --shot, --page uninstall): the uninstall's questions, the first
                                       // one pressed N - 1 times on its first button (the flow, never the run)
    std::wstring un_rows;              // --uninstall-rows suite,manager,mods,everything,steam-on,steam-off (tests): the rows ticked
    int un_panel = 0;                  // --uninstall-panel progress|result|steam|manager (tests, a test folder, SF6_MANAGER_FAKE_BIN
                                       // and SF6_MANAGER_FAKE_STEAM set): the run's panels, the run made in line
    bool un_ref = false;               // --uninstall-remove-ref (tests, --uninstall-panel): the REFramework question answered Remove
    int hb_row = -1;                   // --hb-row N (tests, --page hitboxes): the keys in the colour panel, on its row N (0 Hue,
                                       // 1 Saturation, 2 Brightness, 3 Fill Opacity, 4 Outline Thickness, 5 Reset; 6: the Reset
                                       // All question instead);
                                       // --select N: the box kind's row
    bool ref_question = false;         // --ref-question (tests, --page home --update 1 --manifest --assets): the install's
                                       // REFramework question, when the game folder's dinput8.dll is not the release's
};

int run_window(const UiOptions& o);
// --tray-test: the icon near the clock added and taken away at once (well under a second); 0 when both worked
int run_tray_test();
int run_shot(const UiOptions& o);
