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

/* Load a Vanillaware FTX (BC7 Tegra block-linear) from a CRI CPK in romfs into RGBA8. */
static inline int uo_load_cpk_ftx_rgba(const EdenDsmodHostApi *h, const char *cpk_name,
                                const char *want_dir, const char *want_file,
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
    int found = uo_cpk_find_in_toc(toc + 0x10, (size_t)(toc_sz - 0x10), want_dir, want_file, &rel_off, &fsz);
    free(toc);
    if (!found || fsz == 0 || fsz > (16u << 20)) return 0;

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

    /* Locate first ".tex" header inside FTEX container (typically at 0xC0) */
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
    if (fmt != 0x4Du || w == 0 || ht == 0 || w > 4096 || ht > 4096 ||
        tex_off + data_rel + data_sz > dec_sz) {
        free(dec);
        return 0;
    }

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

#endif /* UO_CPK_H */
