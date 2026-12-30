#pragma once
#include <cstdint>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
#include <unordered_map>
#include <unordered_set>

// ============================================================================
// Murmur3-based path hash (RE Engine pak format)
// ============================================================================

// Hash a path for pak lookup. Normalises separators, collapses double slashes.
// Upper 32 bits = murmur3(UPPER(path) as UTF-16LE, seed 0xFFFFFFFF)
// Lower 32 bits = murmur3(lower(path) as UTF-16LE, seed 0xFFFFFFFF)
uint64_t pak_path_hash(std::wstring_view path);
uint64_t pak_path_hash(std::string_view  path); // ASCII convenience

// A file each loader stores in the patch pak it writes, so that both tell their paks apart from
// the mod paks and from each other. Patch order: mod paks < stage pak < costume pak.
constexpr const char* COSTUME_SLOTS_MARKER = "natives/stm/sf6_costume_slots.marker";
constexpr const char* STAGE_SLOTS_MARKER   = "natives/stm/sf6_stage_slots.marker";

// What a re_chunk_000.pak.patch_NNN.pak is, by the marker file it holds (a pak nobody marked is a
// mod's). Shared by the loader and SF6_SlotsClean, so both see the same paks as ours.
enum class PatchPakKind { Unreadable, Mod, Costume, Stage };
// entries (optional) receives the number of entries; a loader pak with exactly one is a marker-only
// placeholder (write_marker_pak), never a real pak: those hold the marker and at least one more file.
PatchPakKind classify_patch_pak(const char* path, uint32_t* entries = nullptr);

// Writes a valid pak that holds only the marker of a loader (Costume or Stage): it keeps its file
// name in the row of patch paks, loads nothing, and is recognised as that loader's at the next scan.
bool write_marker_pak(const char* path, PatchPakKind kind);

// A pak updated in place (PakWriter::update_in_place) keeps <pak>.undo while it is being changed: what puts the pak back as it was
// (size, header + table, dates) when the update was cut short. Applies it when there is one: true when there is nothing
// to undo or it was undone; false when the pak is held by a program (the undo stays for the next call). Called before anything reads a patch pak
// (classify_patch_pak, the stage loader).
bool pak_undo_apply(const char* pak_path);

// Which of these file names Fluffy Mod Manager's ArchiveList.bin ("ARCH" header, then NUL-separated
// names) lists, compared on the file name alone, case-insensitively. Empty when the file is absent.
std::vector<std::string> archive_list_hits(const std::string& archive_list_path,
                                           const std::vector<std::string>& names);


// ============================================================================
// PakEntry  (48 bytes on disk, v4 format)
// ============================================================================

struct PakEntry {
    uint32_t hash_lower;
    uint32_t hash_upper;
    int64_t  offset;
    int64_t  compressed_size;
    int64_t  decompressed_size;
    int64_t  attributes;
    int64_t  checksum;

    uint64_t combined_hash() const {
        return (uint64_t(hash_upper) << 32) | hash_lower;
    }
    int compression() const { return int(attributes & 0xFF); }
};

// ============================================================================
// PakReader  --  read-only index over one RE Engine v4 pak
// ============================================================================

// Decompresses a pak blob (zstd / deflate / stored) given its compression code (attributes & 0xFF)
// and its decompressed size.
std::vector<uint8_t> pak_decompress(std::vector<uint8_t> raw, int comp, int64_t decompressed_size);

class PakReader;
// The data of an entry of this pak cannot be right (does not decompress, a size or a place outside the file): which pak it is
struct PakReadError : std::runtime_error {
    const PakReader* pak;
    PakReadError(const PakReader* p, const std::string& what) : std::runtime_error(what), pak(p) {}
};

class PakReader {
public:
    PakReader() = default;
    ~PakReader();

    PakReader(const PakReader&) = delete;
    PakReader& operator=(const PakReader&) = delete;

    bool open(const char* path);
    void close();

    size_t entry_count() const { return entries_.size(); }
    // The entry's stored data lies inside the file (a pak cut short by an interrupted download: it does not)
    bool in_file(const PakEntry& e) const { return e.offset >= 0 && e.compressed_size >= 0 && e.offset <= size_ && e.compressed_size <= size_ - e.offset; }

    const PakEntry* find(uint64_t hash) const;

    // A pak the game reads under this one (the DLC paks under re_chunk_000.pak): find() looks in
    // this pak first, then in the added paks in the order they were added, and read() reads an
    // entry from the pak it came from. The added pak must outlive this reader.
    void add_overlay(PakReader* over) { over_.push_back(over); }
    // Which pak an entry found here comes from: 0 this one, 1.. the added paks in order, -1 none.
    int source_of(const PakEntry& e) const;
    // Tests only: the entry reads as turned off (zeroed by a mod manager's PAK method). From ZZtaii's
    // Slotsloader fork (1.9.9), MIT.
    void forget(uint64_t hash) { entries_.erase(hash); }

    // Entries a replacement mod manager turned off (zeros over the hash) that can have held this hash,
    // in this pak then the added ones. The game's tables are sorted by hash and a turned-off entry
    // keeps its row, so only those between the two entries around the hash can. Empty when the
    // table is not sorted, or when this pak has the hash. read() reads them like any other entry.
    // From ZZtaii's Slotsloader fork (1.10.6), MIT.
    std::vector<const PakEntry*> turned_off_candidates(uint64_t hash) const;
    // The same for this pak's own table alone, with the hashes of the two entries around the hash (0 / UINT64_MAX at
    // the table's ends): every path whose row was turned off there hashes between those two, and the rows are in the
    // order of the hashes they had. Nothing is noted.
    std::vector<const PakEntry*> turned_off_between(uint64_t hash, uint64_t& after, uint64_t& before) const;
    // An added pak has turned-off entries that can have held this hash. Nothing is noted.
    bool overlay_turned_off(uint64_t hash) const;
    // Every place of this pak's own table that holds turned-off entries: the hashes of the two entries around them and
    // how many there are. Nothing is noted.
    struct TurnedOffPlace { uint64_t after, before; size_t rows; };
    std::vector<TurnedOffPlace> turned_off_places() const;

    // What was asked of this pak's own table (the added paks are not concerned): each hash find() was given, with
    // whether the table had it, and each hash turned_off_candidates() was asked for, with the offsets of the rows it
    // found in this table ("123,456,"). For a caller that keeps what it built from this pak for as long as the same
    // questions get the same answers (the costume loader in Manager mode: a replacement installed over the game turns
    // rows off and on). quiet > 0: nothing is noted (the caller notes itself what its question decided). Never set:
    // nothing is kept, as before.
    struct Asked {
        std::unordered_map<uint64_t, bool> found;
        std::unordered_map<uint64_t, std::string> off;
        int quiet = 0;
    };
    void record_asked(Asked* asked) { asked_ = asked; }
    // This pak's own table has the hash; nothing is noted.
    bool has_own(uint64_t hash) const { return entries_.count(hash) > 0; }

    // Returns the raw (possibly compressed) blob.
    std::vector<uint8_t> read_raw(const PakEntry& e);

    // Returns decompressed data.  Handles zstd / deflate / raw.
    std::vector<uint8_t> read(const PakEntry& e);

    // The first n bytes of an entry's data (fewer when it is shorter), reading and decompressing only its start: what a
    // file is can be told from them without unpacking a big one. Empty when they cannot be read; never throws.
    std::vector<uint8_t> read_head(const PakEntry& e, size_t n);

    // The content signature PakWriter gives an entry's stored bytes (PakWriter::SourceData::sig), computed from this pak's
    // bytes: only the bytes the signature samples are read. False when they cannot be read.
    bool stored_signature(const PakEntry& e, uint64_t& sig);

    using EntryMap = std::unordered_map<uint64_t, PakEntry>;
    const EntryMap& entries() const { return entries_; }

private:
    FILE*    fp_ = nullptr;
    int64_t  size_ = 0;   // of the file (open)
    EntryMap entries_;
    std::vector<PakReader*> over_;
    // A turned-off entry and the hashes of the entries around it (0 / UINT64_MAX at the table's ends)
    struct TurnedOff { uint64_t after, before; PakEntry e; };
    std::vector<TurnedOff> turned_off_;
    Asked* asked_ = nullptr;

    PakReader* owner_of(const PakEntry& e);
};

// ============================================================================
// PakWriter  --  accumulate entries and write a single v4 pak
// ============================================================================

class PakWriter {
public:
    struct RawEntry {
        uint64_t             hash;
        std::vector<uint8_t> blob;         // the data, when held in memory
        int64_t              attributes;
        int64_t              decompressed_size;
        int64_t              alias = -1;   // index of an entry holding identical data, or -1
        int64_t              spill_at = -1;   // offset of the data in the spill file, or -1
        int64_t              prev_at = -1;    // offset of the data in the previous pak (use_previous), or -1
        uint64_t             size = 0;     // size of the stored (possibly compressed) data
        uint64_t             sig = 0;      // content signature of that data
        bool                 replaced = false;
        uint64_t             data_id = 0;  // names the data this entry holds: another one whenever it changes, never given twice in this process
        mutable std::string  token;        // what these bytes are, for content_token(): empty until known
    };

    PakWriter() = default;
    ~PakWriter();
    PakWriter(const PakWriter&) = delete;
    PakWriter& operator=(const PakWriter&) = delete;

    // Data of min_size bytes or more goes to this scratch file as it is added instead of staying in
    // memory (a costume pak is many GB: held in memory it paged the whole PC out), once such data
    // already held in memory reaches keep_in_memory bytes. The file is deleted when the writer goes
    // away, crash included. False (everything stays in memory) when it cannot be made. The pak written
    // is the same either way.
    bool spill_to(const char* path, uint64_t min_size = 1 << 20, uint64_t keep_in_memory = 0);
    // The same, the scratch file being the pak itself (write() with this path): the big data is written once, at
    // its place in the pak, after room left for the header and `rows` table rows (zeros between the table and
    // the data, the offsets are absolute). write() then adds the rest and the table. More entries than rows:
    // write() copies everything into a new file, as with spill_to. The file is deleted when the writer goes
    // away without a write() that succeeded, crash included.
    bool spill_into_pak(const char* pak_path, uint64_t min_size = 1 << 20, uint64_t keep_in_memory = 0,
                        uint32_t rows = 1u << 16);

    // Store a pre-compressed blob verbatim (passthrough).
    void add_raw(uint64_t hash, std::vector<uint8_t> blob,
                 int64_t attrib, int64_t decompressed_size);

    // Store uncompressed data (attrib = 0).
    void add_uncompressed(uint64_t hash, std::vector<uint8_t> data);

    // The same source again (a mod file, a pak entry, read the same way): the new entry shares the
    // data of the entry first added from it, exactly as if the data had been read and compared again,
    // without reading it. False when that cannot be decided without the data (source not seen, or its
    // entry replaced since): read the source, add it, then note_source().
    bool add_same_source(uint64_t hash, const std::string& source);
    // The entry just added was read from this source, unchanged. lasting: the same source named so
    // that it means the same bytes at the next build (lasting_sources).
    void note_source(const std::string& source, const std::string& lasting = {});

    // Where a lasting source's data is in a pak written: offset, stored size, attributes, decompressed
    // size, content signature (the one push() computes: it decides which entries share data).
    struct SourceData { uint64_t offset = 0, size = 0; int64_t attributes = 0, decompressed_size = 0; uint64_t sig = 0; };
    // The pak built last time, and where it holds the data of each lasting source: add_previous() takes
    // that data from it instead of the source, and write() copies it from there. Only for a pak this
    // writer's code wrote from those very sources (the caller checks it). False when it cannot be opened.
    bool use_previous(const char* pak_path, std::unordered_map<std::string, SourceData> sources);
    // A lasting source the previous pak holds: added from it, with the outcome push() would have had
    // with the source's bytes (the same bytes). False when the previous pak does not hold it.
    bool add_previous(uint64_t hash, const std::string& lasting);

    // The costume pak is changed where it is (InPlacePak), instead of spill_into_pak + use_previous: the file is opened for
    // writing and serves as the spill file (the big new data is appended past its end as it comes) and as the previous
    // pak (add_previous gives offsets in this very file, nothing of it is copied). write() then adds the rest at the end and
    // writes the header and the table again (inside the rows reserved at the first build: first data offset - 16 / 48), at
    // the pak's own path, whatever path it is given. Before anything is written an undo file is made (<pak>.undo, see
    // pak_undo_apply): a build cut short, a failed write or a writer that goes away without a successful write() put the
    // pak back as it was, size and last-write time included. More entries than rows: write() writes a whole new pak at
    // the path it is given, as without this mode (updated_in_place() false), after undoing.
    // False, with why: the pak cannot be opened for writing (the game or another program holds it), has several
    // links, is not a v4 pak, has under 256 free rows, holds more than max_dead unused bytes (data no entry points to
    // any more), or the undo file cannot be written. Nothing is changed then.
    bool update_in_place(const char* pak_path, std::unordered_map<std::string, SourceData> sources, uint64_t min_size,
                         uint64_t keep_in_memory, uint64_t max_dead, std::string* why);
    // update_in_place() done, write() not yet: the pak is put back as it was now (the build keeps the pak it has).
    void cancel_update();
    bool updated_in_place() const { return updated_; }
    // Before write(): the undo file of an update in place stays after write() until commit_update(), so that the caller saves
    // what names the new pak first (pak_sources.tsv). A run cut short in between gets the pak back as it was at the next start
    // (pak_undo_apply); the caller can do the same at once when its own save fails.
    void keep_undo_until_commit() { keep_undo_ = true; }
    // The update in place is final: its undo file goes. True when none is left (nothing to commit included).
    bool commit_update();
    // After an update in place, at the very end of the build (the new table flushed, <pak>.undo gone, pak_sources.tsv and the
    // registry saved: the undo needs the old data until then, and an older list naming the data would let a later build take zeros
    // for a mod's bytes): the bytes no entry of the new table refers to any more are given back to the disk (the pak is sparse;
    // FSCTL_SET_ZERO_DATA), the pak's size and dates left as they were. bytes / ranges: what was zeroed. False (a warning is
    // enough: the data is unreferenced either way) with why.
    bool give_back_unused(uint64_t* bytes, size_t* ranges, std::string* why);
    uint32_t update_free_rows() const { return upd_free_rows_; }       // rows free before the update
    uint64_t update_unused_before() const { return upd_dead_before_; }  // unused bytes in the pak before it
    uint64_t update_appended() const { return upd_appended_; }          // after write(): bytes added at its end
    uint64_t update_unused_after() const { return upd_dead_after_; }    // after write(): unused bytes in it
    // After write(): where the pak written holds each lasting source noted (entries replaced since left out).
    std::vector<std::pair<std::string, SourceData>> lasting_sources() const;
    // Before write() too: the lasting sources noted so far whose entry still holds their data (what lasting_sources will list)
    std::unordered_set<std::string> held_sources() const {
        std::unordered_set<std::string> out;
        for (auto& [key, i] : lasting_) if (!entries_[i].replaced) out.insert(key);
        return out;
    }

    // The entry last added under this hash, its data decompressed, or null / empty.
    const RawEntry* find(uint64_t hash) const;
    std::vector<uint8_t> get(uint64_t hash) const;
    // Which data an entry (find) has: the same number, the same stored bytes
    uint64_t data_id(const RawEntry& e) const { return e.alias >= 0 ? entries_[size_t(e.alias)].data_id : e.data_id; }
    // The first n bytes (fewer if shorter) of an entry stored uncompressed; false otherwise.
    bool head(uint64_t hash, size_t n, std::vector<uint8_t>& out) const;
    // n bytes at `at` of an entry stored uncompressed; false otherwise or past its end. total: its size.
    bool range(uint64_t hash, uint64_t at, size_t n, std::vector<uint8_t>& out, uint64_t* total = nullptr) const;
    // Replaces the data of an entry (stored uncompressed). Entries that shared its data keep it.
    bool replace(uint64_t hash, std::vector<uint8_t> data);

    // durable: the file is flushed to the disk before returning (it is then renamed over a pak).
    // With a spill file, write() gives its space back as it copies: the writer is done afterwards.
    bool write(const char* path, bool durable = false);

    size_t entry_count() const { return entries_.size(); }

    // Entries whose data was identical to an earlier entry, and the bytes that saved. The pak
    // stores such data once; both entries point to the same offset. Costume variants built from
    // one bundle share most of their textures, so this keeps the pak close to the mods' size.
    size_t dedup_count() const { return dedup_count_; }
    uint64_t dedup_bytes() const { return dedup_bytes_; }
    // Entries shared through add_same_source, and the bytes not read for them.
    size_t source_hits() const { return source_hits_; }
    uint64_t source_bytes() const { return source_bytes_; }
    uint64_t spilled_bytes() const { return spill_end_ - spill_base_; }
    // spill_into_pak: data written into the pak, then replaced (replace()) and so left there unused
    uint64_t dead_bytes() const { return dead_bytes_; }
    bool wrote_in_place() const { return wrote_in_place_; }
    // Entries taken from the previous pak, and the bytes not read from their sources.
    size_t previous_hits() const { return previous_hits_; }
    uint64_t previous_bytes() const { return previous_bytes_; }

    // The costume loader's build cache: an entry's bytes named so that the same bytes have the same name at the next build ("s:" +
    // the lasting source the data came from, else "c:" + a digest of the data itself, computed once when asked); "" when no
    // entry has this hash. The hashes looked up (find, get, head, range) are added to `log` while one is set; mutations() counts
    // every entry added or replaced.
    std::string content_token(uint64_t hash) const;
    void set_read_log(std::vector<uint64_t>* log) const { read_log_ = log; }
    uint64_t mutations() const { return mutations_; }

private:
    void push(RawEntry e);
    void push_stored(RawEntry e);   // e's data is not in memory (previous pak): same sharing as push()
    static bool in_memory(const RawEntry& e) { return e.spill_at < 0 && e.prev_at < 0; }
    void store(RawEntry& e);   // spills e's data when it is big enough
    bool read_stored(const RawEntry& owner, uint64_t at, void* dst, size_t n) const;
    bool stored_equals(const RawEntry& owner, const std::vector<uint8_t>& data) const;
    bool stored_equal(const RawEntry& a, const RawEntry& b) const;
    void stored_data(const RawEntry& owner, std::vector<uint8_t>& out) const;

    std::vector<RawEntry> entries_;
    std::unordered_map<uint64_t, size_t> by_hash_;
    std::unordered_map<uint64_t, std::vector<size_t>> by_sig_;
    std::unordered_map<std::string, size_t> by_source_;
    size_t dedup_count_ = 0;
    uint64_t dedup_bytes_ = 0;
    size_t source_hits_ = 0;
    uint64_t source_bytes_ = 0;
    void* spill_ = nullptr;    // HANDLE of the spill file
    uint64_t spill_min_ = 0;
    uint64_t keep_in_memory_ = 0, kept_in_memory_ = 0;
    uint64_t spill_end_ = 0;
    uint64_t given_back_ = 0;  // spill bytes below this were given back by write()
    std::string spill_pak_;    // spill_into_pak: the pak's path, else empty
    uint64_t spill_base_ = 0;  // spill_into_pak: the first data byte (after the header and the rows), else 0
    uint32_t spill_rows_ = 0;
    uint64_t dead_bytes_ = 0;
    bool wrote_in_place_ = false;
    bool write_in_place(bool durable);
    // update_in_place
    bool upd_ = false, updated_ = false;
    bool keep_undo_ = false;   // keep_undo_until_commit
    uint32_t upd_free_rows_ = 0;
    uint64_t upd_dead_before_ = 0, upd_first_data_ = 0, upd_appended_ = 0, upd_dead_after_ = 0;
    uint64_t upd_old_size_ = 0, upd_old_table_len_ = 0;
    uint64_t upd_times_[3] = {0, 0, 0};          // creation, last access, last write (FILETIME) of the pak before
    std::vector<std::pair<uint64_t, uint64_t>> upd_live_;   // [offset, end) of the data the new table uses, sorted, merged
    uint64_t upd_new_size_ = 0;
    std::vector<uint8_t> upd_old_table_;         // its header + table before
    void undo_update();
    void* prev_ = nullptr;     // HANDLE of the previous pak (use_previous), closed by write()
    std::unordered_map<std::string, SourceData> prev_sources_;
    size_t previous_hits_ = 0;
    uint64_t previous_bytes_ = 0;
    std::vector<std::pair<std::string, size_t>> lasting_;   // lasting source -> entry noted
    std::vector<int64_t> written_at_;   // offset of each entry's data in the pak written
    mutable std::vector<uint64_t>* read_log_ = nullptr;   // set_read_log
    uint64_t mutations_ = 0;
};
