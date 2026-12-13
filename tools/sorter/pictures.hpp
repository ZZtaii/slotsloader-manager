// SF6_ModSorter -- a mod's own picture: the screenshot its author put in the archive or the folder (the one a Fluffy-format
// modinfo.ini names, else the best named one, else the first), as a small picture ready to draw. See pictures.cpp.
#pragma once

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

struct IWICImagingFactory;

struct ModPicture {
    int w = 0, h = 0;
    std::vector<uint8_t> bgra;         // 32-bit BGRA rows from the top, opaque
};

// One per thread that loads pictures (it holds the thread's imaging factory: COM must be initialised on that thread).
class PictureLoader {
public:
    // work_dir: where an archive's picture is unpacked for a moment; cache_dir: the small pictures already made ("" : none kept)
    PictureLoader(const std::wstring& work_dir, const std::wstring& cache_dir);
    ~PictureLoader();
    PictureLoader(const PictureLoader&) = delete;
    PictureLoader& operator=(const PictureLoader&) = delete;

    // The picture of the mod at mod_path (a folder or an archive), its longer side at most max_side. False: it has none.
    bool load(const std::wstring& mod_path, int max_side, ModPicture& out);
    // The small pictures of an archive at each of the n sides kept in the cache now (one unpacking for all). False: none made
    // (no picture, not readable, emptied).
    bool make(const std::wstring& arc, const int* sides, int n);

private:
    IWICImagingFactory* wic_ = nullptr;
    std::wstring work_dir_, cache_dir_;
    int seq_ = 0;

    bool cached(const std::wstring& key, int max_side, ModPicture& out, bool& none);
    void keep(const std::wstring& key, int max_side, const ModPicture* pic);
    bool from_folder(const std::wstring& dir, int max_side, ModPicture& out);
    // out: the picture at sides[0]; by_list: hollow_archives.txt is believed too (a file just put in place is judged by its bytes)
    bool from_archive(const std::wstring& arc, const int* sides, int n, ModPicture& out, bool by_list);
};

// The archive readers are the loaders' own code (one archive at a time): held by whoever reads an archive
std::mutex& archive_mutex();

// An archive just put in place (an install, the red line's Reinstall) that the Slots Loader may empty on the disk once its
// bytes are in the pak (keep_pak.hpp): its small pictures made at once, at the sides the Installed page asks (256, and 384 on a
// scaled-up screen), while it is whole. An emptied archive is never read again, and its name, size and dates (the cache's key)
// stay as they were, so the pictures made now are the ones shown later. Any thread (COM initialised for the call when the
// thread has none). The work folder for the unpacking: pictures_set_work_dir (the process's own, main.cpp).
void pictures_set_work_dir(const std::wstring& dir);
void pictures_make_now(const std::wstring& arc);

// A mod renamed into another folder (the Installed page's N: costume_mods <-> costume_mods_nsfw): its name in the cache is made of
// its path, so the pictures already made follow it (an emptied archive could not make them again). old_key: pictures_key of the
// path it had, taken before the rename.
std::wstring pictures_key(const std::wstring& path);
void pictures_rekey(const std::wstring& old_key, const std::wstring& new_path);
