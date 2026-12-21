// LZ5 2.0 / Lizard 1.0 decoder for DRAGON QUEST XI S's pak blocks, written from the format: LIZv1 codewords (levels 20-29, 40-49) only; the LZ4-codeword levels are refused.
// Huffman streams use zstd's HUF decoder (the same Huffman format LZ5 2.0's bundled HUF wrote). Every read and write is bounds-checked; malformed input returns -1.
#include "dq11_lz5.h"
#include <stdlib.h>
#include <string.h>
#include "huf.h"

enum { F_LITERALS = 1, F_FLAGS = 2, F_OFF16 = 4, F_OFF24 = 8, F_LEN = 16, F_STORED = 128 };
enum { SUB_BLOCK = 1 << 17, MAX_SHORT_LIT = 7, MAX_SHORT_MATCH = 15, LAST_LONG_OFF = 31, LONG_OFF_MIN = 16 };

typedef struct { const uint8_t *p, *e; } span;

static uint32_t le24(const uint8_t* p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16; }

// One of a sub-block's five streams: stored (u24 length, bytes) or Huffman (u24 decoded length, u24 coded length, HUF 4-stream data) decoded into buf
static int read_stream(int huff, const uint8_t** ip, const uint8_t* iend, uint8_t* buf, span* s) {
  if (!huff) {
    if (iend - *ip < 3) return 0;
    size_t n = le24(*ip);
    if ((size_t)(iend - *ip - 3) < n) return 0;
    s->p = *ip + 3; s->e = s->p + n; *ip = s->e;
    return 1;
  }
  if (iend - *ip < 6) return 0;
  size_t n = le24(*ip), c = le24(*ip + 3);
  const uint8_t* cs = *ip + 6;
  if (n == 0 || n > SUB_BLOCK || c == 0 || c > n || (size_t)(iend - cs) < c) return 0;
  if (c == n) memcpy(buf, cs, n);
  else if (c == 1) memset(buf, cs[0], n);
  else {
    HUF_CREATE_STATIC_DTABLEX2(dt, HUF_TABLELOG_MAX);
    uint32_t wk[HUF_DECOMPRESS_WORKSPACE_SIZE_U32];
    size_t r = HUF_decompress4X_hufOnly_wksp(dt, buf, n, cs, c, wk, sizeof wk, 0);
    if (HUF_isError(r) || r != n) return 0;
  }
  s->p = buf; s->e = buf + n; *ip = cs + c;
  return 1;
}

// A length past its short field, kept in the literal stream where it falls: one byte below 254, else 254 + u16 or 255 + u24 (the separate length stream stays empty in LZ5 2.0)
static int ext_len(span* s, size_t* v) {
  if (s->p >= s->e) return 0;
  unsigned b = *s->p;
  if (b < 254) { *v = b; s->p += 1; return 1; }
  size_t need = b == 254 ? 3 : 4;
  if ((size_t)(s->e - s->p) < need) return 0;
  *v = b == 254 ? (size_t)(s->p[1] | s->p[2] << 8) : le24(s->p + 1);
  s->p += need;
  return 1;
}

static long decode(const uint8_t* src, size_t src_len, uint8_t* dst, size_t dst_len, uint8_t* bufs) {
  const uint8_t *ip = src + 1, *iend = src + src_len;
  uint8_t *op = dst, *oend = dst + dst_len;
  size_t last_off = 0;
  while (ip < iend) {
    unsigned flags = *ip++;
    if (flags == F_STORED) {
      if (iend - ip < 3) return -1;
      size_t n = le24(ip); ip += 3;
      if ((size_t)(iend - ip) < n || (size_t)(oend - op) < n) return -1;
      memcpy(op, ip, n); op += n; ip += n;
      continue;
    }
    if (flags & ~(unsigned)(F_LITERALS | F_FLAGS | F_OFF16 | F_OFF24)) return -1;
    span len, o16, o24, tok, lit;
    if (!read_stream(0, &ip, iend, NULL, &len)
        || !read_stream(flags & F_OFF16, &ip, iend, bufs, &o16)
        || !read_stream(flags & F_OFF24, &ip, iend, bufs + SUB_BLOCK, &o24)
        || !read_stream(flags & F_FLAGS, &ip, iend, bufs + 2 * SUB_BLOCK, &tok)
        || !read_stream(flags & F_LITERALS, &ip, iend, bufs + 3 * SUB_BLOCK, &lit)) return -1;
    while (tok.p < tok.e) {
      unsigned t = *tok.p++;
      size_t n;
      if (t >= 32) {   // literals (3 bits), 16-bit offset or the last one (bit 7), match length (4 bits)
        n = t & MAX_SHORT_LIT;
        if (n == MAX_SHORT_LIT) { if (!ext_len(&lit, &n)) return -1; n += MAX_SHORT_LIT; }
        if ((size_t)(lit.e - lit.p) < n || (size_t)(oend - op) < n) return -1;
        memcpy(op, lit.p, n); op += n; lit.p += n;
        if (!(t >> 7)) {
          if (o16.e - o16.p < 2) return -1;
          last_off = (size_t)(o16.p[0] | o16.p[1] << 8); o16.p += 2;
        }
        n = (t >> 3) & MAX_SHORT_MATCH;
        if (n == MAX_SHORT_MATCH) { size_t x; if (!ext_len(&lit, &x)) return -1; n = x + MAX_SHORT_MATCH; }
      } else {   // a match with a 24-bit offset and no literals: length 16-46 in the token, or 31 + a length
        if (t < LAST_LONG_OFF) n = t + LONG_OFF_MIN;
        else { if (!ext_len(&lit, &n)) return -1; n += LAST_LONG_OFF + LONG_OFF_MIN; }
        if (o24.e - o24.p < 3) return -1;
        last_off = le24(o24.p); o24.p += 3;
      }
      if (last_off == 0 || last_off > (size_t)(op - dst) || (size_t)(oend - op) < n) return -1;
      const uint8_t* m = op - last_off;
      for (size_t i = 0; i < n; i++) op[i] = m[i];   // byte by byte: a match may overlap its own output
      op += n;
    }
    size_t n = (size_t)(lit.e - lit.p);   // the sub-block's last literals
    if ((size_t)(oend - op) < n) return -1;
    memcpy(op, lit.p, n); op += n;
  }
  return op == oend ? (long)dst_len : -1;
}

long dq_lz5_decode(const uint8_t* src, size_t src_len, uint8_t* dst, size_t dst_len) {
  if (!src || !dst || src_len < 1 || dst_len > 0x7fffffff) return -1;
  unsigned level = src[0];
  if (level < 20 || level > 49 || (level / 10) % 2) return -1;   // 10-19 and 30-39 use LZ4 codewords: not used by the game, refused
  uint8_t* bufs = malloc(4 * (size_t)SUB_BLOCK);
  if (!bufs) return -1;
  long r = decode(src, src_len, dst, dst_len, bufs);
  free(bufs);
  return r;
}
