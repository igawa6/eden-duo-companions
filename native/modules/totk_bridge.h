// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "core/mods/dsmod_module_extensions.h"
#include <cstdint>
#include <cstring>

namespace totk_bridge {

static constexpr uint32_t kMagic = 0x4B544F54u; // "TOTK" LE
static constexpr uint32_t kVersion = 1u;
static constexpr uint32_t kMailboxSize = 4096u;

enum Cmd : uint32_t {
  CMD_HOLD_MATERIALS = 1,
  CMD_PUT_AWAY_ALL = 2,
  CMD_EXTRACT_ZONAI = 3,
  CMD_SET_PURAH_SENSOR = 4,
};

struct alignas(8) Mailbox {
  uint32_t magic;            // +0x00
  uint32_t version;          // +0x04
  uint32_t epoch;            // +0x08 (written by Eden runtime)
  uint32_t tick_count;       // +0x0C (incremented by guest hook every frame)
  uint32_t req_seq;          // +0x10
  uint32_t req_epoch;        // +0x14
  uint32_t req_cmd;          // +0x18
  uint32_t req_arg0;         // +0x1C
  uint32_t req_arg1;         // +0x20
  uint32_t ack_seq;          // +0x24
  int32_t  ack_result;       // +0x28
  uint32_t helper_epoch;     // +0x2C
  int32_t  slots[5];         // +0x30..+0x44
  uint32_t diag_player_ai;   // +0x44
  uint32_t diag_pm_hold;     // +0x48
  uint32_t hold_arm_timer;   // +0x4C
  char     actor_str[64];    // +0x50..+0x90
};
static_assert(sizeof(Mailbox) == 0x90, "TotK Mailbox layout mismatch");

struct BridgeClient {
  bool configured{};
  bool healthy{};
  bool armed{};
  uint32_t epoch{};
  uint32_t last_tick{};
  uint32_t last_req_seq{};
  uint32_t last_ack_seq{};
  int32_t  last_result{};
  uint32_t diag_player_ai{};
  uint32_t diag_pm_hold{};

  void poll(const EdenDsmodHostExtensions* ext) {
    configured = (ext && ext->load_u32 && ext->store_u32 && ext->mailbox_address && ext->mailbox_size >= kMailboxSize);
    if (!configured) {
      healthy = false;
      armed = false;
      return;
    }
    uint32_t magic = 0, ver = 0, ep = 0, ticks = 0, rseq = 0, aseq = 0, res = 0, hep = 0, pai = 0, phold = 0;
    bool ok = true;
    ok = ok && ext->load_u32(ext->userdata, offsetof(Mailbox, magic), &magic);
    ok = ok && ext->load_u32(ext->userdata, offsetof(Mailbox, version), &ver);
    ok = ok && ext->load_u32(ext->userdata, offsetof(Mailbox, epoch), &ep);
    ok = ok && ext->load_u32(ext->userdata, offsetof(Mailbox, tick_count), &ticks);
    ok = ok && ext->load_u32(ext->userdata, offsetof(Mailbox, req_seq), &rseq);
    ok = ok && ext->load_u32(ext->userdata, offsetof(Mailbox, ack_seq), &aseq);
    ok = ok && ext->load_u32(ext->userdata, offsetof(Mailbox, ack_result), &res);
    ok = ok && ext->load_u32(ext->userdata, offsetof(Mailbox, helper_epoch), &hep);
    ok = ok && ext->load_u32(ext->userdata, offsetof(Mailbox, diag_player_ai), &pai);
    ok = ok && ext->load_u32(ext->userdata, offsetof(Mailbox, diag_pm_hold), &phold);
    if (!ok) {
      healthy = false;
      armed = false;
      return;
    }
    epoch = ep;
    last_tick = ticks;
    last_ack_seq = aseq;
    last_result = static_cast<int32_t>(res);
    diag_player_ai = pai;
    diag_pm_hold = phold;
    healthy = (magic == kMagic && ver == kVersion && ep != 0 && hep == ep);
    armed = healthy && ticks > 0;
    if (last_req_seq < aseq) last_req_seq = aseq;
    if (last_req_seq < rseq) last_req_seq = rseq;
  }

  bool send_cmd(const EdenDsmodHostExtensions* ext, uint32_t cmd, uint32_t arg0, uint32_t arg1,
                const int32_t* slots_in = nullptr, int slot_count = 0, const char* actor = nullptr) {
    if (!ext || !ext->load_u32 || !ext->store_u32 || !ext->store_u64 || !ext->mailbox_address) {
      return false;
    }
    uint32_t magic = 0, ep = 0, hep = 0, rseq = 0;
    if (!ext->load_u32(ext->userdata, offsetof(Mailbox, magic), &magic) ||
        !ext->load_u32(ext->userdata, offsetof(Mailbox, epoch), &ep) ||
        !ext->load_u32(ext->userdata, offsetof(Mailbox, helper_epoch), &hep) ||
        !ext->load_u32(ext->userdata, offsetof(Mailbox, req_seq), &rseq)) {
      return false;
    }
    if (magic != kMagic || ep == 0 || hep != ep) {
      return false;
    }
    uint32_t next_seq = (rseq > last_req_seq ? rseq : last_req_seq) + 1u;
    if (next_seq == 0) next_seq = 1u;

    int32_t slots_buf[5]{-1, -1, -1, -1, -1};
    for (int i = 0; i < slot_count && i < 5; ++i) {
      slots_buf[i] = slots_in[i];
    }
    char actor_buf[64]{};
    if (actor && actor[0]) {
      std::strncpy(actor_buf, actor, sizeof(actor_buf) - 1);
    }

    bool ok = true;
    ok = ok && ext->store_u32(ext->userdata, offsetof(Mailbox, req_epoch), ep);
    ok = ok && ext->store_u32(ext->userdata, offsetof(Mailbox, req_cmd), cmd);
    ok = ok && ext->store_u32(ext->userdata, offsetof(Mailbox, req_arg0), arg0);
    ok = ok && ext->store_u32(ext->userdata, offsetof(Mailbox, req_arg1), arg1);
    for (int i = 0; i < 5; ++i) {
      ok = ok && ext->store_u32(ext->userdata, offsetof(Mailbox, slots) + static_cast<uint32_t>(i * 4),
                                static_cast<uint32_t>(slots_buf[i]));
    }
    for (int i = 0; i < 8; ++i) {
      uint64_t chunk = 0;
      std::memcpy(&chunk, actor_buf + i * 8, 8);
      ok = ok && ext->store_u64(ext->userdata, offsetof(Mailbox, actor_str) + static_cast<uint32_t>(i * 8), chunk);
    }
    // Note: ext->store_u32 uses store-release semantics per dsmod_module_extensions.h
    ok = ok && ext->store_u32(ext->userdata, offsetof(Mailbox, req_seq), next_seq);
    if (ok) {
      last_req_seq = next_seq;
    }
    return ok;
  }
};

} // namespace totk_bridge
