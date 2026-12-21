// Decoder for DRAGON QUEST XI S's pak blocks: LZ5 2.0 (the format later named Lizard 1.0), levels 20-29 and 40-49 (LIZv1 codewords, optional Huffman streams).
// One pak block = one LZ5_compress output: the level byte, then 128 KiB sub-blocks, each either stored (flag 0x80) or five streams (lengths, 16-bit offsets, 24-bit offsets, tokens, literals).
#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
// Decodes src into exactly dst_len bytes. Returns dst_len on success, -1 on any malformed or unsupported input (never reads or writes out of bounds).
long dq_lz5_decode(const uint8_t* src, size_t src_len, uint8_t* dst, size_t dst_len);
#ifdef __cplusplus
}
#endif
