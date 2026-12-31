// SPDX-FileCopyrightText: Copyright 2026 Unicorn Overlord Companion Contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef UO_CPK_H
#define UO_CPK_H

#include "core/mods/dsmod_module_abi.h"

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#define BCDEC_IMPLEMENTATION
#define BCDEC_STATIC
#include "third_party/bcdec/bcdec.h"
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint16_t uo_be16(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static uint32_t uo_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static uint64_t uo_be64(const uint8_t *p) {
    return ((uint64_t)uo_be32(p) << 32) | uo_be32(p + 4);
}

static uint32_t uo_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t uo_le64(const uint8_t *p) {
    return (uint64_t)uo_le32(p) | ((uint64_t)uo_le32(p + 4) << 32);
}

static void uo_utf_decrypt(uint8_t *b, size_t n) {
    if (n < 4 || memcmp(b, "@UTF", 4) == 0) return;
    uint16_t m = 0x655Fu;
    for (size_t i = 0; i < n; ++i) {
        b[i] ^= (uint8_t)(m & 0xFFu);
        m = (uint16_t)((m * 0x4115u) & 0xFFFFu);
    }
}

static size_t uo_utf_type_size(uint8_t ct) {
    switch (ct) {
    case 0: case 1: return 1;
    case 2: case 3: return 2;
    case 4: case 5: case 8: case 10: return 4;
    case 6: case 7: case 11: return 8;
    default: return 0;
    }
}

/* Parse a single-row @UTF table (CPK header) to extract TocOffset and TocSize. */
static int uo_cpk_parse_header(uint8_t *b, size_t n, uint64_t *out_toc_off, uint64_t *out_toc_sz) {
    if (n < 48) return 0;
    uo_utf_decrypt(b, n);
    if (memcmp(b, "@UTF", 4) != 0) return 0;
    b[n - 1] = 0; /* names are compared with strcmp: keep the last one inside the table */
    uint32_t rows_off = uo_be32(b + 8);
    uint32_t str_off = uo_be32(b + 12);
    uint16_t ncols = uo_be16(b + 24);
    uint16_t row_sz = uo_be16(b + 26);
    uint32_t nrows = uo_be32(b + 28);
    if (nrows < 1 || ncols > 64 || (size_t)8 + rows_off + row_sz > n || (size_t)8 + str_off >= n) return 0;

    uint32_t pos = 32;
    uint32_t rp = 8u + rows_off;
    uint64_t toc_off = 0, toc_sz = 0;
    for (uint16_t c = 0; c < ncols; ++c) {
        if (pos + 5 > n) return 0;
        uint8_t fl = b[pos++];
        uint32_t noff = uo_be32(b + pos);
        pos += 4;
        if ((size_t)8 + str_off + noff >= n) return 0;
        const char *cn = (const char *)(b + 8u + (size_t)str_off + noff);
        uint8_t ct = fl & 0x0Fu;
        uint8_t st = fl >> 4;
        uint64_t val = 0;
        size_t tsz = uo_utf_type_size(ct);
        if (st == 3) {
            if (pos + tsz > n) return 0;
            if (tsz == 1) val = b[pos];
            else if (tsz == 2) val = uo_be16(b + pos);
            else if (tsz == 4) val = uo_be32(b + pos);
            else if (tsz == 8) val = uo_be64(b + pos);
            pos += (uint32_t)tsz;
        } else if (st == 5) {
            if (rp + tsz > n) return 0;
            if (tsz == 1) val = b[rp];
            else if (tsz == 2) val = uo_be16(b + rp);
            else if (tsz == 4) val = uo_be32(b + rp);
            else if (tsz == 8) val = uo_be64(b + rp);
            rp += (uint32_t)tsz;
        }
        if (strcmp(cn, "TocOffset") == 0) toc_off = val;
        else if (strcmp(cn, "TocSize") == 0) toc_sz = val;
    }
    if (!toc_off || toc_sz <= 0x10 || toc_sz > (4u << 20)) return 0;
    *out_toc_off = toc_off;
    *out_toc_sz = toc_sz;
    return 1;
}

/* Search a CPK TOC @UTF table for (want_dir, want_file). */
static int uo_cpk_find_in_toc(uint8_t *b, size_t n, const char *want_dir, const char *want_file,
                              uint64_t *out_rel_off, uint64_t *out_fsz) {
    if (n < 48) return 0;
    uo_utf_decrypt(b, n);
    if (memcmp(b, "@UTF", 4) != 0) return 0;
    b[n - 1] = 0; /* names are compared with strcmp: keep the last one inside the table */
    uint32_t rows_off = uo_be32(b + 8);
    uint32_t str_off = uo_be32(b + 12);
    uint16_t ncols = uo_be16(b + 24);
    uint16_t row_sz = uo_be16(b + 26);
    uint32_t nrows = uo_be32(b + 28);
    if (ncols == 0 || ncols > 32 || (size_t)8 + str_off >= n) return 0;
    if ((uint64_t)8u + rows_off + (uint64_t)nrows * row_sz > n) return 0;

    int col_dir = -1, col_fn = -1, col_fsz = -1, col_foff = -1;
    uint8_t ctypes[32], cstor[32];
    uint32_t pos = 32;
    for (uint16_t c = 0; c < ncols; ++c) {
        if (pos + 5 > n) return 0;
        uint8_t fl = b[pos++];
        uint32_t noff = uo_be32(b + pos);
        pos += 4;
        if ((size_t)8 + str_off + noff >= n) return 0;
        const char *cn = (const char *)(b + 8u + (size_t)str_off + noff);
        ctypes[c] = fl & 0x0Fu;
        cstor[c] = fl >> 4;
        if (cstor[c] == 3) pos += (uint32_t)uo_utf_type_size(ctypes[c]);
        if (strcmp(cn, "DirName") == 0) col_dir = c;
        else if (strcmp(cn, "FileName") == 0) col_fn = c;
        else if (strcmp(cn, "FileSize") == 0) col_fsz = c;
        else if (strcmp(cn, "FileOffset") == 0) col_foff = c;
    }
    if (col_fn < 0 || col_fsz < 0 || col_foff < 0) return 0;

    for (uint32_t r = 0; r < nrows; ++r) {
        uint32_t rp = 8u + rows_off + r * row_sz;
        const char *dir = "", *fn = "";
        uint64_t fsz = 0, foff = 0;
        for (uint16_t c = 0; c < ncols; ++c) {
            if (cstor[c] != 5) continue;
            uint8_t ct = ctypes[c];
            size_t tsz = uo_utf_type_size(ct);
            if (rp + tsz > n) return 0;
            uint64_t v = 0;
            const char *sv = "";
            if (ct <= 1) v = b[rp];
            else if (ct <= 3) v = uo_be16(b + rp);
            else if (ct <= 5 || ct == 8) v = uo_be32(b + rp);
            else if (ct <= 7) v = uo_be64(b + rp);
            else if (ct == 10) {
                uint32_t so = uo_be32(b + rp);
                if ((size_t)8 + str_off + so < n) sv = (const char *)(b + 8u + (size_t)str_off + so);
            }
            rp += (uint32_t)tsz;
            if (c == col_dir) dir = sv;
            else if (c == col_fn) fn = sv;
            else if (c == col_fsz) fsz = v;
            else if (c == col_foff) foff = v;
        }
        if (strcmp(fn, want_file) == 0 && (!want_dir || !want_dir[0] || strcmp(dir, want_dir) == 0)) {
            *out_rel_off = foff;
            *out_fsz = fsz;
            return 1;
        }
    }
    return 0;
}

typedef struct CriBitReader {
    const uint8_t *src;
    int64_t pos;
    uint32_t pool;
    int bits;
} CriBitReader;

static uint32_t cri_get_bits(CriBitReader *br, int n) {
    uint32_t res = 0;
    while (n > 0) {
        if (br->bits == 0) {
            if (br->pos < 0) return 0;
            br->pool = br->src[br->pos--];
            br->bits = 8;
        }
        int take = (n < br->bits) ? n : br->bits;
        res = (res << take) | ((br->pool >> (br->bits - take)) & ((1u << take) - 1u));
        br->bits -= take;
        n -= take;
    }
    return res;
}

static uint8_t *uo_decompress_crilayla(const uint8_t *src, size_t src_sz, size_t *out_sz) {
    if (src_sz < 0x110 || memcmp(src, "CRILAYLA", 8) != 0) return 0;
    uint32_t uncomp_sz = uo_le32(src + 8);
    uint32_t hdr_off = uo_le32(src + 12);
    if (uncomp_sz > (32u << 20) || (uint64_t)0x10u + hdr_off + 0x100u > src_sz) return 0;

    size_t total = (size_t)uncomp_sz + 0x100u;
    uint8_t *out = (uint8_t *)malloc(total);
    if (!out) return 0;
    memcpy(out, src + 0x10u + hdr_off, 0x100u);

    CriBitReader br;
    br.src = src;
    br.pos = (int64_t)0x10 + (int64_t)hdr_off - 1;
    br.pool = 0;
    br.bits = 0;

    size_t out_end = total - 1u;
    size_t written = 0;
    while (written < uncomp_sz) {
        if (cri_get_bits(&br, 1)) {
            uint32_t dist = cri_get_bits(&br, 13) + 3u;
            uint32_t len = 3u;
            static const int bseq[3] = {2, 3, 5};
            int cont = 1;
            for (int k = 0; k < 3; ++k) {
                uint32_t v = cri_get_bits(&br, bseq[k]);
                len += v;
                if (v != ((1u << bseq[k]) - 1u)) { cont = 0; break; }
            }
            while (cont) {
                uint32_t v = cri_get_bits(&br, 8);
                len += v;
                if (v != 255u) break;
            }
            size_t back = out_end - written + dist;
            if (back >= total) { free(out); return 0; }
            for (uint32_t i = 0; i < len && written < uncomp_sz; ++i) {
                out[out_end - written] = out[back];
                back--;
                written++;
            }
        } else {
            out[out_end - written] = (uint8_t)cri_get_bits(&br, 8);
            written++;
        }
    }
    *out_sz = total;
    return out;
}

static uint32_t uo_tegra_offset(uint32_t x_bytes, uint32_t y, uint32_t width_bytes, uint32_t bh_gobs) {
    uint32_t gob_w = (width_bytes + 63u) / 64u;
    uint32_t block_y = y / (8u * bh_gobs);
    uint32_t gob_x = x_bytes / 64u;
    uint32_t gob_in_block_y = (y / 8u) % bh_gobs;
    uint32_t gob_idx = block_y * gob_w * bh_gobs + gob_x * bh_gobs + gob_in_block_y;
    uint32_t gx = x_bytes & 63u;
    uint32_t gy = y & 7u;
    uint32_t in_gob = ((gx & 0x20u) << 3) | ((gy & 0x6u) << 5) | ((gx & 0x10u) << 1) |
                      ((gy & 0x1u) << 4) | (gx & 0x0Fu);
    return gob_idx * 512u + in_gob;
}

/* Load a specific sub-texture (tex_idx = 0, 1, ...) from a Vanillaware FTX
 * (BC7 Tegra block-linear) inside a CRI CPK in romfs into RGBA8. */
static inline int uo_load_cpk_ftx_tex_rgba(const EdenDsmodHostApi *h, const char *cpk_name,
                                    const char *want_dir, const char *want_file, int tex_idx,
                                    uint32_t *out_w, uint32_t *out_h, uint8_t **out_rgba) {
    if (!h || !h->read_romfs || tex_idx < 0) return 0;

    uint8_t chdr[0x800];
    if (h->read_romfs(h->userdata, cpk_name, 0, chdr, sizeof(chdr)) < 0x100) return 0;
    if (memcmp(chdr, "CPK ", 4) != 0) return 0;
    uint64_t hdr_utf_sz = uo_le64(chdr + 8);
    if (hdr_utf_sz < 48 || hdr_utf_sz > sizeof(chdr) - 0x10) return 0;

    uint64_t toc_off = 0, toc_sz = 0;
    if (!uo_cpk_parse_header(chdr + 0x10, (size_t)hdr_utf_sz, &toc_off, &toc_sz)) return 0;

    uint8_t *toc = (uint8_t *)malloc((size_t)toc_sz);
    if (!toc) return 0;
    if (h->read_romfs(h->userdata, cpk_name, toc_off, toc, (size_t)toc_sz) < toc_sz ||
        memcmp(toc, "TOC ", 4) != 0) {
        free(toc);
        return 0;
    }
    uint64_t rel_off = 0, fsz = 0;
    int found = uo_cpk_find_in_toc(toc + 0x10, (size_t)(toc_sz - 0x10), want_dir, want_file, &rel_off, &fsz);
    free(toc);
    if (!found || fsz == 0 || fsz > (24u << 20)) return 0;

    uint8_t *raw = (uint8_t *)malloc((size_t)fsz);
    if (!raw) return 0;
    if (h->read_romfs(h->userdata, cpk_name, toc_off + rel_off, raw, (size_t)fsz) < fsz) {
        free(raw);
        return 0;
    }

    uint8_t *dec = raw;
    size_t dec_sz = (size_t)fsz;
    if (fsz >= 16 && memcmp(raw, "CRILAYLA", 8) == 0) {
        dec = uo_decompress_crilayla(raw, (size_t)fsz, &dec_sz);
        free(raw);
        if (!dec) return 0;
    }

    /* Locate the tex_idx-th ".tex" header inside FTEX container */
    size_t tex_off = 0;
    int found_tex = 0;
    int cur_idx = 0;
    for (size_t p = 0; p + 0x40 <= dec_sz; p += 16) {
        if (memcmp(dec + p, ".tex", 4) != 0) continue;
        uint32_t fmt = uo_le32(dec + p + 0x04);
        uint32_t tw = uo_le32(dec + p + 0x0C);
        uint32_t th = uo_le32(dec + p + 0x10);
        uint32_t drel = uo_le32(dec + p + 0x1C);
        uint32_t dsz = uo_le32(dec + p + 0x20);
        if (fmt != 0x4Du || tw == 0 || th == 0 || tw > 4096 || th > 4096 || p + drel + dsz > dec_sz) {
            continue;
        }
        if (cur_idx == tex_idx) {
            tex_off = p;
            found_tex = 1;
            break;
        }
        cur_idx++;
        /* Advance past pixel payload to avoid matching ".tex" bytes inside BC7 blocks */
        size_t skip = p + drel + dsz;
        skip = (skip + 15u) & ~(size_t)15u;
        if (skip > p + 16) p = skip - 16;
    }
    if (!found_tex) { free(dec); return 0; }

    uint32_t w = uo_le32(dec + tex_off + 0x0C);
    uint32_t ht = uo_le32(dec + tex_off + 0x10);
    uint32_t data_rel = uo_le32(dec + tex_off + 0x1C);
    uint32_t data_sz = uo_le32(dec + tex_off + 0x20);

    const uint8_t *pix = dec + tex_off + data_rel;
    uint32_t bw = (w + 3u) / 4u;
    uint32_t bh = (ht + 3u) / 4u;
    uint32_t w_bytes = bw * 16u;
    uint32_t gob_w = (w_bytes + 63u) / 64u;

    /* Auto-match Tegra block_height_gobs (16, 8, 4, 2, 1) against data_sz */
    uint32_t bh_gobs = 16u;
    for (uint32_t cand = 16u; cand >= 1u; cand >>= 1) {
        uint32_t blocks_y = (bh + (8u * cand) - 1u) / (8u * cand);
        uint32_t need = blocks_y * gob_w * cand * 512u;
        if (need == data_sz) { bh_gobs = cand; break; }
        if (cand == 1u) break;
    }

    uint8_t *rgba = (uint8_t *)malloc((size_t)w * ht * 4u);
    if (!rgba) { free(dec); return 0; }

    for (uint32_t by = 0; by < bh; ++by) {
        for (uint32_t bx = 0; bx < bw; ++bx) {
            uint32_t off = uo_tegra_offset(bx * 16u, by, w_bytes, bh_gobs);
            if (off + 16u > data_sz) continue;
            uint8_t blk[64];
            bcdec_bc7(pix + off, blk, 16);
            for (uint32_t py = 0; py < 4u; ++py) {
                uint32_t dy = by * 4u + py;
                if (dy >= ht) continue;
                uint8_t *dst_row = rgba + ((size_t)dy * w + bx * 4u) * 4u;
                uint32_t copy_px = (bx * 4u + 4u <= w) ? 4u : (w - bx * 4u);
                memcpy(dst_row, blk + py * 16u, copy_px * 4u);
            }
        }
    }

    free(dec);
    *out_w = w;
    *out_h = ht;
    *out_rgba = rgba;
    return 1;
}

/* Load a Vanillaware FTX (BC7 Tegra block-linear, tex[0]) from a CRI CPK in romfs into RGBA8. */
static inline int uo_load_cpk_ftx_rgba(const EdenDsmodHostApi *h, const char *cpk_name,
                                const char *want_dir, const char *want_file,
                                uint32_t *out_w, uint32_t *out_h, uint8_t **out_rgba) {
    return uo_load_cpk_ftx_tex_rgba(h, cpk_name, want_dir, want_file, 0, out_w, out_h, out_rgba);
}

/* Load a Vanillaware CharaImg bust portrait (1024x1024 BC7 tex[0]) cropped to
 * head-and-shoulders [192..832, 64..704] and 4x4 alpha-weighted box-downsampled
 * directly to crisp 160x160 RGBA8 (100 KB). Searches UnicornPatch.CPK first,
 * then Unicorn.CPK. Thread-safe with zero shared mutable state. */
static int uo_load_portrait_from_cpk(const EdenDsmodHostApi *h, const char *cpk_name,
                                     const char *file_name,
                                     uint32_t *out_w, uint32_t *out_h, uint8_t **out_rgba) {
    if (!h || !h->read_romfs) return 0;

    uint8_t chdr[0x800];
    if (h->read_romfs(h->userdata, cpk_name, 0, chdr, sizeof(chdr)) < 0x100) return 0;
    if (memcmp(chdr, "CPK ", 4) != 0) return 0;
    uint64_t hdr_utf_sz = uo_le64(chdr + 8);
    if (hdr_utf_sz < 48 || hdr_utf_sz > sizeof(chdr) - 0x10) return 0;

    uint64_t toc_off = 0, toc_sz = 0;
    if (!uo_cpk_parse_header(chdr + 0x10, (size_t)hdr_utf_sz, &toc_off, &toc_sz)) return 0;

    uint8_t *toc = (uint8_t *)malloc((size_t)toc_sz);
    if (!toc) return 0;
    if (h->read_romfs(h->userdata, cpk_name, toc_off, toc, (size_t)toc_sz) < toc_sz ||
        memcmp(toc, "TOC ", 4) != 0) {
        free(toc);
        return 0;
    }
    uint64_t rel_off = 0, fsz = 0;
    int found = uo_cpk_find_in_toc(toc + 0x10, (size_t)(toc_sz - 0x10), "CharaImg", file_name, &rel_off, &fsz);
    free(toc);
    if (!found || fsz == 0 || fsz > (8u << 20)) return 0;

    uint8_t *raw = (uint8_t *)malloc((size_t)fsz);
    if (!raw) return 0;
    if (h->read_romfs(h->userdata, cpk_name, toc_off + rel_off, raw, (size_t)fsz) < fsz) {
        free(raw);
        return 0;
    }

    uint8_t *dec = raw;
    size_t dec_sz = (size_t)fsz;
    if (fsz >= 16 && memcmp(raw, "CRILAYLA", 8) == 0) {
        dec = uo_decompress_crilayla(raw, (size_t)fsz, &dec_sz);
        free(raw);
        if (!dec) return 0;
    }

    size_t tex_off = 0;
    for (size_t p = 0; p + 0x100 <= dec_sz && p <= 0x1000; p += 16) {
        if (memcmp(dec + p, ".tex", 4) == 0) { tex_off = p; break; }
    }
    if (!tex_off) { free(dec); return 0; }

    uint32_t fmt = uo_le32(dec + tex_off + 0x04);
    uint32_t w = uo_le32(dec + tex_off + 0x0C);
    uint32_t ht = uo_le32(dec + tex_off + 0x10);
    uint32_t data_rel = uo_le32(dec + tex_off + 0x1C);
    uint32_t data_sz = uo_le32(dec + tex_off + 0x20);
    if (fmt != 0x4Du || w < 256 || ht < 256 || w > 4096 || ht > 4096 ||
        tex_off + data_rel + data_sz > dec_sz) {
        free(dec);
        return 0;
    }

    const uint8_t *pix = dec + tex_off + data_rel;
    uint32_t bw = (w + 3u) / 4u;
    uint32_t bh = (ht + 3u) / 4u;
    uint32_t w_bytes = bw * 16u;
    uint32_t gob_w = (w_bytes + 63u) / 64u;

    uint32_t bh_gobs = 16u;
    for (uint32_t cand = 16u; cand >= 1u; cand >>= 1) {
        uint32_t blocks_y = (bh + (8u * cand) - 1u) / (8u * cand);
        if (blocks_y * gob_w * cand * 512u == data_sz) { bh_gobs = cand; break; }
        if (cand == 1u) break;
    }

    /* Bust crop window in BC7 block coordinates (for 1024x1024: bx 48..208, by 16..176 -> 160x160) */
    uint32_t bx0 = (w >= 1024u) ? 48u : 0u;
    uint32_t by0 = (ht >= 1024u) ? 16u : 0u;
    uint32_t out_s = (w >= 1024u && ht >= 1024u) ? 160u : (bw < bh ? bw : bh);
    if (bx0 + out_s > bw) out_s = bw - bx0;
    if (by0 + out_s > bh) out_s = bh - by0;

    uint8_t *rgba = (uint8_t *)malloc((size_t)out_s * out_s * 4u);
    if (!rgba) { free(dec); return 0; }

    for (uint32_t oy = 0; oy < out_s; ++oy) {
        uint32_t by = by0 + oy;
        for (uint32_t ox = 0; ox < out_s; ++ox) {
            uint32_t bx = bx0 + ox;
            uint32_t off = uo_tegra_offset(bx * 16u, by, w_bytes, bh_gobs);
            uint8_t *dst = rgba + ((size_t)oy * out_s + ox) * 4u;
            if (off + 16u > data_sz) {
                dst[0] = dst[1] = dst[2] = dst[3] = 0;
                continue;
            }
            uint8_t blk[64];
            bcdec_bc7(pix + off, blk, 16);
            uint32_t sr = 0, sg = 0, sb = 0, sa = 0;
            for (int p = 0; p < 16; ++p) {
                uint32_t a = blk[p * 4 + 3];
                sr += (uint32_t)blk[p * 4 + 0] * a;
                sg += (uint32_t)blk[p * 4 + 1] * a;
                sb += (uint32_t)blk[p * 4 + 2] * a;
                sa += a;
            }
            if (sa > 0) {
                dst[0] = (uint8_t)((sr + (sa >> 1)) / sa);
                dst[1] = (uint8_t)((sg + (sa >> 1)) / sa);
                dst[2] = (uint8_t)((sb + (sa >> 1)) / sa);
                dst[3] = (uint8_t)((sa + 8u) >> 4);
            } else {
                dst[0] = dst[1] = dst[2] = dst[3] = 0;
            }
        }
    }

    free(dec);
    *out_w = out_s;
    *out_h = out_s;
    *out_rgba = rgba;
    return 1;
}

static inline int uo_load_cpk_portrait_rgba(const EdenDsmodHostApi *h, const char *code,
                                     uint32_t *out_w, uint32_t *out_h, uint8_t **out_rgba) {
    if (!code || strncmp(code, "CharaImg", 8) != 0) return 0;
    size_t len = strlen(code);
    if (len < 10 || len > 20) return 0;
    for (size_t i = 0; i < len; ++i) {
        char c = code[i];
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'))
            return 0;
    }
    char fname[32];
    snprintf(fname, sizeof(fname), "%s.ftx", code);
    if (uo_load_portrait_from_cpk(h, "UnicornPatch.CPK", fname, out_w, out_h, out_rgba)) return 1;
    return uo_load_portrait_from_cpk(h, "Unicorn.CPK", fname, out_w, out_h, out_rgba);
}

/* Open a CRI CPK in romfs and return its TOC buffer (caller frees). */
static inline uint8_t *uo_cpk_open_toc(const EdenDsmodHostApi *h, const char *cpk_name,
                                uint64_t *out_toc_off, uint64_t *out_toc_sz) {
    if (!h || !h->read_romfs || !cpk_name) return 0;
    uint8_t chdr[0x800];
    if (h->read_romfs(h->userdata, cpk_name, 0, chdr, sizeof(chdr)) < 0x100) return 0;
    if (memcmp(chdr, "CPK ", 4) != 0) return 0;
    uint64_t hdr_utf_sz = uo_le64(chdr + 8);
    if (hdr_utf_sz < 48 || hdr_utf_sz > sizeof(chdr) - 0x10) return 0;

    uint64_t toc_off = 0, toc_sz = 0;
    if (!uo_cpk_parse_header(chdr + 0x10, (size_t)hdr_utf_sz, &toc_off, &toc_sz)) return 0;
    uint8_t *toc = (uint8_t *)malloc((size_t)toc_sz);
    if (!toc) return 0;
    if (h->read_romfs(h->userdata, cpk_name, toc_off, toc, (size_t)toc_sz) < toc_sz ||
        memcmp(toc, "TOC ", 4) != 0) {
        free(toc);
        return 0;
    }
    *out_toc_off = toc_off;
    *out_toc_sz = toc_sz;
    return toc;
}

/* Extract and CRILAYLA-decompress one file from an already-loaded CPK TOC. */
static inline uint8_t *uo_cpk_read_from_toc(const EdenDsmodHostApi *h, const char *cpk_name,
                                     uint8_t *toc, uint64_t toc_off, uint64_t toc_sz,
                                     const char *want_dir, const char *want_file,
                                     size_t *out_sz) {
    if (!h || !h->read_romfs || !toc || toc_sz <= 0x10) return 0;
    uint64_t rel_off = 0, fsz = 0;
    if (!uo_cpk_find_in_toc(toc + 0x10, (size_t)(toc_sz - 0x10), want_dir, want_file, &rel_off, &fsz))
        return 0;
    if (fsz == 0 || fsz > (4u << 20)) return 0;

    uint8_t *raw = (uint8_t *)malloc((size_t)fsz);
    if (!raw) return 0;
    if (h->read_romfs(h->userdata, cpk_name, toc_off + rel_off, raw, (size_t)fsz) < fsz) {
        free(raw);
        return 0;
    }
    if (fsz >= 16 && memcmp(raw, "CRILAYLA", 8) == 0) {
        size_t dec_sz = 0;
        uint8_t *dec = uo_decompress_crilayla(raw, (size_t)fsz, &dec_sz);
        free(raw);
        if (!dec) return 0;
        *out_sz = dec_sz;
        return dec;
    }
    *out_sz = (size_t)fsz;
    return raw;
}

/*
 * Parse a Vanillaware FMSB message sheet (MsgSheet .fms) and copy strings
 * [first_idx .. first_idx + count - 1] into out_buf (stride bytes per slot).
 * FMSB layout: 0x00="FMSB", 0x14=u32 entry_count, 0x20..0x20+8*N runtime ptr slots,
 * followed by N consecutive NUL-terminated UTF-8 strings.
 */
static inline int uo_fmsb_extract(const uint8_t *buf, size_t sz, int first_idx, int count,
                           char *out_buf, size_t stride) {
    if (!buf || sz < 0x20 || memcmp(buf, "FMSB", 4) != 0 || !out_buf || stride < 2) return 0;
    uint32_t total = uo_le32(buf + 0x14);
    if (total == 0 || total > 65536u) return 0;
    size_t pos = 0x20u + (size_t)total * 8u;
    if (pos >= sz) return 0;

    int copied = 0;
    int end_idx = first_idx + count;
    for (int i = 0; i < (int)total && pos < sz; ++i) {
        size_t start = pos;
        while (pos < sz && buf[pos] != 0) ++pos;
        size_t slen = pos - start;
        if (pos < sz) ++pos; /* skip NUL */
        if (i >= first_idx && i < end_idx) {
            char *dst = out_buf + (size_t)(i - first_idx) * stride;
            size_t j = 0;
            for (size_t k = 0; k < slen && j + 1 < stride; ++k) {
                uint8_t ch = buf[start + k];
                if (ch == '\r' || ch == '\n') { dst[j++] = ' '; continue; }
                if (ch < 0x20u) continue;
                dst[j++] = (char)ch;
            }
            dst[j] = '\0';
            if (j > 0) copied++;
        }
        if (i >= end_idx) break;
    }
    return copied;
}

/* ---------- Runtime HD Map Enhancement & In-Game Map Icon Cropping ---------- */
static inline uint8_t uo_clamp_u8(int v) {
    return (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v));
}

static inline float uo_cubic_w(float x) {
    /* Catmull-Rom spline weight (a = -0.5) */
    float ax = x < 0.0f ? -x : x;
    if (ax <= 1.0f) return (1.5f * ax - 2.5f) * ax * ax + 1.0f;
    if (ax < 2.0f)  return ((-0.5f * ax + 2.5f) * ax - 4.0f) * ax + 2.0f;
    return 0.0f;
}

/* Crop [sx0..sx1, sy0..sy1] from src (sw x sh RGBA8), upscale to (dw x dh) via
 * Catmull-Rom bicubic interpolation, and apply an adaptive unsharp mask so
 * zoomed Overworld and Stage Battle terrain looks crisp instead of blurry. */
static inline uint8_t *uo_crop_upscale_sharpen_rgba(const uint8_t *src, uint32_t sw, uint32_t sh,
                                             float sx0, float sy0, float sx1, float sy1,
                                             uint32_t dw, uint32_t dh, float sharp_amt,
                                             int add_tactical_grid) {
    if (!src || sw == 0 || sh == 0 || dw == 0 || dh == 0 || sx1 <= sx0 || sy1 <= sy0) return 0;
    size_t npx = (size_t)dw * dh;
    uint8_t *bic = (uint8_t *)malloc(npx * 4u);
    if (!bic) return 0;

    float scale_x = (sx1 - sx0) / (float)dw;
    float scale_y = (sy1 - sy0) / (float)dh;

    for (uint32_t y = 0; y < dh; ++y) {
        float fy = sy0 + ((float)y + 0.5f) * scale_y - 0.5f;
        int iy = (int)(fy >= 0.0f ? fy : fy - 1.0f);
        float dy = fy - (float)iy;
        float wy[4] = {uo_cubic_w(dy + 1.0f), uo_cubic_w(dy), uo_cubic_w(dy - 1.0f), uo_cubic_w(dy - 2.0f)};
        int ys[4];
        for (int k = 0; k < 4; ++k) {
            int yy = iy + k - 1;
            if (yy < 0) yy = 0;
            if (yy >= (int)sh) yy = (int)sh - 1;
            ys[k] = yy;
        }
        uint8_t *drow = bic + (size_t)y * dw * 4u;
        for (uint32_t x = 0; x < dw; ++x) {
            float fx = sx0 + ((float)x + 0.5f) * scale_x - 0.5f;
            int ix = (int)(fx >= 0.0f ? fx : fx - 1.0f);
            float dx = fx - (float)ix;
            float wx[4] = {uo_cubic_w(dx + 1.0f), uo_cubic_w(dx), uo_cubic_w(dx - 1.0f), uo_cubic_w(dx - 2.0f)};
            int xs[4];
            for (int k = 0; k < 4; ++k) {
                int xx = ix + k - 1;
                if (xx < 0) xx = 0;
                if (xx >= (int)sw) xx = (int)sw - 1;
                xs[k] = xx;
            }
            float acc[3] = {0.0f, 0.0f, 0.0f};
            for (int ky = 0; ky < 4; ++ky) {
                const uint8_t *srow = src + (size_t)ys[ky] * sw * 4u;
                float r0 = 0.0f, g0 = 0.0f, b0 = 0.0f;
                for (int kx = 0; kx < 4; ++kx) {
                    const uint8_t *p = srow + (size_t)xs[kx] * 4u;
                    float w = wx[kx];
                    r0 += (float)p[0] * w;
                    g0 += (float)p[1] * w;
                    b0 += (float)p[2] * w;
                }
                acc[0] += r0 * wy[ky];
                acc[1] += g0 * wy[ky];
                acc[2] += b0 * wy[ky];
            }
            drow[x * 4u + 0u] = uo_clamp_u8((int)(acc[0] + 0.5f));
            drow[x * 4u + 1u] = uo_clamp_u8((int)(acc[1] + 0.5f));
            drow[x * 4u + 2u] = uo_clamp_u8((int)(acc[2] + 0.5f));
            drow[x * 4u + 3u] = 255u;
        }
    }

    if (sharp_amt <= 0.01f) return bic;

    /* Fast 3x3 unsharp mask + optional subtle tactical grid for Stage Battle crops */
    uint8_t *out = (uint8_t *)malloc(npx * 4u);
    if (!out) return bic;
    int amt256 = (int)(sharp_amt * 256.0f);
    for (uint32_t y = 0; y < dh; ++y) {
        uint32_t ym = (y > 0) ? (y - 1u) : 0u;
        uint32_t yp = (y + 1u < dh) ? (y + 1u) : (dh - 1u);
        const uint8_t *rm = bic + (size_t)ym * dw * 4u;
        const uint8_t *rc = bic + (size_t)y  * dw * 4u;
        const uint8_t *rp = bic + (size_t)yp * dw * 4u;
        uint8_t *dst = out + (size_t)y * dw * 4u;
        int grid_y = (add_tactical_grid && y > 0 && (y % 100u) == 0u);
        for (uint32_t x = 0; x < dw; ++x) {
            uint32_t xm = (x > 0) ? (x - 1u) : 0u;
            uint32_t xp = (x + 1u < dw) ? (x + 1u) : (dw - 1u);
            int grid = grid_y || (add_tactical_grid && x > 0 && (x % 100u) == 0u);
            for (int c = 0; c < 3; ++c) {
                int center = rc[x * 4u + (uint32_t)c];
                int blur = (rm[xm * 4u + (uint32_t)c] + 2 * rm[x * 4u + (uint32_t)c] + rm[xp * 4u + (uint32_t)c] +
                            2 * rc[xm * 4u + (uint32_t)c] + 4 * center + 2 * rc[xp * 4u + (uint32_t)c] +
                            rp[xm * 4u + (uint32_t)c] + 2 * rp[x * 4u + (uint32_t)c] + rp[xp * 4u + (uint32_t)c] + 8) >> 4;
                int diff = center - blur;
                int v = center + ((diff * amt256) >> 8);
                if (grid) v = (v * 7 + (c == 0 ? 210 : (c == 1 ? 185 : 130))) >> 3;
                dst[x * 4u + (uint32_t)c] = uo_clamp_u8(v);
            }
            dst[x * 4u + 3u] = 255u;
        }
    }
    free(bic);
    return out;
}

/* Crop a single real Vanillaware map icon from an atlas sheet into a centered
 * square (out_s x out_s) RGBA8 icon with crisp dark rim shadow, optional tint
 * (for Interface.ftx[17] white-with-outline symbols), and optional amber delivery pip. */
static inline uint8_t *uo_crop_icon_square_rgba(const uint8_t *sheet, uint32_t sw, uint32_t sh,
                                         uint32_t rx, uint32_t ry, uint32_t rw, uint32_t rh,
                                         uint32_t out_s, uint32_t tint_rgb, uint32_t badge_rgb) {
    if (!sheet || sw == 0 || sh == 0 || rw == 0 || rh == 0 || out_s < 16) return 0;
    if (rx + rw > sw || ry + rh > sh) return 0;

    uint8_t *dst = (uint8_t *)calloc((size_t)out_s * out_s, 4u);
    if (!dst) return 0;

    /* Leave 3px margin on all sides for subtle readability shadow & delivery badge */
    float pad = 3.0f;
    float avail = (float)out_s - 2.0f * pad;
    float max_dim = (float)(rw > rh ? rw : rh);
    float sc = avail / max_dim;
    float dw = (float)rw * sc;
    float dh = (float)rh * sc;
    float ox = ((float)out_s - dw) * 0.5f;
    float oy = ((float)out_s - dh) * 0.5f;

    uint32_t tr = (tint_rgb >> 16) & 0xFFu;
    uint32_t tg = (tint_rgb >> 8)  & 0xFFu;
    uint32_t tb = tint_rgb & 0xFFu;
    int do_tint = (tint_rgb != 0u);

    for (uint32_t y = 0; y < out_s; ++y) {
        float sy = ((float)y + 0.5f - oy) / sc - 0.5f;
        if (sy < -0.5f || sy > (float)rh - 0.5f) continue;
        int y0 = (int)(sy >= 0.0f ? sy : 0.0f);
        int y1 = y0 + 1;
        if (y1 >= (int)rh) y1 = (int)rh - 1;
        float fy = sy - (float)y0;
        if (fy < 0.0f) fy = 0.0f;
        if (fy > 1.0f) fy = 1.0f;

        for (uint32_t x = 0; x < out_s; ++x) {
            float sx = ((float)x + 0.5f - ox) / sc - 0.5f;
            if (sx < -0.5f || sx > (float)rw - 0.5f) continue;
            int x0 = (int)(sx >= 0.0f ? sx : 0.0f);
            int x1 = x0 + 1;
            if (x1 >= (int)rw) x1 = (int)rw - 1;
            float fx = sx - (float)x0;
            if (fx < 0.0f) fx = 0.0f;
            if (fx > 1.0f) fx = 1.0f;

            const uint8_t *p00 = sheet + ((size_t)(ry + (uint32_t)y0) * sw + (rx + (uint32_t)x0)) * 4u;
            const uint8_t *p10 = sheet + ((size_t)(ry + (uint32_t)y0) * sw + (rx + (uint32_t)x1)) * 4u;
            const uint8_t *p01 = sheet + ((size_t)(ry + (uint32_t)y1) * sw + (rx + (uint32_t)x0)) * 4u;
            const uint8_t *p11 = sheet + ((size_t)(ry + (uint32_t)y1) * sw + (rx + (uint32_t)x1)) * 4u;

            float w00 = (1.0f - fx) * (1.0f - fy);
            float w10 = fx * (1.0f - fy);
            float w01 = (1.0f - fx) * fy;
            float w11 = fx * fy;

            /* Alpha-weighted bilinear interpolation prevents dark fringe bleed */
            float a = w00 * p00[3] + w10 * p10[3] + w01 * p01[3] + w11 * p11[3];
            if (a < 2.0f) continue;
            float wa00 = w00 * p00[3], wa10 = w10 * p10[3], wa01 = w01 * p01[3], wa11 = w11 * p11[3];
            float inv_a = 1.0f / a;
            uint32_t r = (uint32_t)((wa00 * p00[0] + wa10 * p10[0] + wa01 * p01[0] + wa11 * p11[0]) * inv_a + 0.5f);
            uint32_t g = (uint32_t)((wa00 * p00[1] + wa10 * p10[1] + wa01 * p01[1] + wa11 * p11[1]) * inv_a + 0.5f);
            uint32_t b = (uint32_t)((wa00 * p00[2] + wa10 * p10[2] + wa01 * p01[2] + wa11 * p11[2]) * inv_a + 0.5f);
            if (do_tint) {
                r = (r * tr + 127u) / 255u;
                g = (g * tg + 127u) / 255u;
                b = (b * tb + 127u) / 255u;
            }
            uint8_t *dp = dst + ((size_t)y * out_s + x) * 4u;
            dp[0] = (uint8_t)(r > 255u ? 255u : r);
            dp[1] = (uint8_t)(g > 255u ? 255u : g);
            dp[2] = (uint8_t)(b > 255u ? 255u : b);
            dp[3] = uo_clamp_u8((int)(a + 0.5f));
        }
    }

    /* Subtle dark outer halo so icons pop clearly over bright roads & snow */
    uint8_t *halo = (uint8_t *)calloc((size_t)out_s * out_s, 4u);
    if (halo) {
        for (uint32_t y = 0; y < out_s; ++y) {
            for (uint32_t x = 0; x < out_s; ++x) {
                uint8_t max_a = 0;
                for (int dy = -2; dy <= 2; ++dy) {
                    int yy = (int)y + dy;
                    if (yy < 0 || yy >= (int)out_s) continue;
                    for (int dx = -2; dx <= 2; ++dx) {
                        if (dx * dx + dy * dy > 5) continue;
                        int xx = (int)x + dx;
                        if (xx < 0 || xx >= (int)out_s) continue;
                        uint8_t na = dst[((size_t)yy * out_s + (size_t)xx) * 4u + 3u];
                        if (na > max_a) max_a = na;
                    }
                }
                const uint8_t *fg = dst + ((size_t)y * out_s + x) * 4u;
                uint8_t *hp = halo + ((size_t)y * out_s + x) * 4u;
                uint32_t bg_a = ((uint32_t)max_a * 175u) / 255u;
                uint32_t fg_a = fg[3];
                if (fg_a == 255u) {
                    memcpy(hp, fg, 4);
                } else if (fg_a > 0u || bg_a > 0u) {
                    uint32_t out_a = fg_a + (bg_a * (255u - fg_a) + 127u) / 255u;
                    if (out_a > 0u) {
                        hp[0] = (uint8_t)(((uint32_t)fg[0] * fg_a + 12u * bg_a * (255u - fg_a) / 255u) / out_a);
                        hp[1] = (uint8_t)(((uint32_t)fg[1] * fg_a + 16u * bg_a * (255u - fg_a) / 255u) / out_a);
                        hp[2] = (uint8_t)(((uint32_t)fg[2] * fg_a + 24u * bg_a * (255u - fg_a) / 255u) / out_a);
                        hp[3] = (uint8_t)(out_a > 255u ? 255u : out_a);
                    }
                }
            }
        }
        free(dst);
        dst = halo;
    }

    /* Optional bright badge dot in top-right corner (e.g. Delivery Needed indicator) */
    if (badge_rgb != 0u) {
        uint8_t br = (uint8_t)((badge_rgb >> 16) & 0xFFu);
        uint8_t bg = (uint8_t)((badge_rgb >> 8)  & 0xFFu);
        uint8_t bb = (uint8_t)(badge_rgb & 0xFFu);
        float cx = (float)out_s - 12.0f;
        float cy = 12.0f;
        float rad = 9.0f;
        for (uint32_t y = 0; y < out_s; ++y) {
            for (uint32_t x = 0; x < out_s; ++x) {
                float d2 = ((float)x - cx) * ((float)x - cx) + ((float)y - cy) * ((float)y - cy);
                if (d2 <= (rad + 2.5f) * (rad + 2.5f)) {
                    uint8_t *p = dst + ((size_t)y * out_s + x) * 4u;
                    if (d2 <= rad * rad) {
                        p[0] = br; p[1] = bg; p[2] = bb; p[3] = 255u;
                    } else {
                        p[0] = 24u; p[1] = 16u; p[2] = 8u; p[3] = 255u;
                    }
                }
            }
        }
    }

    return dst;
}

#endif /* UO_CPK_H */
