// SPDX-FileCopyrightText: Copyright 2026 bitesnake3
// SPDX-License-Identifier: GPL-3.0-or-later
// ---- Art: the player's game files as the renderer's resources (v0.40) ------------------------------------------
// Fonts (NeueFrutigerWorld-*.ufont, plain OpenType) and the text tables (Game/Data/Event.locres) come from the legacy
// pak pakchunk0-Switch.pak; the UI textures from the IoStore containers (BC1-7 or ASTC, linear). The recipes are
// embedded zlib-compressed (art_recipes_gen.h, made by companion/recipe_bin.py from our own drawing steps).
#pragma once
#include "sz_art.inc"

constexpr const char* kArtPrefix = "module:sz:art/";
EdenDsmodAstcDecoder g_decode_astc = nullptr;
void* g_ext_userdata = nullptr;

// UE FString in a buffer -> UTF-8
inline bool FStrUtf8(const uint8_t* d, size_t size, size_t& p, std::string& out) {
    if (p + 4 > size) return false;
    int32_t n;
    std::memcpy(&n, d + p, 4);
    p += 4;
    out.clear();
    if (n == 0) return true;
    if (n > 0) {
        if (size_t(n) > (1u << 22) || p + size_t(n) > size) return false;
        out.assign(reinterpret_cast<const char*>(d + p), size_t(n) - 1);
        p += size_t(n);
        return true;
    }
    const size_t chars = size_t(-int64_t(n));
    if (chars > (1u << 22) || p + chars * 2 > size) return false;
    for (size_t i = 0; i + 1 < chars; ++i) {
        uint32_t c = d[p + 2 * i] | (d[p + 2 * i + 1] << 8);
        if (c >= 0xD800 && c < 0xDC00 && i + 2 < chars) {
            const uint32_t lo = d[p + 2 * i + 2] | (d[p + 2 * i + 3] << 8);
            c = 0x10000 + ((c - 0xD800) << 10) + (lo - 0xDC00);
            ++i;
        }
        if (c < 0x80) out += char(c);
        else if (c < 0x800) { out += char(0xC0 | (c >> 6)); out += char(0x80 | (c & 63)); }
        else if (c < 0x10000) { out += char(0xE0 | (c >> 12)); out += char(0x80 | ((c >> 6) & 63)); out += char(0x80 | (c & 63)); }
        else { out += char(0xF0 | (c >> 18)); out += char(0x80 | ((c >> 12) & 63)); out += char(0x80 | ((c >> 6) & 63)); out += char(0x80 | (c & 63)); }
    }
    p += chars * 2;
    return true;
}

// The legacy pak (pak v11, encrypted index, Oodle blocks): only what the companion needs from it.
class LegacyPak {
public:
    bool Open(const Rom& rom, const std::string& path, std::string& err) {
        path_ = path;
        const size_t size = rom.Size(path);
        if (size < 1024) { err = "no pak"; return false; }
        uint8_t tail[512];
        if (!rom.Read(path, size - 512, tail, 512)) { err = "tail"; return false; }
        int at = -1;
        for (int i = 512 - 4; i >= 0; --i) if (Le(tail + i, 4) == 0x5A6F12E1u) { at = i; break; }
        if (at < 0 || at + 44 > 512) { err = "no footer"; return false; }
        const uint64_t io = Le(tail + at + 8, 8), isz = Le(tail + at + 16, 8);
        if (isz == 0 || isz > (64u << 20)) { err = "index size"; return false; }
        std::vector<uint8_t> idx((isz + 15) & ~size_t(15));
        if (!rom.Read(path, io, idx.data(), idx.size())) { err = "index read"; return false; }
        if (!g_pak_key_ok) { err = "no key"; return false; }
        AesDecrypt(idx.data(), idx.size());
        size_t p = 0;
        std::string mount;
        if (!FStrUtf8(idx.data(), isz, p, mount)) { err = "mount"; return false; }
        auto i32 = [&]() { int32_t v = 0; if (p + 4 <= isz) std::memcpy(&v, &idx[p], 4); p += 4; return v; };
        auto i64 = [&]() { int64_t v = 0; if (p + 8 <= isz) std::memcpy(&v, &idx[p], 8); p += 8; return v; };
        i32(); i64();                                   // entries, path hash seed
        if (i32()) { i64(); i64(); p += 20; }            // path hash index
        if (!i32()) { err = "no directory index"; return false; }
        const int64_t fo = i64(), fsz = i64();
        p += 20;
        const int32_t encsz = i32();
        if (encsz < 0 || p + size_t(encsz) > isz) { err = "entries"; return false; }
        enc_.assign(idx.begin() + p, idx.begin() + p + encsz);
        if (fsz <= 0 || fsz > (64 << 20)) { err = "dir size"; return false; }
        std::vector<uint8_t> dir((size_t(fsz) + 15) & ~size_t(15));
        if (!rom.Read(path, uint64_t(fo), dir.data(), dir.size())) { err = "dir read"; return false; }
        AesDecrypt(dir.data(), dir.size());
        size_t q = 0;
        auto di32 = [&]() { int32_t v = 0; if (q + 4 <= size_t(fsz)) std::memcpy(&v, &dir[q], 4); q += 4; return v; };
        const int32_t ndirs = di32();
        std::string dn, fn;
        for (int32_t d = 0; d < ndirs && q < size_t(fsz); ++d) {
            if (!FStrUtf8(dir.data(), size_t(fsz), q, dn)) break;
            const int32_t nfiles = di32();
            for (int32_t k = 0; k < nfiles && q < size_t(fsz); ++k) {
                if (!FStrUtf8(dir.data(), size_t(fsz), q, fn)) break;
                const int32_t eo = di32();
                std::string full = mount + dn + fn;
                while (full.rfind("../", 0) == 0) full.erase(0, 3);
                if (full.find("/Localization/") != std::string::npos || full.find("/Font/FontFace/") != std::string::npos)
                    files_[full] = uint32_t(eo);
            }
        }
        return !files_.empty();
    }
    bool Read(const Rom& rom, const std::string& file, std::vector<uint8_t>& out) {
        auto it = files_.find(file);
        if (it == files_.end() || it->second + 4 > enc_.size()) return false;
        const uint8_t* e = enc_.data() + it->second;
        const uint32_t v = uint32_t(Le(e, 4));
        size_t p = 4;
        auto nxt = [&](bool big) { uint64_t x = Le(enc_.data() + it->second + p, big ? 8 : 4); p += big ? 8 : 4; return x; };
        uint64_t bs = uint64_t(v & 0x3f) << 11;
        if ((v & 0x3f) == 0x3f) bs = nxt(false);
        const uint32_t nblocks = (v >> 6) & 0xffff, encrypted = (v >> 22) & 1, cm = (v >> 23) & 0x3f;
        const uint64_t off = nxt(!((v >> 31) & 1)), usz = nxt(!((v >> 30) & 1));
        const uint64_t csz = cm ? nxt(!((v >> 29) & 1)) : usz;
        std::vector<uint32_t> blocks;
        if (cm && (nblocks > 1 || (nblocks == 1 && encrypted)))
            for (uint32_t i = 0; i < nblocks; ++i) blocks.push_back(uint32_t(nxt(false)));
        if (usz > (64u << 20)) return false;
        const uint64_t base = off + 8 + 8 + 8 + 4 + 20 + (cm ? 4 + 16 * uint64_t(nblocks) : 0) + 1 + 4;
        out.clear();
        if (!cm) {
            std::vector<uint8_t> raw(encrypted ? (usz + 15) & ~uint64_t(15) : usz);
            if (!rom.Read(path_, base, raw.data(), raw.size())) return false;
            if (encrypted) AesDecrypt(raw.data(), raw.size());
            out.assign(raw.begin(), raw.begin() + usz);
            return true;
        }
        if (blocks.empty()) blocks.push_back(uint32_t(csz));
        uint64_t pos = base, left = usz;
        out.reserve(usz);
        for (uint32_t c : blocks) {
            const uint64_t rd = encrypted ? (uint64_t(c) + 15) & ~uint64_t(15) : c;
            std::vector<uint8_t> raw(rd);
            if (!rom.Read(path_, pos, raw.data(), raw.size())) return false;
            pos += rd;
            if (encrypted) AesDecrypt(raw.data(), raw.size());
            const uint64_t u = std::min<uint64_t>(bs, left);
            std::vector<uint8_t> dec(u);
            if (cm == 1 && !OodleDecode(raw.data(), c, dec.data(), u)) return false;
            out.insert(out.end(), dec.begin(), dec.end());
            left -= u;
        }
        return out.size() == usz;
    }

private:
    std::string path_;
    std::vector<uint8_t> enc_;
    std::unordered_map<std::string, uint32_t> files_;
};

// Localization table (.locres v2/v3) into "Namespace|Key" -> text
inline bool ParseLocres(const std::vector<uint8_t>& b, std::unordered_map<std::string, std::string>& out) {
    if (b.size() < 32) return false;
    size_t p = 16;
    const uint8_t ver = b[p++];
    int64_t stroff;
    std::memcpy(&stroff, &b[p], 8);
    p += 8;
    auto i32 = [&](size_t& q) { int32_t v = 0; if (q + 4 <= b.size()) std::memcpy(&v, &b[q], 4); q += 4; return v; };
    if (ver >= 3) i32(p);
    if (stroff < 0 || size_t(stroff) >= b.size()) return false;
    size_t q = size_t(stroff);
    const int32_t ns = i32(q);
    if (ns < 0 || ns > 1000000) return false;
    std::vector<std::string> strs(ns);
    for (auto& s : strs) { if (!FStrUtf8(b.data(), b.size(), q, s)) return false; if (ver >= 3) i32(q); }
    const int32_t nns = i32(p);
    std::string space, key;
    for (int32_t i = 0; i < nns; ++i) {
        if (ver >= 2) i32(p);
        if (!FStrUtf8(b.data(), b.size(), p, space)) return false;
        const int32_t nk = i32(p);
        for (int32_t k = 0; k < nk; ++k) {
            if (ver >= 2) i32(p);
            if (!FStrUtf8(b.data(), b.size(), p, key)) return false;
            i32(p);
            const int32_t si = i32(p);
            if (si >= 0 && si < ns) out.emplace(space + "|" + key, strs[size_t(si)]);
        }
    }
    return true;
}

// UTexture2D: mip 0 from the .uasset (inline) or the .ubulk; BC1-7, B8G8R8A8, G8, ASTC (Eden's own decoder)
inline bool DecodeTexture(const std::vector<uint8_t>& asset, const std::vector<uint8_t>& bulk, art::Img& out) {
    const uint8_t* b = asset.data();
    const size_t n = asset.size();
    for (size_t i = 20; i + 16 < n; ++i) {
        if (b[i] != 'P' || b[i + 1] != 'F' || b[i + 2] != '_') continue;
        int32_t slen, w, h;
        std::memcpy(&slen, b + i - 4, 4);
        if (slen < 4 || slen > 32 || i + size_t(slen) > n || b[i + slen - 1] != 0) continue;
        const std::string fmt(reinterpret_cast<const char*>(b + i), size_t(slen) - 1);
        std::memcpy(&w, b + i - 16, 4);
        std::memcpy(&h, b + i - 12, 4);
        if (w <= 0 || h <= 0 || w > 8192 || h > 8192) continue;
        auto source = [&](size_t need) -> const uint8_t* {
            if (bulk.size() >= need) return bulk.data();
            if (i + size_t(slen) + 12 + need <= n) return b + i + slen + 12;
            if (i + size_t(slen) + 16 + need <= n) return b + i + slen + 16;
            return nullptr;
        };
        out = art::Img(w, h, 4);
        if (fmt.rfind("PF_ASTC_", 0) == 0) {
            const int bw = std::atoi(fmt.c_str() + 8), bh = std::atoi(fmt.c_str() + fmt.find('x') + 1);
            if (bw < 4 || bh < 4 || !g_decode_astc) return false;
            const size_t need = size_t((w + bw - 1) / bw) * ((h + bh - 1) / bh) * 16;
            const uint8_t* src = source(need);
            return src && g_decode_astc(g_ext_userdata, w, h, bw, bh, src, need, out.px.data(), out.px.size());
        }
        int bpb = 16, bc = 0;
        if (fmt == "PF_DXT1") { bpb = 8; bc = 1; }
        else if (fmt == "PF_DXT3") bc = 2;
        else if (fmt == "PF_DXT5") bc = 3;
        else if (fmt == "PF_BC4") { bpb = 8; bc = 4; }
        else if (fmt == "PF_BC5") bc = 5;
        else if (fmt == "PF_BC7") bc = 7;
        else if (fmt != "PF_B8G8R8A8" && fmt != "PF_R8G8B8A8" && fmt != "PF_G8") return false;
        const int nbx = (w + 3) / 4, nby = (h + 3) / 4;
        const size_t need = bc ? size_t(nbx) * nby * bpb : size_t(w) * h * (fmt == "PF_G8" ? 1 : 4);
        const uint8_t* src = source(need);
        if (!src) return false;
        std::fill(out.px.begin(), out.px.end(), 255);
        if (!bc) {
            for (size_t q = 0; q < size_t(w) * h; ++q) {
                uint8_t* d = &out.px[q * 4];
                if (fmt == "PF_G8") { d[0] = d[1] = d[2] = src[q]; continue; }
                const uint8_t* s = src + q * 4;
                if (fmt == "PF_B8G8R8A8") { d[0] = s[2]; d[1] = s[1]; d[2] = s[0]; d[3] = s[3]; }
                else std::memcpy(d, s, 4);
            }
            return true;
        }
        for (int by = 0; by < nby; ++by)
            for (int bx = 0; bx < nbx; ++bx) {
                const uint8_t* s = src + (size_t(by) * nbx + bx) * bpb;
                uint8_t* d = out.px.data() + (size_t(by) * 4 * w + size_t(bx) * 4) * 4;
                switch (bc) {
                case 1: bcn::DecodeBc1(s, d, bx * 4, by * 4, w, h); break;
                case 2: bcn::DecodeBc2(s, d, bx * 4, by * 4, w, h); break;
                case 3: bcn::DecodeBc3(s, d, bx * 4, by * 4, w, h); break;
                case 4: bcn::DecodeBc4(s, d, bx * 4, by * 4, w, h, false); break;
                case 5: bcn::DecodeBc5(s, d, bx * 4, by * 4, w, h, false); break;
                default: bcn::DecodeBc7(s, d, bx * 4, by * 4, w, h);
                }
            }
        if (bc == 4) for (size_t q = 0; q < size_t(w) * h; ++q) { out.px[q * 4 + 1] = out.px[q * 4 + 2] = out.px[q * 4]; out.px[q * 4 + 3] = 255; }
        return true;
    }
    return false;
}

// The renderer's resources, read once from the player's game and kept for the session.
struct GameArt : art::Resources {
    Instance* inst = nullptr;
    const EdenDsmodHostApi* host = nullptr;
    bool tried = false, ok = false;
    std::string why;
    LegacyPak pak;
    std::unordered_map<std::string, std::vector<uint8_t>> fontBytes;
    std::unordered_map<std::string, stbtt_fontinfo> fonts;
    std::unordered_map<std::string, std::string> text;
    std::unordered_map<std::string, art::Img> textures;
    art::Renderer renderer;

    std::chrono::steady_clock::time_point last{};
    std::unordered_map<std::string, art::Img> warm;  // v0.40.2: drawn ahead, not yet asked for
    std::unordered_set<std::string> served;           // asked for already (the host caches those)
    bool warm_started = false;
    std::mutex amu;  // serialises drawing; inst->mu is taken only for the moments the game's containers are read
    bool Ready(Instance* i, const EdenDsmodHostApi* h) {
        inst = i; host = h;
        if (ok) return true;
        const auto now = std::chrono::steady_clock::now();
        if (tried && now - last < std::chrono::seconds(1)) return false;  // the game may still be starting: retry
        tried = true;
        last = now;
        text.clear();
        { std::lock_guard l(inst->mu); inst->EnsureOpen(host); }  // also finds the pak key
        Rom rom{host};
        pak = LegacyPak();
        if (!pak.Open(rom, "romfs:/SparkingZERO/Content/Paks/pakchunk0-Switch.pak", why)) { why = "pak: " + why; return false; }
        for (const char* t : {"Game", "Data", "Event", "Scenario"}) {  // the tables the recipes were made from
            std::vector<uint8_t> b;
            const std::string f = std::string("SparkingZERO/Content/Localization/") + t + "/en/" + t + ".locres";
            if (!pak.Read(rom, f, b) || !ParseLocres(b, text)) { why = std::string("text table ") + t; return false; }
        }
        int raw = 0;
        unsigned char* blob = reinterpret_cast<unsigned char*>(stbi_zlib_decode_malloc_guesssize_headerflag(
            reinterpret_cast<const char*>(kArtRecipesZ), int(sizeof kArtRecipesZ), int(kArtRecipesRaw), &raw, 1));
        if (!blob || raw != int(kArtRecipesRaw)) { why = "recipes"; return false; }
        recipes_.assign(blob, blob + raw);
        std::free(blob);
        if (!renderer.Load(recipes_.data(), recipes_.size())) { why = "recipes format"; return false; }
        ok = true;
        Log(host, EDEN_DSMOD_LOG_INFO, "art: " + std::to_string(text.size()) + " strings, " + std::to_string(renderer.recipes().Nodes()) + " recipe steps");
        return true;
    }
    bool Texture(const std::string& name, art::Img& out) override {
        auto it = textures.find(name);
        if (it != textures.end()) { out = it->second; return true; }
        const char* path = ArtTexturePath(name);
        if (!path) return false;
        std::vector<uint8_t> asset, bulk;
        {
            std::lock_guard l(inst->mu);
            if (!inst->ReadFile(host, std::string(path) + ".uasset", asset)) return false;
            inst->ReadFile(host, std::string(path) + ".ubulk", bulk);
        }
        if (!DecodeTexture(asset, bulk, out)) return false;
        textures[name] = out;
        return true;
    }
    const stbtt_fontinfo* Font(const std::string& file) override {
        auto it = fonts.find(file);
        if (it != fonts.end()) return &it->second;
        std::string stem = file.substr(0, file.rfind('.'));
        std::vector<uint8_t>& b = fontBytes[file];
        Rom rom{host};
        if (!pak.Read(rom, "SparkingZERO/Content/SS/UI/Font/FontFace/" + stem + ".ufont", b)) return nullptr;
        stbtt_fontinfo& fi = fonts[file];
        if (!stbtt_InitFont(&fi, b.data(), stbtt_GetFontOffsetForIndex(b.data(), 0))) { fonts.erase(file); return nullptr; }
        return &fi;
    }
    const std::string* Text(const std::string& key) override {
        auto it = text.find(key);
        return it == text.end() ? nullptr : &it->second;
    }

private:
    std::vector<uint8_t> recipes_;
};

// v0.40.2: the pictures a player sees first on each tab. Drawn in the background as soon as the game's files can be
// read, so switching tabs while the game is still loading finds them ready instead of an empty page.
const char* const kArtWarm[] = {"wait_all.png", "page_battle.png", "page_hud.png", "page_objectives.png",
                                "page_stats.png", "st/record.png", "st/live.png", "battle_waiting.png",
                                "hud/wait.png", "o/ob_wait.png", "st/wait.png"};
GameArt* g_art = nullptr;  // one per process: the game files do not change during a session
std::once_flag g_art_once;
std::thread g_warm;
std::mutex g_warm_mu;
std::atomic<bool> g_art_stop{false};

GameArt* Art() {
    std::call_once(g_art_once, [] { g_art = new GameArt(); });
    return g_art;
}

void StartWarm(GameArt* g) {  // caller holds g->amu
    std::lock_guard l(g_warm_mu);
    if (g->warm_started) return;
    g->warm_started = true;
    g_warm = std::thread([g] {
        for (const char* n : kArtWarm) {
            if (g_art_stop) return;
            std::lock_guard lock(g->amu);
            if (g->warm.count(n) || g->served.count(n)) continue;
            art::Img im;
            std::string err;
            if (g->renderer.Picture(n, *g, im, &err)) g->warm[n] = std::move(im);
        }
    });
}

// Called before the instance goes away: the warm-up thread reads the game's containers through it.
void ArtShutdown() {
    g_art_stop = true;
    {
        std::lock_guard l(g_warm_mu);
        if (g_warm.joinable()) g_warm.join();
    }
    if (g_art) {
        std::lock_guard lock(g_art->amu);
        g_art->warm.clear();
        g_art->served.clear();
        g_art->warm_started = false;
    }
    g_art_stop = false;
}

EdenDsmodBool LoadArt(Instance* inst, const EdenDsmodHostApi* host, const std::string& name, void* receiver,
                      EdenDsmodImageSink sink) {
    GameArt* g = Art();
    std::unique_lock lock(g->amu);
    const auto t0 = std::chrono::steady_clock::now();
    // Before the game runs nothing can be drawn. Waiting a little here (on the asset worker) rather than failing at
    // once keeps the host from giving up on the picture: it asks for a failed one only four more times.
    for (int i = 0; !g->Ready(inst, host); ++i) {
        if (i >= 20 || g_art_stop) {
            static bool said = false;
            if (!said && !g->why.empty()) { said = true; Log(host, EDEN_DSMOD_LOG_WARNING, "art unavailable (retrying): " + g->why); }
            return EDEN_DSMOD_FALSE;
        }
        lock.unlock();
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
        lock.lock();
    }
    StartWarm(g);
    g->served.insert(name);
    art::Img im;
    auto w = g->warm.find(name);
    if (w != g->warm.end()) {  // drawn ahead: hand it over (the host keeps it from here on)
        im = std::move(w->second);
        g->warm.erase(w);
    } else {
        std::string err;
        if (!g->renderer.Picture(name, *g, im, &err)) {
            Log(host, EDEN_DSMOD_LOG_WARNING, "art " + name + ": " + err);
            return EDEN_DSMOD_FALSE;
        }
        if (!err.empty()) Log(host, EDEN_DSMOD_LOG_INFO, "art " + name + ": " + err);
    }
    const long ms = long(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
    static int drawn = 0;
    static long total = 0;
    ++drawn;
    total += ms;
    if (ms >= 500 || drawn % 50 == 0)
        Log(host, EDEN_DSMOD_LOG_INFO, "art " + name + ": " + std::to_string(ms) + " ms (" + std::to_string(drawn) + " drawn, " + std::to_string(total) + " ms in all)");
    sink(receiver, uint32_t(im.w), uint32_t(im.h), im.px.data(), im.px.size());
    return EDEN_DSMOD_TRUE;
}
