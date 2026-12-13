// SF6 OVERDRIVE MANAGER -- the player's guide of the Help section: its 14 languages and its pictures are in the exe (one RCDATA resource,
// build\guide.pack, made by guide_pack.py from guide\site), so the Manager's self-update (which replaces the exe only) carries them.
// guide.cpp: reads the pack, parses one language, marks of the texts, decodes a picture.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace guide {

struct Picture {
    std::string id, alt;
    bool ok = true;                    // false: no picture (the reader shows none)
};

struct Page {
    std::string id, title, what, tip;  // marked texts (see parse_marks)
    std::vector<Picture> img;
    std::vector<std::string> path, steps, see;
    std::vector<std::pair<std::string, std::string>> rows;
    int chapter = 0;                   // index in Doc::chapters
    int n = 0;                         // 1-based place in its chapter
    int flat = 0;                      // index in Doc::pages (the reading order: Previous / Next)
};

struct Chapter {
    std::string id, title, short_text, lang;   // lang: the chapter is written in that language when it is not the guide's own (not translated yet)
    std::vector<int> pages;                    // indexes in Doc::pages
};

struct Doc {
    std::string code, version;
    std::map<std::string, std::string> ui;     // the guide's own interface words (already translated): where, steps, rows, info, prev, next, ...
    std::vector<Chapter> chapters;
    std::vector<Page> pages;
    std::map<std::string, int> page_by_id, chapter_by_id;
    std::string word(const char* key) const;   // ui[key], "" when none
};

// The guide's code for the Manager's language code (the same set: en fr it de es es-419 pt pl ru ar ja ko zh-Hans zh-Hant)
bool load(const std::string& code, Doc& out);
// What the pack says of a picture (the pictures themselves are downloaded, guide_pics.hpp): the sha256 and size of its file on the guide's
// website, and its width and height (the placeholder's aspect ratio)
struct PictureInfo {
    std::string sha256;
    int64_t size = 0;
    int w = 0, h = 0;
};
bool picture_info(const std::string& id, PictureInfo& out);
std::vector<std::string> picture_ids();     // every picture of the pack
std::vector<std::string> picture_hashes();  // their sha256 (the cache keeps these files only)

// A picture's JPEG bytes decoded to 32-bit BGRA rows from the top (opaque); false: not readable. Needs COM on the calling thread.
bool decode_picture(const std::string& jpeg, int& w, int& h, std::vector<uint8_t>& bgra);

// A marked text as drawn: the plain wide text and its marked spans (offsets in that text)
//   [[word]] a word of the game's screens, {k:R} a key, {p:X} a controller button, **bold**, [text](#page-id) a link to a page (or a chapter)
//   or [text](https://...) to the web
enum class Mark { Bold, Term, Key, Pad, Link };
struct Span {
    Mark kind;
    size_t from = 0, len = 0;
    std::string target;                // Link: "#id" or the address
    bool bold = false;                 // inside **...**
};
struct Rich {
    std::wstring text;
    std::vector<Span> spans;
};
// ps: the controller buttons with PlayStation names (else Xbox names), as the reader's pad()
Rich parse_marks(const std::string& utf8, bool ps);
std::wstring plain_text(const std::string& utf8);   // the same without marks (titles, search)

}  // namespace guide
