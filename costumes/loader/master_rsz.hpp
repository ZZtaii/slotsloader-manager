#pragma once
// Editing the structure of a World Tour master's prefab (.pfb.17): a component and a user file more, or fewer. Only what
// master_prefab.hpp needs: the Havok cloth of a body part, which about half of the game's masters have and the others do not, and
// the list of a part's joint files, which is as long as Outfit 1 needs it.
// The file is read whole (field table below), and written again unchanged first: unless that gives the same bytes, nothing is
// edited (a game update changed a type: its signature no longer matches the table's).
//
//   PFB header, 56 bytes: "PFB\0", object infos, resources, object references, user files, 0 (u32 x6), then the offsets of
//     the reference, resource and user file tables and of the RSZ block (u64 x4)
//   object info: place in the object table, the parent's (-1: none), components   (i32 x3)
//   object reference: place, property, array index, target's place                (i32 x4)
//   resource: offset of its name (u64). user file: type, 0, offset of its name (u32 x2, u64)
//   RSZ block: "RSZ\0", 16, objects, instances, user files, 0 (u32 x6), offsets of instances, data, user files (u64 x3, from the
//     block's start); the object table; type and signature of each instance; user files: instance, type, offset of the name
//     (from the block's start); the data. Fields are aligned to the FILE's start, the tables to 16 of it.
// Plain bytes: no REFramework or Windows dependency.
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace master_rsz {

// The types the masters' prefabs hold (Outfit 1's, all of them, 30 Dec 2026). A field: b 1 byte, d 4, e 8, t 12, f 16 (all three
// aligned to 4), g 16 aligned to 8, v 16 and B 80 aligned to 16, s a string, o another instance; * a list of what follows it
struct Type { uint32_t id, crc; const char* fields; };
static const Type TYPES[] = {
    {0x011e9ebf, 0xc1c11bea, "bddddb"},   // app.LightPriorityController
    {0x9894e3f5, 0x8eecc70f, "bod"},   // app.PBFacialJointConstraintController
    {0xdc2b37fd, 0x7d29fe3a, "bbsdso"},   // app.PartsSynchroAnimationController
    {0x5cc38e5d, 0x7e1214bd, "boo"},   // app.WTNpcFGVisualDataContainer
    {0x6cb49973, 0x8c311c27, "bdddoo*o*o"},   // app.WrinkleControl
    {0xbae2ad8b, 0x080fdd5a, "sd*o"},   // app.WrinkleControl.Table
    {0xa805daa5, 0xcd76fc73, "ssssddddsd"},   // app.WrinkleControl.TableParam_new
    {0xfee8a843, 0x87f2c6ff, "bb*b"},   // app.esports.JointConstraintsUpdater
    {0xdda0eb64, 0x3984fe5e, "bb*boo*ood"},   // app.esports.MuscleControl
    {0x4965231c, 0x001a2316, "soooooooooooooooooooooooooooooooooooooooooooooooo"},   // app.esports.MuscleControl._TargetMaterial
    {0xe8358a76, 0x943b6acf, "*o"},   // app.esports.MuscleControl._TargetMaterialField
    {0x83d5164d, 0x00e73c30, "sd"},   // app.esports.MuscleControl._TargetMaterialField.DeformMergeParam
    {0xee70b546, 0xe6c94288, "*o"},   // app.sound.SoundDataHolder
    {0x833d12f9, 0xe1f72e6e, "sssooobss*oos*obssooo*d*dobd*odddd"},   // app.worldtour.WTNpcVisualAttachedData
    {0x641999e5, 0x9ea0aa81, "d"},   // app.worldtour.WTNpcVisualAttachedData.SoundNpcEquipMaterial
    {0x9acefb73, 0x7b060d3f, "ss"},   // app.worldtour.avatar.WTFacialController.FacialMotionData
    {0xec6e1041, 0x4dc6ec2e, "bbogggg*g*g*g*go*s"},   // app.wpl000_attach
    {0xc902a417, 0xf24c1ee2, "ssbbd"},   // via.GameObject
    {0xf53c28f9, 0xa0e05e19, "bs"},   // via.Prefab
    {0xdfac3046, 0x239d8ecd, "vvvsbbbb"},   // via.Transform
    {0xb81a6755, 0x83733375, "bbddsdbdb*d*bbdbvdddd"},   // via.havok.HavokCloth
    {0x9d66dbb1, 0x0fd51c33, "bbddsdbdddodddbbddbbbbbgd"},   // via.motion.Chain
    {0xfdcea1a0, 0x3ba977dd, "s"},   // via.motion.ChainWind
    {0x8d8f9b0b, 0xde6d7297, "bddbbbdbbb"},   // via.motion.ChildSecondary
    {0xf53d7bfb, 0x7069022d, "bdgsssvvbb"},   // via.motion.ConstraintParent
    {0xdb4d45d9, 0x0b1c5280, "dbdbdbdss"},   // via.motion.DynamicMotionBank
    {0xeff0c408, 0xf2cc0a6a, "bd*o"},   // via.motion.JointConstraints
    {0x05882a4b, 0xe4a745a2, "bdbds"},   // via.motion.JointConstraintsLayer
    {0xf829f958, 0xee4b6f19, "bddbbbdbdbbssssdb*o*o*obddbbdddd"},   // via.motion.Motion
    {0xe56de1d9, 0x0ea7e365, "bdddbsdddbddbbbddbbbbddddb"},   // via.motion.TreeLayer
    {0x1c14aa67, 0xdbc7a05f, "d"},   // via.relib.effect.behavior.ReLibEPVStandardChild
    {0xd0c4e2be, 0xcc93f434, "bdddd"},   // via.relib.light.LightActionDistanceAttenuation
    {0xec765be7, 0x55720a9e, "bdd"},   // via.relib.light.LightActionDistanceShadow
    {0x6c226040, 0x1852b16c, "sdeeeddddbo*o"},   // via.relib.light.LightBlinkUserCurvePlayer
    {0x1d90e094, 0x1784f75c, "sddddbd*oo"},   // via.relib.light.LightBlinkUserCurveVariationPlayer
    {0x2f846015, 0xfd4f8f8e, "oo"},   // via.relib.light.LightDelayPlayer
    {0x917c4788, 0x393e7d53, "bse"},   // via.relib.light.LightDelayPlayer.DelayParam
    {0x3c58b4ff, 0xa03d8e9e, "booddooo"},   // via.relib.light.ReLibLightBehavior
    {0x9cf4692c, 0xd1b16cb3, "bsddd"},   // via.relib.light.TimelineUserCurvePlayer
    {0x47a4237d, 0x78c66f1b, "bddvbddddddddbdvbbbddbdddddddddvbbbdddddddffdddsgdbddbbdddB*Bbbsvteeb"},   // via.render.DirectionalLight
    {0x291a836c, 0x04019da6, "dbdbbbbbbbbbgssvvvdbbbddbdddbbdbdbb"},   // via.render.LightShaft
    {0x12e376e4, 0xfe2e22f7, "ssfsds"},   // via.render.MaterialParam
    {0xbe980941, 0xd5003ee0, "dbssbdbgdddbvbbbbbbbbbbbbbbbbbdbbdddb*obbdbdbdbbddgbeddbed*bbbbbdbb*dbbb"},   // via.render.Mesh
    {0xb4370344, 0xe6cfec13, "bddvbddddddddbddddbsddbbbddddddddbesb"},   // via.render.PointLight
    {0x0c8b8aca, 0xa5c89523, "dbdbbbbbbbbbdbddddddd"},   // via.render.Primitive
    {0x27c67536, 0x2c6c7501, "*o"},   // via.render.SingleClusterMaterialController
    {0x871cef11, 0x3e813bb3, "ossfsds"},   // via.render.SingleClusterMaterialParamWrapper
    {0x08d6f0e8, 0xf746d6f8, "bddvbddddddddbddddbsdddddbbbdbdbdddddddgbeb"},   // via.render.SpotLight
    {0xe7a5938d, 0x4bf10361, "dbdbbbbbbbbbddsssssssddddbdddeeeeeedbddddddddsbdso"},   // via.render.VolumeDecal
};
constexpr uint32_t CONTAINER = 0x5cc38e5d, HAVOK_CLOTH = 0xb81a6755, MESH = 0xbe980941, GAME_OBJECT = 0xc902a417;
constexpr uint32_t HAVOK_DATA = 0xd3abff1e, HAVOK_DATA_CRC = 0xbcea7ef5;   // app.battle.assets.HavokClothData, a user file

struct Field { char kind = 'b'; bool list = false; std::vector<std::vector<uint8_t>> v; };   // kind o: v holds the instance's number, 4 bytes
struct Inst { uint32_t id = 0, crc = 0; bool user = false; std::u16string name; std::vector<Field> f; };   // name: a user file's
struct Info { int32_t at, parent, parts; };
struct Link { int32_t at, prop, index, target; };
struct File {
    std::vector<Info> infos; std::vector<Link> links;
    std::vector<std::u16string> resources;
    struct User { uint32_t id, zero; std::u16string name; };
    std::vector<User> users;
    std::vector<int32_t> objects;
    std::vector<Inst> inst;
};

inline const Type* type_of(uint32_t id, uint32_t crc) {
    for (auto& t : TYPES) if (t.id == id && t.crc == crc) return &t;
    return nullptr;
}
inline void size_of(char k, size_t& size, size_t& align) {
    switch (k) {
        case 'b': size = 1; align = 1; break;   case 'e': size = 8; align = 4; break;
        case 't': size = 12; align = 4; break;  case 'f': size = 16; align = 4; break;
        case 'g': size = 16; align = 8; break;  case 'v': size = 16; align = 16; break;
        case 'B': size = 80; align = 16; break; default: size = 4; align = 4;   // d, o
    }
}

struct Reader {
    const std::vector<uint8_t>& d; bool ok = true;
    template <class T> T get(size_t at) { T v{}; if (at > d.size() || d.size() - at < sizeof(T)) { ok = false; return v; } std::memcpy(&v, &d[at], sizeof(T)); return v; }
    std::u16string text(size_t at) {
        std::u16string s;
        for (;; at += 2) { const uint16_t c = get<uint16_t>(at); if (!ok || !c) return s; s += (char16_t)c; }
    }
};

inline bool read(const std::vector<uint8_t>& d, File& o) {
    Reader r{d};
    if (d.size() < 56 || std::memcmp(d.data(), "PFB\0", 4) != 0) return false;
    const uint32_t ni = r.get<uint32_t>(4), nr = r.get<uint32_t>(8), nl = r.get<uint32_t>(12), nu = r.get<uint32_t>(16);
    const uint64_t ol = r.get<uint64_t>(24), ores = r.get<uint64_t>(32), ou = r.get<uint64_t>(40), R = r.get<uint64_t>(48);
    const uint64_t n = d.size();
    if (ni > n / 12 || nr > n / 8 || nl > n / 16 || nu > n / 16 || ol > n || ores > n || ou > n || R > n || n - R < 48) return false;
    for (uint32_t i = 0; i < ni; i++) o.infos.push_back({r.get<int32_t>(56 + i * 12), r.get<int32_t>(60 + i * 12), r.get<int32_t>(64 + i * 12)});
    for (uint32_t i = 0; i < nl; i++) { const size_t a = (size_t)ol + i * 16; o.links.push_back({r.get<int32_t>(a), r.get<int32_t>(a + 4), r.get<int32_t>(a + 8), r.get<int32_t>(a + 12)}); }
    for (uint32_t i = 0; i < nr; i++) o.resources.push_back(r.text((size_t)r.get<uint64_t>((size_t)ores + i * 8)));
    for (uint32_t i = 0; i < nu; i++) { const size_t a = (size_t)ou + i * 16; o.users.push_back({r.get<uint32_t>(a), r.get<uint32_t>(a + 4), r.text((size_t)r.get<uint64_t>(a + 8))}); }
    const size_t Z = (size_t)R;
    if (!r.ok || std::memcmp(&d[Z], "RSZ\0", 4) != 0 || r.get<uint32_t>(Z + 4) != 16) return false;
    const uint32_t no = r.get<uint32_t>(Z + 8), nn = r.get<uint32_t>(Z + 12), nx = r.get<uint32_t>(Z + 16);
    const uint64_t oi = r.get<uint64_t>(Z + 24), od = r.get<uint64_t>(Z + 32), ox = r.get<uint64_t>(Z + 40);
    if (no > n / 4 || nn > n / 8 || nx > n / 16 || oi > n - R || od > n - R || ox > n - R || !nn) return false;
    for (uint32_t i = 0; i < no; i++) o.objects.push_back(r.get<int32_t>(Z + 48 + i * 4));
    for (uint32_t i = 0; i < nn; i++) { Inst x; x.id = r.get<uint32_t>(Z + (size_t)oi + i * 8); x.crc = r.get<uint32_t>(Z + (size_t)oi + i * 8 + 4); o.inst.push_back(std::move(x)); }
    for (uint32_t i = 0; i < nx; i++) {
        const size_t a = Z + (size_t)ox + i * 16;
        const uint32_t k = r.get<uint32_t>(a);
        if (k >= nn || r.get<uint32_t>(a + 4) != o.inst[k].id) return false;
        o.inst[k].user = true;
        o.inst[k].name = r.text(Z + (size_t)r.get<uint64_t>(a + 8));
    }
    size_t p = Z + (size_t)od;
    for (uint32_t i = 1; i < nn && r.ok; i++) {
        Inst& x = o.inst[i];
        if (x.user) continue;
        const Type* t = type_of(x.id, x.crc);
        if (!t) return false;
        for (const char* c = t->fields; *c; c++) {
            Field f;
            if (*c == '*') { f.list = true; c++; }
            f.kind = *c;
            size_t size, align, count = 1;
            size_of(f.kind, size, align);
            if (f.list) { p = (p + 3) & ~size_t(3); count = r.get<uint32_t>(p); p += 4; if (!r.ok || count > n) return false; }
            for (size_t e = 0; e < count; e++) {
                size_t len = size;
                p = (p + align - 1) & ~(align - 1);
                if (f.kind == 's') len = 4 + 2 * (size_t)r.get<uint32_t>(p);
                if (!r.ok || p > d.size() || len > d.size() - p) return false;
                f.v.emplace_back(d.begin() + p, d.begin() + p + len);
                p += len;
            }
            x.f.push_back(std::move(f));
        }
    }
    return r.ok && p == d.size();
}

inline std::vector<uint8_t> write(const File& s) {
    std::vector<uint8_t> o;
    const auto raw = [&](const void* p, size_t n) { o.insert(o.end(), (const uint8_t*)p, (const uint8_t*)p + n); };
    const auto u32 = [&](uint32_t v) { raw(&v, 4); };
    const auto u64 = [&](uint64_t v) { raw(&v, 8); };
    const auto pad = [&](size_t a) { while (o.size() % a) o.push_back(0); };
    const auto put64 = [&](size_t at, uint64_t v) { std::memcpy(&o[at], &v, 8); };
    const auto text = [&](const std::u16string& t) { raw(t.data(), t.size() * 2); o.push_back(0); o.push_back(0); };
    raw("PFB\0", 4); u32((uint32_t)s.infos.size()); u32((uint32_t)s.resources.size()); u32((uint32_t)s.links.size()); u32((uint32_t)s.users.size()); u32(0);
    for (int i = 0; i < 4; i++) u64(0);
    for (auto& x : s.infos) { u32((uint32_t)x.at); u32((uint32_t)x.parent); u32((uint32_t)x.parts); }
    put64(24, o.size());
    for (auto& x : s.links) { u32((uint32_t)x.at); u32((uint32_t)x.prop); u32((uint32_t)x.index); u32((uint32_t)x.target); }
    pad(16); put64(32, o.size());
    const size_t ores = o.size();
    for (size_t i = 0; i < s.resources.size(); i++) u64(0);
    pad(16); put64(40, o.size());
    const size_t ou = o.size();
    for (auto& x : s.users) { u32(x.id); u32(x.zero); u64(0); }
    for (size_t i = 0; i < s.resources.size(); i++) { put64(ores + i * 8, o.size()); text(s.resources[i]); }
    for (size_t i = 0; i < s.users.size(); i++) { put64(ou + i * 16 + 8, o.size()); text(s.users[i].name); }
    const size_t Z = o.size();
    put64(48, Z);
    uint32_t nx = 0;
    for (auto& x : s.inst) nx += x.user;
    raw("RSZ\0", 4); u32(16); u32((uint32_t)s.objects.size()); u32((uint32_t)s.inst.size()); u32(nx); u32(0); u64(0); u64(0); u64(0);
    for (int32_t x : s.objects) u32((uint32_t)x);
    put64(Z + 24, o.size() - Z);
    for (auto& x : s.inst) { u32(x.id); u32(x.crc); }
    pad(16); put64(Z + 40, o.size() - Z);
    const size_t ox = o.size();
    for (size_t i = 0; i < s.inst.size(); i++) if (s.inst[i].user) { u32((uint32_t)i); u32(s.inst[i].id); u64(0); }
    size_t k = 0;
    for (auto& x : s.inst) if (x.user) { put64(ox + 16 * k++ + 8, o.size() - Z); text(x.name); }
    pad(16); put64(Z + 32, o.size() - Z);
    for (auto& x : s.inst) for (auto& f : x.f) {
        size_t size, align;
        size_of(f.kind, size, align);
        if (f.list) { pad(4); u32((uint32_t)f.v.size()); }
        for (auto& v : f.v) { pad(align); raw(v.data(), v.size()); }
    }
    return o;
}

inline int32_t link_of(const Field& f) { int32_t v = 0; if (f.kind == 'o' && !f.v.empty() && f.v[0].size() == 4) std::memcpy(&v, f.v[0].data(), 4); return v; }
inline void set_link(Field& f, int32_t v) { std::memcpy(f.v[0].data(), &v, 4); }

// Every number of an instance, changed at once (move: old -> new)
inline void renumber(File& s, const std::function<int32_t(int32_t)>& move) {
    for (int32_t& x : s.objects) x = move(x);
    for (auto& x : s.inst) for (auto& f : x.f) if (f.kind == 'o') for (auto& v : f.v) {
        int32_t n; std::memcpy(&n, v.data(), 4);
        if (n > 0) { n = move(n); std::memcpy(v.data(), &n, 4); }
    }
}
inline void renumber_places(File& s, const std::function<int32_t(int32_t)>& move) {
    for (auto& x : s.infos) { x.at = move(x.at); if (x.parent >= 0) x.parent = move(x.parent); }
    for (auto& x : s.links) { x.at = move(x.at); if (x.target >= 0) x.target = move(x.target); }
}
inline void add_instance(File& s, int32_t at, Inst x) {
    renumber(s, [&](int32_t n) { return n >= at ? n + 1 : n; });
    s.inst.insert(s.inst.begin() + at, std::move(x));
}
inline void drop_instance(File& s, int32_t at) {
    renumber(s, [&](int32_t n) { return n > at ? n - 1 : n; });
    s.inst.erase(s.inst.begin() + at);
}
inline std::string narrow(const std::u16string& t) { std::string s; for (char16_t c : t) s += c < 0x80 ? (char)c : '?'; return s; }

enum class Havok { Same, Added, Removed, Changed, Failed };

// Gives the body part whose mesh `is_part` knows (by the name in its Mesh component) the Havok cloth `user` ("Product/Model/..._havok.user"),
// or takes the part's off when user is empty. As the game's own masters have it: the user file in the part's data container and an
// empty via.havok.HavokCloth beside it, or neither. Same: it is that already. Failed: the data is untouched.
inline Havok set_havok(std::vector<uint8_t>& data, const std::string& user, const std::function<bool(const std::string&)>& is_part) {
    File s;
    if (!read(data, s) || write(s) != data) return Havok::Failed;
    // The object of the part: its components follow it in the object table
    for (size_t g = 0; g < s.infos.size(); g++) {
        const int32_t first = s.infos[g].at, last = first + s.infos[g].parts;
        if (first < 0 || (size_t)last >= s.objects.size()) return Havok::Failed;
        int32_t box = -1, cloth = -1; bool part = false;
        for (int32_t p = first + 1; p <= last; p++) {
            const int32_t k = s.objects[p];
            if (k <= 0 || (size_t)k >= s.inst.size()) return Havok::Failed;
            const Inst& x = s.inst[k];
            if (x.id == CONTAINER) box = p;
            if (x.id == HAVOK_CLOTH) cloth = p;
            if (x.id == MESH) for (auto& f : x.f) if (f.kind == 's' && !f.v.empty()) {
                std::string t;
                for (size_t i = 4; i + 1 < f.v[0].size(); i += 2) if (f.v[0][i]) t += (char)f.v[0][i];
                if (is_part(t)) part = true;
            }
        }
        if (!part) continue;
        if (box < 0) return user.empty() ? Havok::Same : Havok::Failed;
        const int32_t b = s.objects[box];
        if (s.inst[b].f.size() != 3 || s.inst[b].f[2].kind != 'o') return Havok::Failed;
        const int32_t had = link_of(s.inst[b].f[2]);
        if (user.empty()) {
            if (had <= 0 && cloth < 0) return Havok::Same;
            if (cloth >= 0) {
                const int32_t c = s.objects[cloth];
                s.objects.erase(s.objects.begin() + cloth);
                s.infos[g].parts--;
                renumber_places(s, [&](int32_t n) { return n > cloth ? n - 1 : n; });
                drop_instance(s, c);
            }
            const int32_t b2 = [&] { for (int32_t p = first + 1; ; p++) if (s.inst[s.objects[p]].id == CONTAINER) return s.objects[p]; }();
            const int32_t u = link_of(s.inst[b2].f[2]);
            if (u > 0) {
                if (!s.inst[u].user) return Havok::Failed;
                set_link(s.inst[b2].f[2], 0);
                size_t used = 0;
                for (auto& x : s.inst) for (auto& f : x.f) if (f.kind == 'o') for (auto& v : f.v) { int32_t n; std::memcpy(&n, v.data(), 4); used += n == u; }
                if (!used) {
                    for (size_t i = 0; i < s.users.size(); i++) if (s.users[i].name == s.inst[u].name) { s.users.erase(s.users.begin() + i); break; }
                    drop_instance(s, u);
                }
            }
            data = write(s);
            return Havok::Removed;
        }
        if (had > 0) {   // it has one: Outfit 1's
            if (!s.inst[had].user) return Havok::Failed;
            const std::u16string now(user.begin(), user.end());
            if (s.inst[had].name == now) return Havok::Same;
            for (auto& x : s.users) if (x.name == s.inst[had].name) { x.name = now; break; }
            s.inst[had].name = now;
            data = write(s);
            return Havok::Changed;
        }
        const std::u16string name(user.begin(), user.end());
        Inst u; u.id = HAVOK_DATA; u.crc = HAVOK_DATA_CRC; u.user = true; u.name = name;
        // Where the game keeps it: before its container, and in the file's list behind the part's other user files
        size_t place = s.users.size();
        const int32_t chain = link_of(s.inst[b].f[1]);
        if (chain > 0 && s.inst[chain].user) for (size_t i = 0; i < s.users.size(); i++) if (s.users[i].name == s.inst[chain].name) { place = i + 1; break; }
        s.users.insert(s.users.begin() + place, {HAVOK_DATA, 0, name});
        add_instance(s, b, std::move(u));
        set_link(s.inst[b + 1].f[2], b);
        if (cloth < 0) {
            Inst c; c.id = HAVOK_CLOTH; c.crc = 0;
            for (auto& t : TYPES) if (t.id == HAVOK_CLOTH) {
                c.crc = t.crc;
                // The component as every master of the game has it (enabled, 10 steps to settle, no cloth of its own: the container's user file names it)
                const auto val = [](auto v) { std::vector<uint8_t> r(sizeof v); std::memcpy(r.data(), &v, sizeof v); return r; };
                struct V4 { float x, y, z, w; };
                const std::vector<std::vector<uint8_t>> init{val(uint8_t(1)), val(uint8_t(0)), val(0u), val(10u), val(0u), val(1.0f), val(uint8_t(0)),
                    val(0), val(uint8_t(0)), {}, {}, val(uint8_t(0)), val(0.0f), val(uint8_t(0)), val(V4{-1, 0, 0, 0}), val(-1.0f), val(5.0f), val(0.5f), val(3.0f)};
                size_t i = 0;
                for (const char* q = t.fields; *q; q++, i++) {
                    Field f;
                    if (*q == '*') { f.list = true; q++; }
                    f.kind = *q;
                    if (i >= init.size()) return Havok::Failed;
                    if (!f.list) f.v.push_back(init[i]);
                    c.f.push_back(std::move(f));
                }
            }
            add_instance(s, b + 2, std::move(c));
            s.objects.insert(s.objects.begin() + box + 1, b + 2);
            s.infos[g].parts++;
            renumber_places(s, [&](int32_t n) { return n > box ? n + 1 : n; });
        }
        data = write(s);
        return Havok::Added;
    }
    return user.empty() ? Havok::Same : Havok::Failed;
}

// Gives the part's data container the chain file `user` in the place of the one it names. False: it is that already, has none, or the file cannot be edited
inline bool set_chain(std::vector<uint8_t>& data, const std::string& user, const std::function<bool(const std::string&)>& is_part) {
    File s;
    if (user.empty() || !read(data, s) || write(s) != data) return false;
    for (auto& g : s.infos) {
        if (g.at < 0 || (size_t)g.at + (size_t)g.parts >= s.objects.size()) return false;
        int32_t box = 0; bool part = false;
        for (int32_t p = g.at + 1; p <= g.at + g.parts; p++) {
            const int32_t k = s.objects[p];
            if (k <= 0 || (size_t)k >= s.inst.size()) return false;
            if (s.inst[k].id == CONTAINER) box = k;
            if (s.inst[k].id == MESH) for (auto& f : s.inst[k].f) if (f.kind == 's' && !f.v.empty()) {
                std::string t;
                for (size_t i = 4; i + 1 < f.v[0].size(); i += 2) if (f.v[0][i]) t += (char)f.v[0][i];
                if (is_part(t)) part = true;
            }
        }
        if (!part) continue;
        if (!box || s.inst[box].f.size() != 3) return false;
        const int32_t had = link_of(s.inst[box].f[1]);
        const std::u16string now(user.begin(), user.end());
        if (had <= 0 || (size_t)had >= s.inst.size() || !s.inst[had].user || s.inst[had].name == now) return false;
        for (auto& x : s.inst) for (auto& f : x.f) if (&x != &s.inst[box] && f.kind == 'o') for (auto& v : f.v) { int32_t n; std::memcpy(&n, v.data(), 4); if (n == had) return false; }   // (shared with another part)
        for (auto& x : s.users) if (x.name == s.inst[had].name) { x.name = now; break; }
        s.inst[had].name = now;
        data = write(s);
        return true;
    }
    return false;
}

constexpr uint32_t JOINTS = 0xeff0c408, JOINT_LAYER = 0x05882a4b;   // via.motion.JointConstraints and its JointConstraintsLayer, one for each file

inline std::string text_of(const Field& f) {
    std::string t;
    if (f.kind == 's' && !f.v.empty()) for (size_t i = 4; i + 1 < f.v[0].size(); i += 2) if (f.v[0][i]) t += (char)f.v[0][i];
    return t;
}
inline std::vector<uint8_t> text_bytes(const std::string& t) {
    std::vector<uint8_t> r;
    const uint32_t n = t.empty() ? 0 : (uint32_t)t.size() + 1;
    r.insert(r.end(), (const uint8_t*)&n, (const uint8_t*)&n + 4);
    if (n) for (size_t i = 0; i <= t.size(); i++) { r.push_back(i < t.size() ? (uint8_t)t[i] : 0); r.push_back(0); }
    return r;
}
inline std::vector<uint8_t> num_bytes(int32_t v) { return std::vector<uint8_t>((const uint8_t*)&v, (const uint8_t*)&v + 4); }
inline bool same_name(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    const auto low = [](char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; };
    for (size_t i = 0; i < a.size(); i++) if (low(a[i]) != low(b[i])) return false;
    return true;
}
inline Inst new_inst(uint32_t id, const std::vector<std::vector<uint8_t>>& init) {
    Inst c; c.id = id;
    for (auto& t : TYPES) if (t.id == id) {
        c.crc = t.crc;
        size_t i = 0;
        for (const char* q = t.fields; *q; q++, i++) {
            Field f;
            if (*q == '*') { f.list = true; q++; }
            f.kind = *q;
            if (!f.list && i < init.size()) f.v.push_back(init[i]);
            c.f.push_back(std::move(f));
        }
        break;
    }
    return c;
}

// The file's list of resources as the game writes it: every one that is named, once, and no other
inline std::vector<std::u16string> used_resources(const File& s) {
    std::vector<std::u16string> list;
    for (auto& r : s.resources) {
        bool used = false, twice = false;
        for (auto& l : list) if (l == r) twice = true;
        if (twice) continue;
        for (auto& x : s.inst) for (auto& f : x.f) if (f.kind == 's' && !used && !f.list && text_of(f) == narrow(r)) used = true;
        if (used) list.push_back(r);
    }
    return list;
}
// After names were changed for ones the file has already (master_prefab::dress): each once again
inline void tidy(std::vector<uint8_t>& data) {
    File s;
    if (!read(data, s) || write(s) != data) return;
    s.resources = used_resources(s);
    data = write(s);
}

// Gives the part `is_part` knows exactly these joint files, in this order, as its match has them (the masters of the game have their
// Outfit 1's match list: 71 of 73 parts, 30 Dec 2026). The same files already: untouched. 1 changed, 0 the same, -1 failed (untouched)
inline int set_joints(std::vector<uint8_t>& data, const std::vector<std::string>& files, const std::function<bool(const std::string&)>& is_part) {
    File s;
    if (files.empty() || !read(data, s) || write(s) != data) return -1;
    for (size_t g = 0; g < s.infos.size(); g++) {
        const int32_t first = s.infos[g].at, last = first + s.infos[g].parts;
        if (first < 0 || (size_t)last >= s.objects.size()) return -1;
        int32_t mesh = -1, joints = -1; bool part = false;
        for (int32_t p = first + 1; p <= last; p++) {
            const int32_t k = s.objects[p];
            if (k <= 0 || (size_t)k >= s.inst.size()) return -1;
            if (s.inst[k].id == JOINTS) joints = p;
            if (s.inst[k].id == MESH) { mesh = p; for (auto& f : s.inst[k].f) if (is_part(text_of(f))) part = true; }
        }
        if (!part) continue;
        if (joints < 0) {
            const int32_t at = s.objects[mesh] + 1;
            add_instance(s, at, new_inst(JOINTS, {{1}, num_bytes(1)}));   // (enabled, and when it is worked out: as all of the game's masters have it)
            joints = mesh + 1;
            s.objects.insert(s.objects.begin() + joints, at);
            s.infos[g].parts++;
            renumber_places(s, [&](int32_t n) { return n >= joints ? n + 1 : n; });
        }
        const auto me = [&]() -> Inst& { return s.inst[s.objects[joints]]; };
        if (me().f.size() != 3 || !me().f[2].list || me().f[2].kind != 'o') return -1;
        const auto layer = [&](size_t i) { int32_t n; std::memcpy(&n, me().f[2].v[i].data(), 4); return n; };
        std::vector<std::string> has;
        for (size_t i = 0; i < me().f[2].v.size(); i++) {
            const int32_t n = layer(i);
            if (n <= 0 || (size_t)n >= s.inst.size() || s.inst[n].id != JOINT_LAYER || s.inst[n].f.size() != 5) return -1;
            has.push_back(text_of(s.inst[n].f[4]));
        }
        const auto in = [](const std::string& t, const std::vector<std::string>& l) { for (auto& x : l) if (same_name(x, t)) return true; return false; };
        bool same = true;
        for (auto& x : has) if (!in(x, files)) same = false;
        for (auto& x : files) if (!in(x, has)) same = false;
        if (same) return 0;
        while (me().f[2].v.size() > files.size()) {
            const int32_t n = layer(me().f[2].v.size() - 1);
            me().f[2].v.pop_back();
            drop_instance(s, n);
        }
        while (me().f[2].v.size() < files.size()) {
            const int32_t at = s.objects[joints];
            const float one = 1.0f;
            add_instance(s, at, new_inst(JOINT_LAYER, {{0}, num_bytes(3), {0}, std::vector<uint8_t>((const uint8_t*)&one, (const uint8_t*)&one + 4), text_bytes("")}));
            me().f[2].v.push_back(num_bytes(at));
        }
        for (size_t i = 0; i < files.size(); i++) s.inst[layer(i)].f[4].v[0] = text_bytes(files[i]);
        std::vector<std::u16string> list = used_resources(s);
        for (auto& x : files) {
            const std::u16string w(x.begin(), x.end());
            bool there = false;
            for (auto& r : list) if (r == w) there = true;
            if (!there) list.push_back(w);
        }
        s.resources = std::move(list);
        data = write(s);
        return 1;
    }
    return -1;
}

} // namespace master_rsz
