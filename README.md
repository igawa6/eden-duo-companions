<h1 align="center">Eden Duo Companions</h1>

<p align="center">
  Second-screen companions for <a href="https://github.com/igawa6/eden-duo">Eden Duo</a>, one installable package per game.
</p>

<div align="center">
  <a href="https://discord.gg/r6vBWKAqCK"><img src="https://img.shields.io/badge/Discord-5865F2?style=for-the-badge&logo=discord&logoColor=white" alt="Discord"></a>&nbsp;<a href="https://ko-fi.com/igawa6"><img src="https://img.shields.io/badge/Support_me_on_Ko--fi-F16061?style=for-the-badge&logo=ko-fi&logoColor=white" alt="Ko-fi"></a>&nbsp;<a href="https://ko-fi.com/polls/7th-Poll-Next-Switch-Game-on-Eden-Duo-N2D42APT91"><img src="https://img.shields.io/badge/%F0%9F%97%B3%EF%B8%8F_Next_Game_Poll-1ABC9C?style=for-the-badge" alt="Poll"></a>
</div>

---

A companion turns the second screen of a dual-screen Android handheld into a live, touchable panel for the game you are playing: maps, menus, status and more, read from the running game. Since Eden Duo 1.4.0 a companion can also share a single screen with the game, so a phone, tablet or foldable works too. Each companion ships as a `.dsmod.zip` package and is installed from the game's **Add-ons** menu in Eden Duo.

This repository holds the companion source code, packages, documentation and screenshots. The emulator itself lives in [Eden Duo](https://github.com/igawa6/eden-duo).

## Supported Games

| No | Game | Title ID | Patch Version | Download | Contributor/<br>Supporter |
|---:|------|----------|---------------|----------|:---------:|
| 1 | [Persona 5 Royal](#persona-5-royal) | `01005CA01580E000` | 1.0.2 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/persona5royal-1.1.2) | 🥇<br><a href="https://www.reddit.com/user/gymgooner123"><img src="https://img.shields.io/badge/gymgooner123-FF4500?style=flat-square&logo=reddit&logoColor=white" style="vertical-align: middle;" alt="gymgooner123"></a> |
| 2 | [Metroid Dread](#metroid-dread) | `010093801237C000` | 2.1.0 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/metroid-dread-1.0.1) | |
| 3 | [The Legend of Zelda: Link's Awakening](#the-legend-of-zelda-links-awakening) | `01006BB00C6F0000` | 1.0.1 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/links-awakening-1.0.1) | |
| 4 | [Mario Kart 8 Deluxe](#mario-kart-8-deluxe) (also with CTGP-DX v1.1.1) | `0100152000022000` | 4.0.1, 4.0.0, 3.0.3 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/mario-kart-8-deluxe-1.0.3) | |
| 5 | [Super Mario Bros. Wonder](#super-mario-bros-wonder) | `010015100B514000` | 1.2.1 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/super-mario-bros-wonder-1.0.3) | ⭐<br><a href="https://www.patreon.com/cw/KalebPowell"><img src="https://img.shields.io/badge/KalebPowell-FF424D?style=flat-square&logo=patreon&logoColor=white" style="vertical-align: middle;" alt="KalebPowell"></a> |
| 6 | [Animal Crossing: New Horizons](#animal-crossing-new-horizons) | `01006F8002326000` | 3.0.3 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/animal-crossing-new-horizons-1.0.1) | 🥇<br><a href="https://ko-fi.com/W5J3253HW9"><img src="https://img.shields.io/badge/MsMeriBerry-F16061?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="MsMeriBerry"></a> |
| 7 | [Fire Emblem: Three Houses](#fire-emblem-three-houses) | `010055D009F78000` | 1.2.0 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/fire-emblem-three-houses-1.0.4) | |
| 8 | [The Binding of Isaac: Afterbirth+ and Repentance DLC](#the-binding-of-isaac-afterbirth-and-repentance-dlc) | `010021C000B6A000` | 1.7.9b | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/the-binding-of-isaac-1.0.3) | 🥇<br><a href="https://ko-fi.com/U3I527XBIL"><img src="https://img.shields.io/badge/Armando_Chacon-F16061?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Armando Chacon"></a> |
| 9 | [Pokémon Brilliant Diamond / Luminescent Platinum](#pokemon-brilliant-diamond-luminescent-platinum) | `0100000011D90000` | 1.3.0 (vanilla or Luminescent Platinum 2.2F) | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/pokemon-luminescent-platinum-1.0.5) | 🗳️<br><a href="https://ko-fi.com/polls/Next-Switch-Game-on-Eden-Duo-M0V127VUYA"><img src="https://img.shields.io/badge/Poll_Winner-1ABC9C?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Poll Winner"></a> |
| 10 | [Pokémon Shining Pearl / Luminescent Platinum](#pokemon-shining-pearl-luminescent-platinum) | `010018E011D92000` | 1.3.0 (vanilla or Luminescent Platinum 2.2F) | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/pokemon-shining-pearl-1.0.5) | 🗳️<br><a href="https://ko-fi.com/polls/Next-Switch-Game-on-Eden-Duo-M0V127VUYA"><img src="https://img.shields.io/badge/Poll_Winner-1ABC9C?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Poll Winner"></a> |
| 11 | [Crash Team Racing Nitro-Fueled](#crash-team-racing-nitro-fueled) | `0100F9F00C696000` | 1.0.15 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/crash-team-racing-nitro-fueled-1.0.0) | |
| 12 | [Dragon Quest III HD-2D Remake](#dragon-quest-iii-hd-2d-remake) | `01003E601E324000` | 1.1.0, 1.1.2 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/dragon-quest-iii-hd-2d-remake-1.1.1) | 🥇<br><a href="https://ko-fi.com/G0I027XSOG"><img src="https://img.shields.io/badge/jzc-F16061?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="jzc"></a> |
| 13 | [Chained Echoes](#chained-echoes) | `0100C510166F0000` | 1.41 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/chained-echoes-1.0.0) | 🥇<br><a href="https://ko-fi.com/U7U31RLL6S"><img src="https://img.shields.io/badge/Jadesigns-F16061?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Jadesigns"></a> |
| 14 | [Yoru Tomosu](#yoru-tomosu) | `0100C2901153C000` | 1.0.0 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/yoru-tomosu-1.0.0) | 🥇<br><a href="https://ko-fi.com/igawa6/commissions"><img src="https://img.shields.io/badge/Anon.-F16061?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Anon."></a> |
| 15 | [Diablo III: Eternal Collection](#diablo-iii-eternal-collection) | `01001B300B9BE000` | 2.7.7, 2.7.6 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/diablo-iii-eternal-collection-1.0.0) | 🥇<br><a href="https://ko-fi.com/Z2B723BQK6"><img src="https://img.shields.io/badge/shy-F16061?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="shy"></a> |
| 16 | [Farming Simulator: Nintendo Switch Edition](#farming-simulator-nintendo-switch-edition) | `0100D04004176000` | 1.5.0.1 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/farming-simulator-nintendo-switch-edition-1.0.1) | 🥇<br><a href="https://ko-fi.com/igawa6/commissions"><img src="https://img.shields.io/badge/Anon.-F16061?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Anon."></a> |
| 17 | [VA-11 Hall-A: Cyberpunk Bartender Action](#va-11-hall-a-cyberpunk-bartender-action) | `010086500D3C8000` | 1.0.0 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/va-11-hall-a-1.0.1) | ⭐<br><a href="https://ko-fi.com/matinc"><img src="https://img.shields.io/badge/Mati-F16061?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Mati"></a> |
| 18 | [The Legend of Zelda: Breath of the Wild](#the-legend-of-zelda-breath-of-the-wild) | `01007EF00011E000` | 1.9.0, 1.6.0 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/breath-of-the-wild-1.2.0) | 🗳️<br><a href="https://ko-fi.com/polls/2nd-Poll-Next-Switch-Game-on-Eden-Duo-Q6B3284653"><img src="https://img.shields.io/badge/Poll_Winner-1ABC9C?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Poll Winner"></a> |
| 19 | [Castlevania: Belmont's Curse](#castlevania-belmonts-curse) | `0100BA4026E94000` | 1.1.0 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/castlevania-belmonts-curse-1.0.1) | 🥇<br><a href="https://www.reddit.com/user/gymgooner123"><img src="https://img.shields.io/badge/gymgooner123-FF4500?style=flat-square&logo=reddit&logoColor=white" style="vertical-align: middle;" alt="gymgooner123"></a> |
| 20 | [Super Mario Odyssey](#super-mario-odyssey) | `0100000000010000` | 1.4.1 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/super-mario-odyssey-1.0.1) | 🥈<br><a href="https://ko-fi.com/s/9e92af191b"><img src="https://img.shields.io/badge/Chip_In-C0C0C0?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Chip In"></a> |
| 21 | [The Legend of Zelda: Echoes of Wisdom](#the-legend-of-zelda-echoes-of-wisdom) | `01008CF01BAAC000` | 1.1.0 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/echoes-of-wisdom-1.0.3) | 🗳️<br><a href="https://ko-fi.com/polls/3rd-Poll-Next-Switch-Game-on-Eden-Duo-C7J128KB48"><img src="https://img.shields.io/badge/Poll_Winner-1ABC9C?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Poll Winner"></a> |
| 22 | [Dave the Diver](#dave-the-diver) | `010097F018538000` | 1.0.6.1267 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/dave-the-diver-1.0.2) | ⭐<br><a href="https://discord.gg/r6vBWKAqCK"><img src="https://img.shields.io/badge/jadesigns.-5865F2?style=flat-square&logo=discord&logoColor=white" style="vertical-align: middle;" alt="jadesigns."></a> |
| 23 | [Persona 3 Portable](#persona-3-portable) | `0100DCD01525A000` | 1.0.0 (base game) | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/persona-3-portable-1.1.1) | ⭐<br><a href="https://github.com/jschroeder1"><img src="https://img.shields.io/badge/jschroeder1-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="jschroeder1"></a><br><a href="https://github.com/speerit1"><img src="https://img.shields.io/badge/speerit1-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="speerit1"></a> |
| 24 | [Fire Emblem Engage](#fire-emblem-engage) | `0100A6301214E000` | 2.0.0 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/fire-emblem-engage-1.0.1) | 🥇<br><a href="https://ko-fi.com/igawa6/commissions"><img src="https://img.shields.io/badge/Anon.-F16061?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Anon."></a> |
| 25 | [Octopath Traveler 0](#octopath-traveler-0) | `01005270232F2000` | 1.0.5 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/octopath-traveler-0-1.0.0) | 🥇<br><a href="https://ko-fi.com/W7W1DAK7T"><img src="https://img.shields.io/badge/TwoBitSprite-F16061?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="TwoBitSprite"></a> |
| 26 | [Pokémon Sword](#pokemon-sword) | `0100ABF008968000` | 1.3.2 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/pokemon-sword-1.0.3) | 🥇<br><a href="https://ko-fi.com/Y1Q8291E0L"><img src="https://img.shields.io/badge/Khaz_Otter-F16061?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Khaz Otter"></a> |
| 27 | [Pokémon Shield](#pokemon-shield) | `01008DB008C2C000` | 1.3.2 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/pokemon-shield-1.0.3) | 🥇<br><a href="https://ko-fi.com/Y1Q8291E0L"><img src="https://img.shields.io/badge/Khaz_Otter-F16061?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Khaz Otter"></a> |
| 28 | [Cult of the Lamb](#cult-of-the-lamb) | `01002E7016C46000` | 1.5.27, 1.5.28 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/cult-of-the-lamb-1.1.2) | ⭐<br><a href="https://github.com/AlterDigga"><img src="https://img.shields.io/badge/AlterDigga-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="AlterDigga"></a> |
| 29 | [Kirby's Return to Dream Land Deluxe](#kirbys-return-to-dream-land-deluxe) | `01006B601380E000` | 1.0.0 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/kirbys-return-to-dream-land-deluxe-1.0.1) | ⭐<br><a href="https://ko-fi.com/fabvx"><img src="https://img.shields.io/badge/fabvx-F16061?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Support fabvx on Ko-fi"></a> |
| 30 | [Monster Sanctuary](#monster-sanctuary) | `0100A0F00DA68000` | 2.1.0.32 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/monster-sanctuary-1.0.1) | 🥇<br><a href="https://ko-fi.com/igawa6/commissions"><img src="https://img.shields.io/badge/Anon.-F16061?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Anon."></a> |
| 31 | [My Time at Sandrock](#my-time-at-sandrock) | `0100B63016916000` | 1.4.2 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/my-time-at-sandrock-1.0.0) | 🥇<br><a href="https://ko-fi.com/U7U71VTM7K"><img src="https://img.shields.io/badge/Helen_Tracy-F16061?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Helen Tracy"></a> |
| 32 | [Resident Evil 4](#resident-evil-4) | `010099A00BC1E000` | 1.0.2 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/resident-evil-4-1.0.1) | 🗳️<br><a href="https://ko-fi.com/polls/4rd-Poll-Next-Switch-Game-on-Eden-Duo-I7Z428XZNI"><img src="https://img.shields.io/badge/Poll_Winner-1ABC9C?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Poll Winner"></a> |
| 33 | [The Legend of Zelda: Skyward Sword HD](#the-legend-of-zelda-skyward-sword-hd) | `01002DA013484000` | 1.0.1 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/skyward-sword-hd-1.0.2) | 🥇<br><a href="https://discord.gg/r6vBWKAqCK"><img src="https://img.shields.io/badge/eminham-5865F2?style=flat-square&logo=discord&logoColor=white" style="vertical-align: middle;" alt="eminham"></a> |
| 34 | [Star Ocean: The Second Story R](#star-ocean-the-second-story-r) | `010065301A2E0000` | 1.1.0 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/star-ocean-the-second-story-r-1.0.2) | ⭐<br><a href="https://discord.gg/r6vBWKAqCK"><img src="https://img.shields.io/badge/jadesigns.-5865F2?style=flat-square&logo=discord&logoColor=white" style="vertical-align: middle;" alt="jadesigns."></a> |
| 35 | [Pokémon Legends: Z-A](#pokemon-legends-za) | `0100F43008C44000` | 2.0.2 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/pokemon-legends-z-a-1.1.0) | ⭐<br><a href="https://ko-fi.com/sickops"><img src="https://img.shields.io/badge/Sickops-F16061?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Support Sickops on Ko-fi"></a><br><a href="https://github.com/ddagent"><img src="https://img.shields.io/badge/ddagent-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="ddagent"></a> |
| 36 | [FINAL FANTASY RESONANCE](#final-fantasy-resonance) | `0100606026F12000` | 1.0.1 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/final-fantasy-resonance-1.0.13) | ⭐<br><a href="https://github.com/danielcamilo1"><img src="https://img.shields.io/badge/danielcamilo1-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="danielcamilo1"></a><br><a href="https://github.com/victorcarre6"><img src="https://img.shields.io/badge/victorcarre6-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="victorcarre6"></a><br><a href="https://github.com/GeigeeTech"><img src="https://img.shields.io/badge/GeigeeTech-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="GeigeeTech"></a> |
| 37 | [The Legend of Zelda: Tears of the Kingdom](#the-legend-of-zelda-tears-of-the-kingdom) | `0100F2C0115B6000` | 1.4.3 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/tears-of-the-kingdom-1.0.1) | ⭐<br><a href="https://github.com/aldotms89"><img src="https://img.shields.io/badge/aldotms89-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="aldotms89"></a> |
| 38 | [Digimon Story Time Stranger](#digimon-story-time-stranger) | `010062E01FE0C000` | 1.2.2 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/digimon-story-time-stranger-1.0.0) | ⭐<br><a href="https://github.com/TorchicIsla"><img src="https://img.shields.io/badge/TorchicIsla-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="TorchicIsla"></a> |
| 39 | [Pokémon Legends: Arceus](#pokemon-legends-arceus) | `01001F5010DFA000` | 1.1.1 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/pokemon-legends-arceus-1.0.2) | 🗳️<br><a href="https://ko-fi.com/polls/5th-Poll-Next-Switch-Game-on-Eden-Duo-Y2S729BJ48"><img src="https://img.shields.io/badge/Poll_Winner-1ABC9C?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Poll Winner"></a> |
| 40 | [Xenoblade Chronicles X: Definitive Edition](#xenoblade-chronicles-x-definitive-edition) | `0100453019AA8000` | 1.0.2 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/xenoblade-chronicles-x-definitive-edition-1.0.0) | 🥇<br><a href="https://ko-fi.com/Q5X32A9KIV"><img src="https://img.shields.io/badge/Pokemonlover-F16061?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Pokemonlover"></a> |
| 41 | [Pokémon Mystery Dungeon: Rescue Team DX](#pokemon-mystery-dungeon-rescue-team-dx) | `01003D200BAA2000` | 1.0.0 to 1.0.2 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/pokemon-mystery-dungeon-rescue-team-dx-1.0.2) | ⭐<br><a href="https://github.com/TorchicIsla"><img src="https://img.shields.io/badge/TorchicIsla-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="TorchicIsla"></a> |
| 42 | [Mario & Luigi: Brothership](#mario--luigi-brothership) | `01006D0017F7A000` | 1.0.1 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/mario-and-luigi-brothership-1.0.1) | ⭐<br><a href="https://ko-fi.com/fabvx"><img src="https://img.shields.io/badge/fabvx-F16061?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Support fabvx on Ko-fi"></a> |
| 43 | [Metroid Prime Remastered](#metroid-prime-remastered) | `010012101468C000` | 1.0.0 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/metroid-prime-remastered-1.0.1) | ⭐<br><a href="https://github.com/dhjohn0"><img src="https://img.shields.io/badge/dhjohn0-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="dhjohn0"></a> |
| 44 | [The Legend of Zelda: Tears of the Kingdom Purah Pad](#the-legend-of-zelda-tears-of-the-kingdom-purah-pad) | `0100F2C0115B6000` | 1.2.0, 1.4.3 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/tears-of-the-kingdom-purah-pad-1.0.0-sickops.3) | ⭐<br><a href="https://ko-fi.com/sickops"><img src="https://img.shields.io/badge/Sickops-F16061?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Support Sickops on Ko-fi"></a> |
| 45 | [Xenoblade Chronicles 3](#xenoblade-chronicles-3) | `010074F013262000` | 2.2.0 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/xenoblade-chronicles-3-1.0.1) | ⭐<br><a href="https://github.com/arlomonroe"><img src="https://img.shields.io/badge/arlomonroe-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="arlomonroe"></a> |
| 46 | [FINAL FANTASY VI (Pixel Remaster)](#final-fantasy-vi-pixel-remaster) | `0100AA001415E000` | update v458752 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/final-fantasy-vi-pixel-remaster-1.0.2) | ⭐<br><a href="https://github.com/blocker-3"><img src="https://img.shields.io/badge/blocker--3-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="blocker-3"></a> |
| 47 | [Hades II](#hades-ii) | `0100A00019DE0000` | Base, v655360 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/hades-ii-1.0.0) | ⭐<br><a href="https://ko-fi.com/sickops"><img src="https://img.shields.io/badge/Sickops-F16061?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Support Sickops on Ko-fi"></a> |
| 48 | [FANTASY LIFE i: The Girl Who Steals Time](#fantasy-life-i-the-girl-who-steals-time) | `0100755017EE0000` | 2.2.0 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/fantasy-life-i-the-girl-who-steals-time-1.0.0) | ⭐<br><a href="https://github.com/blocker-3"><img src="https://img.shields.io/badge/blocker--3-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="blocker-3"></a> |
| 49 | [Kirby and the Forgotten Land](#kirby-and-the-forgotten-land) | `01004D300C5AE000` | 1.1.0 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/kirby-and-the-forgotten-land-1.0.0) | ⭐<br><a href="https://github.com/AlterDigga"><img src="https://img.shields.io/badge/AlterDigga-181717?style=flat-square&logo=github&logoColor=white" alt="AlterDigga"></a> |
| 50 | [DRAGON BALL Sparking! ZERO](#dragon-ball-sparking-zero) | `010035F022078000` | 2.0.76 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/dragon-ball-sparking-zero-1.0.0) | ⭐<br><a href="https://github.com/bitesnake3"><img src="https://img.shields.io/badge/bitesnake3-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="bitesnake3"></a> |
| 51 | [FINAL FANTASY I (Pixel Remaster)](#final-fantasy-i-v-pixel-remaster) | `01000EA014150000` | update v262144 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/final-fantasy-i-pixel-remaster-1.0.1) | ⭐<br><a href="https://github.com/SeverusQT"><img src="https://img.shields.io/badge/SeverusQT-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="SeverusQT"></a> |
| 52 | [FINAL FANTASY II (Pixel Remaster)](#final-fantasy-i-v-pixel-remaster) | `01006B7014156000` | update v196608 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/final-fantasy-ii-pixel-remaster-1.0.1) | ⭐<br><a href="https://github.com/SeverusQT"><img src="https://img.shields.io/badge/SeverusQT-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="SeverusQT"></a> |
| 53 | [FINAL FANTASY III (Pixel Remaster)](#final-fantasy-i-v-pixel-remaster) | `01002E2014158000` | update v196608 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/final-fantasy-iii-pixel-remaster-1.0.1) | ⭐<br><a href="https://github.com/SeverusQT"><img src="https://img.shields.io/badge/SeverusQT-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="SeverusQT"></a> |
| 54 | [FINAL FANTASY IV (Pixel Remaster)](#final-fantasy-i-v-pixel-remaster) | `01004B301415A000` | update v262144 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/final-fantasy-iv-pixel-remaster-1.0.1) | ⭐<br><a href="https://github.com/SeverusQT"><img src="https://img.shields.io/badge/SeverusQT-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="SeverusQT"></a> |
| 55 | [FINAL FANTASY V (Pixel Remaster)](#final-fantasy-i-v-pixel-remaster) | `0100AA201415C000` | update v327680 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/final-fantasy-v-pixel-remaster-1.0.1) | ⭐<br><a href="https://github.com/SeverusQT"><img src="https://img.shields.io/badge/SeverusQT-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="SeverusQT"></a> |
| 56 | [Sonic Racing CrossWorlds](#sonic-racing-crossworlds) | `01006E001823C000` | 2.00 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/sonic-racing-crossworlds-1.0.0) | ⭐<br><a href="https://github.com/aaron4567891-prog"><img src="https://img.shields.io/badge/aaron4567891--prog-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="aaron4567891-prog"></a> |
| 57 | [Dragon Quest Builders](#dragon-quest-builders) | `010008900705C000` | 1.0.0, 1.0.1 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/dragon-quest-builders-1.1.0) | ⭐<br><a href="https://github.com/mrsnicoleahall"><img src="https://img.shields.io/badge/mrsnicoleahall-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="mrsnicoleahall"></a> |
| 58 | [Dragon Quest Builders 2](#dragon-quest-builders-2) | `010042000A986000` | 1.7.3 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/dragon-quest-builders-2-1.0.1) | ⭐<br><a href="https://github.com/mrsnicoleahall"><img src="https://img.shields.io/badge/mrsnicoleahall-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="mrsnicoleahall"></a> |
| 59 | [Disney Dreamlight Valley](#disney-dreamlight-valley) | `0100D39012C1A000` | 1.25.3 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/disney-dreamlight-valley-1.1.0) | ⭐<br><a href="https://github.com/mrsnicoleahall"><img src="https://img.shields.io/badge/mrsnicoleahall-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="mrsnicoleahall"></a> |
| 60 | [Sea of Stars](#sea-of-stars) | `01008C0016544000` | 3.0.60151a | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/sea-of-stars-1.0.0) | ⭐<br><a href="https://github.com/SeverusQT"><img src="https://img.shields.io/badge/SeverusQT-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="SeverusQT"></a> |
| 61 | [The Witcher 3: Wild Hunt](#the-witcher-3-wild-hunt) | `0100E67012924000` | 4.04b | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/the-witcher-3-1.0.0) | ⭐<br><a href="https://github.com/mrsnicoleahall"><img src="https://img.shields.io/badge/mrsnicoleahall-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="mrsnicoleahall"></a> |
| 62 | [DRAGON QUEST XI S: Echoes of an Elusive Age - Definitive Edition](#dragon-quest-xi-s-echoes-of-an-elusive-age-definitive-edition) | `01006C300E9F0000` | 1.0.3 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/dragon-quest-xi-s-1.1.0) | ⭐<br><a href="https://github.com/mrsnicoleahall"><img src="https://img.shields.io/badge/mrsnicoleahall-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="mrsnicoleahall"></a><br><a href="https://github.com/GeigeeTech"><img src="https://img.shields.io/badge/GeigeeTech-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="GeigeeTech"></a> |
| 63 | [Donkey Kong Country: Tropical Freeze](#donkey-kong-country-tropical-freeze) | `0100C1F0051B6000` | 1.0.2 (v131072) | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/donkey-kong-country-tropical-freeze-1.0.0) | ⭐<br><a href="https://github.com/Sauce4117"><img src="https://img.shields.io/badge/Sauce4117-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="Sauce4117"></a> |
| 64 | [Persona 4 Golden](#persona-4-golden) | `010062B01525C000` | 1.0.2 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/persona-4-golden-1.0.0) | ⭐<br><a href="https://github.com/revvv991"><img src="https://img.shields.io/badge/revvv991-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="revvv991"></a> |
| 65 | [FINAL FANTASY X/X-2 HD Remaster](#final-fantasy-x-x-2-hd-remaster) | `0100BC300CB48000` | 1.0.0 (English) | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/final-fantasy-x-x-2-hd-remaster-1.2.1) | ⭐<br><a href="https://github.com/Borealising"><img src="https://img.shields.io/badge/Borealising-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="Borealising"></a> |
| 66 | [OCTOPATH TRAVELER](#octopath-traveler) | `010057D006492000` | 1.0.5 (v327680) | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/octopath-traveler-1.0.0) | ⭐<br><a href="https://github.com/GeigeeTech"><img src="https://img.shields.io/badge/GeigeeTech-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="GeigeeTech"></a> |
| 67 | [Hades](#hades) | `0100535012974000` | Base, v589824 | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/hades-1.0.1) | ⭐<br><a href="https://github.com/nathacks"><img src="https://img.shields.io/badge/nathacks-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="nathacks"></a> |
| 68 | [Rhythm Heaven Groove](#rhythm-heaven-groove) | `0100D9F01D474000` | Base (no update) | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/rhythm-heaven-groove-1.0.0) | ⭐<br><a href="https://github.com/yizerah"><img src="https://img.shields.io/badge/yizerah-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="yizerah"></a> |
| 69 | [Unicorn Overlord](#unicorn-overlord) | `010069401ADB8000` | 1.05 (v262144) | [.dsmod.zip](https://github.com/igawa6/eden-duo-companions/releases/tag/unicorn-overlord-1.0.0) | ⭐<br><a href="https://github.com/AwsomeFox"><img src="https://img.shields.io/badge/AwsomeFox-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="AwsomeFox"></a> |

⭐ Companion contributor. Big thanks for your mods creation!

🥇 Commissioned companion. Huge thanks for your support!

🗳️ Poll winner. Thanks to everyone who voted!

🥈 Chip-in companion. Thanks to everyone who chipped in!  
<br>

Each companion supports exact game version in **Patch Version**. It checks the running build before it loads. On any other version it does not load and shows a notice, instead of reading memory it does not understand.

## Install

1. Install [Eden Duo](https://github.com/igawa6/eden-duo/releases), at least the version required in the companion’s release notes.
2. Update the game to the version in **Patch Version**.
3. Download the game's `.dsmod.zip` from the table above. Do not rename it; the file name carries the title ID, name and version.
4. In Eden Duo, long-press the game, open **Add-ons** and tap **Install**. In the **Content type** dialog choose **Dual screen mods**, tap **OK**, then select the file. It appears in the Add-ons list as, for example, `Persona5RoyalDS-1.0.0`.
5. Launch the game. The companion appears on the second screen, or next to the game on a single screen, once gameplay starts.

![Installing a companion: Add-ons, Install, Dual screen mods](screenshots/eden-duo/addons_dualscreen.png)

Installing a newer version of a companion replaces the older one.

---

## Persona 5 Royal

🥇 <a href="https://www.reddit.com/user/gymgooner123"><img src="https://img.shields.io/badge/gymgooner123-FF4500?style=flat-square&logo=reddit&logoColor=white" style="vertical-align: middle;" alt="gymgooner123"></a>

<details>
<summary>Screenshots and details</summary>

`01005CA01580E000` · game version 1.0.2 · companion 1.1.2

| Field | Menu | Battle |
|:---:|:---:|:---:|
| <img src="screenshots/persona5royal/field.png" width="300" alt="Persona 5 Royal: Field"> | <img src="screenshots/persona5royal/menu.png" width="300" alt="Persona 5 Royal: Menu"> | <img src="screenshots/persona5royal/battle.png" width="300" alt="Persona 5 Royal: Battle"> |

Follow your position on the area map, browse the native-style camp menu, and keep enemy and party information visible during battle.

A full bottom-screen version of the game's own start menu, with live data:

- **Skill, Item, Equip, Persona, Stats, Confidant, Request, Calendar.** Laid out like the native camp menu.
  - Confidants show the character, arcana, rank and rank abilities.
  - Stats include baton pass and down shot.
- **Use items, change equipment and change Persona from the touch screen.** Changes apply instantly by writing the same values the game's own menu writes. Items and skills the game would refuse are greyed out. Anything that is not reproduced exactly, or any request made while the camp menu is already open, is carried out by driving the native menu with button presses.
- **Calendar.** Browse months with L/R and tap any day for its plans. Past days show the game's Daily Log.
- **Battle.** Choose TACTICAL (enemy grid, selected enemy's details and affinities as in Analyze, party status) or FOLLOW, a lighter view that follows the action.
- **Field.** Area map with your position, date, time of day and money.
- **Dialogue.** Only choices are shown, as large buttons; tapping one selects it.
- **Now playing.** The current background music with its title.

The companion ships no game art: menus, fonts and icons are drawn from your own game files when the page first opens.

</details>

---

## Metroid Dread

<details>
<summary>Screenshots and details</summary>

`010093801237C000` · game version 2.1.0 · companion 1.0.1

| Map | EMMI zone | Water drain |
|:---:|:---:|:---:|
| <img src="screenshots/metroid-dread/map.png" width="300" alt="Metroid Dread: Map"> | <img src="screenshots/metroid-dread/emmi.png" width="300" alt="Metroid Dread: EMMI zone"> | <img src="screenshots/metroid-dread/water.png" width="300" alt="Metroid Dread: Water drain"> |

Keep explored rooms, doors and item markers beside the action. The EMMI and water-area examples show the map following different parts of Artaria.

A live area map on the second screen, drawn the way the game draws its own:

- **Area map** with Samus's position, rooms revealed as you explore, doors, items and your custom markers.
- **EMMI zones**: grey while the EMMI is active and green once it has been destroyed, read from the game's own state.
- **Water** as the game's map shows it, including the level moving while a pool drains or fills.
- **Status**: energy and tanks, missiles, power bombs and item collection percentage.

The companion ships no game art: map geometry and icons are built from your own game files.

</details>

---

## The Legend of Zelda: Link's Awakening

<details>
<summary>Screenshots and details</summary>

`01006BB00C6F0000` · game version 1.0.1 · companion 1.0.1

| Map | Gear | Items |
|:---:|:---:|:---:|
| <img src="screenshots/links-awakening/map.png" width="300" alt="The Legend of Zelda: Link’s Awakening: Map"> | <img src="screenshots/links-awakening/gear.png" width="300" alt="The Legend of Zelda: Link’s Awakening: Gear"> | <img src="screenshots/links-awakening/items.png" width="300" alt="The Legend of Zelda: Link’s Awakening: Items"> |

Browse the island map, equipment and collected items on the companion while the main screen stays on the adventure.

- **Map** of the overworld and dungeons with Link's live position, region names, rupees, seashells and what is on X, Y and B. Dungeon maps show rooms, chests, stairs and the boss room, and switch automatically when you enter a dungeon. Place, change and remove your own map pins.
- **Gear**: the items you can assign, such as magic powder, bombs, arrows, hookshot, rod, boomerang and bottles, with their counts. Equip to X or Y by dragging an item onto a slot, or by tapping the item and then the slot.
- **Items**: sword, shield, tunic, bracelet, boots, flippers and other equipment, the eight instruments, ocarina songs, trading item, heart pieces, secret seashells and secret stones.

The companion ships no game art: it uses your own game files.

</details>

---

## Mario Kart 8 Deluxe

<details>
<summary>Screenshots and details</summary>

`0100152000022000` · game version 4.0.1, 4.0.0 or 3.0.3 (CTGP-DX v1.1.1 on 3.0.3) · companion 1.0.3

Game version 4.0.1 support by [AntonyKor](https://github.com/AntonyKor).

| Map | Horn | Next race |
|:---:|:---:|:---:|
| <img src="screenshots/mario-kart-8-deluxe/map_long_light.png" width="300" alt="Mario Kart 8 Deluxe: Map"> | <img src="screenshots/mario-kart-8-deluxe/horn_short_dark.png" width="300" alt="Mario Kart 8 Deluxe: Horn"> | <img src="screenshots/mario-kart-8-deluxe/waiting.png" width="300" alt="Mario Kart 8 Deluxe: Next race"> |

Follow standings and the course map during a race, use the touch horn, and see the next-race screen between events.

The race screen of the Wii U GamePad, on your second screen:

- **Rank bar.** A glass standings bar with all twelve racers in their live order and the items each one is holding right now. Your row is highlighted, finished racers get the checkered flag, and when racers overtake each other their cards slide into their new places.
- **Horn mode.** A big horn button with your kart's emblem. Tap it and your kart really honks.
- **Map mode.** The course map with every racer's live position, a crown on the leader and a ring around you. The companion starts in map mode.
- **Buttons.** **USE ITEM** fires your item. The other button switches between horn and map.
- **Two row formats and two themes.** Hold the rank bar to switch between short rows (icon and items) and long rows (with names). Hold the horn or the map to switch between the light and the dark theme. Both changes are animated, and taps and holds give haptic feedback.
- **Next race, loading and idle screens** on the game's own loading-screen art, with the course picture, cup and class.
- **CTGP-DX v1.1.1** on game version 3.0.3: custom tracks show their own maps, pictures and names. Install CTGP-DX in Eden Duo as a normal game mod (**Add-ons**, **Install**, **Mods**), next to the companion.
- **Custom cups.** Custom cups added by mods in Peanuts Native (game version 4.0.1) get the loading card and race page too.
- **Other versions.** On an unsupported game version the companion shows which version it found and which ones it supports, and reads nothing.

The companion ships no game art: icons, maps, emblems, backgrounds, the font and all text are read from your own game files.

Limitations:

- One local player only. Local multiplayer (split screen) is not supported.
- Tested in Grand Prix races. VS races and Time Trials are untested.
- An item that is being used, such as an active Bullet Bill, is not shown in the rank bar.
- In Eden Duo, CTGP-DX is supported on game version 3.0.3 only, not on 4.0.0.

</details>

---

## Super Mario Bros. Wonder

⭐ <a href="https://www.patreon.com/cw/KalebPowell"><img src="https://img.shields.io/badge/KalebPowell-FF424D?style=flat-square&logo=patreon&logoColor=white" style="vertical-align: middle;" alt="KalebPowell"></a>

<details>
<summary>Screenshots and details</summary>

`010015100B514000` · game version 1.2.1 · companion 1.0.3

| Title | World map | Course |
|:---:|:---:|:---:|
| <img src="screenshots/super-mario-bros-wonder/title.png" width="300" alt="Super Mario Bros. Wonder: Title"> | <img src="screenshots/super-mario-bros-wonder/map.png" width="300" alt="Super Mario Bros. Wonder: World map"> | <img src="screenshots/super-mario-bros-wonder/course.png" width="300" alt="Super Mario Bros. Wonder: Course"> |

The title, world map and course views keep the game’s visual style across states. Course progress and collectible information sit alongside the platforming.

- **Course.** The world and course name over a blurred picture of the course, with a progress rail from start to goal that your character rides. In multi-area courses the rail follows verified links between areas, showing NEXT AREA at transitions and GOAL at real goal poles. It marks checkpoints, 10-flower coins, Wonder Seeds and the secret goal as found or missing, with Wonder Seed markers following the live collection flags, and shows how far through the area you are.
- **Status.** The course's 10-flower coins, the world's Wonder Seeds (and how many this run), your current form and the item in your balloon.
- **World map.** The world's name and seeds, the selected course, all nine worlds, and an **Open Courses** button that opens the game's course list.
- **Title screen** art while you choose your save and character.
- Lives, coins and flower coins in the game's own lettering.
- **Other versions.** On any other game version the companion shows a notice and reads nothing.

The companion ships no game art: pictures, icons, the font and course names are read from your own game files.

</details>

---

## Animal Crossing: New Horizons

🥇 <a href="https://ko-fi.com/W5J3253HW9"><img src="https://img.shields.io/badge/MsMeriBerry-F16061?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="MsMeriBerry"></a>

<details>
<summary>Screenshots and details</summary>

`01006F8002326000` · game version 3.0.3 · companion 1.0.1

| Island map | Pockets | Critterpedia |
|:---:|:---:|:---:|
| <img src="screenshots/animal-crossing-new-horizons/map.png" width="300" alt="Animal Crossing: New Horizons: Island map"> | <img src="screenshots/animal-crossing-new-horizons/pockets.png" width="300" alt="Animal Crossing: New Horizons: Pockets"> | <img src="screenshots/animal-crossing-new-horizons/critterpedia.png" width="300" alt="Animal Crossing: New Horizons: Critterpedia"> |

Keep the island map and residents visible, inspect pocket contents, and browse recorded creatures with the game’s own artwork.

Your island information and NookPhone pages, always within reach on the second screen:

- **Island map.** Follow your live position, find residents and facilities, and pan and zoom around your island.
- **Pockets.** Browse what you are carrying, with item names and quantities. Touch controls let you select items and equip tools.
- **Critterpedia.** Browse fish, bugs and sea creatures, with collection details and filters.
- **DIY.** Browse recipes by category, see their materials and mark favourites.
- **Today.** A separate page for the day's island information.
- **NookPhone.** Browse the phone's apps and open supported apps through the game's own controls.

The companion ships no game art: maps, item pictures, icons, fonts and text are read from your own game files.

</details>

---

## Fire Emblem: Three Houses

<details>
<summary>Screenshots and details</summary>

`010055D009F78000` · game version 1.2.0 · companion 1.0.4

Korean, Japanese and Chinese text support and labels in the game's language by [aedurappa](https://github.com/aedurappa).

| Monastery | Academy | Battle |
|:---:|:---:|:---:|
| <img src="screenshots/fire-emblem-three-houses/monastery.png" width="300" alt="Fire Emblem: Three Houses: Monastery"> | <img src="screenshots/fire-emblem-three-houses/academy.png" width="300" alt="Fire Emblem: Three Houses: Academy"> | <img src="screenshots/fire-emblem-three-houses/battle.png" width="300" alt="Fire Emblem: Three Houses: Battle"> |

Switch between monastery navigation, academy information and battlefield details without crowding the main game screen.

Keep the monastery, your students and the battlefield on the second screen:

- **Monastery.** A live map with your position, people and facilities. Pan and zoom, switch between the map, people and legend, and toggle the icons.
- **War.** A tactical map and selected unit details, with combined, map and character layouts.
- **Academy.** Browse the roster and inspect a character's status, items, combat arts, abilities, battalion and skill levels.
- **Calendar.** Open the calendar from the Academy page and select a day.
- **Quests and lost items.** Browse the quest log by status, inspect objectives and rewards, and see the lost items you are carrying.

The companion ships no game art: maps, portraits, icons, fonts and text are read from your own game files. Korean, Japanese and Chinese (Simplified and Traditional) text is drawn with the game's own fonts for those languages.

Compatible with the **Fódlan Reborn** mod (with or without Better Monastery): portraits and your units on the War map come from the mod's files.

</details>

---

## The Binding of Isaac: Afterbirth+ and Repentance DLC

🥇 <a href="https://ko-fi.com/U3I527XBIL"><img src="https://img.shields.io/badge/Armando_Chacon-F16061?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Armando Chacon"></a>

<details>
<summary>Screenshots and details</summary>

`010021C000B6A000` · game version 1.7.9b (Switch update v524288) · companion 1.0.3

| Map | Items | Room |
|:---:|:---:|:---:|
| <img src="screenshots/the-binding-of-isaac/map.png" width="300" alt="The Binding of Isaac: Afterbirth+ and Repentance DLC: Map"> | <img src="screenshots/the-binding-of-isaac/items.png" width="300" alt="The Binding of Isaac: Afterbirth+ and Repentance DLC: Items"> | <img src="screenshots/the-binding-of-isaac/room.png" width="300" alt="The Binding of Isaac: Afterbirth+ and Repentance DLC: Room"> |

Keep the floor layout visible, inspect collected items, and read the selected room pickup’s description while the main screen shows the room.

A parchment companion for your run, with one package for **Afterbirth+ without DLC** and **Repentance with its DLC installed and enabled**. It selects the edition automatically.

- **MAP.** Follow the live floor map and your current room.
- **ITEMS.** Browse the items collected during the run and tap one to inspect it.
- **ROOM.** See collectible pedestals and ground trinkets in the current room and inspect what is on offer.
- **Counters and stats.** Keep track of your run alongside the main sheet. The lower card cycles between held items, a bag when available, and stats.
- **External Item Descriptions (EID).** Optional descriptions use the selected edition's item data. The switch starts off and remembers your choice. Descriptions are from [External Item Descriptions](https://github.com/wofsauge/External-Item-Descriptions) by wofsauge and contributors.
- **Touch and swipe.** Switch pages, select items and swipe between the side panels, with short transitions and haptic feedback. The controller stays with the game, so the L+R+L3+R3 quick reset works.

The companion ships no game art: parchment, icons, item pictures and fonts are read from your own game files. EID description data is included separately.

The launcher must be updated to 1.7.9b in either edition; unpatched base v0 is not supported.

</details>

---

<a id="pokemon-brilliant-diamond-luminescent-platinum"></a>

## Pokémon Brilliant Diamond / Luminescent Platinum

🗳️ <a href="https://ko-fi.com/polls/Next-Switch-Game-on-Eden-Duo-M0V127VUYA"><img src="https://img.shields.io/badge/Poll_Winner-1ABC9C?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Poll Winner"></a>

`0100000011D90000` (Brilliant Diamond) · game version 1.3.0 (vanilla or Luminescent Platinum 2.2F) · companion 1.0.5

| Map | Party | Battle |
|:---:|:---:|:---:|
| <img src="screenshots/pokemon-luminescent-platinum/map.png" width="300" alt="Pokémon Brilliant Diamond / Luminescent Platinum: Map"> | <img src="screenshots/pokemon-luminescent-platinum/party.png" width="300" alt="Pokémon Brilliant Diamond / Luminescent Platinum: Party"> | <img src="screenshots/pokemon-luminescent-platinum/battle.png" width="300" alt="Pokémon Brilliant Diamond / Luminescent Platinum: Battle"> |

The Sinnoh map keeps your position and destination visible; Party exposes move order and PP; Battle presents native commands and opponent information.

Requires Eden Duo 1.2.1 or newer.

**This companion changes your game.** Reordering party members and move slots, using medicine, and the battle, ball and move buttons, which press the game's buttons for you, all act on the running game; what they change is written to your save the next time the game saves. The **Run during the battle intro** setting is off by default. With it on, the companion also changes the game speed: from your Run tap during a battle's intro it runs the game's own clock 16× faster until the command menu opens, then restores normal speed. The speed change is never stored in your save. Use these at your own risk and keep a backup of your save. Only game version 1.3.0 (Brilliant Diamond, vanilla or Luminescent Platinum 2.2F) is supported.

Keep the map, party and battle controls on the second screen.

- **Map.** Follow the Town Map edge to edge under the story guidance, pan and zoom, tap a place for its Town Map info and Route Pokémon, open the legend, and keep the saved outdoor position visible while indoors.
- **Party.** Inspect Pokémon and moves, drag to reorder party members and move slots, and use supported medicine actions.
- **Bag and Pokédex.** Browse native items and recorded Pokémon, with pocket and sort controls.
- **Pokétch.** Use supported apps with their game artwork and LCD controls.
- **Battle.** Native command and move controls, party status and supported target selection, trainer party balls, a type chart and the next foe the trainer sends out.
- **Run during the battle intro** (setting, off by default). With it on, Run can be tapped while a battle's intro plays: the companion runs the game's own clock 16× faster until the command menu opens, picks Run, then returns to normal speed. In a trainer battle, or after a failed escape, the menu comes back at normal speed.

The companion ships no game art: pictures, fonts and text are read from your own game files.

Limitations:

- Supports Brilliant Diamond 1.3.0, vanilla or with Luminescent Platinum 2.2F.
- Shining Pearl has its own package; do not install the Brilliant Diamond package for Pearl.

---

<a id="pokemon-shining-pearl-luminescent-platinum"></a>

## Pokémon Shining Pearl / Luminescent Platinum

🗳️ <a href="https://ko-fi.com/polls/Next-Switch-Game-on-Eden-Duo-M0V127VUYA"><img src="https://img.shields.io/badge/Poll_Winner-1ABC9C?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Poll Winner"></a>

`010018E011D92000` · game version 1.3.0 (vanilla or Luminescent Platinum 2.2F) · companion 1.0.5

| Map | Party | Pokétch |
|:---:|:---:|:---:|
| <img src="screenshots/pokemon-shining-pearl/map.png" width="300" alt="Pokémon Shining Pearl / Luminescent Platinum: Map"> | <img src="screenshots/pokemon-shining-pearl/party.png" width="300" alt="Pokémon Shining Pearl / Luminescent Platinum: Party"> | <img src="screenshots/pokemon-shining-pearl/poketch.png" width="300" alt="Pokémon Shining Pearl / Luminescent Platinum: Pokétch"> |

The Shining Pearl companion shows the Sinnoh map, party details and its own Pokétch. The Map shot is the vanilla game; Party and Pokétch are with Luminescent Platinum.

Requires Eden Duo 1.2.1 or newer.

**This companion changes your game.** Reordering party members and move slots, using medicine, and the battle, ball and move buttons, which press the game's buttons for you, all act on the running game; what they change is written to your save the next time the game saves. The **Run during the battle intro** setting is off by default. With it on, the companion also changes the game speed: from your Run tap during a battle's intro it runs the game's own clock 16× faster until the command menu opens, then restores normal speed. The speed change is never stored in your save. Use these at your own risk and keep a backup of your save. Only game version 1.3.0 (Shining Pearl, vanilla or Luminescent Platinum 2.2F) is supported.

It has the same Map, Party, Bag, Pokédex, Pokétch and Battle pages as the Brilliant Diamond companion, and the same **Run during the battle intro** setting (off by default). Install this package for Shining Pearl, vanilla or with Luminescent Platinum 2.2F.

The companion ships no game art: pictures, fonts and text are read from your own game files.

---

## Crash Team Racing Nitro-Fueled

<details>
<summary>Screenshots and details</summary>

`0100F9F00C696000` · game version 1.0.15 · companion 1.0.0

| Race | HUD settings | Native HUD comparison |
|:---:|:---:|:---:|
| <img src="screenshots/crash-team-racing-nitro-fueled/race.png" width="300" alt="Crash Team Racing Nitro-Fueled: Race"> | <img src="screenshots/crash-team-racing-nitro-fueled/settings.png" width="300" alt="Crash Team Racing Nitro-Fueled: HUD settings"> | <img src="screenshots/crash-team-racing-nitro-fueled/hud.png" width="300" alt="Crash Team Racing Nitro-Fueled: Native HUD comparison"> |

Follow racer order, course positions, lap and clock on the companion. The settings and comparison views show control of the native game’s five HUD elements.

A live race panel with the game’s own art and racer names.

- **Standings.** Follow racer order, names and portraits, with animated rank changes.
- **Course map.** Live racer positions on the native minimap.
- **Race status.** Your position, lap and race clock.
- **HUD settings.** Show or hide the native rank list, position, minimap, lap and timer.
- **Other versions.** Known older builds show a version notice and do not use the supported reader.

The companion ships no game art: pictures, fonts and text are read from your own game files.

Limitations:

- Designed for one local player in races.

</details>

---

## Dragon Quest III HD-2D Remake

🥇 <a href="https://ko-fi.com/G0I027XSOG"><img src="https://img.shields.io/badge/jzc-F16061?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="jzc"></a>

<details>
<summary>Screenshots and details</summary>

`01003E601E324000` · game versions 1.1.0 and 1.1.2 · companion 1.1.1

| Map | Party | Battle |
|:---:|:---:|:---:|
| <img src="screenshots/dragon-quest-iii-hd-2d-remake/map.png" width="300" alt="Dragon Quest III HD-2D Remake: Map"> | <img src="screenshots/dragon-quest-iii-hd-2d-remake/party.png" width="300" alt="Dragon Quest III HD-2D Remake: Party"> | <img src="screenshots/dragon-quest-iii-hd-2d-remake/battle.png" width="300" alt="Dragon Quest III HD-2D Remake: Battle"> |

Keep the current map and floor information beside exploration, inspect party spells and equipment, and view enemy details and possible spells during battle.

Keep the world, party and battle information beside the main game.

- **Map.** Live field map, three map scales and a fullscreen view.
- **Party.** Status, equipped gear, carried items and spells.
- **Bag and Journal.** Browse shared items and the game’s journal information.
- **Healing.** Heal All and Handy Heal All straight from the companion, without opening the in-game menu.
- **Battle.** Tactical and Follow pages for the current encounter, including possible enemy spells.

The companion ships no game art: pictures, fonts and text are read from your own game files.

Limitations:

- Supports game version 1.1.0 (executable build 4F41309B39EEBE5E) and 1.1.2 (executable build A6BD61CFB142E663, addresses found by mikikanez); other builds are refused, and the companion says so.

</details>

---

## Chained Echoes

🥇 <a href="https://ko-fi.com/U7U31RLL6S"><img src="https://img.shields.io/badge/Jadesigns-F16061?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Jadesigns"></a>

<details>
<summary>Screenshots and details</summary>

`0100C510166F0000` · game version 1.41 · companion 1.0.0

| Field | Battle | Crystals planner |
|:---:|:---:|:---:|
| <img src="screenshots/chained-echoes/field.png" width="300" alt="Chained Echoes: Field"> | <img src="screenshots/chained-echoes/battle.png" width="300" alt="Chained Echoes: Battle"> | <img src="screenshots/chained-echoes/crystals.png" width="300" alt="Chained Echoes: Crystals planner"> |

Field Home combines the native area map with exploration information. Battle keeps skills, turn order and Overdrive together; Crystals lets you plan slot changes before making them in the native menu.

Follow exploration and combat, and plan skills and crystals on the second screen.

- **Field Home.** The native area map, current objective, area collectibles and Reward Board.
- **Battle.** Live turn strip, Overdrive and selected actor information, including Sky Armor encounters.
- **Skills.** Browse skills and plan slot changes, then follow the native menu’s equipped state.
- **Crystals.** Browse and filter crystals, plan slots and transfers, and mirror supported smith screens.
- **Formation.** Follow active members and linked reserves on the native Formation screen.
- **Motion and touch feedback.** Page changes, strip movement and supported picture transitions; haptics follow the system touch-feedback setting.

The companion ships no game art: pictures, fonts and text are read from your own game files.

Limitations:

- Supports update build 17B6A110CC529FBE; the base build only shows an unsupported-version notice.
- Skill and crystal plans guide changes in the native menu; the companion does not independently apply smith fusion or equipment edits.

</details>

---

## Yoru Tomosu

<details>
<summary>Screenshots and details</summary>

🥇 <a href="https://ko-fi.com/igawa6/commissions"><img src="https://img.shields.io/badge/Anon.-F16061?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Anon."></a>

`0100C2901153C000` · game version 1.0.0 · companion 1.0.0

| Log | Option | CG |
|:---:|:---:|:---:|
| <img src="screenshots/yoru-tomosu/log.png" width="300" alt="Yoru Tomosu: Log"> | <img src="screenshots/yoru-tomosu/option.png" width="300" alt="Yoru Tomosu: Option"> | <img src="screenshots/yoru-tomosu/cg.png" width="300" alt="Yoru Tomosu: CG"> |

Browse past dialogue and unlocked art on the second screen while the story stays on the main one.

- **Log.** The game's own retained dialogue history, newest past line first, with the current line left off the list. Drag or fling to scroll, drag the scrollbar, jump with Latest and Oldest, and set the text size from the header.
- **Option.** Scroll speed, follow-newest, and the installed English patch's two controller diagrams.
- **CG.** A scrolling grid of unlocked art; tap a thumbnail to view it full screen, then tap again to return to the grid.
- Start and waiting screens, and haptic feedback on the second screen.
- Read-only: the companion sends no inputs, calls or memory writes to the game.

The companion ships no game art: dialogue, fonts and pictures are read from your own game files and patch.

</details>

---

## Diablo III: Eternal Collection

<details>
<summary>Screenshots and details</summary>

🥇 <a href="https://ko-fi.com/Z2B723BQK6"><img src="https://img.shields.io/badge/shy-F16061?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="shy"></a>

`01001B300B9BE000` · game version 2.7.7 or 2.7.6 · companion 1.0.0

| Map | Hero | Gear |
|:---:|:---:|:---:|
| <img src="screenshots/diablo-iii-eternal-collection/map.png" width="300" alt="Diablo III: Eternal Collection: Map"> | <img src="screenshots/diablo-iii-eternal-collection/hero.png" width="300" alt="Diablo III: Eternal Collection: Hero"> | <img src="screenshots/diablo-iii-eternal-collection/gear.png" width="300" alt="Diablo III: Eternal Collection: Gear"> |

Keep the map, hero sheet and gear beside the action, read live from the running game.

- **Map.** A hero-centred, smooth-panning map with the game's own markers: waypoints, exits, shrines, chests, and bounty and rift objectives. A skill rail sits alongside it, and nearby elites and champions show their name and affixes on tap.
- **Hero.** Name, class, level and paragon, health and primary resource, gold, blood shards and other currencies, active buffs, core stats, Kanai's Cube powers, and the current difficulty and area.
- **Activities.** Act bounties and their state, and Nephalem/Greater Rift progress with the Rift Guardian.
- **Gear.** The 13-slot paperdoll and backpack grid with item tooltips. Equip and Unequip apply instantly; Drop drives the native inventory menu.
- **Options.** Turn skill-rail tap-to-use on or off.

The companion ships no game art: portraits, item icons and map art are read from your own game files.

</details>

---

## Farming Simulator: Nintendo Switch Edition

<details>
<summary>Screenshots and details</summary>

🥇 <a href="https://ko-fi.com/igawa6/commissions"><img src="https://img.shields.io/badge/Anon.-F16061?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Anon."></a>

`0100D04004176000` · game version 1.5.0.1 · companion 1.0.1

| Map | Garage | Prices |
|:---:|:---:|:---:|
| <img src="screenshots/farming-simulator/map.png" width="300" alt="Farming Simulator: Nintendo Switch Edition: Map"> | <img src="screenshots/farming-simulator/garage.png" width="300" alt="Farming Simulator: Nintendo Switch Edition: Garage"> | <img src="screenshots/farming-simulator/prices.png" width="300" alt="Farming Simulator: Nintendo Switch Edition: Prices"> |

Run the farm's menus on the second screen while the field stays on the main one.

- **Map.** A pan/zoom field map that keeps your own position marked even while you pan or zoom, with the game's own icons for vehicles, harvesters, trailers, tools, selling points and field jobs. A Filters popup picks which of the 7 marker categories show (hidden markers can't be tapped), Expand fills the screen, and Reset glides back to following you. Crops, growth and soil layers overlay the map on the supported build.
- **Garage.** Your owned vehicles with their specs; Enter and Reset apply instantly, with no menu to drive through.
- **Operations, Prices, Finances, Statistics, Animals, Shop and Guide.** The rest of the game's menus, including a five-day price history and finances, session and total statistics, and a static English guide, all on native two-axis scrolling panes.

The companion ships no game art: icons, maps and text are read from your own game files.

</details>

---

## VA-11 Hall-A: Cyberpunk Bartender Action

<details>
<summary>Screenshots and details</summary>

⭐ <a href="https://ko-fi.com/matinc"><img src="https://img.shields.io/badge/Mati-F16061?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Mati"></a>

`010086500D3C8000` · game version 1.0.0 · companion 1.0.1 (VAllhalla, by Mati)

Mix drinks on the second screen while the story plays on the main one.

- **Bar.** Drag cans into the shaker, toggle Ice and Age, then shake the shaker with your finger, tap Mix or press ZR. The blend bar fills as you shake, then SUCCESS or the error windows appear; Serve or Reset. The shaker contents, Ice, Aging, mixing, the night's money and the customers are read from the game, so the panel stays in sync whichever screen you pour with.
- **Stand-by.** Away from the bar, Jill waits at the counter during dialogue with her face following the scene, the game's break doodles show on breaks, and the title screen shows its Jill. Tap Jill's scene to advance the dialogue; hold the stand-by screen to open the bar anyway.
- **Game sounds.** The ice in the shaker and the error-window click are the game's own sounds, played by the game.
- **Inputs.** The companion presses ZR, ZL and A for you (mix, reset, next line) and asks the game to play its sounds; it never writes game memory directly.

The companion ships no game art: Jill, the cans, the shaker, the drinks, the doodles, the sounds and the dialogue are read from your own game files. The bar window, the SUCCESS and error windows and the other overlay art are original to the companion.

</details>

---

## The Legend of Zelda: Breath of the Wild

🗳️ <a href="https://ko-fi.com/polls/2nd-Poll-Next-Switch-Game-on-Eden-Duo-Q6B3284653"><img src="https://img.shields.io/badge/Poll_Winner-1ABC9C?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Poll Winner"></a>

`01007EF00011E000` · game version 1.9.0 or 1.6.0 · works with or without DLC · companion 1.2.0

| Ready | Inventory | Map |
|:---:|:---:|:---:|
| <img src="screenshots/breath-of-the-wild/ready.png" width="300" alt="The Legend of Zelda: Breath of the Wild: Ready"> | <img src="screenshots/breath-of-the-wild/inventory.png" width="300" alt="The Legend of Zelda: Breath of the Wild: Inventory"> | <img src="screenshots/breath-of-the-wild/map.png" width="300" alt="The Legend of Zelda: Breath of the Wild: Map"> |

The Sheikah Slate moves to the second screen: equip, eat, plan and travel without opening the pause menu.

- **Ready.** A round map that follows you, with your location, time, temperature and weather, rupees and the active quest. It shows your equipped weapon, bow, shield and arrows with durability, and your runes. Swap gear or runes from touch grids, or hold a controller button to pick them. Cards appear when you need them: the nearest shrine when the Sheikah Sensor is on, and food when your hearts run low.
- **Inventory.** Every category in the game's own order and sort, with full item details. Tap to equip, remove or eat. Swipe to switch weapons. Hold materials or food to cook. If your weapon breaks, your previous secondary weapon is equipped again.
- **Map.** A pan-and-zoom map of Hyrule with the game's own icons and place names. Place, move and remove pins and stamps, which are saved to your game. Layers choose what shows. Travel to any shrine or tower you have activated.
- **Quests, Trackers and Recipes.** Choose the active quest, track the materials you still need and show where to find them, and browse meals and elixirs you can cook with what you own.
- **Title, loading and pause** each have their own view. While the pause menu is open on the main screen, the second screen dims instead of competing with it.
- **DLC.** Works with or without the DLC. With it, DLC items such as the Travel Medallion appear and work as well.
- **Languages.** Item, quest and place names follow the game's language in English, Spanish, French, German, Italian and Dutch. The companion's own captions are in English and Spanish. On 1.6.0 some detail texts stay in English next to the translated names.
- **Game version 1.9.0.** Everything above works on 1.9.0 as well as on 1.6.0. Code mods made for 1.6.0, such as camera or frame rate mods, must be turned off in **Add-ons** when you play 1.9.0, or the game can hang at boot.
- **Other versions.** On any other game version the companion shows a notice and reads nothing.

The companion ships no game art: icons, the map, the font and all text are read from your own game files.

Game language support and Spanish contributed by [EdGarciaGT](https://github.com/EdGarciaGT).

Requires Eden Duo 1.3.2 or newer.

---

## Castlevania: Belmont's Curse

🥇 <a href="https://www.reddit.com/user/gymgooner123"><img src="https://img.shields.io/badge/gymgooner123-FF4500?style=flat-square&logo=reddit&logoColor=white" style="vertical-align: middle;" alt="gymgooner123"></a>

`0100BA4026E94000` · game version 1.1.0 · companion 1.0.1

| Map | Equipment | Pins |
|:---:|:---:|:---:|
| <img src="screenshots/castlevania-belmont/map.png" width="300" alt="Castlevania: Belmont's Curse: Map"> | <img src="screenshots/castlevania-belmont/equipment.png" width="300" alt="Castlevania: Belmont's Curse: Equipment"> | <img src="screenshots/castlevania-belmont/pins.png" width="300" alt="Castlevania: Belmont's Curse: Pins"> |

Keep the map, your pins and your loadout on the second screen while Belmont explores the castle on the main one.

- **Map.** The game's own Map tab, always open: the current area and sub-area, explored-zone fog, discovered landmark engravings and name ribbons, and the active main objective. An Area/Sub-area rail and Reset drive the local pan/zoom view.
- **Pin.** Choose one of the game's nine native marker symbols and tap the map to place it, or tap an existing pin to change or remove it. Pins are placed directly in the game and saved exactly like the game's own map markers.
- **Equipment.** Arcana, weapon and relics with their art and names, and final ATK/DEF/HP/MP, read the way the game's own menu shows them. Tap an item to equip it instantly.
- **Feel.** Short fades between pages and haptic feedback on taps, equips and pin changes.

The companion ships no game art: map geometry, fog, landmarks, fonts, icons and equipment artwork are read from your own game files.

---

<a id="super-mario-odyssey"></a>

## Super Mario Odyssey

🥈 <a href="https://ko-fi.com/s/9e92af191b"><img src="https://img.shields.io/badge/Chip_In-C0C0C0?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Chip In"></a>

`0100000000010000` · game version 1.4.1 · companion 1.0.1

| Map | Stats | Warp Here |
|:---:|:---:|:---:|
| <img src="screenshots/mario-odyssey/map.png" width="300" alt="Super Mario Odyssey: Map"> | <img src="screenshots/mario-odyssey/stats.png" width="300" alt="Super Mario Odyssey: Stats"> | <img src="screenshots/mario-odyssey/warp-here.png" width="300" alt="Super Mario Odyssey: Warp Here"> |

Mario's Travel Brochure moves to the second screen: track Moons, check in with Toadette and warp across Kingdoms without opening the pause menu.

- **Map.** Your live position and facing, camera direction and the current objective, on the map of the Kingdom you're in. Checkpoint flags you've touched get a one-tap Warp Here, using the game's own travel. Shops, minigames and Talkatoo are marked, along with every Power Moon you've collected; an optional "Show Uncollected Moons" setting reveals the rest.
- **Tasks.** All 61 Toadette achievements, with progress on each and a running count of how many are ready to claim.
- **Stats.** Global and per-Kingdom Moon counts, regional coin totals, your capture list with portraits, and your souvenir, music and costume counts.
- **Globe and Collection Lists.** While the in-game globe (Kingdom select) is open, the selected Kingdom's headline and what's left to find in the Kingdoms you've visited; while a Collection List is open, its own matching page.
- **HUD.** An optional "Hide Top-Screen HUD" setting moves the native overlay off the main screen; it returns the moment the companion itself is hidden.
- Press and hold the companion to open settings.
- Kingdoms you haven't visited yet, and post-game content, stay hidden until you reach them.

The companion ships no game art: text, icons and Kingdom data are read from your own game files.

Limitations:

- The shop overview page is not included yet.

Requires Eden Duo 1.3.2.2 or newer.

---

<a id="the-legend-of-zelda-echoes-of-wisdom"></a>

## The Legend of Zelda: Echoes of Wisdom

🗳️ <a href="https://ko-fi.com/polls/3rd-Poll-Next-Switch-Game-on-Eden-Duo-C7J128KB48"><img src="https://img.shields.io/badge/Poll_Winner-1ABC9C?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Poll Winner"></a>

`01008CF01BAAC000` · game version 1.1.0 · companion 1.0.3

| Map | Notebooks | Equipment |
|:---:|:---:|:---:|
| <img src="screenshots/echoes-of-wisdom/map.png" width="300" alt="The Legend of Zelda: Echoes of Wisdom: Map"> | <img src="screenshots/echoes-of-wisdom/notebooks.png" width="300" alt="The Legend of Zelda: Echoes of Wisdom: Notebooks"> | <img src="screenshots/echoes-of-wisdom/equipment.png" width="300" alt="The Legend of Zelda: Echoes of Wisdom: Equipment"> |

Zelda's map, Echoes and gear on the second screen, so you can swap, eat and plan without opening the pause menu.

- **Map.** The map of Hyrule with the game's own icons and place names, where you are, your rupees and the area you are in. Place map pins (flag, heart, chest, diamond) and travel to any waypoint you have unlocked.
- **Echo circles.** Three circles beside the map. Drag an Echo from Notebooks onto one, or tap an Echo then a circle, to put it there for that save; an open circle fills itself with your favourites first, then your most recently used Echoes. Tap a circle and it is set on Y right away, with the top-screen icon updating too. During Swordfighter Form the circles show the Form's Bow, Sword and Bomb.
- **Notebooks.** Every Echo and Automaton you have learned, with its cost, description and favourite mark. Drag one onto a circle, or tap it then a circle, to put it there.
- **Equipment.** Equip and remove accessories and change outfits straight from the second screen.
- **Items.** Your ingredients with their counts. Tap Eat to recover hearts without opening the menu.
- **Link's opening** has its own view with his Bow, Sword and Bomb. Title, loading and the pause menu keep a calm screen instead of flickering.
- **Other versions.** On any other game version the companion shows its logo and reads nothing.

The companion ships no game art: icons, the map, the font and all text are read from your own game files.

Requires Eden Duo 1.3.2.2 or newer.

---

<a id="dave-the-diver"></a>

## Dave the Diver

⭐ <a href="https://discord.gg/r6vBWKAqCK"><img src="https://img.shields.io/badge/jadesigns.-5865F2?style=flat-square&logo=discord&logoColor=white" style="vertical-align: middle;" alt="jadesigns."></a>

`010097F018538000` · game version 1.0.6.1267 · companion 1.0.2 (by jadesigns.)

Dive maps, cargo, missions and the sushi bar on the second screen, so the top screen stays on the sea.

- **Dive.** A map of the level as the game bounds it, with Dave's position and depth marks, and markers for chests (weapon chests in red), O₂, ammo, escape pods, mission items and fish for pinned recipes; a filter picks which markers show. Gauges for O₂, depth and depth limit, and cargo weight, read live.
- **Loadout.** Melee weapon, Y items and A weapon with ammo, counts and levels. Tap Y or A to swap, the same as L or R in game.
- **Hunt list and popups.** The ingredients of pinned recipes and EcoWatcher goals, plus the game's catch plate and MISSION COMPLETE.
- **Cargo.** Every catch, like the game's Acquired list, sortable, with discard.
- **Missions.** The three missions the top screen tracks with their tasks, then the other active missions; Pin puts a mission's items on the map.
- **Sea People Village.** The game's village map with the buildings and Dave's pin, and your Bei and Credit.
- **Sushi.** Recipes with price and how many you can make: pin to the dive, add, remove or swap on tonight's menu. Ingredients in storage with the recipes that use them.
- **Apps.** The phone's Weapon Shop, iDiver, Call, Mail, Calculator and EcoWatcher.
- **HUD tab (optional).** Hides the top screen's O₂/depth panel, weapon slots, mission list and popups while diving, and the Bei/Credit panels in the village. Off at each launch; switching it off restores them.

Use **NCE**, not JIT: with JIT the game can crash on the first dive of a new save or fail to boot.

The companion ships no game art: every picture and the font are read from your own game files. The dive-map idea comes from DaveDiverExpansion 2.0 by yslailo (MIT).

Requires Eden Duo 1.1.0 or newer.

---

<a id="persona-3-portable"></a>

## Persona 3 Portable

⭐ <a href="https://github.com/jschroeder1"><img src="https://img.shields.io/badge/jschroeder1-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="jschroeder1"></a> <a href="https://github.com/speerit1"><img src="https://img.shields.io/badge/speerit1-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="speerit1"></a>

Community companion by [jschroeder1](https://github.com/jschroeder1), redesigned by [speerit1](https://github.com/speerit1).

<details>
<summary>Screenshots and details</summary>

`0100DCD01525A000` · game version 1.0.0 (base game) · companion 1.1.1 · needs Eden Duo 1.3.0 or later (runtime 22)

| Start | Main | Battle |
|:---:|:---:|:---:|
| <img src="screenshots/persona3portable/start.png" width="300" alt="Persona 3 Portable: Start"> | <img src="screenshots/persona3portable/hub.png" width="300" alt="Persona 3 Portable: Main"> | <img src="screenshots/persona3portable/battle.png" width="300" alt="Persona 3 Portable: Battle"> |

A bottom-screen version of the camp menu, in blue or pink to match the protagonist. Companion 1.0.1 was tested on AYN Thor with Eden Duo 1.3.2.2; the 1.1.0 redesign was checked on AYN Thor on the Start, Main and Battle pages (male route). The screenshots are bottom-screen captures from an AYN Thor. The UI font and help text use English game resources; full multilingual support is not claimed.

- **Skill, Item, Persona, Equip, Status, S.Link, Calendar.** Laid out like the native camp menu, with the game's own descriptions for items, equipment and skills.
  - Persona shows stats, affinities, skills, skill card and the next skill to learn.
  - S.Link shows each link's rank, its Details line and the members' profiles.
  - Calendar shows holidays, today and full moons.
- **Use items, change equipment and change Persona from the touch screen.** The companion drives the game's own camp menu one button press at a time, then backs out; nothing is written to the game's memory.
- **Battle.** Party HP/SP, ailments and stat changes; enemies with level, arcana, HP and affinities once analyzed. Opens by itself during battles.
- **Tartarus map.** The floor as the game's minimap reveals it, with the party's position and facing, stairs, chests, teleporter and nearby Shadows.
- **Dialogue.** Choice lists in large text with the speaker and current line; tap to highlight, tap again to choose.

The companion ships no game art: menus, fonts, portraits and text are read from your own game files.

Other game versions are refused, and the companion says so.

[Package details](packages/Persona3Portable/README.md) · [Tools and build](tools/p3p/README.md)

</details>

---

<a id="fire-emblem-engage"></a>

## Fire Emblem Engage

🥇 <a href="https://ko-fi.com/igawa6/commissions"><img src="https://img.shields.io/badge/Anon.-F16061?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Anon."></a>

<details>
<summary>Screenshots and details</summary>

`0100A6301214E000` · game version 2.0.0 · companion 1.0.1

| War | Unit details | Somniel |
|:---:|:---:|:---:|
| <img src="screenshots/fire-emblem-engage/war.png" width="300" alt="Fire Emblem Engage: War"> | <img src="screenshots/fire-emblem-engage/unit-details.png" width="300" alt="Fire Emblem Engage: Unit details"> | <img src="screenshots/fire-emblem-engage/somniel.png" width="300" alt="Fire Emblem Engage: Somniel"> |

Keep the battlefield, your army and the Somniel on the second screen.

- **War.** Inspect the tactical map, danger zone and units with All, Map and Char layouts; pan and zoom without moving the native cursor.
- **Unit details.** Stats, items, skills, Engage information and Emblem bonds. Matchup follows the native attack forecast and combat.
- **Somniel.** Map, People and Legend views with live positions, people and facilities.
- **Units and Roster.** Browse deployed units, the preparation bench and your army.
- **World Map.** Current chapter and available destinations from the game's own state.
- **HUD and feedback.** Top-screen HUD toggles, reduced motion and haptic settings. Unit and terrain windows are shown by default; minimaps are hidden by default.
- **Compatibility.** Requires Eden Duo 1.3.2.2 or newer (runtime 22). Unsupported game builds are refused. Tested on AYN Thor with Eden Duo 1.3.3.

By igawa6. Source: GPL-3.0-or-later. The companion ships no game art: maps, portraits, icons, fonts and localized text are read from your own game files; those assets remain the property of their respective owners.

</details>

---

<a id="octopath-traveler-0"></a>

## Octopath Traveler 0

🥇 <a href="https://ko-fi.com/W7W1DAK7T"><img src="https://img.shields.io/badge/TwoBitSprite-F16061?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="TwoBitSprite"></a>

<details>
<summary>Screenshots and details</summary>

`01005270232F2000` · game version 1.0.5 · companion 1.0.0

| Map | Party | Battle |
|:---:|:---:|:---:|
| <img src="screenshots/octopath-traveler-0/map.png" width="300" alt="Octopath Traveler 0: Map"> | <img src="screenshots/octopath-traveler-0/party.png" width="300" alt="Octopath Traveler 0: Party"> | <img src="screenshots/octopath-traveler-0/battle.png" width="300" alt="Octopath Traveler 0: Battle"> |

A revealed local map, party reference and live battle view on the bottom screen. Requires Eden Duo 1.3.2 or newer (runtime 22).

- **Map.** Pan and zoom the current revealed section with native markers and party HP/SP.
- **Party.** Status and equipment; read-only Items and Quests pages keep native information at hand.
- **Battle.** Party resources, BP forecast, enemy shields, Break, revealed weaknesses and status icons.
  Auto follows native targeting; Overview enables companion-only enemy focus.
- **Healing Skills.** Preview a learned, affordable field recovery skill and confirm the native SP transaction.
- **Settings.** Restore the native top HUD, reduce motion and toggle touch feedback.
- **Limits.** English/current section only; unsupported builds are refused. Helper-dependent information
  is unavailable when native relocation is unsupported. Consumables are read-only; live revival is untested. Tested on AYN Thor with pre-release builds. No newer-patch compatibility claim.

The companion ships no game art: maps, icons, sprites, text and fonts are read from your game files.
Code: GPL-3.0-or-later; third-party decoder and font-rasterizer notices are included in the package.

</details>

---

<a id="pokemon-sword"></a>

## Pokémon Sword

🥇 <a href="https://ko-fi.com/Y1Q8291E0L"><img src="https://img.shields.io/badge/Khaz_Otter-F16061?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Khaz Otter"></a>

<details>
<summary>Screenshots and details</summary>

`0100ABF008968000` · game version 1.3.2 (Isle of Armor and Crown Tundra supported) · companion 1.0.3

| Town Map | Battle | Pokédex |
|:---:|:---:|:---:|
| <img src="screenshots/pokemon-sword/town-map.png" width="300" alt="Pokémon Sword: Town Map"> | <img src="screenshots/pokemon-sword/battle.png" width="300" alt="Pokémon Sword: Battle"> | <img src="screenshots/pokemon-sword/pokedex.png" width="300" alt="Pokémon Sword: Pokédex"> |

Keep Galar's Town Map, your party, Pokédex, Bag and League Card on the second screen, with touch battle commands that follow the game's own menus.

- **Town Map.** Your position, weather and Wild Area zone. Tap a town or route to see its wild Pokémon by weather, then Fly there with the game's Flying Taxi. Rotom Bike toggle and raid dens.
- **Pokémon.** Stats, nature, ability, moves and type matchups; drag to reorder the party.
- **Pokédex and Bag.** Regional lists with entries, stats and evolutions; every pocket, and medicine, PP items, candies and evolution stones used through the game's own effects.
- **League Card.** Your trainer card picture, money, BP, Watts, badges and caught counts.
- **Battles.** Commands and moves in step with the game's cursor, type effectiveness, a Poké Ball picker, foe/own/field details that fold away, and offline Max Raids with Dynamax.
- **Settings.** Language, reduced motion, battle HP and battle menus on the top screen, and the folded battle layout. Native battle menus are hidden on top by default; native HP plates stay.
- **Compatibility.** Requires Eden Duo 1.3.2.2 or newer (runtime 22). Korean and Chinese text needs Eden Duo 1.3.3 (runtime 23) and the console's system fonts from your own firmware. Pokémon Shield has its own package; do not install the Sword package for Shield. Other game versions are refused.

By igawa6. Source: GPL-3.0-or-later. The companion ships no game art and no game text: maps, icons, Pokémon sprites, the font and all game text (names, descriptions, menu and battle words, place names) are read from your own game files; those assets remain the property of their respective owners. Research credits: SysBot.NET and CaptureSight (heap offsets), PKHeX (save and Pokémon data layouts), pkNX and pokedat (game file formats), PKHeX_Raid_Plugin (den locations).

</details>

---

<a id="pokemon-shield"></a>

## Pokémon Shield

🥇 <a href="https://ko-fi.com/Y1Q8291E0L"><img src="https://img.shields.io/badge/Khaz_Otter-F16061?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Khaz Otter"></a>

<details>
<summary>Screenshots and details</summary>

`01008DB008C2C000` · game version 1.3.2 (Isle of Armor and Crown Tundra supported) · companion 1.0.3

| Town Map | Battle | Pokédex |
|:---:|:---:|:---:|
| <img src="screenshots/pokemon-shield/town-map.png" width="300" alt="Pokémon Shield: Town Map"> | <img src="screenshots/pokemon-shield/battle.png" width="300" alt="Pokémon Shield: Battle"> | <img src="screenshots/pokemon-shield/pokedex.png" width="300" alt="Pokémon Shield: Pokédex"> |

The Pokémon Sword companion, built for Shield: Galar's Town Map, your party, Pokédex, Bag and League Card on the second screen, with touch battle commands that follow the game's own menus.

- **Town Map.** Your position, weather and Wild Area zone. Tap a town or route to see its wild Pokémon by weather (Shield's encounter tables), then Fly there with the game's Flying Taxi. Rotom Bike toggle and raid dens.
- **Pokémon.** Stats, nature, ability, moves and type matchups; drag to reorder the party.
- **Pokédex and Bag.** Regional lists with Shield's entries, stats and evolutions; every pocket, and medicine, PP items, candies and evolution stones used through the game's own effects.
- **League Card.** Your trainer card picture, money, BP, Watts, badges and caught counts.
- **Battles.** Commands and moves in step with the game's cursor, type effectiveness, a Poké Ball picker, foe/own/field details that fold away, and offline Max Raids with Dynamax.
- **Settings.** Language, reduced motion, battle HP and battle menus on the top screen, and the folded battle layout. Native battle menus are hidden on top by default; native HP plates stay.
- **Compatibility.** Requires Eden Duo 1.3.2.2 or newer (runtime 22). Korean and Chinese text needs Eden Duo 1.3.3 (runtime 23) and the console's system fonts from your own firmware. Pokémon Sword has its own package; do not install the Shield package for Sword. Other game versions are refused. Tested on the desktop build; Android handheld check pending.

By igawa6. Source: GPL-3.0-or-later. The companion ships no game art and no game text: maps, icons, Pokémon sprites, the font and all game text (names, descriptions, menu and battle words, place names) are read from your own game files; those assets remain the property of their respective owners. Research credits: SysBot.NET and CaptureSight (heap offsets), PKHeX (save and Pokémon data layouts), pkNX and pokedat (game file formats), PKHeX_Raid_Plugin (den locations).

</details>

---

<a id="cult-of-the-lamb"></a>

## Cult of the Lamb

⭐ Contributed by [AlterDigga](https://github.com/AlterDigga).

<details>
<summary>Screenshots and details</summary>

`01002E7016C46000` · game versions 1.5.27 and 1.5.28 (same build) · companion 1.1.1

| Cult | Followers |
|:---:|:---:|
| <img src="screenshots/cult-of-the-lamb/cult.png" width="400" alt="Cult of the Lamb: Cult"> | <img src="screenshots/cult-of-the-lamb/followers.png" width="400" alt="Cult of the Lamb: Followers"> |
| **Follower commands** | **Dungeon** |
| <img src="screenshots/cult-of-the-lamb/commands.png" width="400" alt="Cult of the Lamb: Follower commands"> | <img src="screenshots/cult-of-the-lamb/dungeon.png" width="400" alt="Cult of the Lamb: Dungeon"> |

Live status of your cult and your current run on the bottom screen, and follower commands by touch. Requires Eden Duo 1.3.2 or newer (runtime 22).

- **Cult.** Faith, hunger, health, the day and its phases, follower counts, dirt, bodies and silo levels.
- **Problems.** Followers who need attention, with their pictures and filters; tap a follower to see all their problems, open their commands or walk over to them.
- **Quests.** Offered and accepted quests with the game's text, steps, givers and deadlines. Walk over to a follower who offers a quest.
- **Followers.** Every follower with picture, role, age, traits and current thoughts. Tap one for the commands the game's command wheel offers them: Bless, Inspire, Intimidate, Extort, Romance, Sleep, Work, Eat, Drink, Gift, Give Pet and more, each greyed out with the game's reason when it isn't possible. Walk over sends the Lamb to that follower.
- **Items.** Your inventory with the game's icons and descriptions; marks items an open quest needs.
- **Dungeon.** HUD-style hearts, a map of what you have discovered, and your tarot cards. Tap a card, your weapon, curse or relic for its effect, stats and description.
- **Commands.** A small in-game helper runs each command through the game's own command code, at the base only, and not while a menu or dialogue is open.
- **Limits.** English text, player 1 only. Unsupported builds are refused. Weapon and curse damage leaves out co-op tarot cards.

The companion ships no game art: icons, images, text and fonts are read from your game files. Frames and icons are its own pixel art.
Code: GPL-3.0-or-later. Tested on an AYN Thor.

</details>

---

<a id="kirbys-return-to-dream-land-deluxe"></a>

## Kirby's Return to Dream Land Deluxe

⭐ Contributed by Fab (fabvx on Discord).

<details>
<summary>Screenshots and details</summary>

`01006B601380E000` · game version 1.0.0 · companion 1.0.1

| File select | Stage | Magolor Epilogue |
|:---:|:---:|:---:|
| <img src="screenshots/kirbys-return-to-dream-land-deluxe/file-select.png" width="300" alt="Kirby's Return to Dream Land Deluxe: File select"> | <img src="screenshots/kirbys-return-to-dream-land-deluxe/stage.png" width="300" alt="Kirby's Return to Dream Land Deluxe: Stage"> | <img src="screenshots/kirbys-return-to-dream-land-deluxe/magolor-epilogue.png" width="300" alt="Kirby's Return to Dream Land Deluxe: Magolor Epilogue"> |

The game's own menus, maps and boss effects on the second screen, from the title screen to the staff roll. Requires Eden Duo 1.1.0 or newer (runtime 17), or Peanuts Native.

- **Title and menus.** A tappable Start, the three save files with Kirby's face and each file's completion, then Story, Extra, the Magolor Epilogue, the Arena, the True Arena and Merry Magoland.
- **World map.** Pop Star and Halcandra drawn from the game's models. Tap a world to go straight there.
- **Stage.** Lives, Point Stars, Energy Spheres, the souvenir, amiibo, the battery and a Pause button, with the copy ability's description and moves from the game's pause pages. Options: a still or animated background and the top screen's HUD counters.
- **Kirby's colours.** 86 colour presets, put on with a spray can. Each save file keeps its own, and more unlock through the story. The colour also shows on the world map and in Merry Magoland. Peanuts Native draws them from the version that translates the shaders a companion changes; on an older one Kirby stays pink.
- **Boss fights.** The bottom screen shakes, is cut and shatters with Grand Doomer's and Magolor's attacks. Magolor Soul's second phase plays on the True Arena page.
- **Magolor Epilogue.** Magic moves by technique level, the gauge buttons, options and the Master Crown finale.
- **Arena and True Arena.** Kirby and the next boss drawn from the game's models, with the round and the time.
- **Merry Magoland.** Minigames (tap a door or the globe to start one), Missions (pin up to five per file), Masks (wear one with a tap) and Stamp Cards. During an attraction, its ticket, the pinned missions and the Magoland Tour's rounds.
- **Films, menus and credits.** Cutscenes darken the page behind the logo, Past Adventures, the Jukebox and the Theater close a curtain, and the companion's credits roll over the game's staff roll.
- **Changes to the game.** The companion includes optional cheats that change the game. The stage cheats give Kirby any copy or super ability. The Epilogue cheats fill Magolor's magic gauge and add magic points, and these are saved with your file the next time the game saves. It also adds two moves the game does not have to the Magolor Epilogue, Heal and Magolor Blast.
- **Limits.** Game version 1.0.0 only; other builds are refused. Tested on Eden Duo 1.3.0 on desktop, by beta testers on an AYN Thor, and on Peanuts Native on an AYN Thor.

The companion ships no game art: pictures, models, fonts and text are read from your own game files. The battery icon is its own art.
Code: GPL-3.0-or-later.

</details>

---

<a id="monster-sanctuary"></a>

## Monster Sanctuary

🥇 <a href="https://ko-fi.com/igawa6/commissions"><img src="https://img.shields.io/badge/Anon.-F16061?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Anon."></a>

<details>
<summary>Screenshots and details</summary>

`0100A0F00DA68000` · game version 2.1.0.32 (update v524288) · companion 1.0.1

| Map | Combat | Team |
|:---:|:---:|:---:|
| <img src="screenshots/monster-sanctuary/map.png" width="300" alt="Monster Sanctuary: Map"> | <img src="screenshots/monster-sanctuary/battle.png" width="300" alt="Monster Sanctuary: Combat"> | <img src="screenshots/monster-sanctuary/team.png" width="300" alt="Monster Sanctuary: Team"> |

Your team, the map and the battle commands on the second screen, drawn in the game's own windows, so the top screen stays on the Sanctuary. Requires Eden Duo 1.3.2 or newer (runtime 22).

- **Exploration.** Your monsters with their explore abilities. Tap one to make it your follower; its card shows the ability and what it does. A minimap shows where you are and the area name.
- **Map.** Every area you have explored, with the game's own map icons and your position. Drag to pan, pinch to zoom. The teleporter list fast travels to any teleporter you have unlocked; collapse it for a wider map.
- **Combat.** Attack, Items, Monster Info, Switch Monster and Retreat, with skills, mana costs and targets, the same as the game's command window. Tap to choose; the buttons keep working too. Skill levels open from Select Level. Descriptions that are longer than one line show a page at a time, turning every few seconds or when you tap them. Combo, damage, difficulty and execution are shown live. During a Keeper Duel's first turn the game's turn-1 rule is shown, and unknown enemies stay `? ? ?`.
- **Hidden battle menu.** The game's command menu, item window and Monster Info card are hidden on the top screen while the second screen shows them, so the battle stays clear. Switch it off in Options to bring them back.
- **Team.** Your active three and the rest of the team. Swap their order and change equipment from the touch screen. In battle the page is read-only.
- **Options.** Hide battle menu on top (on by default), Hide combo counter on top, Reduce motion and Haptics. The choices are kept between sessions.
- **Title, loading and dialogue.** The title and loading screens show the game's backdrop with the spectral familiars; during dialogue the page dims and ignores taps.
- **Actions.** Fast travel, team swap, equipment and battle commands go through the game's own menus with a small in-game helper, so the game's rules still apply.
- **Limits.** English text only. Game version 2.1.0.32 only; on any other version the companion does not load and shows a notice to update the game. Map icons are drawn at their native size; zoom in to read them. Item lists and the Keeper Duel's first-turn rows keep the game's compact layout, so their touch rows are smaller than the others. Tested on an AYN Thor.

The companion ships no game art: sprites, map, icons, fonts and text are read from your own game files. Monster Sanctuary is by Moi Rai Games.
Code: GPL-3.0-or-later.

</details>

---

<a id="my-time-at-sandrock"></a>

## My Time at Sandrock

🥇 <a href="https://ko-fi.com/U7U71VTM7K"><img src="https://img.shields.io/badge/Helen_Tracy-F16061?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Helen Tracy"></a>

<details>
<summary>Screenshots and details</summary>

`0100B63016916000` · game version 1.4.2 (update v851968) · companion 1.0.0

| Today | Inventory | Social |
|:---:|:---:|:---:|
| <img src="screenshots/my-time-at-sandrock/today.png" width="300" alt="My Time at Sandrock: Today"> | <img src="screenshots/my-time-at-sandrock/inventory.png" width="300" alt="My Time at Sandrock: Inventory"> | <img src="screenshots/my-time-at-sandrock/social.png" width="300" alt="My Time at Sandrock: Social"> |

The calendar, accepted missions, inventory, townsfolk and workshop progress on the second screen, read from the running game. Requires Eden Duo 1.4.0 or newer (runtime 25).

- **Today and Mission.** The time, date and gold, the calendar with town events, machine status, and your accepted missions with their objectives, required items and deadlines.
- **Inventory and Ingredients.** Bag and loaded storage counts, item details, and the cooking recipes you know with their materials.
- **Social.** The townsfolk you have met, relationship progress, the daily Chat and Gift status, birthdays and the gift preferences you have discovered. In dialogue, a card shows who is speaking.
- **Workshop and Handbook.** Workshop rankings and your level, and the blueprints you have unlocked with the materials you own.
- **Map.** Your position outdoors and the terrain you have explored, drawn from your own game files and save.
- **Settings.** Show the clock or the mission tracker on the top screen, the dialogue card, haptics and reduced motion. The choices are kept between sessions.
- **Limits.** Landscape and portrait layouts. Game version 1.4.2 only; other builds are refused. Tested on an AYN Thor.

The companion ships no game art and no game text: maps, portraits, icons, fonts and text are read from your own game files. My Time at Sandrock is by Pathea Games.
Code: GPL-3.0-or-later.

</details>

---

<a id="resident-evil-4"></a>

## Resident Evil 4

🗳️ <a href="https://ko-fi.com/polls/4rd-Poll-Next-Switch-Game-on-Eden-Duo-I7Z428XZNI"><img src="https://img.shields.io/badge/Poll_Winner-1ABC9C?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Poll Winner"></a>

<details>
<summary>Screenshots and details</summary>

`010099A00BC1E000` · game version 1.0.2 (update v131072) · companion 1.0.1

| Field map | Attache Case | Key Items |
|:---:|:---:|:---:|
| <img src="screenshots/resident-evil-4/field.png" width="300" alt="Resident Evil 4: Field map"> | <img src="screenshots/resident-evil-4/case.png" width="300" alt="Resident Evil 4: Attache Case"> | <img src="screenshots/resident-evil-4/key-items.png" width="300" alt="Resident Evil 4: Key Items"> |

The field map, your weapons and your Attache Case on the second screen, so the top screen stays on the game. Requires Eden Duo 1.4.0 or newer (runtime 25).

- **Field map.** The village, castle, island and Separate Ways rooms in their native placement, with your live position and facing. The legend follows the game's map: doors Open, Locked or Have key, rooms Entered, Not entered or Sealed, destination and typewriters. Pan and zoom.
- **Treasures and medallions.** Treasure and blue medallion markers follow the game's own treasure maps and progress. A setting hides them until you want them.
- **Weapon slots.** Four slots next to the map. Hold a slot to pick an owned weapon or clear it, drag one onto another to swap, tap to equip. Equipping goes through the game's own weapon refresh and only when the game allows it.
- **Ammo.** Loaded ammo for the weapons it is proven for, and reserve counts where supported. Other weapons show unavailable rather than a guess.
- **Case and Key Items.** The Attache Case with its live capacity, item positions and rotations, item pictures and names. Key Items lists your keys and treasures by category.
- **Ashley.** A Wait or Follow button appears when the game lets you give the command.
- **Settings.** Show the top screen's Leon, Ashley and ammo HUD again, show treasures and medallions, haptics and reduced motion. In the shooting range the page is dimmed and slot equip is refused.
- **Limits.** Mercenaries shows unavailable. Separate Ways room pictures load as you enter a room, so a revisited room can take a moment to draw. The largest Attache Case keeps the game's proportions, so its cells are small. Game version 1.0.2 only; other builds are refused. Tested on an AYN Thor.

The companion ships no game art: the map, item pictures, icons, item names, fonts and text are read from your own game files. Its buttons and markers are its own art.
Code: GPL-3.0-or-later.

</details>

---

<a id="the-legend-of-zelda-skyward-sword-hd"></a>

## The Legend of Zelda: Skyward Sword HD

🥇 <a href="https://discord.gg/r6vBWKAqCK"><img src="https://img.shields.io/badge/eminham-5865F2?style=flat-square&logo=discord&logoColor=white" style="vertical-align: middle;" alt="eminham"></a>

<details>
<summary>Screenshots and details</summary>

`01002DA013484000` · game version 1.0.1 (update v65536) · companion 1.0.2

| Ready | Map | Flying |
|:---:|:---:|:---:|
| <img src="screenshots/skyward-sword-hd/ready.png" width="300" alt="The Legend of Zelda: Skyward Sword HD: Ready"> | <img src="screenshots/skyward-sword-hd/map.png" width="300" alt="The Legend of Zelda: Skyward Sword HD: Map"> | <img src="screenshots/skyward-sword-hd/flying.png" width="300" alt="The Legend of Zelda: Skyward Sword HD: Flying"> |

A minimap, your gear, the Adventure Pouch and every map on the second screen, with touch controls for the sword, so the top screen stays on the game. Requires Eden Duo 1.3.3 or newer (runtime 23).

- **Ready.** A round minimap that follows Link, with the stamina ring, the area name, Gratitude Crystals and Goddess Cubes. Corners for a shield bash, the ZR and R items and an L lock for the free camera, two spin attack buttons, your rupees and the game's own D-pad cluster.
- **Sword on the touch screen.** Hold and drag the swipe pad to guide the sword, and a quick stroke slashes. A gold trail follows the stroke, drawn under your finger on Eden Duo 1.4.0 or newer. Tap the round map for a stab.
- **Map.** A map for every stage: the field areas, the Sand Sea, the seven dungeons with the game's floor tabs, the Silent Realms and the Sky. Bird statues, doors, chests, Goddess Chests and people in the game's own colours. Drag to pan, pinch to zoom, Reset to come back to Link.
- **Flying.** The Sky map with the islands and their names, the Loftwing, the altitude gauge, dash feathers and your beacons.
- **Gear.** Your sword, shield and the item wheel. Tap or drag an item onto the hub to make it the ZR item, through the game's own wheel.
- **Bag.** The pouch beside the 60-slot Item Check storage: set the R item, rearrange, store and retrieve by dragging. Collection shows your bugs and treasures with counts. Options: the dungeon layout before you own the map, the game's Simple HUD, and the top screen's D-pad and rupees.
- **Title and loading.** A standby page on the title screen and the Quest Logs.
- **Actions.** Equips and pouch and storage moves go through the game's own code with a small in-game helper, and only while you are in play. When something cannot run now, a pill says **Not now**, or **Put away** when Link has an item in his hands.
- **Limits.** Game version 1.0.1 only; on other builds the companion shows a notice and reads nothing. Tested on an AYN Thor.

The companion ships no game art: maps, icons, fonts and item names are read from your own game files.
Code: GPL-3.0-or-later.

</details>

---

<a id="star-ocean-the-second-story-r"></a>

## Star Ocean: The Second Story R

⭐ <a href="https://discord.gg/r6vBWKAqCK"><img src="https://img.shields.io/badge/jadesigns.-5865F2?style=flat-square&logo=discord&logoColor=white" style="vertical-align: middle;" alt="jadesigns."></a>

`010065301A2E0000` · game version 1.1.0 · companion 1.0.2 (by jadesigns.)

Your party, the Guide Map, missions and the battle controls on the second screen, in the game's own look, so the top screen stays on the game.

- **Party.** The roster in the Party Formation look with level, HP and MP, and Leader. Status with every stat, elements, ailments, Friendship Level and Talents. Equipment slots with item icons beside full-body art, Special Arts/Spells with levels and BP cost, and Skills with their levels and costs. Equip, arts and Improve open the game's own screens.
- **Guide Map.** The game's minimap of your area and floor, or the Expel / Nede world map, with your position and the game's icons for towns, dungeons, the destination, Private Actions, save points, shops and enemies. Place and floor names, the next objective, the battle party bar, and shortcuts to the game's Items, IC/Specialty, Quick Heal, Camp Menu and Switch PA.
- **Missions.** Challenge Missions in the four rank tabs and Guild Missions with their progress; tapping one opens it in the game's Missions menu.
- **Battle.** The controlled member with level, HP and MP, the other members' cards (tap to switch control), ailments, the bonus gauge, Assault Action members, and the battle buttons with the game's own button icons.
- **Hide HUD (optional).** Hides the top screen's shortcut list, minimaps, place names and field icons, and in battle the party status, button guide, bonus gauge, assist panel and item cool time. Off at each launch; switching it off restores them. Game files on disk are not changed; this switch patches game code in memory while the game runs.

Use **NCE**, not JIT: it was developed and tested with NCE only.

The companion ships no game art: every picture, the game's fonts and the words are read from your own game files. The Hide HUD switch follows the Dave the Diver companion's approach.

Requires Eden Duo 1.3.2.2 or newer (runtime 22). Game version 1.1.0 only.

<a id="pokemon-legends-za"></a>

## Pokémon Legends: Z-A

⭐ <a href="https://ko-fi.com/sickops"><img src="https://img.shields.io/badge/Sickops-F16061?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Support Sickops on Ko-fi"></a> <a href="https://github.com/ddagent"><img src="https://img.shields.io/badge/ddagent-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="ddagent"></a>

Community companion by [Sickops](https://github.com/Sickops) and [ddagent](https://github.com/ddagent).

<details>
<summary>Screenshots and details</summary>

`0100F43008C44000` · game version 2.0.2 · companion 1.1.0 · needs Eden Duo 1.4.0 or later (runtime 25)

| Team | Map | Pokédex |
|:---:|:---:|:---:|
| <img src="screenshots/pokemon-legends-za/01-team.png" width="300" alt="Party and touch move buttons"> | <img src="screenshots/pokemon-legends-za/10-map.png" width="300" alt="Lumiose map with a highlighted mission"> | <img src="screenshots/pokemon-legends-za/05-pokedex.png" width="300" alt="Lumiose Pokédex with Chikorita selected"> |

Keep the game on the main screen and use the touchscreen for the live party, Lumiose map, and reference screens. Tested on Pocket DS and AYN Thor with Eden Duo 1.4.0 (runtime 25). The screenshots are live captures from an AYN Thor.

**This companion changes your game.** Replacing a move, swapping a boxed Pokémon with a party member, changing held items, using medicine, placing a waypoint, requesting fast travel, and the touch buttons that press game buttons all act on the running game. What they change is written to your save the next time the game saves. Use them at your own risk and keep a backup of your save. Only Pokémon Legends: Z-A 2.0.2 is supported; on any other version the companion shows a message and does nothing.

- **Team and moves.** Follow HP and recharge, send out the selected Pokémon, and use moves from the touch controls. Inspect or replace party moves and see power, accuracy, and type.
- **Map and missions.** Follow your position, filter map points, and jump to known active mission locations. Inspect Wild Zone encounters and Hyperspace distortions, set or clear a waypoint, and request fast travel with the game's confirmation.
- **Pokédex and Boxes.** Search stored Pokémon and browse the Lumiose, Mega Dimension, and Mega Evolution catalogs. Inspect stats and moves, or swap a boxed Pokémon with a party member.
- **Bag and planning.** Use supported medicine and held-item actions, follow Mable's research and Z-A Royale progress, and pin goals in the Notebook to build a capture plan.

The companion reads Pokémon artwork, UI icons, map art, font, and game text from the player's own game files.

[Full feature list and installation](packages/PokemonLegendsZA/README.md) · [Build the Android package](tools/za/README.md)

</details>

---

<a id="final-fantasy-resonance"></a>

## FINAL FANTASY RESONANCE

⭐ <a href="https://github.com/danielcamilo1"><img src="https://img.shields.io/badge/danielcamilo1-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="danielcamilo1"></a> <a href="https://github.com/victorcarre6"><img src="https://img.shields.io/badge/victorcarre6-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="victorcarre6"></a> <a href="https://github.com/GeigeeTech"><img src="https://img.shields.io/badge/GeigeeTech-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="GeigeeTech"></a>

<details>
<summary>Screenshots and details</summary>

`0100606026F12000` · game version 1.0.1 · companion 1.0.13 · runtime 25

| Map | Equipment | Battle |
|:---:|:---:|:---:|
| <img src="screenshots/final-fantasy-resonance/map.png" width="300" alt="FINAL FANTASY RESONANCE: Map"> | <img src="screenshots/final-fantasy-resonance/equipment.png" width="300" alt="FINAL FANTASY RESONANCE: Equipment"> | <img src="screenshots/final-fantasy-resonance/battle.png" width="300" alt="FINAL FANTASY RESONANCE: Battle"> |

| Dialog log | Turn order | Victory |
|:---:|:---:|:---:|
| <img src="screenshots/final-fantasy-resonance/dialog-log.png" width="300" alt="FINAL FANTASY RESONANCE: Dialog log"> | <img src="screenshots/final-fantasy-resonance/turn-order.png" width="300" alt="FINAL FANTASY RESONANCE: Turn order"> | <img src="screenshots/final-fantasy-resonance/victory.png" width="300" alt="FINAL FANTASY RESONANCE: Victory"> |

| Dungeon Map | Enemies | Visions |
|:---:|:---:|:---:|
| <img src="screenshots/final-fantasy-resonance/dungeon-map.png" width="300" alt="FINAL FANTASY RESONANCE: Dungeon Map"> | <img src="screenshots/final-fantasy-resonance/enemies.png" width="300" alt="FINAL FANTASY RESONANCE: Enemies"> | <img src="screenshots/final-fantasy-resonance/visions.png" width="300" alt="FINAL FANTASY RESONANCE: Visions"> |

| All Visions | Map Spoilers | Map Search |
|:---:|:---:|:---:|
| <img src="screenshots/final-fantasy-resonance/all-visions.png" width="300" alt="FINAL FANTASY RESONANCE: All Visions"> | <img src="screenshots/final-fantasy-resonance/map-spoilers.png" width="300" alt="FINAL FANTASY RESONANCE: Map with Spoilers on"> | <img src="screenshots/final-fantasy-resonance/map-search.png" width="300" alt="FINAL FANTASY RESONANCE: Map Search"> |

The map, your party, your items, your quests and the battle on the second screen, drawn in the game's own look. Requires runtime 25 (Eden Duo 1.4.0 or later).

- **Map.** The default tab. The current town's or dungeon's floor plan, or the world map with its islands over the game's sea chart, which stays still while the map moves and zooms. Your position and heading move live: you stay in the centre and the map moves around you, at the zoom you set with +/-, kept for the next visit. Drag or pinch to look around; Home brings the map back to you at the zoom you set with +/- and follows you again. Shops, the inn and save points are marked with the game's own icons. On the world map, each esper's dwelling the game has marked (once you hear the rumor) shows with its own icon, and goes when the game removes it. Doors, the airship, the colosseum and the quest givers are marked as the game's minimap marks them, and the people you can talk to show as small dots. In a town or dungeon, the floor you are on is drawn clear and the dungeon's other floors faint around it. A pulse around you grows and changes colour as a random battle comes closer, as on the game's minimap. A minimap switch under the zoom buttons follows the game's own and hides or shows the game's minimap on the top screen. Its three modes are shown, hidden in this zone and automatic hiding in new zones. Quests and Interactive control separate marker groups. The beast and bag drawers list monsters observed here and their loot. On the world map, a cursor snaps to the nearest place as you drag and offers Fast Travel, and the map is drawn sharper. The story objective is marked in gold and side quests in progress in blue. An arrow at the edge of the map points to each objective that is out of view.
- **Spoilers and Search.** All five switches start off. Places, Treasure, Tablet Shards and Vision Crystals reveal undiscovered places or pickups. Turn on Collected items to see pickups your save marks as collected in grey. A place's card lists what it holds, area by area, and a tap shows where on that floor it lies. Search finds what the map shows by name, kind or place, and takes you to it. Its keyboard shows the key under your finger enlarged: slide to correct it, lift to type.
- **Fast travel.** On the world map, the places you know are marked with their names; tap one for its card, then Fast Travel. The game's own travel runs, with its own rules: no travel out of a dungeon, during a story event or to a place you have not visited, and the card says why when the game refuses. In a town or dungeon, a World switch shows the world map, and Back returns to where you are.
- **Party.** Your party and the members who have joined, with the game's character art, HP and MP, and the equipped weapon, armor and vision. The detail page includes EXP to the next level and Vision progression. Stats and max HP/MP include the vision's mastery bonuses. Tap a member for the full portrait, stats and every equipment slot.
- **Items.** The Loadout tab holds the items, the equipment and the visions. Outside battle, use recovery items with one finger: tap a Potion, then tap the member to heal. The members it can help light up, the others say why not ("HP is full", "KO"), and the card shows "+120 HP". Party items heal everyone in one tap. Scroll the inventory, then tap a row to select it. Changing category returns to the top. Key Items and Artifacts are listed with the game's descriptions.
- **Equipment.** Pick a member, a slot, then a piece: only the pieces the game lets that member wear are listed, each with its stat changes in the game's stat icons and its description in the game's words (such as more EXP or gil). One tap equips it, and accessories can be removed. Both work with the game's own menu open.
- **Visions.** Pick a member, then a vision: its Awakening Level, the member's Mastery Rank and the MRP to the next one, and the member's stats with it equipped, what rises in green and what falls in red. Two tabs list its abilities: Awakening Level (its resonance, skills and passives) and Mastery Bonuses, rank by rank. Equip or Remove with one tap. All Visions shows every member's rank on every vision, and who wears it.
- **Quests.** The game's journal with its Main and Side tabs: each quest's place and story so far, which scrolls under your finger when it is long. Track or stop tracking a side quest, as the journal's Track does; the map's objective follows it.
- **Logs.** The full-width journal opens during dialogue, keeps lines observed on the current save across scenes, battles and map changes, and returns to the previous tab. Browse with Earlier or inertial scrolling; Latest appears over the log while you read earlier lines. Bold and italic text keep their formatting.
- **Bestiary.** Lists the monsters you have met, scanned or beaten. Sort by Recent, Name, Level or Wins in either direction. Browse race groups or a flat list, filter by Boss or Here and inspect revealed affinities, stats and loot.
- **No spoilers.** Only what the game has shown you: a monster's HP, MP, type and items wait for Libra, and each weakness stays a "?" until Libra or a hit with that element reveals it. The map can reveal undiscovered places, chests, shards and crystals only when you turn its Spoilers switches on; all of them start off.
- **Enemies.** A third battle view shows what the game's Libra window shows for every kind of enemy at once, with an HP bar for each enemy (A, B, C...), and follows Libra as soon as you use it.
- **Battle.** Opens by itself and takes the whole screen; the tabs come back when the battle ends. Enemies on the left, the party and any guest ally on the right, with HP and MP, a tag on staggered enemies, and each vision beside the character it is equipped to.
  The cards show statuses, Limit Burst, revealed affinities and predicted target HP. The skill banner resolves tokens and Turn Order includes an HP/MP log.
- **Turn order.** A switch in the battle header shows the game's timeline on a solid background: who acts now (the character you are choosing a command for, or the enemy attacking), then who comes next this turn and in the next turn, with the game's own timeline faces and HP. Extra actions (the bonus phase after a stagger) and the visions' resonance finish are followed as they happen and marked. The view you pick is kept for the next battles.
- **Victory.** While the game shows a battle's results, the battle page shows what it brought: EXP, gil with your new total, and MRP, with any bonus; each member's EXP, MRP and level, with level ups marked; each vision's MRP and rank; and the items found.
  The Report view shows observed damage, healing, KOs and elapsed time.
- **Battle commands by touch.** The command window is mirrored: tap a command, skill or item, then a target. The game's target pointer is shown, and the resonance wheel's choices can be tapped too. Limit Bursts appear only when the game lists them.
- **Sounds.** Taps play the game's own menu sounds: the cursor, equip and unequip, heal, error, and tracking on or off.
- **How commands work.** Battle commands are ordinary button presses, one at a time, sent only while the game shows the matching menu. The Map tab's minimap switch presses the right stick (RS), the game's own minimap switch, for you, only while the field is free. Fast travel, items, equipment, quest tracking and the sounds call the game's own code through a small guest helper, on the game's thread, with the game's own checks. Without the helper, fast travel falls back to button presses through the game's map. The companion never writes the game's memory or saves itself; what the game's code changes is saved by the game as usual.
- **Limits.** English text only. Game version 1.0.1 only; other builds are refused, and the page says so. Tested on Android (AYN Thor). Linux testing is pending. On Peanuts Native, start the game with frame generation off (it keeps the helper from installing at launch) and turn it on once the game is running. An item count already on screen in the game's open menu updates when you reopen it.

**Warning: this companion changes your game.** Fast travel, using items, equipping and unequipping, tracking a quest and the menu sounds run the game's own code, so items are used up, gear changes and your party travels, as if you had done it in the game's menus. The minimap switch presses the right stick for you to hide or show the game's minimap, and to hide it again when the game shows it by itself after you hid it. The game saves those changes at its next save, as usual. The helper's hook stays installed until the game closes.

The companion ships no game art: fonts, icons, portraits, map captures, menu art and text are read from your own game files.
Daniel Vergara built the companion and its official 1.0.6 update. Victor ported the journal, Bestiary, battle report and map changes onto that base (1.0.7); 1.0.8 adds the snapping world map cursor, the Enemies view and hides what the game has not shown yet; 1.0.9 fixes the town map icons, keeps summoned espers off the Enemies view and gives the log more room; 1.0.10 keeps a hidden minimap hidden, fits every affinity and resistance on the Enemies view and adds the Visions screen; 1.0.11 adds the map's Spoilers switches, Search and each place's list of what it holds; 1.0.12 fixes the "Unsupported game version" page on Eden Duo with the right game version installed; 1.0.13 steadies the zoomed-out world map, shows only the landmasses the game's own map shows and makes the touch controls easier to press. The Collected items switch is off by default. Contributors: [danielcamilo1](https://github.com/danielcamilo1), [victorcarre6](https://github.com/victorcarre6) and [GeigeeTech](https://github.com/GeigeeTech). [Controls and known limits](packages/FinalFantasyResonance/README.md). Code: GPL-3.0-or-later.

</details>

---

<a id="the-legend-of-zelda-tears-of-the-kingdom"></a>

## The Legend of Zelda: Tears of the Kingdom

⭐ <a href="https://github.com/aldotms89"><img src="https://img.shields.io/badge/aldotms89-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="aldotms89"></a>

<details>
<summary>Screenshots and details</summary>

`0100F2C0115B6000` · game version 1.4.3 (update v720896) · companion 1.0.1 · runtime 22

| Status | Map | Items |
|:---:|:---:|:---:|
| <img src="screenshots/tears-of-the-kingdom/status.png" width="300" alt="The Legend of Zelda: Tears of the Kingdom: Status"> | <img src="screenshots/tears-of-the-kingdom/map.png" width="300" alt="The Legend of Zelda: Tears of the Kingdom: Map"> | <img src="screenshots/tears-of-the-kingdom/items.png" width="300" alt="The Legend of Zelda: Tears of the Kingdom: Items"> |

A read-only second screen in the game's own look. It reads the running game and never changes it.

- **Status.** The place (Sky, Surface or Depths) and Link's position, rupees and poes, hearts as heart icons in quarters (bonus hearts yellow, gloom hearts purple), stamina wheels, battery, the equipped weapon, bow, shield and armor with icons and in-game names, the active ability and the five sages with their cooldowns.
- **Map.** The game's own Sky, Surface and Depths maps, with Link's marker and heading. Drag and pinch; Center returns to Link; the layer follows you or you pick one.
- **Items.** The eight pouch tabs, an icon grid with durability or count, and the game's own name and description for the selected item.
- **Info.** Diagnostics: build match, the game-data tables, the player actor and the raw values.
- **Art pack.** The font, UI sprites, item icons, item names and descriptions (in the language you choose, English by default) and the maps are not part of the package. `tools/totk/make_art.py` makes them from your own dumped RomFS and you put them in the game's `user:` folder (steps in the package README), so they survive reinstalling the companion and work in Eden Duo and Peanuts Native. Without them the companion still runs with a built-in font and no pictures.
- **Limits.** Game version 1.4.3 only (main build `277178B7DBA1B6D4…`); on another build every page says "Requires game version 1.4.3". Stamina shows capacity, not the current value. No item actions. Item names are the game's own, in the language of the art pack.

Tested on Peanuts Native on an AYN Thor; not yet verified on Eden Duo. Parts of the reader are ported from [TotK Native](https://github.com/AurelioB/totk-android) (MIT, see `packages/TearsOfTheKingdom/dualscreen/NOTICE-TotKNative.txt`).

Contributed by [aldotms89](https://github.com/aldotms89). Code: GPL-3.0-or-later, with the MIT-licensed parts noted above.

</details>

---

<a id="the-legend-of-zelda-tears-of-the-kingdom-purah-pad"></a>

## The Legend of Zelda: Tears of the Kingdom Purah Pad

⭐ <a href="https://ko-fi.com/sickops"><img src="https://img.shields.io/badge/Sickops-F16061?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Support Sickops on Ko-fi"></a>

<details>
<summary>Screenshots and details</summary>

`0100F2C0115B6000` · game versions **1.2.0** (`6F32C68DD3BC7D77`) and **1.4.3** (`277178B7DBA1B6D4`) · companion 1.0.0-sickops.3 · runtime 22

| Purah Pad (HUD) | Hyrule Map (3 Layers) | Pouch & Gear |
|:---:|:---:|:---:|
| <img src="screenshots/tears-of-the-kingdom-purah-pad/01-tablette.png" width="300" alt="The Legend of Zelda: Tears of the Kingdom Purah Pad: HUD"> | <img src="screenshots/tears-of-the-kingdom-purah-pad/02-carte.png" width="300" alt="The Legend of Zelda: Tears of the Kingdom Purah Pad: Map"> | <img src="screenshots/tears-of-the-kingdom-purah-pad/03-sac.png" width="300" alt="The Legend of Zelda: Tears of the Kingdom Purah Pad: Pouch"> |

| Compendium | Adventure Log | Armor Sets |
|:---:|:---:|:---:|
| <img src="screenshots/tears-of-the-kingdom-purah-pad/04-encyclopedie.png" width="300" alt="The Legend of Zelda: Tears of the Kingdom Purah Pad: Compendium"> | <img src="screenshots/tears-of-the-kingdom-purah-pad/05-journal.png" width="300" alt="The Legend of Zelda: Tears of the Kingdom Purah Pad: Adventure Log"> | <img src="screenshots/tears-of-the-kingdom-purah-pad/06-sets-armures.png" width="300" alt="The Legend of Zelda: Tears of the Kingdom Purah Pad: Armor Sets"> |

| Recipe Grimoire | Fuse Simulator |
|:---:|:---:|
| <img src="screenshots/tears-of-the-kingdom-purah-pad/07-grimoire.png" width="300" alt="The Legend of Zelda: Tears of the Kingdom Purah Pad: Recipe Grimoire"> | <img src="screenshots/tears-of-the-kingdom-purah-pad/08-amalgame.png" width="300" alt="The Legend of Zelda: Tears of the Kingdom Purah Pad: Fuse Simulator"> |

The Purah Pad by Sickops: an interactive second screen for game versions 1.2.0 and 1.4.3, designed for 4:3 handhelds (tested on Pocket DS with Eden Duo and Peanuts Native). Icons, map tiles, game font, and localized text (shrines, quests, bosses, items, buffs/effects, regions, and recipes) are decoded at runtime directly from the player's own RomFS — no external art pack required.

**This companion changes your game.** Equip, fuse, pouch edits, meals and fast travel act directly on the running game. On both supported versions (1.2.0 and 1.4.3) it also patches the game's code when the game loads, and for some actions it presses buttons for you. Keep a backup of your save.

**Tested versions.** Verified end-to-end on Pocket DS for **1.2.0** (Eden Duo) and **1.4.3** (Eden Duo and Peanuts Native, with no issues found so far in my testing; happy to look into and fix any bug if one comes up). Players on game version **1.4.3** can choose this companion or the [other Tears of the Kingdom companion](#the-legend-of-zelda-tears-of-the-kingdom) by aldotms89 (read-only; same title ID, so installing one replaces the other). Players on game versions **1.0.0** to **1.1.2** should keep Purah Pad 1.0.0-sickops, because this update no longer supports those versions (1.2.1 is not supported either).

- **Purah Pad (HUD).** Live mini-map centered on Link with `-`/`+` zoom, hearts with quarter-heart and gloom-broken precision (+ yellow bonus hearts), stamina wheel, Zonai battery (`X / 16`), weather forecast, active food buff, Sage Vow toggles, 1-tap Purah Pad abilities, and equipped Weapon/Bow/Shield cards with Fuse info and durability gauges.
- **Map (3-Layer Hyrule Map).** Switch between Sky, Surface, and Depths with real-time completion tracking (152 Shrines, 120 Lightroots, 15 Skyview Towers, 900 Koroks, 260 Major Bosses), To-Do / All filter, custom pins (`0/8`), Purah Sensor+, and 1-tap Fast Travel.
- **Pouch & Crafting.** Browse all 8 pouch categories (Weapons, Bows, Shields, Armor, Materials, Meals/Elixirs, Zonai Devices, Key Items) with real RomFS icons, equip gear, save custom outfit sets, inspect Great Fairy upgrade materials & set bonus requirements (`2*`), simulate weapon fusions, hold/fuse items, and browse the Recipe Grimoire.
- **Compendium & Adventure Log.** Track all 509 Compendium entries with missing/acquired filters and 1-tap Sensor+, and all 285 Quests across 4 categories with map pinning.

[Full feature list and build instructions](packages/TearsOfTheKingdomPurahPad/README.md) · [Tools and load plan notes](tools/totk-purahpad/README.md) · Contributed by [Sickops](https://ko-fi.com/sickops). Code: GPL-3.0-or-later.

</details>

---

<a id="digimon-story-time-stranger"></a>

## Digimon Story Time Stranger

⭐ <a href="https://github.com/TorchicIsla"><img src="https://img.shields.io/badge/TorchicIsla-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="TorchicIsla"></a>

<details>
<summary>Screenshots and details</summary>

`010062E01FE0C000` · game version 1.2.2 (build `135C83CDEA06AEC2`) · companion 1.0.0 (Time Stranger Field Guide) · runtime 19

| Now | Wild Digimon | Chests |
|:---:|:---:|:---:|
| <img src="screenshots/digimon-story-time-stranger/now.png" width="300" alt="Digimon Story Time Stranger: Now page with the live area and party"> | <img src="screenshots/digimon-story-time-stranger/area.png" width="300" alt="Digimon Story Time Stranger: wild Digimon in an area"> | <img src="screenshots/digimon-story-time-stranger/chests.png" width="300" alt="Digimon Story Time Stranger: the chests in an area"> |

A field guide on the second screen. It reads the running game and never changes it.

- **Now.** A location bar with the area you are in. Tap it to open that area's guide. The page also shows your party (three battle and three reserve Digimon, with live levels), the current mission and tips for this part of the story.
- **Quests.** All 42 main missions, with spoilers hidden until you show them. Each mission has the game's own objective list and boss cards: weaknesses, picks and tips. The side quests are listed under the mission they open in, with when they open, the fight, the reward and a done box.
- **Digimon dex.** Every Digimon by rank, by first letter or by type. Tick a Digimon to record it. Hold a row to open its summary: portrait, type matchups, how to get it, the areas it is found wild in, and what it digivolves into.
- **Type chart, tips, items and area guide.** Every item has its description, price and the chests it is in. Every area lists its chests and its wild Digimon. Tap a wild Digimon to open its dex page.
- **From your game files.** The package ships no game pictures, text or data. Portraits, icons, the menu font, names and descriptions are read from your own game at run time, and so are prices, chests, wild Digimon and rewards.
- **Limits.** English text only. Game version 1.2.2 only; on any other version every page says "Needs game version 1.2.2". Missions done and Digimon recorded are ticked by hand (the game's own records are not read). Tested on Eden Duo on an AYN Thor.

Requires Eden Duo 1.2.0 or newer.

Contributed by [TorchicIsla](https://github.com/TorchicIsla). Code: GPL-3.0-or-later. [Build and test](tools/digimon-time-stranger/README.md)

</details>

---

<a id="pokemon-legends-arceus"></a>

## Pokémon Legends: Arceus

🗳️ <a href="https://ko-fi.com/polls/5th-Poll-Next-Switch-Game-on-Eden-Duo-Y2S729BJ48"><img src="https://img.shields.io/badge/Poll_Winner-1ABC9C?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Poll Winner"></a> Poll winner. Thanks to everyone who voted!

<details>
<summary>Screenshots and details</summary>

`01001F5010DFA000` · game version 1.1.1 (build `AEE8F150DDA1B5A8`) · companion 1.0.2

| Map | Pokémon | Pokédex |
|:---:|:---:|:---:|
| <img src="screenshots/pokemon-legends-arceus/map.png" width="300" alt="Pokémon Legends: Arceus: Map"> | <img src="screenshots/pokemon-legends-arceus/pokemon.png" width="300" alt="Pokémon Legends: Arceus: Pokémon"> | <img src="screenshots/pokemon-legends-arceus/pokedex.png" width="300" alt="Pokémon Legends: Arceus: Pokédex"> |

The area map, your party, the Pokédex, the Satchel and your missions on the second screen, so the top screen stays on Hisui. Requires Eden Duo 1.4.0 or newer (runtime 25).

- **Map.** The game's own area map with your marker, turning the way you travel. It follows you; pinch to zoom, drag to look around, and one button glides back to you. With a game menu open it shows the whole area.
- **Throw dock.** Below the map, the Poké Balls and items of the game's throw selector and your six party Pokémon. Tap one to select it in the game.
- **Pokémon.** The party with HP and level, and a card with Stats (effort levels), Moves (power, accuracy, PP, style effects) and Weak (type matchups).
- **Pokédex.** Seen and Caught counts per area, the list with research levels, and Entry, Research tasks and Weak for each species. Order by number or research level, or show only species with unreported research.
- **Satchel.** Everyday Items, Key Items and Recipes, with how many of each recipe you can craft from what the Satchel holds.
- **Missions.** Missions and Requests with the tracked one first, and an Active only filter.
- **Battle.** Replaces the Map during a turn battle: your Pokémon and the opponent, HP, status, moves with PP and effectiveness, the action order and the party. The Map returns when the battle ends.
- **Settings.** Follow player, Reduced motion, Haptics, and Show throw selector on top.
- **Limits.** Companion text is English whatever language the game uses. Game version 1.1.1 only; on other builds the companion shows a notice and reads nothing. Tested on desktop Eden Duo.

**This companion changes your game.** Tapping the throw dock makes the game select that ball, item or Pokémon, through a small hook in the game's code that runs the game's own selector code. The hook stays installed until the game closes and acts only after a tap. While the Map tab is shown, the companion also hides the game's throw selector on the top screen by clearing one visibility flag; it puts it back on every other tab and when the companion closes, and the setting Show throw selector on top keeps it visible. Your save file is not changed.

The companion ships no game art: map art, portraits, icons, fonts and text are read from your own game files.
Code: GPL-3.0-or-later.

</details>

---

<a id="xenoblade-chronicles-x-definitive-edition"></a>

## Xenoblade Chronicles X: Definitive Edition

🥇 <a href="https://ko-fi.com/Q5X32A9KIV"><img src="https://img.shields.io/badge/Pokemonlover-F16061?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Pokemonlover"></a>

<details>
<summary>Screenshots and details</summary>

`0100453019AA8000` · game version 1.0.2 (update v131072) · companion 1.0.0

| Map | Battle | Skell |
|:---:|:---:|:---:|
| <img src="screenshots/xenoblade-chronicles-x-definitive-edition/map.png" width="300" alt="Xenoblade Chronicles X: Definitive Edition: Map"> | <img src="screenshots/xenoblade-chronicles-x-definitive-edition/battle.png" width="300" alt="Xenoblade Chronicles X: Definitive Edition: Battle"> | <img src="screenshots/xenoblade-chronicles-x-definitive-edition/skell.png" width="300" alt="Xenoblade Chronicles X: Definitive Edition: Skell"> |

The FrontierNav map, your party and your Skell on the second screen, so the top screen stays on Mira. Requires Eden Duo 1.4.0 or newer (runtime 25).

- **Map.** The FrontierNav map of Mira with its hex grid, NLA and the BLADE Barracks. Overworld shows the whole planet, Area the district around you. The game's own arrow follows you and turns with you, and a parked Skell has its own icon. Drag to pan, pinch to zoom, Find Self to come back. The right pane lists your party with HP and your Skell's fuel and HP. Tap a member to take control of them.
- **Party.** Your four members with HP and TP. Pick one for their profile: class, level, rank, the full stats table with all six resistances, and their ground gear with levels and Additional Effects.
- **Skell.** Your Skell in its own paint with its weapons, with fuel, HP, GP and Skell Insurance.
- **Battle.** Opens by itself when a fight starts and closes after it ends. HP, TP and GP for the whole party, who is down, your Skell, and a Battle Commands button that opens the game's battle menu.
- **Skell button.** Board or Exit when your Skell is close, hold Return to Skell when it is far away, from any page.
- **Top screen.** The minimap and the Skell fuel gauge are hidden on the top screen while the companion runs. Your saved Display Settings are never changed, and both can be shown again in Settings.
- **Title and loading.** The game's logo on the title screen, and a loading plate while the game loads. Pages dim while a game menu is open.
- **Limits.** Game version 1.0.2 only; on other builds the companion shows a notice and reads nothing. Tested on desktop Eden Duo.

**This companion changes your game.** Hiding the minimap and the Skell fuel gauge writes to the running game, and Board, Exit, Return to Skell and switching the controlled character run the game's own functions through a small in-game helper, as if you had done them yourself. Battle Commands presses + for you. They run only when the game would allow them; otherwise the companion says Not available now. Your saved settings are not changed. The helper's hook stays installed until the game closes.

The companion ships no game art: the map, UI frames, icons, fonts, portraits, names and the Skell model are read from your own game files.
Code: GPL-3.0-or-later.

</details>

---

<a id="pokemon-mystery-dungeon-rescue-team-dx"></a>

## Pokémon Mystery Dungeon: Rescue Team DX

⭐ <a href="https://github.com/TorchicIsla"><img src="https://img.shields.io/badge/TorchicIsla-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="TorchicIsla"></a>

<details>
<summary>Screenshots and details</summary>

`01003D200BAA2000` · game versions 1.0.0 to 1.0.2 (builds `CA19D0695861144B8A0FD0C438264A76`, `9DDA1EFEEF70DE46821AEA8429CA22CF` and `3AB632DEE82D59448599B2291F30994A`) · companion 1.0.2 (Explorer's Journal) · runtime 18

| Home | Bag | Wonder Mail |
|:---:|:---:|:---:|
| <img src="screenshots/pokemon-mystery-dungeon-rescue-team-dx/home.png" width="300" alt="Rescue Team DX: the home page with your team, bag and rescue camps"> | <img src="screenshots/pokemon-mystery-dungeon-rescue-team-dx/bag.png" width="300" alt="Rescue Team DX: the bag with item icons and category tabs"> | <img src="screenshots/pokemon-mystery-dungeon-rescue-team-dx/wondermail.png" width="300" alt="Rescue Team DX: a Wonder Mail code page with reward icons (code blurred)"> |

An explorer's journal on the second screen. It reads the running game and never changes it.

- **Home.** Your team, your bag and the dungeon you are in, always one glance away.
- **Rescue camps.** Every camp, its residents, what you own and what is left to unlock. Tap a resident to mark it recruited, or hold for its profile, moves and where to find it.
- **Dungeon guide.** The Pokémon on each floor with their levels, the items you can find, and whether their camp is ready.
- **Recruit log.** Your collection by generation, filtered by recruited or missing.
- **Your bag.** Read from your save, duplicates merged into counts. Tap an item for what it does and which dungeons drop it.
- **Wonder Mail.** All 74 Wonder Mails with their name, reward icons and code, ready to type in at the counter. Filter by what is left to claim.
- **From your game files.** The package ships no game pictures, text or data. Portraits, item and mail icons, backdrops, the menu font, names, descriptions, mail titles, codes and rewards are read from your own game at run time.
- **Limits.** English text only. Game versions 1.0.0 to 1.0.2; on any other version every page says "Needs Rescue Team DX 1.0.0 to 1.0.2". Recruited Pokémon can follow your game or be ticked by hand (a setting); claimed Wonder Mail is ticked by hand, because the game's own record of used codes is not read. Tested on Eden Duo and Peanuts Native on an AYN Thor.

Requires Eden Duo 1.1.0 or newer (runtime 18), or Peanuts Native.

Contributed by [TorchicIsla](https://github.com/TorchicIsla). Code: GPL-3.0-or-later. [Build and test](tools/rescue-team-dx/README.md)

</details>

---

<a id="mario--luigi-brothership"></a>

## Mario & Luigi: Brothership

⭐ Contributed by Fab (fabvx on Discord).

<details>
<summary>Screenshots and details</summary>

`01006D0017F7A000` · game version 1.0.1 · companion 1.0.1

| Map | Ocean Map | Battle |
|:---:|:---:|:---:|
| <img src="screenshots/mario-and-luigi-brothership/map.png" width="300" alt="Mario & Luigi: Brothership: Map"> | <img src="screenshots/mario-and-luigi-brothership/ocean.png" width="300" alt="Mario & Luigi: Brothership: Ocean Map"> | <img src="screenshots/mario-and-luigi-brothership/battle.png" width="300" alt="Mario & Luigi: Brothership: Battle"> |

The island map, the Ocean Map, your items and gear and the brothers' battle logbooks on the second screen, drawn with the game's own art and fonts. Requires Eden Duo 1.3.0 or newer (runtime 22).

**This companion changes your game.** Using items, changing gear and Battle Plugs, and setting sail or warping from the second screen act in the game as if you did them in its menus, and the game saves those changes as usual. The game runs at 60 fps, with the Bros. Attack timing and sound adjusted to match. Hard Mode (off until you turn it on) raises enemy damage and defence and the BP cost of Bros. Attacks. Keep a backup of your save.

- **Title.** The title's sea and island, the game's logo in your language, and Resume and New Game buttons. The autosave notice gets an OK button.
- **Map.** The island's guide map with the brothers and the current objective. It zooms and holds up to 100 pins per save file.
- **Ocean Map.** The sea chart with the currents and the ship. Tap a current to see the route and tap again to set sail; fast sailing and, once the game unlocks it, warping.
- **Items, Gear and Battle Plugs.** Drag an item onto a brother to use it, a piece of gear to equip it (with the stat changes) or a plug into an outlet.
- **Challenges, Side Quests and the Gold Pipe.** The challenge board, the quest list with each quest's details, and a Gold Pipe button.
- **Battle.** Both brothers' logbooks with their stats, a sticky note over a stat a battle effect changed, the status ailment and its chance to wear off, the buttons that work at that moment and a Battle Plugs button.
- **Settings.** Rumble, Luigi uses B, and Hard Mode. Luigi uses B and Hard Mode are kept per save file.
- **Limits.** Game version 1.0.1 only; other builds are refused. Tested on Eden Duo 1.3.0 on desktop and by beta testers on an AYN Thor.

The companion ships no game art: pictures, fonts and text are read from your own game files.
Code: GPL-3.0-or-later.

</details>

---

<a id="metroid-prime-remastered"></a>

## Metroid Prime Remastered

⭐ <a href="https://github.com/dhjohn0"><img src="https://img.shields.io/badge/dhjohn0-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="dhjohn0"></a>

<details>
<summary>Screenshots and details</summary>

`010012101468C000` · game version 1.0.0 (build `67C9CA1428222752`) · companion 1.0.1 · runtime 17

| Map | Morph Ball | Lock-on |
|:---:|:---:|:---:|
| <img src="screenshots/metroid-prime-remastered/minimum-equipment.png" width="300" alt="Metroid Prime Remastered: the live map with a Save Station icon"> | <img src="screenshots/metroid-prime-remastered/morph-ball.png" width="300" alt="Metroid Prime Remastered: the map turning with Samus in Morph Ball"> | <img src="screenshots/metroid-prime-remastered/lock-on-popup.png" width="300" alt="Metroid Prime Remastered: the Log Book popup for a locked-on Space Pirate"> |

| Inventory | Log Book | Settings |
|:---:|:---:|:---:|
| <img src="screenshots/metroid-prime-remastered/inventory.png" width="300" alt="Metroid Prime Remastered: the Inventory with the Power Beam description"> | <img src="screenshots/metroid-prime-remastered/log-book.png" width="300" alt="Metroid Prime Remastered: the Log Book with a Space Pirate Data entry"> | <img src="screenshots/metroid-prime-remastered/settings.png" width="300" alt="Metroid Prime Remastered: the settings page"> |

Samus's status and a live map beside the action, with touch buttons for beams and visors, the
Inventory and the Log Book. It reads the running game and never changes it.

- **Map.** The room you are in and the rooms around it, built from your own game files, with
  doors, pickups, Chozo Artifacts and the game's map icons. It turns with Samus, also in Morph Ball.
- **Status.** Energy, energy tanks, missiles and power bombs.
- **Beams and visors.** Touch buttons for the ones you have. They follow the game's Swap Beam and
  Visor setting and send the same buttons you would press.
- **Inventory.** Your upgrades, suits, visors, movement and Chozo Artifacts with the game's own
  descriptions.
- **Log Book.** Your completed scans by category with their text, and an optional popup when you
  lock on to something you have scanned.
- **Settings.** Which pickups the map shows, the lock-on popup, and a frame rate cap for the map.
- **Limits.** Game version 1.0.0 only; on any other version the companion says so. Tested on an
  AYN Thor with Eden Duo 1.4.0.

The map, icons and text are read from your own game files. The companion's own pictures are
original art ([ASSETS.md](packages/MetroidPrimeRemastered/ASSETS.md)).

Requires Eden Duo 1.1.0 or newer (runtime 17).

Contributed by [dhjohn0](https://github.com/dhjohn0). Code: GPL-3.0-or-later. [Build and test](packages/MetroidPrimeRemastered/README.md)

</details>

---

<a id="xenoblade-chronicles-3"></a>

## Xenoblade Chronicles 3

⭐ <a href="https://github.com/arlomonroe"><img src="https://img.shields.io/badge/arlomonroe-181717?style=flat-square&logo=github&logoColor=white" style="vertical-align: middle;" alt="arlomonroe"></a>

<details>
<summary>Screenshots and details</summary>

`010074F013262000` · game version 2.2.0 (main `82D187FE9EF9BE92`) · companion 1.0.1 · runtime 25

| Map | Party | Character |
|:---:|:---:|:---:|
| <img src="screenshots/xenoblade-chronicles-3/map.png" width="300" alt="Xenoblade Chronicles 3: area map"> | <img src="screenshots/xenoblade-chronicles-3/party.png" width="300" alt="Xenoblade Chronicles 3: party"> | <img src="screenshots/xenoblade-chronicles-3/character.png" width="300" alt="Xenoblade Chronicles 3: character"> |

| Quests | Items |
|:---:|:---:|
| <img src="screenshots/xenoblade-chronicles-3/quests.png" width="300" alt="Xenoblade Chronicles 3: quests"> | <img src="screenshots/xenoblade-chronicles-3/items.png" width="300" alt="Xenoblade Chronicles 3: items"> |

The area map, the party, quests and items on the second screen, drawn with the game's own menu art. Requires Eden Duo 1.4.0 or newer (runtime 25).

**This companion changes your game.** It installs a small helper in the running game that calls the game's own routines. Skip travel, placing and removing the user marker, equipping accessories and gems, changing class, setting arts and master skills, acquiring Soul Tree nodes, activating a quest and quick save all go through that helper, as if you had done them in the game's menus. Soul Tree nodes spend SP. These actions only run when you're free to move in the field. The game saves those changes as usual. Keep a backup of your save.

- **Map.** The area map of the floor you are on, with your arrow, the explored fog, and the region and floor name. Discovered landmarks, colonies, locations, secrets and rest spots, and the main story and tracked quest markers. Gimmick icons from the game's own area-map sheet: containers, ether channels, named graves, doors, elevators, ladders, climbable walls, grapple points, fabricators, supply drops and points of interest. Opened containers stay hidden. Filter chips for each group. Drag to pan and pinch to zoom.
- **Marker.** Place, move and remove your own marker on the floor.
- **Skip travel.** A list of the region's discovered landmarks and rest spots.
- **World map.** The game's world painting. Discovered regions can be tapped to open that region's map, and a region with more than one floor has a Regions list.
- **Party.** The six members with portrait, class, role, rank, level and HP, plus the meal effect and its time left, Nopon coins and ether cylinders.
- **Character.** Class, CP, talent art, class arts, master arts, skills, gems, accessories and stats. Open another class to change to it. Interlink shows its arts and skills, SP and Soul Tree progress, and a Soul Tree node can be acquired. Gems and accessories can be equipped or removed, and class arts and master skills can be set.
- **Quests.** Story, standard, hero and completed quests, with the summary, conditions, rewards and an Activate button for a quest that is not tracked. Colony cards list what a colony still needs and where it grows.
- **Items.** Key items, collectibles, accessories, gems, precious items and pouch items, with rarity, value, how many you own and, for collectibles, where they are found. The list can be sorted.
- **Gold and quick save.** Shown on every page. Quick save runs the game's own autosave.
- **Limits.** Game version 2.2.0 only; on any other version the companion says so. Soldier's husks are not shown. A gimmick is hidden by the fog and, for a container, once it is opened; the game's other show conditions are not applied. Tested on an AYN Thor.

The companion ships no game art: the maps, icons, portraits, fonts and text are read from your own game files.
Contributed by [arlomonroe](https://github.com/arlomonroe). Code: GPL-3.0-or-later. [Build and test](packages/XenobladeChronicles3/README.md)

</details>

---

<a id="final-fantasy-vi-pixel-remaster"></a>

## FINAL FANTASY VI (Pixel Remaster)

<details>
<summary>Details</summary>

`0100AA001415E000` · game update v458752 (build `E77331AA7883B588`) · companion 1.0.2 · runtime 25

| Party | Minimap | Battle |
|:---:|:---:|:---:|
| <img src="screenshots/final-fantasy-vi/status.png" width="300" alt="FINAL FANTASY VI: Party"> | <img src="screenshots/final-fantasy-vi/minimap.png" width="300" alt="FINAL FANTASY VI: Minimap"> | <img src="screenshots/final-fantasy-vi/battle.png" width="300" alt="FINAL FANTASY VI: Battle"> |

| Magitek list | Lists | World map |
|:---:|:---:|:---:|
| <img src="screenshots/final-fantasy-vi/battle-magic.png" width="300" alt="FINAL FANTASY VI: Battle, Magitek list"> | <img src="screenshots/final-fantasy-vi/lists.png" width="300" alt="FINAL FANTASY VI: Lists"> | <img src="screenshots/final-fantasy-vi/world-map.png" width="300" alt="FINAL FANTASY VI: World map"> |

| Themes |
|:---:|
| <img src="screenshots/final-fantasy-vi/themes.png" width="640" alt="FINAL FANTASY VI: Themes"> |

A status page for the second screen (with battle input: tap a command, spell, item or target and the game's own cursor walks there): play time, gil and the current place, the four party slots with name, level, row (Front or Back), HP and MP bars and status effects, and quick buttons for Menu (X), Map (Y), Encounters (R3) and, in battle, Auto-battle (Y). In a fight the screen switches by itself to a battle page with the enemies (HP, status), the party (HP, MP, status, ATB gauge, the character choosing a command highlighted) and the Auto button, and back afterwards. A Lists page shows items, key items, espers and each party member's magic as paged lists. A Minimap button opens a Map page that shows the game's own field minimap (read back from the GPU with the runtime's texture readback; it scrolls smoothly with the party and a red arrow shows the way the party faces; the game's minimap stays on the first screen too). On the world map the page shows the world-map picture with the same arrow, but only on Peanuts Native: that needs a block-compressed texture readback that Eden Duo does not offer, so on Eden Duo the world map shows "No map here". The tab you had open comes back after a battle. A Records and settings page holds the step, battle, defeated, escape, chest and save counters and a Theme choice (Charcoal, Classic blue or Parchment; Charcoal is the default and the choice is kept). One option, **Hide battle menu on top** (a switch on the battle page, off by default), hides the game's own battle menu windows on the first screen while the second screen shows them; the party HP/ATB window and the enemy names stay. **This companion changes your game:** while that option is on, a guest helper keeps those windows at a scale too small to see, and gives them back when the option is turned off, the companion closes or the game quits. Hold Minus and press ZR to move focus with the D-pad. Until a game is loaded it shows the game's own gallery illustration of Terra on the Magitek armor, read from your game files, with "Waiting for a game to be loaded" in a strip below it.

- **How it works.** The module reads the game's own `UserDataManager` and writes nothing to the game, except for the hide option above: its guest helper (a format-2 load plan, `native/helper/FF6-HELPER.md`) writes only the scale of eight battle menu windows, never gameplay values or the save. Update v458752 only; on other builds the module does not load, no helper is installed and the second screen says "Needs update v458752".
- **Names.** The page uses the bundled Fira Sans font (SIL OFL 1.1), so names and places are shown in Latin letters only.
- **Maximum HP and MP.** Computed without the percentage bonus of learned esper abilities, so a member with one can show a lower maximum than the game does.
- **Compatibility.** Tested on Peanuts Native on a Retroid Pocket Duo; not tested on Eden Duo.

The companion ships no game art or text: the waiting page's illustration and the map pictures come from your own game at run time. Its Fira Sans font is under the SIL OFL 1.1.
Contributed by [blocker-3](https://github.com/blocker-3). Code: GPL-3.0-or-later. [Build and test](packages/FinalFantasyVI/README.md)

</details>

---

<a id="hades-ii"></a>

## Hades II

<details>
<summary>Details</summary>

⭐ <a href="https://ko-fi.com/sickops"><img src="https://img.shields.io/badge/Sickops-F16061?style=flat-square&logo=ko-fi&logoColor=white" style="vertical-align: middle;" alt="Support Sickops on Ko-fi"></a>

`0100A00019DE0000` · Base (`5219053E5EB156BE`), Update v655360 (`A862861FA2EEEDEA`) · companion 1.0.0 · runtime 25

| Current Night | Active Boons | Altar of Ashes | Book of Shadows |
|:---:|:---:|:---:|:---:|
| <img src="screenshots/hades-ii/01-run.png" width="220" alt="Hades II: Current Night"> | <img src="screenshots/hades-ii/02-boons.png" width="220" alt="Hades II: Active Boons"> | <img src="screenshots/hades-ii/03-altar.png" width="220" alt="Hades II: Altar of Ashes"> | <img src="screenshots/hades-ii/04-grimoire.png" width="220" alt="Hades II: Book of Shadows"> |

A 26-page touchscreen Nocturnal Grimoire designed for 4:3 dual-screen handhelds (tested on AYANEO Pocket DS with Eden Duo and Peanuts Native, plus Windows desktop Eden). Reads Hades II's Lua 5.2 VM live state and decodes textures, icons, XNB font (`P22UndergroundSCHeavy.xnb`), and localized `.sjson` texts directly from the player's own RomFS.

- **Current Night & Boon Choice Helper.** Tracks Life, Death Defiances, Magick (including primed Magick), Gold Crowns, Nocturnal Arm & Aspect, Selene Hex & unlocked Talents, Biome room progress & last 6 chamber reward icons, active Chaos curse, available vs. collected room bonuses (greyed out once collected), and Exit Doors with `DUO!` synergy indicators. Automatically opens a live **Boon Choice Helper** when choosing boons to highlight Duo unlocks, Legendaries, Elemental Infusions, and slot replacements.
- **Boons, Duos, Oath & Fated List.** Full Boon inspector with next-Pom scaling, Elemental affinities & active/pending Infusion status, interactive Duo tracker with instant bonus details & prerequisites, active Vows & Total Fear, Forget-Me-Not Pinned Recipes (`StoreItemPins`) alerts, and Records per Arm.
- **Altar, Armory, Familiars & Crossroads.** Inspect Arcana ranks and next-tier costs, all 6 Arms & 24 Aspects, Animal Familiars, Keepsake chamber evolution, Garden plots & remaining combat timers, Cauldron Incantations, Wretched Broker, and Charon's Orders.
- **Codex, Bonds & Inventory.** 160-entry categorized Codex, Olympian & Chthonic Bond heart gauges, Fated List prophecies with completion checklists, and Resource Inventory. Follows the game's active language across 15 supported RomFS locales (`ui.*` localized in EN/FR/DE/ES/IT/PT).

The companion is **100% read-only** and ships **no game assets**: all artwork, icons, fonts, and localized `.sjson` game texts are read at runtime from the player's own RomFS.
Contributed by [Sickops](https://ko-fi.com/sickops). Code: GPL-3.0-or-later. [Full feature list and build guide](packages/HadesII/README.md) · [Tools and reader notes](tools/hades2/README.md)

</details>

---

<a id="fantasy-life-i-the-girl-who-steals-time"></a>

## FANTASY LIFE i: The Girl Who Steals Time

<details>
<summary>Details</summary>

`0100755017EE0000` · game 2.2.0 (build `6E4502B822CB1204`) · companion 1.0.0 · runtime 25

| Status | Map | Quests |
|:---:|:---:|:---:|
| <img src="screenshots/fantasy-life-i/status.png" width="300" alt="FANTASY LIFE i: Status"> | <img src="screenshots/fantasy-life-i/map.png" width="300" alt="FANTASY LIFE i: Map"> | <img src="screenshots/fantasy-life-i/quests.png" width="300" alt="FANTASY LIFE i: Quests"> |

| Lives | Waiting |
|:---:|:---:|
| <img src="screenshots/fantasy-life-i/lives.png" width="300" alt="FANTASY LIFE i: Lives"> | <img src="screenshots/fantasy-life-i/waiting.png" width="300" alt="FANTASY LIFE i: Waiting for a save"> |

A status companion for the second screen, with four tabs: Status (your card with HP, SP and EXP gauges and a card for each of up to three companions, with a round minimap of the area), Map (a large pan and zoom map), Quests (main quest and accepted requests) and Lives (all your Lives with rank and progress). The minimap uses the game's own minimap data for every area that has one, the HUD's tiled map for Ginormosia, and a radar where the game has none. Until a save is loaded it shows a waiting page with the game's own logo.

- **This companion changes your game.** Two switches on the Status page, **Hide my card up top** and **Hide party up top**, hide the game's own HUD cards on the first screen by setting those widgets' opacity to 0. The original opacity is put back when the switch is turned off, the companion closes or the game quits. Nothing else is written: no save data, stats or items.
- **Game version.** 2.2.0 only; on another version the companion does not load and the waiting page says "Needs game 2.2.0".
- **Tested on.** Tested by the author on Peanuts Native (Retroid Pocket Duo and AYN Thor) and on Eden Duo 1.4.1 on an AYN Thor. On Eden Duo the game itself may freeze in the opening ship scene, with or without the companion.
- **Assets.** The companion ships no game art, fonts or text; everything is read from your own game files at runtime.

Contributed by [blocker-3](https://github.com/blocker-3). Code: GPL-3.0-or-later. [Build and test](packages/FantasyLifeI/README.md)

</details>

---

<a id="kirby-and-the-forgotten-land"></a>

## Kirby and the Forgotten Land

<details>
<summary>Details</summary>

`01004D300C5AE000` · game version 1.1.0 (build `A6CE40DC3AEDB1BE`) · companion 1.0.0 · runtime 22

| Now | Town | Collection |
|:---:|:---:|:---:|
| <img src="screenshots/kirby-forgotten-land/now.png" width="300" alt="Kirby and the Forgotten Land: Now"> | <img src="screenshots/kirby-forgotten-land/town.png" width="300" alt="Kirby and the Forgotten Land: Town"> | <img src="screenshots/kirby-forgotten-land/collection.png" width="300" alt="Kirby and the Forgotten Land: Collection"> |

Four tabs drawn in the game's own style (its font, icons and mission stars): **Now** shows the stage being played with its Waddle Dees and missions, **Town** the rescued Waddle Dees, the town level and the places that are open, **Collection** the Star Coins, Rare Stones, Copy Abilities and their evolutions (tap one for its description and the shop's stars), figures and Treasure Roads, and **Stages** the reached worlds stage by stage. The page follows the game: Now in a stage, Town in Waddle Dee Town, Collection on the world map; swipe to change tabs.

- **Live in a stage.** Missions and cages tick off the moment they are done, before the game saves them at the end of the stage, and counted missions show how far they are (`2/5`). Loading screens inside a stage keep the page as it was.
- **No spoilers.** Missions not yet revealed show as `???`, worlds not reached yet are not listed, figures not owned are question marks.
- **How it works.** The module reads the live save tree from the current scene's script VM, the current map path, and the stage's mission manager; it writes nothing to the game.
- **Compatibility.** Game version 1.1.0 only (other builds are refused). Tested on Peanuts Native on an AYN Thor Max; Eden Duo was tested headless only.

The companion ships no game art or text: names, texts, pictures and the font come from your own game at run time.
Contributed by [AlterDigga](https://github.com/AlterDigga). Code: GPL-3.0-or-later. [Build and test](packages/KirbyAndTheForgottenLand/README.md)

</details>

---

<a id="dragon-ball-sparking-zero"></a>

## DRAGON BALL Sparking! ZERO

<details>
<summary>Details</summary>

`010035F022078000` · game update 2.0.76 (build `68EDAFD68C7BC1A1`) · companion 1.0.0 · runtime 17

| HUD | Battle | Objectives |
|:---:|:---:|:---:|
| <img src="screenshots/sparking-zero/hud.jpg" width="300" alt="DRAGON BALL Sparking! ZERO: HUD"> | <img src="screenshots/sparking-zero/battle.jpg" width="300" alt="DRAGON BALL Sparking! ZERO: Battle"> | <img src="screenshots/sparking-zero/objectives.jpg" width="300" alt="DRAGON BALL Sparking! ZERO: Zen-Oh's Orders"> |

| My fighters | Stats | Global |
|:---:|:---:|:---:|
| <img src="screenshots/sparking-zero/objectives-my-fighters.jpg" width="300" alt="DRAGON BALL Sparking! ZERO: My fighters"> | <img src="screenshots/sparking-zero/stats.jpg" width="300" alt="DRAGON BALL Sparking! ZERO: Battle stats"> | <img src="screenshots/sparking-zero/stats-global.jpg" width="300" alt="DRAGON BALL Sparking! ZERO: Battle Record"> |

| Episode objectives | Routes | Episode details |
|:---:|:---:|:---:|
| <img src="screenshots/sparking-zero/episode-objectives.jpg" width="300" alt="DRAGON BALL Sparking! ZERO: Episode objectives"> | <img src="screenshots/sparking-zero/episode-map-routes.jpg" width="300" alt="DRAGON BALL Sparking! ZERO: Routes"> | <img src="screenshots/sparking-zero/episode-details-battle.jpg" width="300" alt="DRAGON BALL Sparking! ZERO: Episode details"> |

A battle companion in the game's own look. **HUD**: both fighters' health, Ki, Skill Count, Sparking! state and switch and transform readiness; while this tab is open the game's own HUD on the first screen is hidden. **Battle**: your Blasts, Ultimate, Skills, transformations and team switches as touch buttons with their costs, what you still need and which moves you can use right now; hold one for its details. **Objectives**: Zen-Oh's Orders that can still move in this battle, closest first and counted live, for all orders or only your team's fighters; in an Episode Battle, its objective, alternate objective and failure conditions with time left, and the saga's routes, with each episode's details on the Episode map (touch and hold). **Stats**: this battle's numbers for your team or one fighter against the opponent, or your all-time Battle Record. Until the save has loaded every tab shows one "Waiting for game data" screen.

**This companion changes your game.** While the HUD tab is open in a battle, it hides the game's own HUD on the first screen by writing the visibility byte of each top-level HUD widget, and turns off the game's UI invalidation flag so that change is drawn. It puts both back when you leave the tab or the battle, or close the companion.

- **How it works.** The module reads the battle from memory and draws every picture itself from the companion's own drawing steps and your own game files (fonts and English text tables from `pakchunk0-Switch.pak`, UI textures and portraits from the IoStore containers). The pak key is found at run time in the game's code; none is stored. The move buttons press controller buttons, and the HUD tab hides the game's HUD as described above; nothing else is written, and your save is not changed. Update 2.0.76 only; on other builds the module does not load and the second screen says "Needs game update 2.0.76".
- **Compatibility.** Tested on Peanuts Native on an AYN Thor and on the Eden Duo desktop build.

The companion ships no game art, text or fonts.
Contributed by [bitesnake3](https://github.com/bitesnake3). Code: GPL-3.0-or-later. [Build and test](packages/SparkingZero/README.md)

</details>

---

<a id="final-fantasy-i-v-pixel-remaster"></a>

## FINAL FANTASY I-V (Pixel Remaster)

<details>
<summary>Details</summary>

Five companions, one package per game · companion 1.0.1 · runtime 25

| Game | Title ID | Game update | Build |
|---|---|---|---|
| FINAL FANTASY I | `01000EA014150000` | v262144 | `6B0BD4F481C41149` |
| FINAL FANTASY II | `01006B7014156000` | v196608 | `C3E3F12D5C46367D` |
| FINAL FANTASY III | `01002E2014158000` | v196608 | `A2FD98846A80B591` |
| FINAL FANTASY IV | `01004B301415A000` | v262144 | `820F132913929855` |
| FINAL FANTASY V | `0100AA201415C000` | v327680 | `398E519CEA82A9BD` |

| FINAL FANTASY I: Battle | FINAL FANTASY II: Party | FINAL FANTASY III: Party |
|:---:|:---:|:---:|
| <img src="screenshots/final-fantasy-i-v/ff1-battle.png" width="300" alt="FINAL FANTASY I: Battle"> | <img src="screenshots/final-fantasy-i-v/ff2-party.png" width="300" alt="FINAL FANTASY II: Party"> | <img src="screenshots/final-fantasy-i-v/ff3-party.png" width="300" alt="FINAL FANTASY III: Party"> |

| FINAL FANTASY IV: Party | FINAL FANTASY IV: Battle | FINAL FANTASY V: Battle |
|:---:|:---:|:---:|
| <img src="screenshots/final-fantasy-i-v/ff4-party.png" width="300" alt="FINAL FANTASY IV: Party"> | <img src="screenshots/final-fantasy-i-v/ff4-battle.png" width="300" alt="FINAL FANTASY IV: Battle"> | <img src="screenshots/final-fantasy-i-v/ff5-battle.png" width="300" alt="FINAL FANTASY V: Battle"> |

One dashboard shared by the five games. The Field page puts the map and party side by side. During battle the dashboard shows monster sprites, targets and enemy HP. Party shows character sprites, HP history and status. Map expands the map, Items lists inventory, Enemies records encounters, History shows recent fights and Options controls the display.

- **How it works.** Each module reads the game from memory and writes nothing to it; your save is not changed. Character and monster sprites and the world map are decoded at run time from your own game files; the module only holds where their bytes lie and checksums. The minimap is read back from the running game. Some enemies or jobs may lack a matching image. Each package works with the one game update listed above; on other builds the module does not load.
- **Compatibility.** All five were tested by the author on Peanuts Native 0.2.1 on an AYN Thor: each game launched and showed its party, and a live battle showed the right enemy sprite in every game.

The companion ships no game art or text. The interface icons were drawn by hand by the author for this companion; the page uses the host's built-in font.
Contributed by [SeverusQT](https://github.com/SeverusQT). Code: GPL-3.0-or-later. Build and test: [I](packages/FinalFantasyI/README.md) · [II](packages/FinalFantasyII/README.md) · [III](packages/FinalFantasyIII/README.md) · [IV](packages/FinalFantasyIV/README.md) · [V](packages/FinalFantasyV/README.md) · [tools](tools/ffpr/README.md)

</details>

---

<a id="sonic-racing-crossworlds"></a>

## Sonic Racing CrossWorlds

<details>
<summary>Details</summary>

`01006E001823C000` · game update 2.00 (build `D2B8094093CE27AE`) · companion 1.0.0 · runtime 23

| Race | Finish | Menu |
|:---:|:---:|:---:|
| <img src="screenshots/sonic-racing-crossworlds/race.jpg" width="300" alt="Sonic Racing CrossWorlds: Race"> | <img src="screenshots/sonic-racing-crossworlds/finish.jpg" width="300" alt="Sonic Racing CrossWorlds: Finish"> | <img src="screenshots/sonic-racing-crossworlds/menu.jpg" width="300" alt="Sonic Racing CrossWorlds: Menu"> |

A race page for the second screen: every racer in order with portrait, full name, lap and rings, your own row marked; the course map with the racers on it, traced from where they drive, one picture per world; your position, lap and race time (GOAL and your finishing time once you are in); and the item box (tap to use an item, the same as L). The menus show the game's key art and logo. The page follows the game: the race page opens when a race starts.

**This companion changes your game.** While the second screen is shown, it hides the game's own course map on the first screen by writing the draw type of the HUD's course-map pictures. Without a second screen (a one-screen device, the pane closed, the display unplugged) it puts the map back, and the value is never saved, so the next start of the game shows the map again.

- **How it works.** The module reads the race through the engine's own reflection (the object array and name pool at fixed places in `main` for update 2.00, every field looked up by name). Portraits, the key art and the logo are decoded at run time from your own paks; the pak key is read from the running game and none is stored. The item box presses L; besides the course map nothing else is written, and your save is not changed. Update 2.00 only; on other builds the module does not load.
- **Compatibility.** Tested by the author on Peanuts Native on an AYN Thor, in races and menus and with the second screen closed.

The companion ships no game art, text or fonts: text uses the console's shared font (`sysfont:`), drawn with [stb_truetype](https://github.com/nothings/stb) (public domain or MIT). Paks are read with [tiny-AES](https://github.com/kokke/tiny-AES-c) (the Unlicense), [ooz](https://github.com/powzix/ooz) (GPL-3.0-or-later) and [bcdec](https://github.com/iOrange/bcdec) (MIT or the Unlicense).
Contributed by [aaron4567891-prog](https://github.com/aaron4567891-prog). Code: GPL-3.0-or-later. [Build](packages/SonicRacingCrossWorlds/README.md)

</details>

---

<a id="dragon-quest-builders"></a>

## Dragon Quest Builders

<details>
<summary>Details</summary>

`010008900705C000` · game version 1.0.0, 1.0.1 (build `93A84D948C179001`) · companion 1.1.0 · runtime 22

| You | Items | Map | Island |
|:---:|:---:|:---:|:---:|
| <img src="screenshots/dragon-quest-builders/you.png" width="220" alt="Dragon Quest Builders: You"> | <img src="screenshots/dragon-quest-builders/items.png" width="220" alt="Dragon Quest Builders: Items"> | <img src="screenshots/dragon-quest-builders/map.png" width="220" alt="Dragon Quest Builders: Map"> | <img src="screenshots/dragon-quest-builders/island.png" width="220" alt="Dragon Quest Builders: Island"> |

<sub>Pages drawn by Eden Duo's own renderer with invented data.</sub>

Four tabs for the first Dragon Quest Builders: **You** shows your builder's name, HP, hunger, attack, defence and everything being worn (five weapons or tools, armour, shield, two accessories), **Items** the 15 items and 16 pieces of gear you carry and the colossal coffer (192 items, 64 pieces of gear), **Map** the island you are on with your place on it, and **Island** how full your pockets and the coffer are and where you are standing.

- **Find things.** Search by name on an on-screen keyboard, show one type at a time, sort by order, name or amount, and look at what is on you or in the coffer on its own. Stacks of one thing are added up.
- **A map of your island.** Drawn from the world as it is now, so what you build shows up on it. Pinch to zoom, drag to move, and the round button brings you back to yourself. Other islands appear once you reach them.
- **How it works.** The module reads the player's data through one fixed pointer in the game's program. Item names are copied once from the game's own text table in memory, a few seconds at most after a save loads; until then, and for a few items the table has no name for, it shows `Item 123`. It writes nothing to the game or your save.
- **Compatibility.** Game 1.0.0 and 1.0.1 only (they are the same program). Tested by the author on Eden Duo 1.4.2 on an AYN Thor Max, early in the game: the coffer, the shield, the accessories and tools 2 to 5 follow the same layout but have not been compared with the game's screens yet, and the map has only been tried in chapter 1. English only so far.

The companion ships no game art or text: item names come from your own running game, and every picture is its own. Font: Exo 2 (SIL OFL 1.1).
Contributed by [mrsnicoleahall](https://github.com/mrsnicoleahall). Code: GPL-3.0-or-later. [Build and test](packages/DragonQuestBuilders/README.md)

</details>

---

<a id="dragon-quest-builders-2"></a>

## Dragon Quest Builders 2

<details>
<summary>Details</summary>

`010042000A986000` · game version 1.7.3 (build `4F3D7E03666AF9B8`) · companion 1.0.1 · runtime 22

| You | Items | Map | Island |
|:---:|:---:|:---:|:---:|
| <img src="screenshots/dragon-quest-builders-2/you.png" width="220" alt="Dragon Quest Builders 2: You"> | <img src="screenshots/dragon-quest-builders-2/items.png" width="220" alt="Dragon Quest Builders 2: Items"> | <img src="screenshots/dragon-quest-builders-2/map.png" width="220" alt="Dragon Quest Builders 2: Map"> | <img src="screenshots/dragon-quest-builders-2/island.png" width="220" alt="Dragon Quest Builders 2: Island"> |

<sub>Pages drawn by Eden Duo's own renderer with invented data.</sub>

Four tabs for Dragon Quest Builders 2: **You** shows your builder's name, level, HP, hunger, attack, defence and worn gear, **Items** the 15 slots you carry and the 420 in the bag, **Map** the island as far as you have explored it with your place on it, and **Island** the gratitude points, how far through the day it is, bag space and your position.

- **Find things.** Search by name on an on-screen keyboard, show one type at a time, sort by bag order, name or amount, and look at what is on you or in the bag on its own. Stacks of one thing are added up.
- **The map fills in as you explore.** Pinch to zoom, drag to move, and the round button brings you back to yourself. Places the game keeps no map for say so.
- **How it works.** The module finds the player's data in the game's memory and accepts it only when every value behind it is in range. The map picture is drawn by the module from the squares the game marks as explored. Item names are copied once from the game's own text table in memory, a few seconds after a save loads; until then it shows `Item 123`. It writes nothing to the game or your save.
- **Compatibility.** Game 1.7.3 only (build `4F3D7E03666AF9B8`). Tested by the author on Eden Duo 1.4.1 on an AYN Thor Max, early in the story: a full bag, travelling between islands and a long session have not been tried yet. English only so far.

The companion ships no game art or text: item names come from your own running game, and every picture is its own. Font: Exo 2 (SIL OFL 1.1).
Contributed by [mrsnicoleahall](https://github.com/mrsnicoleahall). Code: GPL-3.0-or-later. [Build and test](packages/DragonQuestBuilders2/README.md)

</details>

---

<a id="disney-dreamlight-valley"></a>

## Disney Dreamlight Valley

<details>
<summary>Details</summary>

`0100D39012C1A000` · game version 1.25.3 (update v4259840, build `9A239D3DB569756D`) · companion 1.1.0 · runtime 22

The valley map on the bottom screen, with your place on it as you walk around, an arrow showing which way you are going, and the name of the area you are in. Under the map, the quest you are tracking; a second page lists every quest in progress; the villagers out in the valley are on the map by name.

- **Move around the map.** Pinch to zoom, drag to move, and **Whole map** shows the whole valley again. Inside a house the marker steps aside until you are back out in the valley.
- **Your quests.** The quest card shows the tracked quest's name and its objectives as the game's own tracker shows them, counts and ticks included. **Quests** lists every quest in progress, the tracked one first, with what to do next.
- **Villagers.** Each villager out in the valley is a dot with their name, and the one your tracked quest sends you to has a pulsing gold ring. **Villagers** turns them off and on.
- **How it works.** The module reads where your villager stands, your quests and the villagers from the game's memory. The map is the game's own map-menu art, read from your installed game when the companion starts (the map bundle in its romfs, decoded with the host's ASTC decoder); area names, quest names, quest steps and villager names come from the game's own English text and item lists, read on a background thread. It writes nothing to the game or your save.
- **Compatibility.** Game 1.25.3 only (build `9A239D3DB569756D`). Tested by the author on an AYN Thor Max. English names and quest steps only.

The companion ships no game art or text: the map pictures and every name and quest step are read from your own copy of the game, and the marker, pills, ring and villagers' pins are its own. For that reason there are no screenshots here. Font: Exo 2 (SIL OFL 1.1).
Contributed by [mrsnicoleahall](https://github.com/mrsnicoleahall). Code: GPL-3.0-or-later. [Build and test](packages/DisneyDreamlightValley/README.md)

</details>

---

<a id="sea-of-stars"></a>

## Sea of Stars

<details>
<summary>Details</summary>

`01008C0016544000` · game version 3.0.60151a, update v983040 (build `A98AED47B317106C`) · companion 1.0.0 · runtime 25

No screenshots yet.

One page with seven tabs for Sea of Stars: **Chart** shows the area you are in, or either world or the Sea of Nightmare, with save points, exits and three waypoint slots and a compass to the one you pick, **Gear** each member's weapon, armour and trinkets with the stat change before you equip, **Skills** moves and MP costs with how many casts the MP allows, **Bag** and **Relics** what you carry and wear, **Lineup** the party order, and **Bestiary** the species met. In battle it shows enemy HP, turn countdowns, locks, shields and affinities, a Threats list by next turn or lowest HP, and a recap of the last five fights. A sidebar keeps the party's HP and MP.

**This companion changes your game.** A small helper is put into the game's code when the game loads (a hook in the camera update that runs once a frame). After a tap it calls the game's own functions to equip a weapon, armour or trinket, swap two lineup members, use a snack or put a relic on or off, only while you are free to move in the field or on the world map. A used snack is gone, and gear, lineup and relics change as if you had used the game's menus; the game writes that into your save the next time it saves. The companion never writes your save file itself. The hook stays installed until the game closes. Keep a backup of your save.

- **Your pictures, from your game.** The charts, portraits, icons, enemy portraits and the game's bitmap font are not in the package. You make them once from your own dump of the game with the tools in `tools/sea-of-stars/` and copy them into the title's user folder (`dualscreen/user/01008C0016544000/`); the steps are in the [package README](packages/SeaOfStars/README.md#make-your-user-folder). Without them the companion runs with empty charts and pictures and the built-in lettering.
- **Compatibility.** Game update 3.0.60151a (v983040) only; on any other build the module does not load. Android only.

The companion ships no game art, text or fonts: those come from your own game files, and the HUD icons are drawn in code by the author.
Contributed by [SeverusQT](https://github.com/SeverusQT). Code: GPL-3.0-or-later. [Build and test](packages/SeaOfStars/README.md)

</details>

---

<a id="the-witcher-3-wild-hunt"></a>

## The Witcher 3: Wild Hunt

<details>
<summary>Details</summary>

`0100E67012924000` · game version 4.04b (update v262144, build `B151A224A429F9A7`) · companion 1.0.0 · runtime 25

The world map of the hub Geralt is in on the bottom screen, with the game's own map pins, an arrow where he stands pointing the way he faces, and the hub's name.

- **Move around the map.** Pinch to zoom, drag to move; closer in, the map's finer tiles load. **Whole map** shows the whole hub and **Find Geralt** goes back to the view around him.
- **How it works.** The module reads which hub is loaded and where Geralt stands from the game's memory. The map is the game's own world map, read from your installed game's texture caches as it comes into view (decoded with the host's ASTC decoder), and the pins and their pictures come from the game's own pin lists and world map icons. It writes nothing to the game or your save.
- **Compatibility.** Game 4.04b only (build `B151A224A429F9A7`). Tested by the author on an AYN Thor Max, with both expansions. English hub names only.

The companion ships no game art: the map, the pins and Geralt's arrow are read from your own copy of the game, and the name pill is its own. For that reason there are no screenshots here. Font: Exo 2 (SIL OFL 1.1). Kraken data in the game's files is read with [ooz](https://github.com/powzix/ooz) (GPL-3.0-or-later).
Contributed by [mrsnicoleahall](https://github.com/mrsnicoleahall). Code: GPL-3.0-or-later. [Build and test](packages/TheWitcher3/README.md)

</details>

---

<a id="dragon-quest-xi-s-echoes-of-an-elusive-age-definitive-edition"></a>

## DRAGON QUEST XI S: Echoes of an Elusive Age - Definitive Edition

<details>
<summary>Details</summary>

`01006C300E9F0000` · game version 1.0.3 (update v196608, build `1719AABFA5EAE42B`) · companion 1.1.0 · runtime 22

The map, your party, items, recipes, quests, bestiary and the battle on the second screen, drawn with the game's own windows, icons and font.

**This companion changes your game.** Using items, changing gear and opening the game's skill screen by touch are off until you switch them on. They run the game's own code, so what you do with them is written to your save the next time the game saves. Even with them off, the companion adds a small helper to the running game when it starts. Keep a backup of your save.

- **Map.** The area you are in, on the game's own parchment, with your arrow. The story goal, quests, shops and camps are marked; Filter adds chests, sparkly spots, gathering spots, pots and bookshelves, off at first. What you already have turns grey, or is hidden.
- **Black background.** A switch in Filter makes every page true black, for OLED screens; off at first.
- **Places.** The map of any place you have been to, floor by floor, and the world map with your Zoom points.
- **Party, Items, Recipes.** HP, MP, attributes and gear; the whole bag with the game's descriptions; the recipes you know with the materials you have or miss, and the next mini medal reward.
- **Quests and Bestiary.** Quests under way, available and finished, each shown on the map with a tap; the monsters you have beaten, with their weak points, drops and where they live.
- **Battle.** Opens by itself: turn order, monsters, and the party's HP, MP and statuses, then the rewards. Monsters' HP, their details and the pep gauge are options, off at first.
- **By touch, off at first.** Use an item, change gear with the difference shown first, and open the game's skill screen. The game's own code does it, by its own rules. Needs frame generation off when the game starts.
- **No spoilers.** Places not visited, recipes not learned, quests not open yet and monsters not beaten stay hidden.
- **Compatibility.** Game 1.0.3 only (build `1719AABFA5EAE42B`), in English. Tested on an AYN Thor in the first part of act 1; the rest was checked against the game's files on a computer. The 2D mode is not covered.

The companion ships no game art or text: pictures, font and texts are read from your own copy of the game. For that reason there are no screenshots here.
Contributed by [mrsnicoleahall](https://github.com/mrsnicoleahall) (1.0.0) and [GeigeeTech](https://github.com/GeigeeTech) (1.1.0). Code: GPL-3.0-or-later. [Build and test](packages/DragonQuestXIS/README.md)

</details>

---

<a id="donkey-kong-country-tropical-freeze"></a>

## Donkey Kong Country: Tropical Freeze

<details>
<summary>Details</summary>

`0100C1F0051B6000` · Base `v0` (`0E7A480A50A0D3DD`) and Update `v131072` (`F48BD40D89B529C1`) · companion 1.0.0 · runtime 18 · Android `arm64-v8a`

| Level | Live Tracker | World |
|:---:|:---:|:---:|
| <img src="screenshots/donkey-kong-country-tropical-freeze/level.png" width="300" alt="Donkey Kong Country: Tropical Freeze: Level"> | <img src="screenshots/donkey-kong-country-tropical-freeze/tracker.png" width="300" alt="Donkey Kong Country: Tropical Freeze: Live Tracker"> | <img src="screenshots/donkey-kong-country-tropical-freeze/world.png" width="300" alt="Donkey Kong Country: Tropical Freeze: World"> |

Companion rendered in the game's own style using textures and fonts decoded at runtime from the player's own `UI/UIPak.pak` RomFS.

- **Level & Live Progress Tracker.** Large Normal and Hard Mode (Blue) K-O-N-G letter tiles, Puzzle Pieces, compact Secret Exits & Bonus Rooms cards, optional Time Attack medal targets, and an interactive `FIT` / `FOLLOW` (2.5x zoom) timeline with a live DK barrel cursor, collectible pins, optional position percentages, and selectable `DIRECT` / `DOGLEG` connector lines.
- **World Tab.** Campaign summary strip (Completion %, K-O-N-G, Puzzle Pieces out of 343, optional Time Attack) plus vertical tabs for W1 Lost Mangroves through W7 Secret Seclusion and a scrollable stage list.
- **Settings & Cheats.** Configurable visibility for locked levels, Time Attack targets, tracker percentages, and connector lines. Includes an opt-in Cheats tab (all toggles default Off: Infinite Hearts, Red Balloons, Banana Coins, Underwater Air, Vehicle Shield, Banana Juice). Note: All cheats are off by default; enabling cheats writes into the running game, and modified Banana Coin or Red Balloon counts can persist into your save file, so please keep a backup of your save before enabling them.
- **Compatibility.** Supports Base `v0` and Update `v131072`. Read-only by default; tested on Eden Duo and Peanuts Native (Android `arm64-v8a`); ships Android `arm64-v8a` only.

The companion ships no game art or text: icons, parchment, title logo, and fonts come from your own game at runtime.
Contributed by [Sauce4117](https://github.com/Sauce4117). Code: GPL-3.0-or-later. [Build and test](packages/DonkeyKongCountryTropicalFreeze/README.md)

</details>

---

<a id="persona-4-golden"></a>

## Persona 4 Golden

<details>
<summary>Details</summary>

`010062B01525C000` · game version 1.0.2 (build `66B2B6D53549A636`) · companion 1.0.0 · runtime 18 · Android `arm64-v8a`

| Main | Battle | Map |
|:---:|:---:|:---:|
| <img src="screenshots/persona-4-golden/home.png" width="300" alt="Persona 4 Golden: Main"> | <img src="screenshots/persona-4-golden/battle.png" width="300" alt="Persona 4 Golden: Battle"> | <img src="screenshots/persona-4-golden/map.png" width="300" alt="Persona 4 Golden: Map"> |

The camp menu's pages, the dungeon map and the battle readout on the bottom screen.

**This companion changes your game.** Using healing items, changing equipment and changing Persona from the touch screen act on the running game, and the result is written to your save the next time you save. Keep a backup of your save.

- **Main, Personas, Skills, Items, Equipment, Status, Social Links, Quests, Calendar.** With the game's own descriptions, portraits and icons.
- **Map.** The dungeon floor as the game's own map has it, with closed doors, stairs, chests and the Shadows the minimap shows.
- **Battle.** Opens by itself; enemies with level, HP and the affinities Analyze knows. What the game hides stays hidden.
- **Use healing items, change equipment and change Persona from the touch screen.** Only while you walk freely, with nothing else open.
- **4:3 and 31:27.** Two layouts, picked by the shape of the screen (runtime 25; older runtimes show 4:3).
- **Compatibility.** Game 1.0.2 only. English, and the Russian translation that replaces it. Tested by the author on a Retroid Pocket Duo with Peanuts Native, in English and Russian; see the package README for what was not checked on a device.

The companion ships no game art or text: everything is read from your own copy of the game.
Contributed by [revvv991](https://github.com/revvv991). Code: GPL-3.0-or-later. [Build and test](packages/Persona4Golden/README.md)

</details>

---

<a id="final-fantasy-x-x-2-hd-remaster"></a>

## FINAL FANTASY X/X-2 HD Remaster

<details>
<summary>Details</summary>

`0100BC300CB48000` · English collection 1.0.0 (`1CE9F39DDB8A1A93`) · Spira 1.2.1 · runtime 25 · Android `arm64-v8a`

| Launch | X Growth | X-2 Battle |
|:---:|:---:|:---:|
| <img src="screenshots/final-fantasy-x/launch.png" width="220" alt="Spira launch menu"> | <img src="screenshots/final-fantasy-x/x-growth.png" width="220" alt="Sphere Levels, AP and field stats in X"> | <img src="screenshots/final-fantasy-x/x2-formation.png" width="220" alt="HP changes beside the X-2 party in battle"> |

**Spira** opens the matching Home when the collection loads X or X-2. At the launcher you can browse either guide.

- **Home and Party** show HP, MP and recent battle changes. Tap an ally for status and gear. In X, check AP, Sphere Levels and Overdrive modes. X-2 keeps the field layout in battle.
- **Map** shows visited regions, routes between known stops and supported local rooms. Zoom in or tap a marker.
- **Journal** tracks 250 goals across both games. Pin one per game to Home. Check Monster Arena captures in X or the Creature Creator roster, trap pods and Fiend Arena in X-2.
- **Loadout** compares equipment and shows inventory, the current battle and five recent reports.
- **Dialogue** lets you review and bookmark recent English subtitles for the session.

Spira only reads the game. Checks, pins and visited rooms stay on the device. Portraits, menu textures, lettering and room floors come from your own game.

- **Compatibility.** English collection 1.0.0 only. Tested on an AYN Thor in early play in both games on Eden Duo 1.4.2 and an isolated Peanuts Native build. The first search for the running game can take about 12 seconds.

Contributed by [Borealising](https://github.com/Borealising). GPLv3. [Build, previews and test coverage](packages/Spira/README.md)

</details>

---

<a id="octopath-traveler"></a>

## OCTOPATH TRAVELER

<details>
<summary>Details</summary>

`010057D006492000` · Update 1.0.5 `v327680` (`67DACC049CEEE858`) · companion 1.0.0 · runtime 25 · English

Four pages in the game's own style, and a battle screen that opens by itself.

**This companion changes your game.** Battle commands by touch are on from the start. Using items and changing gear by touch are off until you switch them on. All of them run the game's own code, so what they do is written to your save the next time the game saves. The companion also adds a small helper to the running game when it starts. Keep a backup of your save.

- **Journey.** Where you are, your party, and what this area has: the current objective, danger level, chests, shops with their prices, and what your travelers can do with each person.
- **Treasure finder.** An arrow and a distance to every unopened chest here, and a radar. Off until you turn it on.
- **Party.** Gear and attributes, the skills of both jobs and the bag, with the game's own descriptions.
- **Tales.** Each traveler's chapters and your side stories, as far as you have come.
- **Map.** The world map with where you are, where the story leads and what each visited place has.
- **Battle.** HP, shields, known weaknesses and turn order, with the commands by touch.
- **Items and gear by touch.** Heal with an item or change gear from the companion. Both are off by default.
- **Spoilers.** Unopened chests, what people hold, enemy HP, undiscovered weaknesses and where to meet travelers stay hidden until you ask for them.
- **Compatibility.** Update 1.0.5 only. Tested by the author on an AYN Thor with Peanuts Native, early in the first chapter with up to two travelers; see the [package README](packages/OctopathTraveler/README.md) for what has not been checked yet.

The companion ships no game art or text: pictures, fonts and names come from your own game at runtime.
Contributed by [GeigeeTech](https://github.com/GeigeeTech). Code: GPL-3.0-or-later. [Build and test](packages/OctopathTraveler/README.md)

</details>

---

<a id="hades"></a>

## Hades

<details>
<summary>Details</summary>

`0100535012974000` · Base (`C7C02B758C0E1840`), Update v589824 / 1.0.38233 (`D41357A3DA356B09`) · companion 1.0.1 · runtime 25

| Escape | Boon Choice | Active Boons | House of Hades |
|:---:|:---:|:---:|:---:|
| <img src="screenshots/hades/01-run.png" width="220" alt="Hades: Escape"> | <img src="screenshots/hades/02-choice.png" width="220" alt="Hades: Boon Choice"> | <img src="screenshots/hades/03-boons.png" width="220" alt="Hades: Active Boons"> | <img src="screenshots/hades/04-house.png" width="220" alt="Hades: House of Hades"> |

A second screen for the House of Hades and every escape. It reads Hades' Lua 5.2 game state live and decodes the game's own GUI art and texts from your RomFS.

- **Follows the game.** A start page before a save is loaded (a rotating Codex character and your records), the House between escapes, the Escape page in a run, and the boon choice page that opens on a god's offer.
- **Escape.** Biome and chamber, Health, Death Defiances, Obols, Heat, weapon and aspect, keepsake, companion, Exit Doors with the reward behind each, and your boons.
- **Boon choice helper.** Each offer is tagged `DUO!`, `LEGENDARY!`, `Unlocks: <Duo>`, Upgrade, Exchange or New, with the god's Duos and Legendaries listed underneath.
- **Boons, Duos & Legendaries, House.** Every boon with rarity and level; every Duo and Legendary in reach with what is missing; the House room and the realm's resources.
- **Tap for details.** Boons and offers show their description with the game's own numbers, Duos their prerequisites, the weapon, keepsake and companion their effect, doors and resources their Codex text, Heat the Pact of Punishment.
- **Your language.** Follows the game's language setting; labels in English, French, German, Spanish, Italian and Brazilian Portuguese.

The companion only reads the game; your save is not changed.

- **Compatibility.** Update v589824 and the base game. Tested by the author on an AYN Thor with Peanuts Native, with the update and with the base game alone.

The companion ships no game art: textures, portraits and texts are read from your own copy of the game.
Contributed by [nathacks](https://github.com/nathacks). Code: GPL-3.0-or-later. [Pages, tap details and limits](packages/Hades/README.md) · [Build, tests and reader notes](tools/hades/README.md)

</details>

---

<a id="rhythm-heaven-groove"></a>

## Rhythm Heaven Groove

<details>
<summary>Screenshots and details</summary>

`0100D9F01D474000` · base game, no update (`03FF4A3BEC96BDE3`) · companion 1.0.0 · runtime 17 · English

| Timing | Off the beat | Stage select |
|:---:|:---:|:---:|
| <img src="screenshots/rhythm-heaven-groove/timing.png" width="260"> | <img src="screenshots/rhythm-heaven-groove/off-beat.png" width="260"> | <img src="screenshots/rhythm-heaven-groove/stage-select.png" width="260"> |

| In a stage | Settings |
|:---:|:---:|
| <img src="screenshots/rhythm-heaven-groove/in-stage.png" width="260"> | <img src="screenshots/rhythm-heaven-groove/settings.png" width="260"> |

See how early or late each press was, next to the beat.

- **Timing.** A star bursts where the press landed: left is early, right is late. Presses on the beat burst in rainbow colours.
- **Milliseconds** for stages and remixes, and a short history of the last presses.
- **Music note goal** (optional). The score against the goal the stage asks for, and whether the note is still possible.
- **Stage select** (optional). The saved score, the score to aim for and how many plays at that score it takes.
- **Settings.** Each element can be switched on or off, with a short explanation of the note, score and target. Milliseconds, history and guide are on by default; the rest are off.

The companion patches the running game's code to record each press; see the [package README](packages/RhythmHeavenGroove/README.md). It writes nothing to your save, and ships no game art or text.

- **Compatibility.** The base game without updates. Tested by the author on an AYN Thor with Eden Duo 1.4.2 and Peanuts Native; not every stage and remix has been played.

Contributed by [yizerah](https://github.com/yizerah). Code: GPL-3.0-or-later. [Build and test](tools/rhythm-heaven-groove/README.md)

</details>

---

<a id="unicorn-overlord"></a>

## Unicorn Overlord

<details>
<summary>Screenshots and details</summary>

`010069401ADB8000` · Western v1.05 (`C841FFE2717FF03A`) · companion 1.0.0 · runtime 18

| Overworld Map | Live Stage Battle | Squads & Portraits | Tap-to-Pin Quests |
|:---:|:---:|:---:|:---:|
| <img src="screenshots/unicorn-overlord/01-map.png" width="220" alt="Unicorn Overlord: Overworld Map"> | <img src="screenshots/unicorn-overlord/02-battle.png" width="220" alt="Unicorn Overlord: Live Stage Battle"> | <img src="screenshots/unicorn-overlord/03-squads.png" width="220" alt="Unicorn Overlord: Squads"> | <img src="screenshots/unicorn-overlord/04-quests.png" width="220" alt="Unicorn Overlord: Quests"> |

A second screen for Fevrith exploration, Stage Battles, squad building, Rapport tracking, and live quest management. Decodes the game's hand-painted world map (`GUI/Minimap_BG.ftx`), all 62 playable hero portraits (`CharaImg/CharaImg*.ftx`), and character, class, region, and quest titles (`MsgSheet/*.fms`) live at runtime from your own RomFS CPK archives.

**This companion changes your game.** Tapping an active quest row (or **Unpin**) on the Quests tab updates the pinned active quest ID in the running game, which is written to your save the next time the game saves. The **Hide Top-Screen Minimap** setting is off by default; when enabled, it toggles the draw-hide flag on the game's minimap widgets while viewing the bottom-screen map and restores them on leaving (never written to your save). Use these at your own risk and keep a backup of your save. Only Western v1.05 (`C841FFE2717FF03A`) is supported; other builds are refused safely.

- **Interactive Overworld & Battle Map.** Touch pan/pinch-zoom over Vanillaware's Fevrith map with 6 live Overworld layers (**All**, **Deliver**, **Towns**, **Quests**, **Tasks**, **Rapport**) plotting discovered towns needing deliveries, restored towns, forts, pinned & active quests, cemeteries/stone slabs/shrines/quarries/bridges/field tasks, treasure spots & collectibles, and ready Rapport conversations. During Stage Battles, automatically zooms tightly onto the battlefield showing Ally & Enemy Command Posts, garrisons, watchtowers, bridges, barricades, stage collectibles, and live moving squads with HP bars.
- **Live Stage Battle HUD.** Auto-switches on entering a Stage Battle (toggleable in Settings) with live Valor/Gauge bars, Stage Clock countdown synced to the game's time limit dial, split-screen tactical minimap, and deployed squad HP & Stamina cards with leader portraits.
- **Squads & Synergy Advisor.** Inspect all 10 unit formations (3×2 Front/Back grid with runtime-decoded portraits, AP/PP, roles, and intra-squad Rapport links), live composition advice (frontline tank, healer, anti-armor, anti-flier, leader mobility), and a Class Counter Matrix toggle.
- **Allies, Rapport & Spoiler Shield.** Filter recruited, benched, promotable, and unrecruited heroes; track Ready Now and near-level-up Rapport conversations against the game's in-memory Rapport table. Spoiler Shield (ON by default) hides unrecruited hero names, portraits, and hints.
- **Tap-to-Pin Active Quests & Optional Minimap Hide.** Tap any active quest row on the Quests tab to switch your active quest live in-game (updating the top-screen `ZR` objective HUD and Map Gold Star pin), or enable **Hide Top-Screen Minimap** in Settings (`Off` / `Map Tab` / `Map + Battle`) to cleanly hide the top-right minimap box while viewing the bottom-screen map.

The companion ships no game assets: the map texture, hero portraits, character/class/region/quest names, class definitions, Rapport tables, and stage limits are all decoded at runtime from your own copy of the game.

- **Compatibility.** Western v1.05 (`010069401ADB8000`, `C841FFE2717FF03A`). Tested by the author on an AYN Thor with Peanuts Native 0.2.3 and on desktop `eden-cli`.

Contributed by [AwsomeFox](https://github.com/AwsomeFox). Code: GPL-3.0-or-later. [Pages, writes and safety](packages/UnicornOverlord/README.md) · [Build and test](tools/unicorn-overlord/README.md)

</details>

---

<a id="dragon-ball-z-kakarot"></a>

## DRAGON BALL Z: KAKAROT

<details>
<summary>Details</summary>

`010051C0134F8000` · game update 1.70 (build `E99DFFA39354B606`) · companion 1.0.0 · runtime 17

| Map | Battle | Town map |
|:---:|:---:|:---:|
| <img src="screenshots/kakarot/map.jpg" width="300" alt="DRAGON BALL Z: KAKAROT: Map"> | <img src="screenshots/kakarot/battle.jpg" width="300" alt="DRAGON BALL Z: KAKAROT: Battle"> | <img src="screenshots/kakarot/town-map.jpg" width="300" alt="DRAGON BALL Z: KAKAROT: Town map"> |

| Items | Characters | Skill Tree |
|:---:|:---:|:---:|
| <img src="screenshots/kakarot/items.jpg" width="300" alt="DRAGON BALL Z: KAKAROT: Items"> | <img src="screenshots/kakarot/attacks.jpg" width="300" alt="DRAGON BALL Z: KAKAROT: Characters"> | <img src="screenshots/kakarot/skill-tree.jpg" width="300" alt="DRAGON BALL Z: KAKAROT: Skill Tree"> |

| Story | Community | Victory |
|:---:|:---:|:---:|
| <img src="screenshots/kakarot/story.jpg" width="300" alt="DRAGON BALL Z: KAKAROT: Story"> | <img src="screenshots/kakarot/community.jpg" width="300" alt="DRAGON BALL Z: KAKAROT: Community"> | <img src="screenshots/kakarot/victory.jpg" width="300" alt="DRAGON BALL Z: KAKAROT: Victory"> |

A map, menu and battle panel in the game's own look. **Map**: the area or town you are in with your position, quests, collectibles, shops and training spots; tap a pin to track it, place your own marker, or filter the pins. **Items**: heal, set the battle shortcuts, see what you can cook and where to get what is missing. **Characters**: attacks, transformations, support attacks, stats, Know-How and the Skill Tree for the leader and both supports. **Story**: main and side quests with goals and rewards. **Community**: all seven boards, with each member's links and the points a change would bring. **Battle**: opens by itself, with the enemy's HP and your attacks, supports, transformations and items as touch buttons. The DLC stories are supported too.

**This companion changes your game.** When you ask it to, it learns skills for Z Orbs, uses recovery items, and changes equipped attacks, Know-How, battle shortcuts and Community boards in the game's memory; the game keeps these the next time it saves. While the Map tab is open it hides the game's radar, quest banner and the notice below it, and it puts them back on the other tabs and when the companion closes.

- **How it works.** The module reads the game from memory and takes portraits, icons, maps, the font and the English text from your own game files; they are not encrypted, so no key is involved. The battle buttons press controller buttons. The World Map button sets two bytes for one press so that the World Map opens directly, and puts them back. Update 1.70 only; on other builds the module does not load.
- **Compatibility.** Tested on Peanuts Native on an AYN Thor and on the Eden Duo desktop build, with the game in English.

The companion ships no game art, text or fonts.
Contributed by [bitesnake3](https://github.com/bitesnake3). Code: GPL-3.0-or-later. [Build and test](packages/Kakarot/README.md)

</details>

---

## Contribute to Another Game

Anyone can write a companion for another game, without rebuilding Eden Duo. Start with [**Contribute to Another Game**](docs/CONTRIBUTE.md): what a companion is, what the runtime offers, the reverse-engineering tools, which documents to read in which order, and how to share your companion.

## Building Packages

| Path | Contents |
|------|----------|
| [`native/`](native/) | Native game modules, shared companion helpers, tests and standalone CMake build. See [`native/README.md`](native/README.md). |
| [`packages/`](packages/) | Package sources, one folder per game: `dualscreen/manifest.json`, the per-build data file `<BUILD16>.json` (one per supported build) and, for Persona 5 Royal, the art recipe table `p5r_art.rec`. |
| [`tools/`](tools/) | `build_release.sh` packages its supported companion targets from the package sources and separately built native modules; companions maintained in separate source trees use their own packaging tools. The page generators for Persona 5 Royal ([`tools/p5r/`](tools/p5r/)), Persona 3 Portable ([`tools/p3p/`](tools/p3p/)), Metroid Dread ([`tools/dread/`](tools/dread/)), Mario Kart 8 Deluxe ([`tools/mk8d/`](tools/mk8d/)) and Super Mario Bros. Wonder ([`tools/wonder/`](tools/wonder/)) are here too. |
| [`docs/`](docs/) | How the companion runtime works, the package format, writing a native module and porting a new game. Start with [`docs/CONTRIBUTE.md`](docs/CONTRIBUTE.md). |
| [`screenshots/`](screenshots/) | Captures of both screens for each game. |

The native modules for Persona 5 Royal, Metroid Dread, Mario Kart 8 Deluxe, Super Mario Bros. Wonder, Animal Crossing: New Horizons, Fire Emblem: Three Houses and The Binding of Isaac are C++ and live in this repository under [`native/modules`](https://github.com/igawa6/eden-duo-companions/tree/main/native/modules). Build them here using [the native build guide](native/README.md), strip them, and pass them to the release script:

```sh
P5R_LINUX_SO=... P5R_ANDROID_SO=... DREAD_LINUX_SO=... DREAD_ANDROID_SO=... \
MK8D_LINUX_SO=... MK8D_ANDROID_SO=... WONDER_LINUX_SO=... WONDER_ANDROID_SO=... \
ACNH_LINUX_SO=... ACNH_ANDROID_SO=... FE3H_LINUX_SO=... FE3H_ANDROID_SO=... \
ISAAC_LINUX_SO=... ISAAC_ANDROID_SO=... tools/build_release.sh dist
```

See [`tools/README.md`](tools/README.md) for the details. Link's Awakening needs no native module.

Everything a companion needs is in this repository: the package source, the native module source, the generators and the documentation. The Eden Duo runtime itself is game-agnostic — it has no title IDs, offsets or game names of its own — so a companion is the only place a game's details live. A companion can be built and run on a desktop with `eden-cli` and its virtual second screen (`--aux-virtual`) before it goes to a device; see [`docs/PORTING_A_GAME.md`](docs/PORTING_A_GAME.md). The maintainer's reverse-engineering notes and working files are not published; the comments in each module state what a value is and how it was derived.

## Reporting Problems

Open an issue and include:

- the game, its version and its title ID;
- the companion version (in **Add-ons**);
- the Eden Duo version;
- the device.

A screenshot of both screens helps.

## Game Assets

Companion packages contain **no game assets**: no art, text, audio or level data. Everything game-specific that a companion shows is read at runtime from the player's own game files and from the running game. Do not upload game files, keys, firmware or ROMs to this repository.

## AI Assistance

These companions were developed with AI assistance. The companion modules, the reverse engineering of each game's data and the package generators were written with an AI coding assistant, then reviewed, tested and verified against each game's own screens.

## License

Companion packages and tools are free software, released under the [GNU General Public License v3.0](LICENSE). They are not affiliated with or endorsed by Nintendo, Retro Studios, Monolith Soft, HAL Laboratory, Acquire, Atlus, SEGA, Sukeban Games, Ysbryd Games, the CTGP-DX team, or the Eden project. All trademarks belong to their respective owners.
