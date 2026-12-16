// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Explorer's Journal (Pokemon Mystery Dungeon: Rescue Team DX) module test. A synthetic self-test: it
// builds a small wonder_mail.bin and reward.bin in memory with made-up values, checks the table reader,
// then checks that the module loads, accepts all three supported game builds, refuses another one and keeps
// running with no game files at all. No game files are needed.
//
// With --romfs <native_data folder> it instead reads the player's own native_data folder and prints the
// parsed Wonder Mail table (tools/rescue-team-dx/check_gamedata.py compares this with its own reader).

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "rtdx_db.cpp"  // the test reads the table loader directly, so it includes the unit

extern "C" const EdenDsmodModuleApi* eden_dsmod_get_module(uint32_t, uint64_t);
extern "C" const EdenDsmodFontExtensions* eden_dsmod_get_font_extensions(uint32_t, uint64_t);

namespace {
std::vector<uint8_t> g_wm, g_rw;
std::string g_dir;

size_t Read(void*, const char* path, uint64_t off, void* out, size_t n) {
    const char* pre = "Data/StreamingAssets/native_data/";
    if (strncmp(path, pre, strlen(pre))) return 0;
    const char* name = path + strlen(pre);
    const std::vector<uint8_t>* mem = nullptr;
    if (g_dir.empty()) {
        if (!strcmp(name, "wonder_mail.bin")) mem = &g_wm;
        else if (!strcmp(name, "reward.bin")) mem = &g_rw;
        if (!mem || mem->empty()) return 0;
        if (!out) return mem->size();
        if (off >= mem->size()) return 0;
        size_t k = std::min(n, size_t(mem->size() - off));
        memcpy(out, mem->data() + off, k);
        return k;
    }
    FILE* f = fopen((g_dir + "/" + name).c_str(), "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    if (!out) { fclose(f); return size_t(sz); }
    fseek(f, long(off), SEEK_SET);
    size_t r = fread(out, 1, n, f);
    fclose(f);
    return r;
}

void Put16(std::vector<uint8_t>& b, size_t at, const std::string& s) {
    for (size_t i = 0; i < s.size(); i++) { b[at + i * 2] = uint8_t(s[i]); b[at + i * 2 + 1] = 0; }
}
void Put64(std::vector<uint8_t>& b, size_t at, uint64_t v) { memcpy(&b[at], &v, 8); }

void BuildSynthetic() {
    g_wm.assign(0x12a0 + 74 * 32, 0);
    g_rw.assign(256 * 48, 0);
    size_t str = 0x40;  // strings sit before the record table, as in the game's file
    for (uint32_t k = 0; k < 74; k++) {
        uint32_t num = 74 - k;  // stored out of order: the loader sorts by mail number
        std::string code = "TEST";
        code += char('A' + num % 26);
        code += "00";
        code += char('0' + num % 10);
        char id[32];
        snprintf(id, sizeof id, "MAIL_PRESENT_%03u", num);
        size_t o = 0x12a0 + k * 32, cp = str + k * 48, ip = cp + 16;
        Put16(g_wm, cp, code);
        Put16(g_wm, ip, id);
        Put64(g_wm, o, cp);
        Put64(g_wm, o + 8, ip);
        Put64(g_wm, o + 16, (num % 5 == 0 ? (uint64_t(1) << 32) : 0) | num);
        Put64(g_wm, o + 24, num);
    }
}
}  // namespace

int main(int argc, char** argv) {
    EdenDsmodHostApi h;
    memset(&h, 0, sizeof h);
    h.read_romfs = Read;
    if (argc >= 3 && !strcmp(argv[1], "--romfs")) {
        g_dir = argv[2];
        if (mail_load(&h)) { printf("ERR\n"); return 1; }
        for (int i = 0; i < g_nmail; i++) {
            const DbMail& m = g_mail[i];
            printf("%d\t%s\t%d\t%u", m.num, m.code, m.special, m.nrw);
            for (int k = 0; k < m.nrw; k++) printf("\t%u:%u", m.rid[k], m.rq[k]);
            printf("\n");
        }
        return 0;
    }
    BuildSynthetic();
    int rc = mail_load(&h);
    assert(rc == 0);
    assert(g_nmail == 74);
    for (int i = 0; i < 74; i++) assert(g_mail[i].num == i + 1);  // sorted
    assert(g_mail[0].code[0] == 'T' && g_mail[0].code[8] == 0);
    assert(g_mail[4].special && !g_mail[3].special);  // mail 5 has the special-request bit
    assert(g_mail[0].nrw == 0);                       // no reward rows were given, so none are listed

    // a broken table is refused, not read past its end
    g_wm.resize(0x12a0 + 10 * 32);
    assert(mail_load(&h) != 0);

    // the module: the supported builds are accepted, another one is refused, and it runs with no files
    const EdenDsmodModuleApi* m = eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH);
    assert(m);
    assert(m->supports_build("9DDA1EFEEF70DE46821AEA8429CA22CF00000000000000000000000000000000"));
    assert(m->supports_build("CA19D0695861144B8A0FD0C438264A7600000000000000000000000000000000"));
    assert(m->supports_build("3AB632DEE82D59448599B2291F30994A00000000000000000000000000000000"));
    assert(!m->supports_build("0000000000000000000000000000000000000000000000000000000000000000"));
    EdenDsmodHostApi none;
    memset(&none, 0, sizeof none);
    none.abi_version = 1;
    none.abi_hash = EDEN_DSMOD_MODULE_ABI_HASH;
    none.read_romfs = Read;  // the synthetic or missing files above: every other read fails
    none.read_memory = [](void*, uint64_t, void*, size_t) -> EdenDsmodBool { return 0; };
    none.is_mapped = [](void*, uint64_t, uint64_t) -> EdenDsmodBool { return 0; };
    none.publish_i64 = [](void*, const char*, int64_t) {};
    none.publish_text = [](void*, const char*, const char*) {};
    none.get_i64 = [](void*, const char*, int64_t f) -> int64_t { return f; };
    none.abi_version = EDEN_DSMOD_MODULE_ABI_VERSION;
    static const uint8_t kEden[16] = {0x9D, 0xDA, 0x1E, 0xFE, 0xEF, 0x70, 0xDE, 0x46, 0x82, 0x1A, 0xEA, 0x84, 0x29, 0xCA, 0x22, 0xCF};
    static const uint8_t kPeanuts[16] = {0xCA, 0x19, 0xD0, 0x69, 0x58, 0x61, 0x14, 0x4B, 0x8A, 0x0F, 0xD0, 0xC4, 0x38, 0x26, 0x4A, 0x76};
    memset(none.build_id, 0x11, sizeof none.build_id);
    assert(!m->create(&none, "{}"));  // another game build: refused, the host shows the version cover
    for (const uint8_t* id : {kEden, kPeanuts}) {
        memcpy(none.build_id, id, 16);
        void* inst = m->create(&none, "{}");
        assert(inst);
        for (int t = 0; t < 8; t++) m->sample(inst, &none);  // no memory and no game files: keeps running
        // the font comes from the player's ui.ab: with no game files decode_font declines (the host retries) and calls the sink never
        const EdenDsmodFontExtensions* fe = eden_dsmod_get_font_extensions(EDEN_DSMOD_FONT_EXT_VERSION, EDEN_DSMOD_FONT_EXT_HASH);
        assert(fe && fe->decode_font && !eden_dsmod_get_font_extensions(EDEN_DSMOD_FONT_EXT_VERSION, 1));
        int sunk = 0;
        assert(!fe->decode_font(inst, (const uint8_t*)"x", 1, &sunk,
                                [](void* r, uint32_t, uint32_t, const EdenDsmodFontGlyph*, uint32_t) { ++*(int*)r; }));
        assert(sunk == 0);
        m->destroy(inst);
    }
    printf("rescue team dx module test: ok\n");
    return 0;
}
