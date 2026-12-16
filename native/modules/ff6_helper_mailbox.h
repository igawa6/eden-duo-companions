// SPDX-FileCopyrightText: Copyright 2026 blocker-3
// SPDX-License-Identifier: GPL-3.0-or-later

// FINAL FANTASY VI (Pixel Remaster) guest helper mailbox (native/helper/ff6_guest_helper.S): the
// module side. 4096 bytes, epoch word at 4092 (the load plan's mailbox_epoch_offset). The helper
// has no request/answer ops; the module only sets the hide option and renews its lease, and reads
// the helper's own words for the log. Offsets here and the .equ table at the top of the .S file
// must match.
#pragma once

#include <cstdint>

namespace ff6_helper_mailbox {

inline constexpr std::uint32_t MailboxSize = 4096;
inline constexpr std::uint32_t EpochOffset = 4092;
inline constexpr std::uint32_t MagicValue = 0x48364646; // 'FF6H'

inline constexpr std::uint32_t OffMagic = 0x000;
/// guest: +1 every MainGame.LateUpdate (once per game frame)
inline constexpr std::uint32_t OffHeartbeat = 0x004;
/// module: bit 0 = hide the game's battle menu windows on the first screen
inline constexpr std::uint32_t OffHideOn = 0x080;
/// module: the heartbeat value the hide holds until; renewed every sample, so a companion that
/// stopped sampling (closed, crashed, paused) gives the windows back after HideLeaseFrames
inline constexpr std::uint32_t OffHideLease = 0x084;
/// guest: passes that ran with the option on and the lease fresh
inline constexpr std::uint32_t OffDiagPasses = 0x0A0;
/// guest: bit k set while window k is held (0 command list, 1 item window, 2 target header,
/// 3 ability list, 4 equip window, 5 key help bar, 6 command message, 7 command input)
inline constexpr std::uint32_t OffDiagHeld = 0x0A4;
/// guest: BattleInfomationController state tag, -1 when there is no battle UI
inline constexpr std::uint32_t OffDiagState = 0x0A8;
inline constexpr std::uint32_t OffDiagMenu = 0x0B0; // u64
inline constexpr std::uint32_t OffDiagInfo = 0x0B8; // u64

/// Game frames the lease outlives the last sample (~1.5 s at 60 fps).
inline constexpr std::uint32_t HideLeaseFrames = 90;

} // namespace ff6_helper_mailbox
