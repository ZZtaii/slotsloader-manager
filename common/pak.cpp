#include "pak.hpp"
#include <cstring>
#include <cctype>
#include <cstdlib>
#include <atomic>
#include <algorithm>
#include <stdexcept>
#include <io.h>

#define NOMINMAX
#include <windows.h>
#include <winioctl.h>

// -- Third-party forward declarations (avoids including huge headers) ---------

// zstd (zstddeclib.c -- decode only)
extern "C" {
size_t ZSTD_decompress(void* dst, size_t dstCapacity,
                       const void* src, size_t compressedSize);
unsigned    ZSTD_isError(size_t code);
const char* ZSTD_getErrorName(size_t code);
// streaming, for read_head()
typedef struct ZSTD_DCtx_s ZSTD_DCtx;
typedef struct { const void* src; size_t size; size_t pos; } ZSTD_inBuffer;
typedef struct { void* dst; size_t size; size_t pos; } ZSTD_outBuffer;
ZSTD_DCtx*  ZSTD_createDCtx(void);
size_t      ZSTD_freeDCtx(ZSTD_DCtx* dctx);
size_t      ZSTD_decompressStream(ZSTD_DCtx* zds, ZSTD_outBuffer* output, ZSTD_inBuffer* input);
}

// miniz (miniz.h / miniz.c)
#include "miniz.h"
#include "build_progress.hpp"

// ============================================================================
// Murmur3  (x86-32, seed 0xFFFFFFFF)
// ============================================================================

static inline uint32_t rotl32(uint32_t x, int r) {
    return (x << r) | (x >> (32 - r));
}

static uint32_t murmur3_32(const void* data, size_t len, uint32_t seed) {
    auto p = static_cast<const uint8_t*>(data);
    const uint32_t c1 = 0xCC9E2D51;
    const uint32_t c2 = 0x1B873593;
    uint32_t h1 = seed;

    size_t nblocks = len / 4;
    for (size_t i = 0; i < nblocks; i++) {
        uint32_t k1;
        std::memcpy(&k1, p + i * 4, 4);           // little-endian on x86
        k1 *= c1; k1 = rotl32(k1, 15); k1 *= c2;
        h1 ^= k1;
        h1 = rotl32(h1, 13);
        h1 = h1 * 5 + 0xE6546B64;
    }

    const uint8_t* tail = p + nblocks * 4;
    uint32_t k1 = 0;
    switch (len & 3) {
        case 3: k1 ^= uint32_t(tail[2]) << 16; [[fallthrough]];
        case 2: k1 ^= uint32_t(tail[1]) << 8;  [[fallthrough]];
        case 1: k1 ^= uint32_t(tail[0]);
                k1 *= c1; k1 = rotl32(k1, 15); k1 *= c2;
                h1 ^= k1;
    }

    h1 ^= uint32_t(len);
    h1 ^= h1 >> 16; h1 *= 0x85EBCA6B;
    h1 ^= h1 >> 13; h1 *= 0xC2B2AE35;
    h1 ^= h1 >> 16;
    return h1;
}

// ============================================================================
// pak_path_hash
// ============================================================================

static std::wstring normalize_path(std::wstring_view path) {
    // Trim whitespace
    size_t s = 0, e = path.size();
    while (s < e && (path[s] == L' ' || path[s] == L'\t' ||
                     path[s] == L'\r' || path[s] == L'\n'))
        ++s;
    while (e > s && (path[e-1] == L' ' || path[e-1] == L'\t' ||
                     path[e-1] == L'\r' || path[e-1] == L'\n'))
        --e;

    std::wstring p(path.substr(s, e - s));

    // Backslash -> slash
    for (auto& c : p) if (c == L'\\') c = L'/';

    // Collapse double slashes
    std::wstring out;
    out.reserve(p.size());
    bool prev = false;
    for (wchar_t c : p) {
        if (c == L'/') {
            if (!prev) out += c;
            prev = true;
        } else {
            out += c;
            prev = false;
        }
    }
    return out;
}

uint64_t pak_path_hash(std::wstring_view path) {
    std::wstring p = normalize_path(path);

    // Lowercase copy
    std::wstring lo = p;
    for (auto& c : lo) c = towlower(c);
    uint32_t h_lo = murmur3_32(lo.data(), lo.size() * sizeof(wchar_t), 0xFFFFFFFF);

    // Uppercase copy
    std::wstring hi = p;
    for (auto& c : hi) c = towupper(c);
    uint32_t h_hi = murmur3_32(hi.data(), hi.size() * sizeof(wchar_t), 0xFFFFFFFF);

    return (uint64_t(h_hi) << 32) | h_lo;
}

uint64_t pak_path_hash(std::string_view path) {
    // For ASCII paths: widen byte-by-byte
    std::wstring wide;
    wide.reserve(path.size());
    for (char c : path) wide += static_cast<wchar_t>(static_cast<unsigned char>(c));
    return pak_path_hash(std::wstring_view(wide));
}

// ============================================================================
// PakReader
// ============================================================================

static constexpr uint32_t PAK_MAGIC  = 0x414B504B;  // 'KPKA'
static constexpr int      ENTRY_SIZE = 48;

#pragma pack(push, 1)
struct PakHeader {
    uint32_t magic;
    uint8_t  major;
    uint8_t  minor;
    int16_t  features;
    uint32_t count;
    uint32_t fingerprint;
};
static_assert(sizeof(PakHeader) == 16);

struct PakEntryDisk {
    uint32_t hash_lower;
    uint32_t hash_upper;
    int64_t  offset;
    int64_t  compressed_size;
    int64_t  decompressed_size;
    int64_t  attributes;
    int64_t  checksum;
};
static_assert(sizeof(PakEntryDisk) == 48);
#pragma pack(pop)

PakReader::~PakReader() { close(); }

bool PakReader::open(const char* path) {
    close();
    fp_ = std::fopen(path, "rb");
    if (!fp_) return false;

    PakHeader hdr{};
    if (std::fread(&hdr, 1, sizeof(hdr), fp_) != sizeof(hdr)) {
        close(); return false;
    }
    if (hdr.magic != PAK_MAGIC || hdr.major != 4) {
        close(); return false;
    }

    // (a damaged count: no memory is asked for a table the file cannot hold; the read below failed for such a file before)
    _fseeki64(fp_, 0, SEEK_END);
    size_ = _ftelli64(fp_);
    if (size_ < int64_t(sizeof(hdr) + uint64_t(hdr.count) * sizeof(PakEntryDisk)) || _fseeki64(fp_, sizeof(hdr), SEEK_SET) != 0) {
        close(); return false;
    }

    // Read full entry table in one shot
    std::vector<PakEntryDisk> table(hdr.count);
    size_t table_bytes = size_t(hdr.count) * sizeof(PakEntryDisk);
    if (std::fread(table.data(), 1, table_bytes, fp_) != table_bytes) {
        close(); return false;
    }

    entries_.reserve(hdr.count + hdr.count / 4); // ~25% slack for unordered_map
    // Turned-off rows (zeros over the hash) and the hashes around them (ZZtaii's Slotsloader fork 1.10.6, MIT)
    uint64_t last = 0;
    bool sorted = true;
    size_t open_from = 0;   // first of the turned-off rows whose next entry is not read yet
    for (uint32_t i = 0; i < hdr.count; i++) {
        auto& d = table[i];
        PakEntry e;
        e.hash_lower       = d.hash_lower;
        e.hash_upper       = d.hash_upper;
        e.offset            = d.offset;
        e.compressed_size   = d.compressed_size;
        e.decompressed_size = d.decompressed_size;
        e.attributes        = d.attributes;
        e.checksum          = d.checksum;
        const uint64_t h = e.combined_hash();
        entries_[h] = e;
        if (h == 0) { turned_off_.push_back({last, UINT64_MAX, e}); continue; }
        if (h < last) sorted = false;
        for (; open_from < turned_off_.size(); open_from++) turned_off_[open_from].before = h;
        last = h;
    }
    if (!sorted) turned_off_.clear();
    return true;
}

void PakReader::close() {
    if (fp_) { std::fclose(fp_); fp_ = nullptr; }
    entries_.clear();
    turned_off_.clear();
}

std::vector<const PakEntry*> PakReader::turned_off_candidates(uint64_t hash) const {
    std::vector<const PakEntry*> out;
    const bool note = asked_ && !asked_->quiet;
    if (hash == 0 || entries_.count(hash)) { if (note) asked_->off.emplace(hash, std::string()); return out; }
    for (auto& t : turned_off_)
        if (t.after < hash && hash < t.before) out.push_back(&t.e);
    if (note) {   // this table's rows only: the added paks are known by their own identity
        std::string rows;
        for (auto* e : out) { rows += std::to_string((long long)e->offset); rows += ','; }
        asked_->off.emplace(hash, rows);
    }
    for (auto* o : over_)
        for (auto* e : o->turned_off_candidates(hash)) out.push_back(e);
    return out;
}

std::vector<const PakEntry*> PakReader::turned_off_between(uint64_t hash, uint64_t& after, uint64_t& before) const {
    std::vector<const PakEntry*> out;
    after = 0; before = UINT64_MAX;
    if (hash == 0 || entries_.count(hash)) return out;
    for (auto& t : turned_off_)
        if (t.after < hash && hash < t.before) { out.push_back(&t.e); after = t.after; before = t.before; }
    return out;
}

std::vector<PakReader::TurnedOffPlace> PakReader::turned_off_places() const {
    std::vector<TurnedOffPlace> out;
    for (auto& t : turned_off_) {   // in the table's order: the rows of one place follow each other
        if (!out.empty() && out.back().after == t.after && out.back().before == t.before) out.back().rows++;
        else out.push_back({t.after, t.before, 1});
    }
    return out;
}

bool PakReader::overlay_turned_off(uint64_t hash) const {
    for (auto* o : over_) {
        uint64_t a, b;
        if (!o->turned_off_between(hash, a, b).empty() || o->overlay_turned_off(hash)) return true;
    }
    return false;
}

const PakEntry* PakReader::find(uint64_t hash) const {
    auto it = entries_.find(hash);
    if (asked_ && !asked_->quiet) asked_->found.emplace(hash, it != entries_.end());
    if (it != entries_.end()) return &it->second;
    for (auto* o : over_)
        if (auto* e = o->find(hash)) return e;
    return nullptr;
}

PakReader* PakReader::owner_of(const PakEntry& e) {
    for (auto* o : over_) {
        auto it = o->entries_.find(e.combined_hash());
        if (it != o->entries_.end() && &it->second == &e) return o;
        for (auto& t : o->turned_off_) if (&t.e == &e) return o;
    }
    return nullptr;
}

int PakReader::source_of(const PakEntry& e) const {
    auto it = entries_.find(e.combined_hash());
    if (it != entries_.end() && &it->second == &e) return 0;
    for (size_t i = 0; i < over_.size(); i++) {
        auto jt = over_[i]->entries_.find(e.combined_hash());
        if (jt != over_[i]->entries_.end() && &jt->second == &e) return int(i) + 1;
    }
    return -1;
}

std::vector<uint8_t> PakReader::read_raw(const PakEntry& e) {
    if (auto* o = owner_of(e)) return o->read_raw(e);
    if (!fp_) return {};
    if (e.compressed_size < 0 || e.compressed_size > size_) throw PakReadError(this, "an entry larger than the pak");
    std::vector<uint8_t> buf(size_t(e.compressed_size));
    _fseeki64(fp_, e.offset, SEEK_SET);
    std::fread(buf.data(), 1, buf.size(), fp_);
    return buf;
}

std::vector<uint8_t> PakReader::read(const PakEntry& e) {
    std::vector<uint8_t> raw = read_raw(e);
    if (e.compression() != 0 && e.decompressed_size != e.compressed_size
        && (e.decompressed_size < 0 || e.decompressed_size > (int64_t(1) << 32))) throw PakReadError(this, "an entry of an impossible size");
    try { return pak_decompress(std::move(raw), e.compression(), e.decompressed_size); }
    catch (const std::bad_alloc&) { throw; }   // (short of memory: not the pak's fault)
    catch (const std::exception& x) { throw PakReadError(this, x.what()); }
}

std::vector<uint8_t> PakReader::read_head(const PakEntry& e, size_t n) {
    if (auto* o = owner_of(e)) return o->read_head(e, n);
    if (!fp_ || e.compressed_size <= 0 || e.decompressed_size <= 0 || n == 0) return {};
    const int comp = e.compression();
    const bool stored = comp == 0 || e.compressed_size == e.decompressed_size;
    if (int64_t(n) > e.decompressed_size) n = size_t(e.decompressed_size);
    // The start of the stored data: the bytes themselves, or enough of the stream for its first block (a zstd block
    // is 128 KB at most, a deflate one gives its first bytes long before that)
    const int64_t want = stored ? int64_t(n) : int64_t(256 * 1024);
    std::vector<uint8_t> raw(size_t(e.compressed_size < want ? e.compressed_size : want));
    if (_fseeki64(fp_, e.offset, SEEK_SET) != 0) return {};
    raw.resize(std::fread(raw.data(), 1, raw.size(), fp_));
    if (stored) { if (raw.size() > n) raw.resize(n); return raw; }
    std::vector<uint8_t> out(n);
    if (comp == 2 || (comp & 0xF) == 2) {
        ZSTD_DCtx* d = ZSTD_createDCtx();
        if (!d) return {};
        ZSTD_inBuffer in{raw.data(), raw.size(), 0};
        ZSTD_outBuffer to{out.data(), out.size(), 0};
        bool bad = false;
        while (to.pos < to.size && in.pos < in.size) {
            const size_t r = ZSTD_decompressStream(d, &to, &in);
            if (ZSTD_isError(r)) { bad = true; break; }
            if (r == 0) break;   // the end of the frame
        }
        ZSTD_freeDCtx(d);
        if (bad) return {};
        out.resize(to.pos);
        return out;
    }
    if (comp == 1 || (comp & 0xF) == 1) {
        for (int bits : { -MZ_DEFAULT_WINDOW_BITS, MZ_DEFAULT_WINDOW_BITS }) {   // raw deflate, then with a zlib header
            mz_stream strm{};
            strm.next_in   = raw.data();
            strm.avail_in  = static_cast<unsigned int>(raw.size());
            strm.next_out  = out.data();
            strm.avail_out = static_cast<unsigned int>(out.size());
            if (mz_inflateInit2(&strm, bits) != MZ_OK) continue;
            const int rc = mz_inflate(&strm, MZ_SYNC_FLUSH);
            const size_t got = size_t(strm.total_out);
            mz_inflateEnd(&strm);
            if ((rc == MZ_OK || rc == MZ_STREAM_END || rc == MZ_BUF_ERROR) && got == out.size()) return out;
        }
        return {};
    }
    return {};
}

std::vector<uint8_t> pak_decompress(std::vector<uint8_t> raw, int comp, int64_t decompressed_size) {
    // Uncompressed
    if (comp == 0 || int64_t(raw.size()) == decompressed_size) {
        return raw;
    }

    std::vector<uint8_t> out(static_cast<size_t>(decompressed_size));

    // zstd (compression type 2, 0x82, etc.)
    if (comp == 2 || (comp & 0xF) == 2) {
        size_t ret = ZSTD_decompress(out.data(), out.size(),
                                     raw.data(), raw.size());
        if (ZSTD_isError(ret))
            throw std::runtime_error(std::string("zstd: ") +
                                     ZSTD_getErrorName(ret));
        out.resize(ret);
        return out;
    }

    // deflate (compression type 1, 0x81, etc.)
    if (comp == 1 || (comp & 0xF) == 1) {
        // Try raw deflate first (no zlib header)
        mz_stream strm{};
        strm.next_in   = raw.data();
        strm.avail_in  = static_cast<unsigned int>(raw.size());
        strm.next_out  = out.data();
        strm.avail_out = static_cast<unsigned int>(out.size());

        int rc = mz_inflateInit2(&strm, -MZ_DEFAULT_WINDOW_BITS);
        if (rc == MZ_OK) {
            rc = mz_inflate(&strm, MZ_FINISH);
            mz_inflateEnd(&strm);
        }

        if (rc == MZ_STREAM_END) {
            out.resize(strm.total_out);
            return out;
        }

        // Fallback: zlib format (with header)
        strm = {};
        strm.next_in   = raw.data();
        strm.avail_in  = static_cast<unsigned int>(raw.size());
        strm.next_out  = out.data();
        strm.avail_out = static_cast<unsigned int>(out.size());

        rc = mz_inflateInit(&strm);
        if (rc == MZ_OK) {
            rc = mz_inflate(&strm, MZ_FINISH);
            mz_inflateEnd(&strm);
        }

        if (rc == MZ_STREAM_END) {
            out.resize(strm.total_out);
            return out;
        }

        throw std::runtime_error("deflate decompression failed");
    }

    // Unknown compression -- try zstd as fallback
    {
        size_t ret = ZSTD_decompress(out.data(), out.size(),
                                     raw.data(), raw.size());
        if (!ZSTD_isError(ret)) {
            out.resize(ret);
            return out;
        }
    }

    // Last resort: return raw
    return raw;
}

// ============================================================================
// PakWriter
// ============================================================================

// Cheap content signature: size, attributes and sampled bytes. Two blobs with the same signature
// are then compared in full before being shared, so a collision can never merge different data.
static uint64_t blob_signature(const std::vector<uint8_t>& b, int64_t attrib) {
    uint64_t h = 1469598103934665603ULL;
    auto mix = [&](uint8_t c) { h ^= c; h *= 1099511628211ULL; };
    uint64_t n = b.size();
    for (int i = 0; i < 8; ++i) mix(uint8_t(n >> (8 * i)));
    mix(uint8_t(attrib));
    size_t head = std::min<size_t>(b.size(), 4096);
    for (size_t i = 0; i < head; ++i) mix(b[i]);
    size_t tail = std::min<size_t>(b.size(), 4096);
    for (size_t i = b.size() - tail; i < b.size(); ++i) mix(b[i]);
    if (b.size() > 8192)
        for (size_t k = 1; k < 64; ++k) mix(b[(b.size() / 64) * k]);
    return h;
}

// blob_signature of an entry's stored bytes, read from the pak: the same bytes in the same order, only those it samples
bool PakReader::stored_signature(const PakEntry& e, uint64_t& sig) {
    if (auto* o = owner_of(e)) return o->stored_signature(e, sig);
    if (!fp_ || e.compressed_size < 0 || e.offset < 0) return false;
    const uint64_t n = uint64_t(e.compressed_size);
    auto at = [&](uint64_t pos, uint8_t* dst, size_t k) {
        return k == 0 || (_fseeki64(fp_, e.offset + int64_t(pos), SEEK_SET) == 0 && std::fread(dst, 1, k, fp_) == k);
    };
    const size_t head = size_t(std::min<uint64_t>(n, 4096));
    std::vector<uint8_t> first(head), last(head);
    if (!at(0, first.data(), head) || !at(n - head, last.data(), head)) return false;
    uint64_t h = 1469598103934665603ULL;
    auto mix = [&](uint8_t c) { h ^= c; h *= 1099511628211ULL; };
    for (int i = 0; i < 8; ++i) mix(uint8_t(n >> (8 * i)));
    mix(uint8_t(e.attributes));
    for (uint8_t c : first) mix(c);
    for (uint8_t c : last) mix(c);
    if (n > 8192)
        for (uint64_t k = 1; k < 64; ++k) {
            uint8_t c = 0;
            if (!at((n / 64) * k, &c, 1)) return false;
            mix(c);
        }
    sig = h;
    return true;
}

PakWriter::~PakWriter() {
    if (upd_) undo_update();   // update_in_place without a write() that succeeded: the pak as it was (closes the handle)
    if (spill_) CloseHandle(HANDLE(spill_));   // FILE_FLAG_DELETE_ON_CLOSE: the spill file goes with it
    if (prev_) CloseHandle(HANDLE(prev_));
}

// ---------------------------------------------------------------------------------------------
// Update in place (update_in_place): the undo file and what applies it
// ---------------------------------------------------------------------------------------------
// <pak>.undo: "sf6-pak-undo-1\n", then one line each: the pak's size, its creation, last access and last write times
// (FILETIME, decimal), "<table bytes> <region bytes>", then the pak's header + table bytes (16 + count * 48). The region is
// the first data offset: what lies between the table and the data is zeros (checked), and the update only writes
// the header and the table, so undoing is: the old bytes back, zeros up to the region's end, the old size, the old dates.
static const char* const UNDO_MAGIC = "sf6-pak-undo-1\n";

static bool file_read_at(HANDLE h, uint64_t pos, void* dst, size_t n) {
    for (size_t got = 0; got < n;) {
        OVERLAPPED ov{};
        const uint64_t at = pos + got;
        ov.Offset = DWORD(at);
        ov.OffsetHigh = DWORD(at >> 32);
        const DWORD want = DWORD(std::min<size_t>(n - got, size_t(64) << 20));
        DWORD r = 0;
        if (!ReadFile(h, static_cast<uint8_t*>(dst) + got, want, &r, &ov) || r != want) return false;
        got += r;
    }
    return true;
}

static bool file_write_at(HANDLE h, uint64_t pos, const void* src, size_t n) {
    for (size_t done = 0; done < n;) {
        OVERLAPPED ov{};
        const uint64_t at = pos + done;
        ov.Offset = DWORD(at);
        ov.OffsetHigh = DWORD(at >> 32);
        const DWORD k = DWORD(std::min<size_t>(n - done, size_t(64) << 20));
        DWORD w = 0;
        if (!WriteFile(h, static_cast<const uint8_t*>(src) + done, k, &w, &ov) || w != k) return false;
        done += k;
    }
    return true;
}

static FILETIME ft_from(uint64_t v) { FILETIME f; f.dwLowDateTime = DWORD(v); f.dwHighDateTime = DWORD(v >> 32); return f; }
static uint64_t ft_to(const FILETIME& f) { return (uint64_t(f.dwHighDateTime) << 32) | f.dwLowDateTime; }

// The pak as it was: header + table, zeros to the end of the region, the old size, the old dates (the last call before the
// handle is closed: nothing written after it)
static bool undo_on_handle(HANDLE h, uint64_t old_size, const uint64_t times[3], const std::vector<uint8_t>& table, uint64_t region) {
    bool ok = file_write_at(h, 0, table.data(), table.size());
    if (region > table.size()) {
        std::vector<uint8_t> zeros(size_t(region - table.size()), 0);
        ok = file_write_at(h, table.size(), zeros.data(), zeros.size()) && ok;
    }
    FILE_END_OF_FILE_INFO eof{};
    eof.EndOfFile.QuadPart = LONGLONG(old_size);
    ok = SetFileInformationByHandle(h, FileEndOfFileInfo, &eof, sizeof(eof)) != 0 && ok;
    ok = FlushFileBuffers(h) != 0 && ok;
    const FILETIME c = ft_from(times[0]), a = ft_from(times[1]), w = ft_from(times[2]);
    ok = SetFileTime(h, &c, &a, &w) != 0 && ok;
    return ok;
}

bool pak_undo_apply(const char* pak_path) {
    const std::string up = std::string(pak_path) + ".undo";
    if (GetFileAttributesA(up.c_str()) == INVALID_FILE_ATTRIBUTES) return true;
    HANDLE uh = CreateFileA(up.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (uh == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER usz{};
    std::string txt;
    if (GetFileSizeEx(uh, &usz) && usz.QuadPart > 0 && usz.QuadPart < (256 << 20)) {
        txt.resize(size_t(usz.QuadPart));
        if (!file_read_at(uh, 0, txt.data(), txt.size())) txt.clear();
    }
    CloseHandle(uh);
    // header lines
    const size_t ml = std::strlen(UNDO_MAGIC);
    unsigned long long size = 0, c = 0, a = 0, w = 0, tl = 0, region = 0;
    size_t pos = ml;
    bool parsed = txt.compare(0, ml, UNDO_MAGIC) == 0;
    for (int line = 0; parsed && line < 5; ++line) {
        const size_t e = txt.find('\n', pos);
        if (e == std::string::npos) { parsed = false; break; }
        const std::string l = txt.substr(pos, e - pos);
        pos = e + 1;
        if (line == 0) parsed = std::sscanf(l.c_str(), "%llu", &size) == 1;
        else if (line == 1) parsed = std::sscanf(l.c_str(), "%llu", &c) == 1;
        else if (line == 2) parsed = std::sscanf(l.c_str(), "%llu", &a) == 1;
        else if (line == 3) parsed = std::sscanf(l.c_str(), "%llu", &w) == 1;
        else parsed = std::sscanf(l.c_str(), "%llu %llu", &tl, &region) == 2;
    }
    if (!parsed || tl < sizeof(PakHeader) || txt.size() - pos != tl || region < tl) return false;   // not ours: left alone
    HANDLE h = CreateFileA(pak_path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        if (GetLastError() == ERROR_FILE_NOT_FOUND || GetLastError() == ERROR_PATH_NOT_FOUND) { DeleteFileA(up.c_str()); return true; }
        return false;   // held by a program: the next call undoes it
    }
    LARGE_INTEGER cur{};
    bool ok = GetFileSizeEx(h, &cur) != 0;
    if (ok && uint64_t(cur.QuadPart) >= size) {   // smaller: it is not the pak this undo was made for (replaced since)
        const uint64_t times[3] = { c, a, w };
        std::vector<uint8_t> table(txt.begin() + pos, txt.end());
        ok = undo_on_handle(h, size, times, table, region);
    }
    ok = CloseHandle(h) != 0 && ok;
    if (ok) DeleteFileA(up.c_str());
    return ok;
}

void PakWriter::undo_update() {
    if (!upd_) return;
    upd_ = false;
    updated_ = false;
    const HANDLE h = HANDLE(spill_);
    if (h) {
        const bool ok = undo_on_handle(h, upd_old_size_, upd_times_, upd_old_table_, upd_first_data_);
        CloseHandle(h);
        if (ok) DeleteFileA((spill_pak_ + ".undo").c_str());   // else the undo file stays: pak_undo_apply puts it back at the next start
    }
    spill_ = nullptr;
    prev_ = nullptr;   // the same handle
}

void PakWriter::cancel_update() { undo_update(); }

bool PakWriter::commit_update() {
    if (!updated_ || spill_pak_.empty()) return true;
    const std::string up = spill_pak_ + ".undo";
    // Linux (Wine, Proton): on Btrfs a deletion may be lost in a power cut while files flushed after it are kept, and the undo file that is back
    // would cut the entries of textures emptied since out of the pak. A new name is on the disk once the file is flushed under it.
    static const bool wine = GetProcAddress(GetModuleHandleA("ntdll.dll"), "wine_get_version") != nullptr;
    if (wine && GetFileAttributesA(up.c_str()) != INVALID_FILE_ATTRIBUTES) {
        const std::string done = up + ".done";
        if (!MoveFileExA(up.c_str(), done.c_str(), MOVEFILE_REPLACE_EXISTING)) return false;
        HANDLE h = CreateFileA(done.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        const bool ok = h != INVALID_HANDLE_VALUE && FlushFileBuffers(h) != 0;
        if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
        DeleteFileA(done.c_str());   // (left behind by a power cut, it means nothing: the next update writes over it)
        return ok;
    }
    return DeleteFileA(up.c_str()) != 0 || GetFileAttributesA(up.c_str()) == INVALID_FILE_ATTRIBUTES;
}

bool PakWriter::give_back_unused(uint64_t* bytes, size_t* ranges, std::string* why) {
    if (bytes) *bytes = 0;
    if (ranges) *ranges = 0;
    auto say = [&](const char* m) { if (why) *why = m; return false; };
    if (!updated_ || spill_pak_.empty()) return say("the pak was not updated in place");
    // (an undo file still there puts the old table back at the next start: the data it names must stay)
    if (GetFileAttributesA((spill_pak_ + ".undo").c_str()) != INVALID_FILE_ATTRIBUTES) return say("its undo file is still there");
    HANDLE h = CreateFileA(spill_pak_.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return say("the pak cannot be opened for writing");
    BY_HANDLE_FILE_INFORMATION bi{};
    bool ok = GetFileInformationByHandle(h, &bi) != 0;
    const uint64_t size = (uint64_t(bi.nFileSizeHigh) << 32) | bi.nFileSizeLow;
    if (!ok || size != upd_new_size_ || bi.nNumberOfLinks != 1) { CloseHandle(h); return say("the pak is not the one this build wrote"); }
    DWORD ret = 0;
    DeviceIoControl(h, FSCTL_SET_SPARSE, nullptr, 0, nullptr, 0, &ret, nullptr);
    uint64_t total = 0;
    size_t count = 0;
    bool all = true;
    auto zero = [&](uint64_t a, uint64_t b) {
        if (b <= a) return;
        FILE_ZERO_DATA_INFORMATION z{};
        z.FileOffset.QuadPart = LONGLONG(a);
        z.BeyondFinalZero.QuadPart = LONGLONG(b);
        DWORD r = 0;
        if (DeviceIoControl(h, FSCTL_SET_ZERO_DATA, &z, sizeof(z), nullptr, 0, &r, nullptr)) { total += b - a; count++; }
        else all = false;
    };
    uint64_t cursor = upd_first_data_;
    for (auto& r : upd_live_) {
        zero(cursor, std::min(r.first, size));
        cursor = std::max(cursor, r.second);
    }
    zero(cursor, size);
    // the pak's dates stay what pak_sources.tsv and the registry noted
    FlushFileBuffers(h);
    const FILETIME c = bi.ftCreationTime, a = bi.ftLastAccessTime, w = bi.ftLastWriteTime;
    SetFileTime(h, &c, &a, &w);
    CloseHandle(h);
    if (bytes) *bytes = total;
    if (ranges) *ranges = count;
    if (!all) return say("some ranges could not be given back");
    return true;
}

bool PakWriter::update_in_place(const char* pak_path, std::unordered_map<std::string, SourceData> sources, uint64_t min_size,
                                uint64_t keep_in_memory, uint64_t max_dead, std::string* why) {
    auto say = [&](const std::string& m) { if (why) *why = m; };
    if (spill_ || prev_ || upd_) { say("the writer already has a file"); return false; }
    HANDLE h = CreateFileA(pak_path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        say("it cannot be opened for writing (error " + std::to_string(GetLastError()) + "), the game or another program holds it");
        return false;
    }
    auto fail = [&](const std::string& m) { CloseHandle(h); say(m); return false; };
    BY_HANDLE_FILE_INFORMATION bi{};
    if (!GetFileInformationByHandle(h, &bi)) return fail("its file information cannot be read");
    if (bi.nNumberOfLinks != 1) return fail("it has another link (a copy of its bytes somebody keeps): never edited");
    const uint64_t size = (uint64_t(bi.nFileSizeHigh) << 32) | bi.nFileSizeLow;
    PakHeader hdr{};
    if (size < sizeof(hdr) || !file_read_at(h, 0, &hdr, sizeof(hdr))) return fail("its header cannot be read");
    if (hdr.magic != PAK_MAGIC || hdr.major != 4 || hdr.features != 0) return fail("it is not a plain v4 pak");
    const uint64_t table_len = sizeof(PakHeader) + uint64_t(hdr.count) * ENTRY_SIZE;
    if (hdr.count > (1u << 24) || table_len > size) return fail("its table does not fit the file");
    std::vector<uint8_t> table(static_cast<size_t>(table_len), uint8_t(0));
    if (!file_read_at(h, 0, table.data(), table.size())) return fail("its table cannot be read");
    uint64_t first = size, live = 0;
    std::unordered_map<uint64_t, uint64_t> blobs;   // offset -> size
    for (uint32_t i = 0; i < hdr.count; ++i) {
        PakEntryDisk d;
        std::memcpy(&d, table.data() + sizeof(PakHeader) + size_t(i) * ENTRY_SIZE, sizeof(d));
        if (d.compressed_size <= 0) continue;
        if (d.offset < 0 || uint64_t(d.offset) < table_len || uint64_t(d.offset) + uint64_t(d.compressed_size) > size)
            return fail("an entry lies outside the pak");
        first = std::min<uint64_t>(first, uint64_t(d.offset));
        auto& b = blobs[uint64_t(d.offset)];
        b = std::max<uint64_t>(b, uint64_t(d.compressed_size));
    }
    for (auto& kv : blobs) live += kv.second;
    if (blobs.empty()) first = table_len;
    const uint64_t capacity = (first - sizeof(PakHeader)) / ENTRY_SIZE;
    if (capacity < hdr.count + 256u) return fail("its table has no free rows (" + std::to_string(capacity - std::min<uint64_t>(capacity, hdr.count)) + ")");
    if (size < first + live) return fail("its entries overlap");
    const uint64_t dead = size - first - live;
    if (dead > max_dead) return fail(std::to_string(dead >> 20) + " MB of it are unused (more than " + std::to_string(max_dead >> 20) + " MB)");
    // what lies between the table and the data must be zeros: the undo puts zeros back there
    {
        std::vector<uint8_t> gap(size_t(std::min<uint64_t>(first - table_len, uint64_t(4) << 20)));
        for (uint64_t at = table_len; at < first;) {
            const size_t k = size_t(std::min<uint64_t>(gap.size(), first - at));
            if (!file_read_at(h, at, gap.data(), k)) return fail("its free rows cannot be read");
            for (size_t j = 0; j < k; ++j) if (gap[j]) return fail("its free rows are not empty");
            at += k;
        }
    }
    // the undo file, on the disk before the pak is touched
    {
        char head[256];
        const uint64_t c = ft_to(bi.ftCreationTime), a = ft_to(bi.ftLastAccessTime), w = ft_to(bi.ftLastWriteTime);
        const int n = std::snprintf(head, sizeof(head), "%s%llu\n%llu\n%llu\n%llu\n%llu %llu\n", UNDO_MAGIC,
                                    (unsigned long long)size, (unsigned long long)c, (unsigned long long)a,
                                    (unsigned long long)w, (unsigned long long)table_len, (unsigned long long)first);
        const std::string up = std::string(pak_path) + ".undo", ut = up + ".tmp";
        HANDLE uh = CreateFileA(ut.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        bool ok = uh != INVALID_HANDLE_VALUE;
        if (ok) {
            ok = n > 0 && file_write_at(uh, 0, head, size_t(n)) && file_write_at(uh, size_t(n), table.data(), table.size())
                 && FlushFileBuffers(uh) != 0;
            ok = CloseHandle(uh) != 0 && ok;
        }
        ok = ok && MoveFileExA(ut.c_str(), up.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
        if (!ok) { DeleteFileA(ut.c_str()); return fail("its undo file cannot be written"); }
        upd_times_[0] = c; upd_times_[1] = a; upd_times_[2] = w;
    }
    {   // sparse: what the next updates leave out is given back to the disk (give_back_unused)
        DWORD ret = 0;
        DeviceIoControl(h, FSCTL_SET_SPARSE, nullptr, 0, nullptr, 0, &ret, nullptr);
    }
    spill_ = h;
    prev_ = h;   // the same handle: closed once (undo_update / write)
    prev_sources_ = std::move(sources);
    spill_pak_ = pak_path;
    spill_rows_ = uint32_t(std::min<uint64_t>(capacity, 0xFFFFFFFFu));
    spill_base_ = spill_end_ = size;
    spill_min_ = min_size;
    keep_in_memory_ = keep_in_memory;
    upd_ = true;
    upd_old_size_ = size;
    upd_old_table_len_ = table_len;
    upd_old_table_ = std::move(table);
    upd_first_data_ = first;
    upd_free_rows_ = uint32_t(capacity - hdr.count);
    upd_dead_before_ = dead;
    return true;
}

bool PakWriter::use_previous(const char* pak_path, std::unordered_map<std::string, SourceData> sources) {
    if (prev_) return true;
    // shared for deletion: the loader replaces or retires that pak once write() has closed it
    HANDLE h = CreateFileA(pak_path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    prev_ = h;
    prev_sources_ = std::move(sources);
    return true;
}

bool PakWriter::add_previous(uint64_t hash, const std::string& lasting) {
    if (!prev_ || lasting.empty()) return false;
    auto it = prev_sources_.find(lasting);
    if (it == prev_sources_.end()) return false;
    const SourceData& s = it->second;
    RawEntry e;
    e.hash = hash;
    e.attributes = s.attributes;
    e.decompressed_size = s.decompressed_size;
    e.size = s.size;
    e.sig = s.sig;
    e.prev_at = int64_t(s.offset);
    e.token = "s:" + lasting;
    previous_hits_++;
    previous_bytes_ += s.size;
    push_stored(std::move(e));
    return true;
}

std::vector<std::pair<std::string, PakWriter::SourceData>> PakWriter::lasting_sources() const {
    std::vector<std::pair<std::string, SourceData>> out;
    if (written_at_.size() != entries_.size()) return out;
    for (auto& [key, i] : lasting_) {
        const RawEntry& e = entries_[i];
        if (e.replaced) continue;   // its data is not the source's any more
        const size_t holder = e.alias >= 0 ? size_t(e.alias) : i;
        SourceData s;
        s.offset = uint64_t(written_at_[holder]);
        s.size = entries_[holder].size;
        s.attributes = e.attributes;
        s.decompressed_size = e.decompressed_size;
        s.sig = e.sig;
        out.push_back({key, s});
    }
    return out;
}

bool PakWriter::spill_to(const char* path, uint64_t min_size, uint64_t keep_in_memory) {
    if (spill_) return true;
    HANDLE h = CreateFileA(path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    // Sparse: write() gives back the space of what it has copied, so that the disk does not hold the
    // data three times (spill file, new pak, old pak) at the end
    DWORD ret = 0;
    DeviceIoControl(h, FSCTL_SET_SPARSE, nullptr, 0, nullptr, 0, &ret, nullptr);
    spill_ = h;
    spill_min_ = min_size;
    keep_in_memory_ = keep_in_memory;
    spill_end_ = 0;
    return true;
}

bool PakWriter::spill_into_pak(const char* pak_path, uint64_t min_size, uint64_t keep_in_memory, uint32_t rows) {
    if (spill_) return true;
    HANDLE h = CreateFileA(pak_path, GENERIC_READ | GENERIC_WRITE | DELETE, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    // Deleted with the last handle until write() has finished it: a build cut short leaves nothing
    FILE_DISPOSITION_INFO del{};
    del.DeleteFile = TRUE;
    if (!SetFileInformationByHandle(h, FileDispositionInfo, &del, sizeof(del))) {
        CloseHandle(h);
        DeleteFileA(pak_path);
        return false;
    }
    {   // sparse (see update_in_place)
        DWORD ret = 0;
        DeviceIoControl(h, FSCTL_SET_SPARSE, nullptr, 0, nullptr, 0, &ret, nullptr);
    }
    spill_ = h;
    spill_pak_ = pak_path;
    spill_rows_ = rows;
    spill_base_ = uint64_t(sizeof(PakHeader)) + uint64_t(rows) * ENTRY_SIZE;
    spill_min_ = min_size;
    keep_in_memory_ = keep_in_memory;
    spill_end_ = spill_base_;
    return true;
}

void PakWriter::store(RawEntry& e) {
    e.size = e.blob.size();
    if (!spill_ || given_back_ || e.blob.size() < spill_min_) return;
    if (kept_in_memory_ + e.blob.size() <= keep_in_memory_) { kept_in_memory_ += e.blob.size(); return; }
    const uint64_t at = spill_end_;
    for (size_t put = 0; put < e.blob.size();) {
        const uint64_t pos = at + put;
        OVERLAPPED ov{};
        ov.Offset = DWORD(pos);
        ov.OffsetHigh = DWORD(pos >> 32);
        const DWORD n = DWORD(std::min<size_t>(e.blob.size() - put, size_t(64) << 20));
        DWORD w = 0;
        if (!WriteFile(HANDLE(spill_), e.blob.data() + put, n, &w, &ov) || w != n) return;   // disk full: kept in memory
        put += n;
    }
    spill_end_ = at + e.blob.size();
    e.spill_at = int64_t(at);
    std::vector<uint8_t>().swap(e.blob);
}

bool PakWriter::read_stored(const RawEntry& o, uint64_t at, void* dst, size_t n) const {
    if (at + n > o.size) return false;
    if (in_memory(o)) {
        if (n) std::memcpy(dst, o.blob.data() + at, n);
        return true;
    }
    if (o.spill_at >= 0 && (uint64_t(o.spill_at) < given_back_ || !spill_)) return false;   // given back, or closed, by write()
    if (o.spill_at < 0 && !prev_) return false;   // closed by write()
    const HANDLE file = HANDLE(o.spill_at >= 0 ? spill_ : prev_);
    const uint64_t base = uint64_t(o.spill_at >= 0 ? o.spill_at : o.prev_at);
    for (size_t got = 0; got < n;) {
        const uint64_t pos = base + at + got;
        OVERLAPPED ov{};
        ov.Offset = DWORD(pos);
        ov.OffsetHigh = DWORD(pos >> 32);
        const DWORD want = DWORD(std::min<size_t>(n - got, size_t(64) << 20));
        DWORD r = 0;
        if (!ReadFile(file, static_cast<uint8_t*>(dst) + got, want, &r, &ov) || r != want) return false;
        got += r;
    }
    return true;
}

void PakWriter::stored_data(const RawEntry& o, std::vector<uint8_t>& out) const {
    if (in_memory(o)) { out = o.blob; return; }
    out.resize(size_t(o.size));
    if (!read_stored(o, 0, out.data(), out.size())) out.clear();
}

bool PakWriter::stored_equals(const RawEntry& o, const std::vector<uint8_t>& d) const {
    if (o.size != d.size()) return false;
    if (in_memory(o)) return d.empty() || std::memcmp(o.blob.data(), d.data(), d.size()) == 0;
    std::vector<uint8_t> buf(std::min<size_t>(d.size(), size_t(4) << 20));
    for (size_t at = 0; at < d.size(); at += buf.size()) {
        const size_t n = std::min(buf.size(), d.size() - at);
        if (!read_stored(o, at, buf.data(), n) || std::memcmp(buf.data(), d.data() + at, n) != 0) return false;
    }
    return true;
}

bool PakWriter::stored_equal(const RawEntry& a, const RawEntry& b) const {
    if (a.size != b.size) return false;
    if (a.prev_at >= 0 && a.prev_at == b.prev_at) return true;   // the same bytes of the previous pak
    if (in_memory(a)) return stored_equals(b, a.blob);
    if (in_memory(b)) return stored_equals(a, b.blob);
    const size_t chunk = size_t(std::min<uint64_t>(a.size, uint64_t(4) << 20));
    std::vector<uint8_t> x(chunk), y(chunk);
    for (uint64_t at = 0; at < a.size; at += chunk) {
        const size_t n = size_t(std::min<uint64_t>(chunk, a.size - at));
        if (!read_stored(a, at, x.data(), n) || !read_stored(b, at, y.data(), n)
            || std::memcmp(x.data(), y.data(), n) != 0) return false;
    }
    return true;
}

static uint64_t new_data_id() { static std::atomic<uint64_t> last{0}; return ++last; }

void PakWriter::push(RawEntry e) {
    mutations_++;
    e.data_id = new_data_id();
    by_hash_[e.hash] = entries_.size();
    e.size = e.blob.size();
    e.sig = blob_signature(e.blob, e.attributes);
    auto& same = by_sig_[e.sig];
    for (size_t idx : same) {
        const RawEntry& o = entries_[idx];
        if (o.size == e.size && o.attributes == e.attributes
            && o.decompressed_size == e.decompressed_size && stored_equals(o, e.blob)) {
            dedup_count_++;
            dedup_bytes_ += e.size;
            e.alias = int64_t(idx);
            std::vector<uint8_t>().swap(e.blob);
            entries_.push_back(std::move(e));
            return;
        }
    }
    same.push_back(entries_.size());
    store(e);
    entries_.push_back(std::move(e));
}

void PakWriter::push_stored(RawEntry e) {
    mutations_++;
    e.data_id = new_data_id();
    by_hash_[e.hash] = entries_.size();
    auto& same = by_sig_[e.sig];
    for (size_t idx : same) {
        const RawEntry& o = entries_[idx];
        if (o.size == e.size && o.attributes == e.attributes
            && o.decompressed_size == e.decompressed_size && stored_equal(o, e)) {
            dedup_count_++;
            dedup_bytes_ += e.size;
            e.alias = int64_t(idx);
            e.prev_at = -1;
            entries_.push_back(std::move(e));
            return;
        }
    }
    same.push_back(entries_.size());
    entries_.push_back(std::move(e));
}

bool PakWriter::add_same_source(uint64_t hash, const std::string& source) {
    auto it = by_source_.find(source);
    if (it == by_source_.end()) return false;
    const RawEntry& first = entries_[it->second];
    if (first.replaced) return false;   // its data is not the source's any more
    // What push() would do with that data: share the first entry of its signature that holds the same
    // data. The data is the one of the entry holding it for `first`: comparing needs no read of the source.
    const size_t holder = first.alias >= 0 ? size_t(first.alias) : it->second;
    auto sit = by_sig_.find(first.sig);
    if (sit == by_sig_.end()) return false;
    for (size_t idx : sit->second) {
        const RawEntry& o = entries_[idx];
        if (o.size != first.size || o.attributes != first.attributes
            || o.decompressed_size != first.decompressed_size) continue;
        if (idx != holder && !stored_equal(o, entries_[holder])) continue;
        RawEntry e;
        e.hash = hash;
        e.attributes = first.attributes;
        e.decompressed_size = first.decompressed_size;
        e.alias = int64_t(idx);
        e.size = first.size;
        e.sig = first.sig;
        e.token = first.token;
        mutations_++;
        by_hash_[hash] = entries_.size();
        dedup_count_++;
        dedup_bytes_ += e.size;
        source_hits_++;
        source_bytes_ += e.size;
        entries_.push_back(std::move(e));
        return true;
    }
    return false;   // no entry holds that data any more: read the source
}

void PakWriter::note_source(const std::string& source, const std::string& lasting) {
    if (entries_.empty()) return;
    by_source_[source] = entries_.size() - 1;
    if (!lasting.empty()) lasting_.push_back({lasting, entries_.size() - 1});
    if (!lasting.empty()) entries_.back().token = "s:" + lasting;
}

const PakWriter::RawEntry* PakWriter::find(uint64_t hash) const {
    if (read_log_) read_log_->push_back(hash);
    auto it = by_hash_.find(hash);
    return it == by_hash_.end() ? nullptr : &entries_[it->second];
}

std::vector<uint8_t> PakWriter::get(uint64_t hash) const {
    const RawEntry* e = find(hash);
    if (!e) return {};
    const RawEntry& src = (e->alias >= 0) ? entries_[size_t(e->alias)] : *e;
    std::vector<uint8_t> raw;
    stored_data(src, raw);
    return pak_decompress(std::move(raw), int(e->attributes & 0xFF), e->decompressed_size);
}

bool PakWriter::head(uint64_t hash, size_t n, std::vector<uint8_t>& out) const {
    const RawEntry* e = find(hash);
    if (!e || (e->attributes & 0xFF) != 0) return false;
    const RawEntry& src = (e->alias >= 0) ? entries_[size_t(e->alias)] : *e;
    out.resize(size_t(std::min<uint64_t>(n, src.size)));
    return read_stored(src, 0, out.data(), out.size());
}

bool PakWriter::range(uint64_t hash, uint64_t at, size_t n, std::vector<uint8_t>& out, uint64_t* total) const {
    const RawEntry* e = find(hash);
    if (!e || (e->attributes & 0xFF) != 0) return false;
    const RawEntry& src = (e->alias >= 0) ? entries_[size_t(e->alias)] : *e;
    if (total) *total = src.size;
    if (at > src.size || n > src.size - at) return false;
    out.resize(n);
    return read_stored(src, at, out.data(), n);
}

bool PakWriter::replace(uint64_t hash, std::vector<uint8_t> data) {
    auto it = by_hash_.find(hash);
    if (it == by_hash_.end()) return false;
    const size_t i = it->second;
    RawEntry& e = entries_[i];
    if (e.alias < 0) {
        // Other entries may share this entry's data: the first of them takes it over
        auto& same = by_sig_[e.sig];
        same.erase(std::remove(same.begin(), same.end(), i), same.end());
        int64_t heir = -1;
        for (size_t j = 0; j < entries_.size(); ++j) {
            if (entries_[j].alias != int64_t(i)) continue;
            if (heir < 0) {
                heir = int64_t(j);
                RawEntry& h = entries_[j];
                h.blob = std::move(e.blob);
                h.spill_at = e.spill_at;
                h.prev_at = e.prev_at;
                h.size = e.size;
                h.data_id = e.data_id;
                h.alias = -1;
                same.push_back(j);
            } else {
                entries_[j].alias = heir;
            }
        }
        if (heir < 0 && e.spill_at >= 0 && !spill_pak_.empty()) dead_bytes_ += e.size;   // stays in the pak, unused
    }
    mutations_++;
    e.token.clear();
    e.data_id = new_data_id();
    e.blob = std::move(data);
    e.attributes = 0;
    e.decompressed_size = int64_t(e.blob.size());
    e.alias = -1;
    e.spill_at = -1;
    e.prev_at = -1;
    e.replaced = true;
    e.sig = blob_signature(e.blob, e.attributes);
    store(e);
    return true;
}

// 128 bits of the data, two independent 64-bit mixes over its 8-byte words (content_token)
static void content_digest(const std::vector<uint8_t>& d, uint64_t& a, uint64_t& b) {
    a = 0x9E3779B97F4A7C15ULL ^ d.size();
    b = 0xC2B2AE3D27D4EB4FULL + d.size();
    size_t i = 0;
    auto mix = [&](uint64_t w) {
        a = (a ^ w) * 0xFF51AFD7ED558CCDULL; a ^= a >> 32;
        b = (b + w) * 0xC4CEB9FE1A85EC53ULL; b ^= b >> 29; b = (b << 13) | (b >> 51);
    };
    for (; i + 8 <= d.size(); i += 8) { uint64_t w; std::memcpy(&w, d.data() + i, 8); mix(w); }
    uint64_t t = 0;
    if (i < d.size()) { std::memcpy(&t, d.data() + i, d.size() - i); mix(t ^ 0xA5A5A5A5A5A5A5A5ULL); }
    a ^= a >> 33; a *= 0xC4CEB9FE1A85EC53ULL; a ^= a >> 29;
    b ^= b >> 31; b *= 0xFF51AFD7ED558CCDULL; b ^= b >> 33;
}

std::string PakWriter::content_token(uint64_t hash) const {
    auto it = by_hash_.find(hash);
    if (it == by_hash_.end()) return {};
    const RawEntry& e = entries_[it->second];
    if (!e.token.empty()) return e.token;
    const RawEntry& src = (e.alias >= 0) ? entries_[size_t(e.alias)] : e;
    std::vector<uint8_t> raw;
    stored_data(src, raw);
    uint64_t a = 0, b = 0;
    content_digest(raw, a, b);
    char buf[96];
    std::snprintf(buf, sizeof buf, "c:%016llx%016llx:%llx:%llx", (unsigned long long)a, (unsigned long long)b,
                  (unsigned long long)e.attributes, (unsigned long long)e.decompressed_size);
    e.token = buf;
    return e.token;
}

void PakWriter::add_raw(uint64_t hash, std::vector<uint8_t> blob,
                        int64_t attrib, int64_t decompressed_size) {
    RawEntry e;
    e.hash = hash; e.blob = std::move(blob); e.attributes = attrib;
    e.decompressed_size = decompressed_size;
    push(std::move(e));
}

void PakWriter::add_uncompressed(uint64_t hash, std::vector<uint8_t> data) {
    RawEntry e;
    e.hash = hash; e.attributes = 0; e.decompressed_size = int64_t(data.size());
    e.blob = std::move(data);
    push(std::move(e));
}

// Tests only: SF6_PAK_TEST_STOP=append | table ends the process right after the appended data / in the middle of the table
// of an update in place (read once)
static bool update_test_stop_wanted(const char* where) {
    static const std::string v = [] { char b[16] = {}; const DWORD n = GetEnvironmentVariableA("SF6_PAK_TEST_STOP", b, sizeof b); return n > 0 && n < sizeof b ? std::string(b) : std::string(); }();
    return v == where;
}
static void update_test_stop(const char* where) {
    if (update_test_stop_wanted(where)) TerminateProcess(GetCurrentProcess(), 77);
}

// spill_into_pak: the data not in the pak yet (held in memory, or in the previous pak) goes after the data already
// there, in entry order, then the header and the table at the start
bool PakWriter::write_in_place(bool durable) {
    const HANDLE f = HANDLE(spill_);
    std::vector<int64_t> offs(entries_.size(), 0);
    uint64_t end = spill_end_;
    for (size_t i = 0; i < entries_.size(); ++i) {
        const RawEntry& re = entries_[i];
        if (re.alias >= 0) continue;
        if (re.spill_at >= 0) { offs[i] = re.spill_at; continue; }
        if (upd_ && re.prev_at >= 0) { offs[i] = re.prev_at; continue; }   // already in this very file
        offs[i] = int64_t(end);
        end += re.size;
    }
    const size_t cap = size_t(16) << 20;
    std::vector<uint8_t> buf, chunk;
    buf.reserve(cap);
    uint64_t pos = spill_end_;
    auto put_at = [&](uint64_t at, const uint8_t* p, size_t k) {
        for (size_t done = 0; done < k;) {
            OVERLAPPED ov{};
            ov.Offset = DWORD(at + done);
            ov.OffsetHigh = DWORD((at + done) >> 32);
            const DWORD n = DWORD(std::min<size_t>(k - done, size_t(64) << 20));
            DWORD w = 0;
            if (!WriteFile(f, p + done, n, &w, &ov) || w != n) return false;
            done += n;
        }
        return true;
    };
    auto flush = [&]() {
        const bool ok = put_at(pos, buf.data(), buf.size());
        pos += buf.size();
        buf.clear();
        return ok;
    };
    auto put = [&](const uint8_t* p, size_t k) {
        if (buf.size() + k > cap && !flush()) return false;
        if (k >= cap) { const bool ok = put_at(pos, p, k); pos += k; return ok; }
        buf.insert(buf.end(), p, p + k);
        return true;
    };
    bool ok = true;
    const uint64_t to_write = end - spill_end_;   // build_progress.hpp: the bytes written here
    uint64_t reported = 0;
    for (size_t i = 0; i < entries_.size() && ok; ++i) {
        const RawEntry& re = entries_[i];
        if (re.alias >= 0 || re.size == 0 || re.spill_at >= 0 || (upd_ && re.prev_at >= 0)) continue;
        if (pos + buf.size() - spill_end_ >= reported + (uint64_t(16) << 20)) {
            reported = pos + buf.size() - spill_end_;
            build_progress::report("pak.write", reported, to_write);
        }
        if (in_memory(re)) { ok = put(re.blob.data(), re.blob.size()); continue; }
        if (chunk.empty()) chunk.resize(cap);
        for (uint64_t at = 0; at < re.size && ok; at += chunk.size()) {
            const size_t k = size_t(std::min<uint64_t>(chunk.size(), re.size - at));
            ok = read_stored(re, at, chunk.data(), k) && put(chunk.data(), k);
        }
    }
    ok = ok && flush() && pos == end;
    if (upd_) {   // the new data is on the disk before the table that names it
        ok = ok && FlushFileBuffers(f) != 0;
        update_test_stop("append");
    }

    // Header and table; the rows reserved past them stay zeros
    PakHeader hdr{};
    hdr.magic = PAK_MAGIC;
    hdr.major = 4;
    hdr.minor = 0;
    hdr.features = 0;
    hdr.count = uint32_t(entries_.size());
    hdr.fingerprint = 0;
    // update: the rows between the new count and the old one are zeroed
    const size_t table_rows = upd_ ? std::max<size_t>(entries_.size(), size_t((upd_old_table_len_ - sizeof(PakHeader)) / ENTRY_SIZE))
                                   : entries_.size();
    std::vector<uint8_t> table(sizeof(PakHeader) + table_rows * sizeof(PakEntryDisk));
    std::memcpy(table.data(), &hdr, sizeof(hdr));
    for (size_t i = 0; i < entries_.size(); ++i) {
        const RawEntry& re = entries_[i];
        const RawEntry& src = (re.alias >= 0) ? entries_[size_t(re.alias)] : re;
        PakEntryDisk d{};
        d.hash_lower        = uint32_t(re.hash & 0xFFFFFFFF);
        d.hash_upper        = uint32_t(re.hash >> 32);
        d.offset            = (re.alias >= 0) ? offs[size_t(re.alias)] : offs[i];
        d.compressed_size   = int64_t(src.size);
        d.decompressed_size = re.decompressed_size;
        d.attributes        = re.attributes;
        d.checksum          = 0;
        std::memcpy(table.data() + sizeof(PakHeader) + i * sizeof(PakEntryDisk), &d, sizeof(d));
    }
    if (upd_) {
        // the table is written in two halves when a test stops the build in the middle of it
        const size_t half = update_test_stop_wanted("table") ? table.size() / 2 : table.size();
        ok = ok && put_at(0, table.data(), half);
        if (ok && half != table.size()) { FlushFileBuffers(f); update_test_stop("table"); }
        ok = ok && put_at(half, table.data() + half, table.size() - half);
        ok = ok && FlushFileBuffers(f) != 0;
        if (ok) {   // done: nothing to undo any more (keep_undo_until_commit: once commit_update() is called)
            if (!keep_undo_) DeleteFileA((spill_pak_ + ".undo").c_str());
            upd_ = false;
            updated_ = true;
            upd_appended_ = end - upd_old_size_;
            std::unordered_set<uint64_t> seen;
            uint64_t live = 0;
            for (size_t i = 0; i < entries_.size(); ++i)
                if (entries_[i].alias < 0 && entries_[i].size > 0 && seen.insert(uint64_t(offs[i])).second) live += entries_[i].size;
            upd_dead_after_ = end - upd_first_data_ - live;
            upd_new_size_ = end;
            for (size_t i = 0; i < entries_.size(); ++i)
                if (entries_[i].alias < 0 && entries_[i].size > 0) upd_live_.push_back({uint64_t(offs[i]), uint64_t(offs[i]) + entries_[i].size});
            std::sort(upd_live_.begin(), upd_live_.end());
            size_t m = 0;   // merged: aliases and overlaps share data, a range any entry uses is never given back
            for (size_t i = 0; i < upd_live_.size(); ++i) {
                if (m && upd_live_[i].first <= upd_live_[m - 1].second) upd_live_[m - 1].second = std::max(upd_live_[m - 1].second, upd_live_[i].second);
                else upd_live_[m++] = upd_live_[i];
            }
            upd_live_.resize(m);
        } else {
            undo_update();   // closes the handle
            return false;
        }
        prev_ = nullptr;   // the same handle as spill_
    } else {
        ok = ok && put_at(0, table.data(), table.size());
    }

    if (prev_) {   // the previous pak is replaced or retired next
        CloseHandle(HANDLE(prev_));
        prev_ = nullptr;
    }
    if (ok && durable && !updated_) ok = FlushFileBuffers(f) != 0;
    if (ok && !updated_) {   // finished: kept
        FILE_DISPOSITION_INFO keep{};
        keep.DeleteFile = FALSE;
        ok = SetFileInformationByHandle(f, FileDispositionInfo, &keep, sizeof(keep)) != 0;
    }
    ok = CloseHandle(f) && ok;
    spill_ = nullptr;
    if (ok) {
        written_at_.assign(entries_.size(), 0);
        for (size_t i = 0; i < entries_.size(); ++i)
            written_at_[i] = entries_[i].alias >= 0 ? offs[size_t(entries_[i].alias)] : offs[i];
        wrote_in_place_ = true;
    }
    return ok;
}

bool PakWriter::write(const char* path, bool durable) {
    // spill_into_pak: the pak is finished in place; with more entries than rows reserved, everything is copied into
    // another file, which then takes the pak's name
    std::string copy_to;
    if (upd_ && entries_.size() <= spill_rows_) return write_in_place(durable);   // update in place: path is not written
    if (!upd_ && !spill_pak_.empty() && spill_ && _stricmp(path, spill_pak_.c_str()) == 0) {
        if (entries_.size() <= spill_rows_) return write_in_place(durable);
        copy_to = spill_pak_ + ".copy";
        path = copy_to.c_str();
    }
    FILE* fp = std::fopen(path, "wb");
    if (!fp) return false;
    std::setvbuf(fp, nullptr, _IOFBF, size_t(1) << 20);
    {   // a big pak is sparse (see update_in_place); a marker-only pak is not
        uint64_t total = 0;
        for (auto& e : entries_) if (e.alias < 0) total += e.size;
        if (total >= (uint64_t(64) << 20)) {
            DWORD ret = 0;
            DeviceIoControl(HANDLE(_get_osfhandle(_fileno(fp))), FSCTL_SET_SPARSE, nullptr, 0, nullptr, 0, &ret, nullptr);
        }
    }

    uint32_t n = uint32_t(entries_.size());

    // Header
    PakHeader hdr{};
    hdr.magic       = PAK_MAGIC;
    hdr.major       = 4;
    hdr.minor       = 0;
    hdr.features    = 0;
    hdr.count       = n;
    hdr.fingerprint = 0;
    bool ok = std::fwrite(&hdr, 1, sizeof(hdr), fp) == sizeof(hdr);

    // Compute entry table (offsets start after header + table)
    int64_t data_start = int64_t(sizeof(PakHeader)) + int64_t(n) * ENTRY_SIZE;
    int64_t offset = data_start;

    // Offsets of the entries that own their data; aliases reuse their source's offset and size.
    std::vector<int64_t> offs(entries_.size(), 0);
    for (size_t i = 0; i < entries_.size(); ++i) {
        if (entries_[i].alias >= 0) continue;
        offs[i] = offset;
        offset += int64_t(entries_[i].size);
    }
    for (size_t i = 0; i < entries_.size(); ++i) {
        const RawEntry& re = entries_[i];
        const RawEntry& src = (re.alias >= 0) ? entries_[size_t(re.alias)] : re;
        PakEntryDisk d{};
        d.hash_lower       = uint32_t(re.hash & 0xFFFFFFFF);
        d.hash_upper       = uint32_t(re.hash >> 32);
        d.offset            = (re.alias >= 0) ? offs[size_t(re.alias)] : offs[i];
        d.compressed_size   = int64_t(src.size);
        d.decompressed_size = re.decompressed_size;
        d.attributes        = re.attributes;
        d.checksum          = 0;
        ok = ok && std::fwrite(&d, 1, sizeof(d), fp) == sizeof(d);
    }

    // Blob data, once per distinct content. Spilled data is copied in big blocks, and the spill file's
    // space below the first spilled data not copied yet is given back as the copy goes.
    std::vector<std::pair<int64_t, size_t>> live;   // (spill offset, entry) of the spilled data, in file order
    for (size_t i = 0; i < entries_.size(); ++i)
        if (entries_[i].alias < 0 && entries_[i].spill_at >= 0) live.push_back({entries_[i].spill_at, i});
    std::sort(live.begin(), live.end());
    std::vector<uint8_t> copied(entries_.size(), 0);
    size_t next_live = 0;
    uint64_t given_back = 0;
    std::vector<uint8_t> buf;
    const uint64_t to_write = uint64_t(offset - data_start);   // build_progress.hpp: the data's bytes
    uint64_t written = 0, reported = 0;
    for (size_t i = 0; i < entries_.size() && ok; ++i) {
        const RawEntry& re = entries_[i];
        if (re.alias >= 0 || re.size == 0) continue;
        if (written >= reported + (uint64_t(16) << 20)) {
            reported = written;
            build_progress::report("pak.write", written, to_write);
        }
        written += re.size;
        if (in_memory(re)) {
            ok = std::fwrite(re.blob.data(), 1, re.blob.size(), fp) == re.blob.size();
            continue;
        }
        if (buf.empty()) buf.resize(size_t(16) << 20);
        for (uint64_t at = 0; at < re.size && ok; at += buf.size()) {
            const size_t k = size_t(std::min<uint64_t>(buf.size(), re.size - at));
            ok = read_stored(re, at, buf.data(), k) && std::fwrite(buf.data(), 1, k, fp) == k;
        }
        if (re.spill_at < 0 || !spill_pak_.empty()) continue;   // from the previous pak, or the pak being replaced
        copied[i] = 1;
        while (next_live < live.size() && copied[live[next_live].second]) next_live++;
        const uint64_t upto = next_live < live.size() ? uint64_t(live[next_live].first) : spill_end_;
        if (upto >= given_back + (uint64_t(256) << 20) || (next_live == live.size() && upto > given_back)) {
            FILE_ZERO_DATA_INFORMATION z{};
            z.FileOffset.QuadPart = LONGLONG(given_back);
            z.BeyondFinalZero.QuadPart = LONGLONG(upto);
            DWORD ret = 0;
            DeviceIoControl(HANDLE(spill_), FSCTL_SET_ZERO_DATA, &z, sizeof(z), nullptr, 0, &ret, nullptr);
            given_back = upto;
            given_back_ = upto;   // that data is gone: the writer is done
        }
    }

    if (prev_ && !upd_) {   // the previous pak is replaced or retired next
        CloseHandle(HANDLE(prev_));
        prev_ = nullptr;
    }
    if (ok && durable) {
        ok = std::fflush(fp) == 0;
        ok = ok && FlushFileBuffers(HANDLE(_get_osfhandle(_fileno(fp))));
    }
    ok = (std::fclose(fp) == 0) && ok;
    if (upd_) undo_update();   // more entries than rows: the whole pak is in `path`, the pak in place as it was
    if (!copy_to.empty()) {   // the pak begun in place goes (deleted with its handle), the copy takes its name
        CloseHandle(HANDLE(spill_));
        spill_ = nullptr;
        ok = ok && MoveFileExA(copy_to.c_str(), spill_pak_.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
        if (!ok) DeleteFileA(copy_to.c_str());
    }
    if (ok) {
        written_at_.assign(entries_.size(), 0);
        for (size_t i = 0; i < entries_.size(); ++i)
            written_at_[i] = entries_[i].alias >= 0 ? offs[size_t(entries_[i].alias)] : offs[i];
    }
    return ok;
}

// ============================================================================
// Patch pak kinds, marker-only paks, Fluffy's ArchiveList.bin
// ============================================================================

PatchPakKind classify_patch_pak(const char* path, uint32_t* entries) {
    pak_undo_apply(path);   // an update in place cut short: the pak as it was, before anything reads it
    FILE* fp = std::fopen(path, "rb");
    if (!fp) return PatchPakKind::Unreadable;
    PatchPakKind kind = PatchPakKind::Mod;
    PakHeader hdr{};
    if (entries) *entries = 0;
    if (std::fread(&hdr, 1, sizeof(hdr), fp) == sizeof(hdr)) {
        if (entries) *entries = hdr.count;
        const uint64_t costume_h = pak_path_hash(std::string_view(COSTUME_SLOTS_MARKER));
        const uint64_t stage_h = pak_path_hash(std::string_view(STAGE_SLOTS_MARKER));
        for (uint32_t i = 0; i < hdr.count; i++) {
            PakEntryDisk d;
            if (std::fread(&d, 1, sizeof(d), fp) != sizeof(d)) break;
            const uint64_t h = (uint64_t(d.hash_upper) << 32) | d.hash_lower;
            if (h == costume_h) { kind = PatchPakKind::Costume; break; }
            if (h == stage_h) { kind = PatchPakKind::Stage; break; }
        }
    }
    std::fclose(fp);
    return kind;
}

bool write_marker_pak(const char* path, PatchPakKind kind) {
    // The same bytes the loaders write into their own paks
    static const char costume_data[20] = { 'S','F','6','_','C','o','s','t','u','m','e','S','l','o','t','s',' ','v','1','\n' };
    static const char stage_data[21] = { 'S','F','6','_','S','t','a','g','e','S','l','o','t','s',' ','v','1','\n',0,0,0 };
    PakWriter w;
    if (kind == PatchPakKind::Costume)
        w.add_uncompressed(pak_path_hash(std::string_view(COSTUME_SLOTS_MARKER)),
                           std::vector<uint8_t>(costume_data, costume_data + sizeof(costume_data)));
    else if (kind == PatchPakKind::Stage)
        w.add_uncompressed(pak_path_hash(std::string_view(STAGE_SLOTS_MARKER)),
                           std::vector<uint8_t>(stage_data, stage_data + sizeof(stage_data)));
    else
        return false;
    return w.write(path);
}

std::vector<std::string> archive_list_hits(const std::string& archive_list_path,
                                           const std::vector<std::string>& names) {
    std::vector<std::string> hits;
    FILE* fp = std::fopen(archive_list_path.c_str(), "rb");
    if (!fp) return hits;
    std::string data;
    char buf[65536];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), fp)) > 0) data.append(buf, n);
    std::fclose(fp);
    auto lower = [](std::string s) { for (auto& c : s) c = char(std::tolower((unsigned char)c)); return s; };
    std::vector<std::string> listed;   // file names (no folder), lower case
    for (size_t i = 0; i < data.size();) {
        size_t e = data.find('\0', i);
        if (e == std::string::npos) e = data.size();
        std::string tok = data.substr(i, e - i);
        size_t sl = tok.find_last_of("\\/");
        if (sl != std::string::npos) tok = tok.substr(sl + 1);
        if (!tok.empty()) listed.push_back(lower(tok));
        i = e + 1;
    }
    for (auto& nm : names) {
        const std::string l = lower(nm);
        if (std::find(listed.begin(), listed.end(), l) != listed.end()) hits.push_back(nm);
    }
    return hits;
}
