#!/bin/bash
# Build the release archives from packages/ into an output directory:
#
#   01005CA01580E000-Persona5RoyalDS-<ver>.dsmod.zip
#   010093801237C000-MetroidDreadDS-<ver>.dsmod.zip
#   01006BB00C6F0000-LinkAwakeningDS-<ver>.dsmod.zip
#   0100152000022000-MarioKart8DeluxeDS-<ver>.dsmod.zip
#   010015100B514000-SuperMarioWonderDS-<ver>.dsmod.zip
#   0100000011D90000-BrilliantDiamondLuminescentPlatinumDS-<ver>.dsmod.zip
#   010018E011D92000-ShiningPearlLuminescentPlatinumDS-<ver>.dsmod.zip
#   0100F9F00C696000-CrashTeamRacingNitroFueledDS-<ver>.dsmod.zip
#   01003E601E324000-DragonQuest3HD2DDS-<ver>.dsmod.zip
#   0100C510166F0000-ChainedEchoesDS-<ver>.dsmod.zip
#   0100DCD01525A000-Persona3PortableDS-<ver>.dsmod.zip
#   01008CF01BAAC000-EchoesOfWisdom-<ver>.dsmod.zip
#   0100606026F12000-FinalFantasyResonance-<ver>.dsmod.zip (opt-in GAMES=ffr)
#   0100F2C0115B6000-TearsOfTheKingdom-<ver>.dsmod.zip (opt-in GAMES=totk)
#   0100F2C0115B6000-TearsOfTheKingdomPurahPad-<ver>.dsmod.zip (opt-in GAMES=totk-purahpad)
#   010062E01FE0C000-TimeStrangerFieldGuide-<ver>.dsmod.zip (opt-in GAMES=dsts)
#   01003D200BAA2000-ExplorersJournal-<ver>.dsmod.zip (opt-in GAMES=rtdx)
#   01006D0017F7A000-MarioAndLuigiBrothership-<ver>.dsmod.zip (opt-in GAMES=mlb)
#   010012101468C000-MetroidPrimeRemasteredDS-<ver>.dsmod.zip (opt-in GAMES=mpr)
#   010074F013262000-XenobladeChronicles3-<ver>.dsmod.zip (opt-in GAMES=xc3)
#   0100AA001415E000-FinalFantasyVI-<ver>.dsmod.zip (opt-in GAMES=ff6)
#   0100A00019DE0000-HadesII-<ver>.dsmod.zip (opt-in GAMES=hades2)
#   0100755017EE0000-FantasyLifeI-<ver>.dsmod.zip (opt-in GAMES=fli)
#   01004D300C5AE000-KirbyAndTheForgottenLand-<ver>.dsmod.zip (opt-in GAMES=kfl)
#   010035F022078000-DragonBallSparkingZero-<ver>.dsmod.zip (opt-in GAMES=sz)
#   01000EA014150000-FinalFantasyI-<ver>.dsmod.zip (opt-in GAMES=ff1)
#   01006B7014156000-FinalFantasyII-<ver>.dsmod.zip (opt-in GAMES=ff2)
#   01002E2014158000-FinalFantasyIII-<ver>.dsmod.zip (opt-in GAMES=ff3)
#   01004B301415A000-FinalFantasyIV-<ver>.dsmod.zip (opt-in GAMES=ff4)
#   0100AA201415C000-FinalFantasyV-<ver>.dsmod.zip (opt-in GAMES=ff5)
#   01006E001823C000-SonicRacingCrossWorlds-<ver>.dsmod.zip (opt-in GAMES=crossworlds)
#   010008900705C000-DragonQuestBuilders-<ver>.dsmod.zip (opt-in GAMES=dqb1)
#   010042000A986000-DragonQuestBuilders2-<ver>.dsmod.zip (opt-in GAMES=dqb2)
#   0100D39012C1A000-DisneyDreamlightValley-<ver>.dsmod.zip (opt-in GAMES=ddv)
#   01008C0016544000-SeaOfStars-<ver>.dsmod.zip (opt-in GAMES=sos)
#   0100E67012924000-TheWitcher3-<ver>.dsmod.zip (opt-in GAMES=w3)
#   01006C300E9F0000-DragonQuestXIS-<ver>.dsmod.zip (opt-in GAMES=dq11)
#   0100C1F0051B6000-DonkeyKongCountryTropicalFreeze-<ver>.dsmod.zip (opt-in GAMES=dkctf)
#   010062B01525C000-Persona4Golden-<ver>.dsmod.zip (opt-in GAMES=p4g)
#   0100BC300CB48000-Spira-<ver>.dsmod.zip (opt-in GAMES=spira)
#   0100535012974000-Hades-<ver>.dsmod.zip (opt-in GAMES=hades)
#   0100D9F01D474000-RhythmHeavenGroove-<ver>.dsmod.zip (no module, opt-in GAMES=rhg)
#   010057D006492000-OctopathTraveler-<ver>.dsmod.zip (opt-in GAMES=ot1)
#   0100D0B00FB74001-XCOM2Tactical-<ver>.dsmod.zip (opt-in GAMES=xcom2)
#   0100D0B00FB74002-WaroftheChosenTactical-<ver>.dsmod.zip (opt-in GAMES=xcom2-wotc)
#
# usage: tools/build_release.sh [out dir]            (default: dist)
#
# Native modules (already stripped: llvm-strip --strip-all) come from this repository
# (native/modules; see native/README.md for every target). Pass them
# by environment:
#   P5R_LINUX_SO     linux-x86_64 build of the Persona 5 Royal module
#   P5R_ANDROID_SO   android-arm64-v8a build of the Persona 5 Royal module
#   DREAD_LINUX_SO   linux-x86_64 build of the Metroid Dread module
#   DREAD_ANDROID_SO android-arm64-v8a build of the Metroid Dread module
#   MK8D_LINUX_SO    linux-x86_64 build of the Mario Kart 8 Deluxe module
#   MK8D_ANDROID_SO  android-arm64-v8a build of the Mario Kart 8 Deluxe module
#   WONDER_LINUX_SO   linux-x86_64 build of the Super Mario Bros. Wonder module
#   WONDER_ANDROID_SO android-arm64-v8a build of the Super Mario Bros. Wonder module
#   LP_LINUX_SO / LP_ANDROID_SO         Pokémon Brilliant Diamond / Luminescent Platinum (dsmod-lp)
#   LP_PEARL_LINUX_SO / LP_PEARL_ANDROID_SO  Pokémon Shining Pearl / Luminescent Platinum (dsmod-lp-pearl)
#   CTR_LINUX_SO / CTR_ANDROID_SO       Crash Team Racing Nitro-Fueled (dsmod-ctr)
#   DQ3_LINUX_SO / DQ3_ANDROID_SO       Dragon Quest III HD-2D Remake (dsmod-dq3)
#   CE_LINUX_SO / CE_ANDROID_SO         Chained Echoes (dsmod-ce)
#   P3P_LINUX_SO / P3P_ANDROID_SO       Persona 3 Portable (dsmod-p3p)
#   OT0_LINUX_SO / OT0_ANDROID_SO       Octopath Traveler 0 (dsmod-ot0, opt-in GAMES=ot0)
#   COTL_LINUX_SO / COTL_ANDROID_SO     Cult of the Lamb (dsmod-cotl, opt-in GAMES=cotl)
#   ECHOES_LINUX_SO / ECHOES_ANDROID_SO The Legend of Zelda: Echoes of Wisdom (dsmod-echoes, opt-in GAMES=echoes)
#   FFR_LINUX_SO / FFR_ANDROID_SO       FINAL FANTASY RESONANCE (dsmod-ffr, opt-in GAMES=ffr)
#   TOTK_LINUX_SO / TOTK_ANDROID_SO     The Legend of Zelda: Tears of the Kingdom (dsmod-totk, opt-in GAMES=totk)
#   TOTK_PURAHPAD_LINUX_SO / TOTK_PURAHPAD_ANDROID_SO
#                                       Tears of the Kingdom Purah Pad (dsmod-totk-purahpad, opt-in GAMES=totk-purahpad)
#   DSTS_LINUX_SO / DSTS_ANDROID_SO     Digimon Story Time Stranger (dsmod-dsts, opt-in GAMES=dsts)
#   RTDX_LINUX_SO / RTDX_ANDROID_SO     Pokemon Mystery Dungeon: Rescue Team DX (dsmod-rtdx, opt-in GAMES=rtdx)
#   MLB_LINUX_SO / MLB_ANDROID_SO       Mario & Luigi: Brothership (dsmod-mlb, opt-in GAMES=mlb)
#   MPR_LINUX_SO / MPR_ANDROID_SO       Metroid Prime Remastered (dsmod-mpr, opt-in GAMES=mpr)
#   XC3_LINUX_SO / XC3_ANDROID_SO       Xenoblade Chronicles 3 (dsmod-xc3, opt-in GAMES=xc3)
#   FF6_LINUX_SO / FF6_ANDROID_SO       FINAL FANTASY VI (Pixel Remaster) (dsmod-ff6, opt-in GAMES=ff6)
#   HADES2_LINUX_SO / HADES2_ANDROID_SO Hades II (dsmod-hades2, opt-in GAMES=hades2)
#   FLI_LINUX_SO / FLI_ANDROID_SO       FANTASY LIFE i: The Girl Who Steals Time (dsmod-fli, opt-in GAMES=fli)
#   KFL_LINUX_SO / KFL_ANDROID_SO       Kirby and the Forgotten Land (dsmod-kfl, opt-in GAMES=kfl)
#   SZ_LINUX_SO / SZ_ANDROID_SO         DRAGON BALL Sparking! ZERO (dsmod-sz, opt-in GAMES=sz)
#   FF1_ANDROID_SO                      FINAL FANTASY I (Pixel Remaster) (01000EA014150000.so from tools/ffpr/build_all.py, Android only, opt-in GAMES=ff1)
#   FF2_ANDROID_SO                      FINAL FANTASY II (Pixel Remaster) (01006B7014156000.so from tools/ffpr/build_all.py, Android only, opt-in GAMES=ff2)
#   FF3_ANDROID_SO                      FINAL FANTASY III (Pixel Remaster) (01002E2014158000.so from tools/ffpr/build_all.py, Android only, opt-in GAMES=ff3)
#   FF4_ANDROID_SO                      FINAL FANTASY IV (Pixel Remaster) (01004B301415A000.so from tools/ffpr/build_all.py, Android only, opt-in GAMES=ff4)
#   FF5_ANDROID_SO                      FINAL FANTASY V (Pixel Remaster) (0100AA201415C000.so from tools/ffpr/build_all.py, Android only, opt-in GAMES=ff5)
#   CROSSWORLDS_LINUX_SO / CROSSWORLDS_ANDROID_SO Sonic Racing CrossWorlds (dsmod-crossworlds, opt-in GAMES=crossworlds)
#   DQB1_LINUX_SO / DQB1_ANDROID_SO     Dragon Quest Builders (dsmod-dqb1, opt-in GAMES=dqb1)
#   DQB2_LINUX_SO / DQB2_ANDROID_SO     Dragon Quest Builders 2 (dsmod-dqb2, opt-in GAMES=dqb2)
#   DDV_LINUX_SO / DDV_ANDROID_SO       Disney Dreamlight Valley (dsmod-ddv, opt-in GAMES=ddv)
#   SOS_ANDROID_SO                      Sea of Stars (01008C0016544000.so from tools/sea-of-stars/package.py module, Android only, opt-in GAMES=sos)
#   W3_LINUX_SO / W3_ANDROID_SO         The Witcher 3: Wild Hunt (dsmod-w3, opt-in GAMES=w3)
#   DQ11_LINUX_SO / DQ11_ANDROID_SO     DRAGON QUEST XI S (dsmod-dq11, opt-in GAMES=dq11)
#   DKCTF_ANDROID_SO                    Donkey Kong Country: Tropical Freeze (dsmod-dkctf, Android only, opt-in GAMES=dkctf)
#   P4G_ANDROID_SO                      Persona 4 Golden (dsmod-p4g, Android only, opt-in GAMES=p4g)
#   SPIRA_ANDROID_SO                    FINAL FANTASY X/X-2 HD Remaster (tools/spira/build.py, Android only, opt-in GAMES=spira)
#   SPIRA_VERSION defaults to 1.1.0.
#   HADES_LINUX_SO / HADES_ANDROID_SO   Hades (dsmod-hades, opt-in GAMES=hades)
#   OT1_LINUX_SO / OT1_ANDROID_SO       OCTOPATH TRAVELER (dsmod-octopath-traveler, opt-in GAMES=ot1)
# Versions default to each package's current release; override with P5R_VERSION, DREAD_VERSION,
# LA_VERSION, MK8D_VERSION, WONDER_VERSION, LP_VERSION, LP_PEARL_VERSION, CTR_VERSION, DQ3_VERSION,
# CE_VERSION, P3P_VERSION, ECHOES_VERSION; OT0_VERSION defaults to 1.0.0, COTL_VERSION to 1.1.2
# FFR_VERSION to 1.0.12, TOTK_VERSION to 1.0.1, DSTS_VERSION to 1.0.0, RTDX_VERSION to 1.0.2, MLB_VERSION to 1.0.1, MPR_VERSION to 1.0.1, XC3_VERSION to 1.0.1, FF6_VERSION to 1.0.2, HADES2_VERSION to 1.0.0, FLI_VERSION to 1.0.0, KFL_VERSION to 1.0.0, SZ_VERSION to 1.0.0, FF1_VERSION to FF5_VERSION to 1.0.0, CROSSWORLDS_VERSION to 1.0.0, DQB1_VERSION to 1.1.0, DQB2_VERSION to 1.0.1, DDV_VERSION to 1.1.0, SOS_VERSION to 1.0.0, W3_VERSION to 1.0.0, DQ11_VERSION to 1.1.0, DKCTF_VERSION to 1.0.0, OT1_VERSION to 1.0.0, XCOM2_VERSION and XCOM2_WOTC_VERSION to 1.3.16.
# GAMES selects which archives to build (default: "p5r dread la mk8d wonder acnh fe3h isaac
# lp lp-pearl ctr dq3 ce p3p"); only the selected
# games' modules are required.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=${1:-dist}
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
GAMES=" ${GAMES:-p5r dread la mk8d wonder acnh fe3h isaac lp lp-pearl ctr dq3 ce p3p} "
want() { [[ $GAMES == *" $1 "* ]]; }
if want p5r; then
  : "${P5R_LINUX_SO:?set P5R_LINUX_SO}" "${P5R_ANDROID_SO:?set P5R_ANDROID_SO}"
fi
if want dread; then
  : "${DREAD_LINUX_SO:?set DREAD_LINUX_SO}" "${DREAD_ANDROID_SO:?set DREAD_ANDROID_SO}"
fi
if want mpr; then
  : "${MPR_LINUX_SO:?set MPR_LINUX_SO}" "${MPR_ANDROID_SO:?set MPR_ANDROID_SO}"
fi
if want mk8d; then
  : "${MK8D_LINUX_SO:?set MK8D_LINUX_SO}" "${MK8D_ANDROID_SO:?set MK8D_ANDROID_SO}"
fi
if want wonder; then
  : "${WONDER_LINUX_SO:?set WONDER_LINUX_SO}" "${WONDER_ANDROID_SO:?set WONDER_ANDROID_SO}"
fi
if want acnh; then
  : "${ACNH_LINUX_SO:?set ACNH_LINUX_SO}" "${ACNH_ANDROID_SO:?set ACNH_ANDROID_SO}"
fi
if want fe3h; then
  : "${FE3H_LINUX_SO:?set FE3H_LINUX_SO}" "${FE3H_ANDROID_SO:?set FE3H_ANDROID_SO}"
fi
if want isaac; then
  : "${ISAAC_LINUX_SO:?set ISAAC_LINUX_SO}" "${ISAAC_ANDROID_SO:?set ISAAC_ANDROID_SO}"
fi
if want lp; then
  : "${LP_LINUX_SO:?set LP_LINUX_SO}" "${LP_ANDROID_SO:?set LP_ANDROID_SO}"
fi
if want lp-pearl; then
  : "${LP_PEARL_LINUX_SO:?set LP_PEARL_LINUX_SO}" "${LP_PEARL_ANDROID_SO:?set LP_PEARL_ANDROID_SO}"
fi
if want ctr; then
  : "${CTR_LINUX_SO:?set CTR_LINUX_SO}" "${CTR_ANDROID_SO:?set CTR_ANDROID_SO}"
fi
if want dq3; then
  : "${DQ3_LINUX_SO:?set DQ3_LINUX_SO}" "${DQ3_ANDROID_SO:?set DQ3_ANDROID_SO}"
fi
if want ce; then
  : "${CE_LINUX_SO:?set CE_LINUX_SO}" "${CE_ANDROID_SO:?set CE_ANDROID_SO}"
fi
if want p3p; then
  : "${P3P_LINUX_SO:?set P3P_LINUX_SO}" "${P3P_ANDROID_SO:?set P3P_ANDROID_SO}"
fi
if want ot0; then
  : "${OT0_LINUX_SO:?set OT0_LINUX_SO}" "${OT0_ANDROID_SO:?set OT0_ANDROID_SO}"
fi
if want cotl; then
  : "${COTL_LINUX_SO:?set COTL_LINUX_SO}" "${COTL_ANDROID_SO:?set COTL_ANDROID_SO}"
fi
if want echoes; then
  : "${ECHOES_LINUX_SO:?set ECHOES_LINUX_SO}" "${ECHOES_ANDROID_SO:?set ECHOES_ANDROID_SO}"
fi
if want ffr; then
  : "${FFR_LINUX_SO:?set FFR_LINUX_SO}" "${FFR_ANDROID_SO:?set FFR_ANDROID_SO}"
fi
if want totk; then
  : "${TOTK_LINUX_SO:?set TOTK_LINUX_SO}" "${TOTK_ANDROID_SO:?set TOTK_ANDROID_SO}"
fi
if want totk-purahpad; then
  : "${TOTK_PURAHPAD_LINUX_SO:?set TOTK_PURAHPAD_LINUX_SO}" "${TOTK_PURAHPAD_ANDROID_SO:?set TOTK_PURAHPAD_ANDROID_SO}"
fi
if want dsts; then
  : "${DSTS_LINUX_SO:?set DSTS_LINUX_SO}" "${DSTS_ANDROID_SO:?set DSTS_ANDROID_SO}"
fi
if want rtdx; then
  : "${RTDX_LINUX_SO:?set RTDX_LINUX_SO}" "${RTDX_ANDROID_SO:?set RTDX_ANDROID_SO}"
fi
if want mlb; then
  : "${MLB_LINUX_SO:?set MLB_LINUX_SO}" "${MLB_ANDROID_SO:?set MLB_ANDROID_SO}"
fi
if want xc3; then
  : "${XC3_LINUX_SO:?set XC3_LINUX_SO}" "${XC3_ANDROID_SO:?set XC3_ANDROID_SO}"
fi
if want ff6; then
  : "${FF6_LINUX_SO:?set FF6_LINUX_SO}" "${FF6_ANDROID_SO:?set FF6_ANDROID_SO}"
fi
if want hades2; then
  : "${HADES2_LINUX_SO:?set HADES2_LINUX_SO}" "${HADES2_ANDROID_SO:?set HADES2_ANDROID_SO}"
fi
if want fli; then
  : "${FLI_LINUX_SO:?set FLI_LINUX_SO}" "${FLI_ANDROID_SO:?set FLI_ANDROID_SO}"
fi
if want kfl; then
  : "${KFL_LINUX_SO:?set KFL_LINUX_SO}" "${KFL_ANDROID_SO:?set KFL_ANDROID_SO}"
fi
if want sz; then
  : "${SZ_LINUX_SO:?set SZ_LINUX_SO}" "${SZ_ANDROID_SO:?set SZ_ANDROID_SO}"
fi
if want ff1; then
  : "${FF1_ANDROID_SO:?set FF1_ANDROID_SO}"
fi
if want ff2; then
  : "${FF2_ANDROID_SO:?set FF2_ANDROID_SO}"
fi
if want ff3; then
  : "${FF3_ANDROID_SO:?set FF3_ANDROID_SO}"
fi
if want ff4; then
  : "${FF4_ANDROID_SO:?set FF4_ANDROID_SO}"
fi
if want ff5; then
  : "${FF5_ANDROID_SO:?set FF5_ANDROID_SO}"
fi
if want crossworlds; then
  : "${CROSSWORLDS_LINUX_SO:?set CROSSWORLDS_LINUX_SO}" "${CROSSWORLDS_ANDROID_SO:?set CROSSWORLDS_ANDROID_SO}"
fi
if want dqb1; then
  : "${DQB1_LINUX_SO:?set DQB1_LINUX_SO}" "${DQB1_ANDROID_SO:?set DQB1_ANDROID_SO}"
fi
if want dqb2; then
  : "${DQB2_LINUX_SO:?set DQB2_LINUX_SO}" "${DQB2_ANDROID_SO:?set DQB2_ANDROID_SO}"
fi
if want ddv; then
  : "${DDV_LINUX_SO:?set DDV_LINUX_SO}" "${DDV_ANDROID_SO:?set DDV_ANDROID_SO}"
fi
if want sos; then
  : "${SOS_ANDROID_SO:?set SOS_ANDROID_SO}"
fi
if want w3; then
  : "${W3_LINUX_SO:?set W3_LINUX_SO}" "${W3_ANDROID_SO:?set W3_ANDROID_SO}"
fi
if want dq11; then
  : "${DQ11_LINUX_SO:?set DQ11_LINUX_SO}" "${DQ11_ANDROID_SO:?set DQ11_ANDROID_SO}"
fi
if want dkctf; then
  : "${DKCTF_ANDROID_SO:?set DKCTF_ANDROID_SO}"
fi
if want p4g; then
  : "${P4G_ANDROID_SO:?set P4G_ANDROID_SO}"
fi
if want spira; then
  : "${SPIRA_ANDROID_SO:?set SPIRA_ANDROID_SO}"
fi
if want ot1; then
  : "${OT1_LINUX_SO:?set OT1_LINUX_SO}" "${OT1_ANDROID_SO:?set OT1_ANDROID_SO}"
fi
if want hades; then
  : "${HADES_LINUX_SO:?set HADES_LINUX_SO}" "${HADES_ANDROID_SO:?set HADES_ANDROID_SO}"
fi
if want xcom2; then
  : "${XCOM2_ANDROID_SO:?set XCOM2_ANDROID_SO}"
fi
if want xcom2-wotc; then
  : "${XCOM2_WOTC_ANDROID_SO:?set XCOM2_WOTC_ANDROID_SO}"
fi
PY=${PYTHON:-python3}
export PYTHONDONTWRITEBYTECODE=1
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

build_ids() {  # the build IDs the package's manifest declares, as --build-id arguments
  "$PY" -c 'import json,sys; [print("--build-id", b) for b in json.load(open(sys.argv[1]))["module"]["build_ids"]]' \
    "$ROOT/packages/$1/dualscreen/manifest.json"
}

# pkg <package dir name> <release name> <version> [module args...]
pkg() {
  local dir=$1 name=$2 version=$3; shift 3
  local stage="$TMP/$dir"; mkdir -p "$stage"
  local built
  built=$("$PY" "$ROOT/tools/build_dualscreen_package.py" --package "$ROOT/packages/$dir" \
    --output "$stage" --version "$version" "$@")
  local title; title=$(basename "$built" .dsmod.zip)
  local final="$OUT/$title-$name-$version.dsmod.zip"
  mv "$built" "$final"
  "$PY" "$ROOT/tools/compact_zip.py" "$final" >/dev/null
  echo "$final"
}

if want p5r; then
  # shellcheck disable=SC2046
  pkg Persona5Royal Persona5RoyalDS "${P5R_VERSION:-1.1.2}" \
    --module "android-arm64-v8a=$P5R_ANDROID_SO" --module "linux-x86_64=$P5R_LINUX_SO" \
    $(build_ids Persona5Royal)
fi
if want dread; then
  # shellcheck disable=SC2046
  pkg MetroidDread MetroidDreadDS "${DREAD_VERSION:-1.0.1}" \
    --module "android-arm64-v8a=$DREAD_ANDROID_SO" --module "linux-x86_64=$DREAD_LINUX_SO" \
    $(build_ids MetroidDread)
fi
if want mpr; then
  # Game version 1.0.0 (main build 67C9CA1428222752...); other builds are refused and the pages say so.
  # shellcheck disable=SC2046
  pkg MetroidPrimeRemastered MetroidPrimeRemasteredDS "${MPR_VERSION:-1.0.1}" --min-runtime 17 \
    --module "android-arm64-v8a=$MPR_ANDROID_SO" --module "linux-x86_64=$MPR_LINUX_SO" \
    $(build_ids MetroidPrimeRemastered)
fi
if want la; then
  pkg LinksAwakening LinkAwakeningDS "${LA_VERSION:-1.0.1}"
fi
if want mk8d; then
  # One module serves 4.0.0 and 3.0.3 (with or without CTGP-DX); build_ids lists both.
  # shellcheck disable=SC2046
  pkg MarioKart8Deluxe MarioKart8DeluxeDS "${MK8D_VERSION:-1.0.3}" \
    --module "android-arm64-v8a=$MK8D_ANDROID_SO" --module "linux-x86_64=$MK8D_LINUX_SO" \
    $(build_ids MarioKart8Deluxe)
fi
if want wonder; then
  # build_ids lists 1.2.1 and the two older builds the module answers with the wrong-pipe page.
  # shellcheck disable=SC2046
  pkg SuperMarioWonder SuperMarioWonderDS "${WONDER_VERSION:-1.0.3}" \
    --module "android-arm64-v8a=$WONDER_ANDROID_SO" --module "linux-x86_64=$WONDER_LINUX_SO" \
    $(build_ids SuperMarioWonder)
fi
if want acnh; then
  # shellcheck disable=SC2046
  pkg AnimalCrossingNH AnimalCrossingNH "${ACNH_VERSION:-1.0.1}" \
    --module "android-arm64-v8a=$ACNH_ANDROID_SO" --module "linux-x86_64=$ACNH_LINUX_SO" \
    $(build_ids AnimalCrossingNH)
fi
if want fe3h; then
  # shellcheck disable=SC2046
  pkg FireEmblemThreeHouses FireEmblemThreeHousesDS "${FE3H_VERSION:-1.0.4}" \
    --module "android-arm64-v8a=$FE3H_ANDROID_SO" --module "linux-x86_64=$FE3H_LINUX_SO" \
    $(build_ids FireEmblemThreeHouses)
fi
if want isaac; then
  # shellcheck disable=SC2046
  pkg BindingOfIsaac BindingOfIsaacDS "${ISAAC_VERSION:-1.0.3}" --min-runtime 18 \
    --module "android-arm64-v8a=$ISAAC_ANDROID_SO" --module "linux-x86_64=$ISAAC_LINUX_SO" \
    $(build_ids BindingOfIsaac)
fi
if want lp; then
  # The manifest pins the library hashes; min_runtime 19 because its helper manifest is over 1 MiB.
  # shellcheck disable=SC2046
  pkg LuminescentPlatinum BrilliantDiamondLuminescentPlatinumDS "${LP_VERSION:-1.0.5}" --min-runtime 19 \
    --module "linux-x86_64=$LP_LINUX_SO" --module "android-arm64-v8a=$LP_ANDROID_SO" \
    $(build_ids LuminescentPlatinum)
fi
if want lp-pearl; then
  # shellcheck disable=SC2046
  pkg LuminescentPlatinumPearl ShiningPearlLuminescentPlatinumDS "${LP_PEARL_VERSION:-1.0.5}" --min-runtime 19 \
    --module "linux-x86_64=$LP_PEARL_LINUX_SO" --module "android-arm64-v8a=$LP_PEARL_ANDROID_SO" \
    $(build_ids LuminescentPlatinumPearl)
fi
if want ctr; then
  # 1.0.15 (BuildId) first, then OtherBuilds, as in native/modules/0100F9F00C696000.cpp; the
  # other builds get the wrong-patch page.
  pkg CrashTeamRacingNitroFueled CrashTeamRacingNitroFueledDS "${CTR_VERSION:-1.0.0}" --min-runtime 18 \
    --module "linux-x86_64=$CTR_LINUX_SO" --module "android-arm64-v8a=$CTR_ANDROID_SO" \
    --build-id 1C68951840693051 --build-id 04D1CFEB1E0B9349 --build-id 20E862BD6C39D8AE \
    --build-id 22DF179B89611807 --build-id 47E60871471F1CE9 --build-id 64736428D344E78E \
    --build-id 67813B3F85782991 --build-id 6D693314DAC7B040 --build-id 9A5CF70301FBEB93 \
    --build-id D614A20DDE59E4D7 --build-id DFCFAFF44673EF2B
fi
if want dq3; then
  pkg DragonQuest3HD2D DragonQuest3HD2DDS "${DQ3_VERSION:-1.1.1}" --min-runtime 18 \
    --module "linux-x86_64=$DQ3_LINUX_SO" --module "android-arm64-v8a=$DQ3_ANDROID_SO" \
    --build-id 4F41309B39EEBE5E --build-id A6BD61CFB142E663
fi
if want ce; then
  pkg ChainedEchoes ChainedEchoesDS "${CE_VERSION:-1.0.0}" --min-runtime 18 \
    --module "linux-x86_64=$CE_LINUX_SO" --module "android-arm64-v8a=$CE_ANDROID_SO" \
    --build-id 17B6A110CC529FBE --build-id 3D730AA2C1DADC4C
fi
if want p3p; then
  # shellcheck disable=SC2046
  pkg Persona3Portable Persona3PortableDS "${P3P_VERSION:-1.1.1}" --min-runtime 22 \
    --module "linux-x86_64=$P3P_LINUX_SO" --module "android-arm64-v8a=$P3P_ANDROID_SO" \
    $(build_ids Persona3Portable)
fi
if want ot0; then
  pkg OctopathTraveler0 OctopathTraveler0DS "${OT0_VERSION:-1.0.0}" --min-runtime 25 \
    --module "linux-x86_64=$OT0_LINUX_SO" --module "android-arm64-v8a=$OT0_ANDROID_SO" \
    --build-id 9FE60A212CFF9B9A3656AB63D4F882E500000000000000000000000000000000
fi
if want cotl; then
  # Game versions 1.5.27 and 1.5.28 share this build.
  pkg CultOfTheLamb CultOfTheLambDS "${COTL_VERSION:-1.1.2}" --min-runtime 22 \
    --module "linux-x86_64=$COTL_LINUX_SO" --module "android-arm64-v8a=$COTL_ANDROID_SO" \
    --build-id 316A4D4881A9F1E077A07262E917917C00000000000000000000000000000000
fi
if want echoes; then
  # shellcheck disable=SC2046
  pkg EchoesOfWisdom EchoesOfWisdom "${ECHOES_VERSION:-1.0.3}" --min-runtime 22 \
    --module "linux-x86_64=$ECHOES_LINUX_SO" --module "android-arm64-v8a=$ECHOES_ANDROID_SO" \
    $(build_ids EchoesOfWisdom)
fi
if want ffr; then
  # Update 1.0.1; other builds are refused.
  pkg FinalFantasyResonance FinalFantasyResonance "${FFR_VERSION:-1.0.12}" --min-runtime 25 \
    --module "linux-x86_64=$FFR_LINUX_SO" --module "android-arm64-v8a=$FFR_ANDROID_SO" \
    --build-id 84E182F72EE1DA4F477804BD05B54C1500000000000000000000000000000000
fi
if want totk; then
  # Game version 1.4.3 (main build 277178B7DBA1B6D4...); the art pack is the player's own (user:art), not in the package.
  pkg TearsOfTheKingdom TearsOfTheKingdom "${TOTK_VERSION:-1.0.1}" --min-runtime 22 \
    --module "linux-x86_64=$TOTK_LINUX_SO" --module "android-arm64-v8a=$TOTK_ANDROID_SO" \
    --build-id 277178B7DBA1B6D4
fi
if want totk-purahpad; then
  # Game versions 1.2.0 and 1.4.3 (Purah Pad edition by Sickops); older builds (1.0.0-1.1.2) are refused.
  # shellcheck disable=SC2046
  pkg TearsOfTheKingdomPurahPad TearsOfTheKingdomPurahPad "${TOTK_PURAHPAD_VERSION:-1.0.0-sickops.3}" --min-runtime 22 \
    --module "linux-x86_64=$TOTK_PURAHPAD_LINUX_SO" --module "android-arm64-v8a=$TOTK_PURAHPAD_ANDROID_SO" \
    $(build_ids TearsOfTheKingdomPurahPad)
fi
if want dsts; then
  # Update 1.2.2 (main build 135C83CDEA06AEC2); other builds are refused and the pages say so.
  # min_runtime 19: the manifest is over 1 MiB.
  pkg TimeStrangerFieldGuide TimeStrangerFieldGuide "${DSTS_VERSION:-1.0.0}" --min-runtime 19 \
    --module "linux-x86_64=$DSTS_LINUX_SO" --module "android-arm64-v8a=$DSTS_ANDROID_SO" \
    --build-id 135C83CDEA06AEC2
fi
if want rtdx; then
  # Game 1.0.0 to 1.0.2: builds CA19D0695861144B..., 9DDA1EFEEF70DE46... and 3AB632DEE82D5944... in one package
  # (one module, the build id picks the pins); other builds are refused and the pages say so.
  pkg ExplorersJournal ExplorersJournal "${RTDX_VERSION:-1.0.2}" --min-runtime 18 \
    --module "linux-x86_64=$RTDX_LINUX_SO" --module "android-arm64-v8a=$RTDX_ANDROID_SO" \
    --build-id 9DDA1EFEEF70DE46821AEA8429CA22CF00000000000000000000000000000000 \
    --build-id CA19D0695861144B8A0FD0C438264A7600000000000000000000000000000000 \
    --build-id 3AB632DEE82D59448599B2291F30994A00000000000000000000000000000000
fi
if want mlb; then
  # Game version 1.0.1 (main build BF0607AC795B593A...); other builds are refused and the page says so. The load plan
  # (dualscreen/loadplan/<build>.json, from tools/mlb/gen_load_plan.py) is packaged with the manifest.
  # shellcheck disable=SC2046
  pkg MarioAndLuigiBrothership MarioAndLuigiBrothership "${MLB_VERSION:-1.0.1}" --min-runtime 22 \
    --module "linux-x86_64=$MLB_LINUX_SO" --module "android-arm64-v8a=$MLB_ANDROID_SO" \
    $(build_ids MarioAndLuigiBrothership)
fi
if want xc3; then
  # Game version 2.2.0 (main build 82D187FE9EF9BE92...). min_runtime 25: image src_hold and a format-2 guest helper.
  # The load plan (dualscreen/guest/<build>/load-plan.json) comes from tools/xenoblade-chronicles-3/build_helper_plan.py.
  # shellcheck disable=SC2046
  pkg XenobladeChronicles3 XenobladeChronicles3 "${XC3_VERSION:-1.0.1}" --min-runtime 25 \
    --module "linux-x86_64=$XC3_LINUX_SO" --module "android-arm64-v8a=$XC3_ANDROID_SO" \
    $(build_ids XenobladeChronicles3)
fi
if want ff6; then
  # Update v458752 (main build E77331AA7883B588...). min_runtime 25: a format-2 guest helper and the R3 button.
  # The load plan (dualscreen/guest/<build>/load-plan.json) comes from tools/ff6/build_helper_plan.py.
  # shellcheck disable=SC2046
  pkg FinalFantasyVI FinalFantasyVI "${FF6_VERSION:-1.0.2}" --min-runtime 25 \
    --module "linux-x86_64=$FF6_LINUX_SO" --module "android-arm64-v8a=$FF6_ANDROID_SO" \
    $(build_ids FinalFantasyVI)
fi
if want hades2; then
  # Base v0 (5219053E5EB156BE) & Update v655360 (A862861FA2EEEDEA). Reads Lua 5.2 VM, RomFS .pkg/.bntx, XNB font and .sjson.
  # shellcheck disable=SC2046
  pkg HadesII HadesII "${HADES2_VERSION:-1.0.0}" --min-runtime 25 \
    --module "linux-x86_64=$HADES2_LINUX_SO" --module "android-arm64-v8a=$HADES2_ANDROID_SO" \
    $(build_ids HadesII)
fi
if want fli; then
  # Game 2.2.0 (main build 6E4502B822CB1204...; the module compares all 32 bytes). min_runtime 25.
  # shellcheck disable=SC2046
  pkg FantasyLifeI FantasyLifeI "${FLI_VERSION:-1.0.0}" --min-runtime 25 \
    --module "linux-x86_64=$FLI_LINUX_SO" --module "android-arm64-v8a=$FLI_ANDROID_SO" \
    $(build_ids FantasyLifeI)
fi
if want kfl; then
  # Game version 1.1.0 (main build A6CE40DC3AEDB1BE...); other builds are refused. Pictures and the font
  # are decoded from the player's romfs at runtime (kirby_assets, kirby_font); nothing of the game ships.
  # min_runtime 22: the manifest uses the top-level "preload" key.
  # shellcheck disable=SC2046
  pkg KirbyAndTheForgottenLand KirbyAndTheForgottenLand "${KFL_VERSION:-1.0.0}" --min-runtime 22 \
    --module "linux-x86_64=$KFL_LINUX_SO" --module "android-arm64-v8a=$KFL_ANDROID_SO" \
    $(build_ids KirbyAndTheForgottenLand)
fi
if want sz; then
  # Game update 2.0.76 (main build 68EDAFD68C7BC1A1...; the module compares all 32 bytes). The pictures, fonts and text are
  # drawn at runtime from the player's own game files; nothing of the game ships. min_runtime 17.
  # shellcheck disable=SC2046
  pkg SparkingZero DragonBallSparkingZero "${SZ_VERSION:-1.0.0}" --min-runtime 17 \
    --module "linux-x86_64=$SZ_LINUX_SO" --module "android-arm64-v8a=$SZ_ANDROID_SO" \
    $(build_ids SparkingZero)
fi
if want ff1; then
  # Update v262144 (main build 6B0BD4F481C41149...; the module compares all 32 bytes). Plain C module built, tested and stripped by
  # tools/ffpr/build_all.py (Android arm64 only); it reads the game and writes nothing. Sprites and the world map come
  # from the player's own romfs at runtime; nothing of the game ships. min_runtime 25: texture readback.
  # shellcheck disable=SC2046
  pkg FinalFantasyI FinalFantasyI "${FF1_VERSION:-1.0.0}" --min-runtime 25 \
    --module "android-arm64-v8a=$FF1_ANDROID_SO" \
    $(build_ids FinalFantasyI)
fi
if want ff2; then
  # Update v196608 (main build C3E3F12D5C46367D...; the module compares all 32 bytes). Plain C module built, tested and stripped by
  # tools/ffpr/build_all.py (Android arm64 only); it reads the game and writes nothing. Sprites and the world map come
  # from the player's own romfs at runtime; nothing of the game ships. min_runtime 25: texture readback.
  # shellcheck disable=SC2046
  pkg FinalFantasyII FinalFantasyII "${FF2_VERSION:-1.0.0}" --min-runtime 25 \
    --module "android-arm64-v8a=$FF2_ANDROID_SO" \
    $(build_ids FinalFantasyII)
fi
if want ff3; then
  # Update v196608 (main build A2FD98846A80B591...; the module compares all 32 bytes). Plain C module built, tested and stripped by
  # tools/ffpr/build_all.py (Android arm64 only); it reads the game and writes nothing. Sprites and the world map come
  # from the player's own romfs at runtime; nothing of the game ships. min_runtime 25: texture readback.
  # shellcheck disable=SC2046
  pkg FinalFantasyIII FinalFantasyIII "${FF3_VERSION:-1.0.0}" --min-runtime 25 \
    --module "android-arm64-v8a=$FF3_ANDROID_SO" \
    $(build_ids FinalFantasyIII)
fi
if want ff4; then
  # Update v262144 (main build 820F132913929855...; the module compares all 32 bytes). Plain C module built, tested and stripped by
  # tools/ffpr/build_all.py (Android arm64 only); it reads the game and writes nothing. Sprites and the world map come
  # from the player's own romfs at runtime; nothing of the game ships. min_runtime 25: texture readback.
  # shellcheck disable=SC2046
  pkg FinalFantasyIV FinalFantasyIV "${FF4_VERSION:-1.0.0}" --min-runtime 25 \
    --module "android-arm64-v8a=$FF4_ANDROID_SO" \
    $(build_ids FinalFantasyIV)
fi
if want ff5; then
  # Update v327680 (main build 398E519CEA82A9BD...; the module compares all 32 bytes). Plain C module built, tested and stripped by
  # tools/ffpr/build_all.py (Android arm64 only); it reads the game and writes nothing. Sprites and the world map come
  # from the player's own romfs at runtime; nothing of the game ships. min_runtime 25: texture readback.
  # shellcheck disable=SC2046
  pkg FinalFantasyV FinalFantasyV "${FF5_VERSION:-1.0.0}" --min-runtime 25 \
    --module "android-arm64-v8a=$FF5_ANDROID_SO" \
    $(build_ids FinalFantasyV)
fi
if want crossworlds; then
  # Game update 2.00 (main build D2B8094093CE27AE...). Portraits, key art and logo are decoded at runtime from the player's
  # own paks (pak key read from the running game, none stored); nothing of the game ships. Hides the game's course map
  # while the second screen is shown. min_runtime 23: sysfont: text.
  # shellcheck disable=SC2046
  pkg SonicRacingCrossWorlds SonicRacingCrossWorlds "${CROSSWORLDS_VERSION:-1.0.0}" --min-runtime 23 \
    --module "linux-x86_64=$CROSSWORLDS_LINUX_SO" --module "android-arm64-v8a=$CROSSWORLDS_ANDROID_SO" \
    $(build_ids SonicRacingCrossWorlds)
fi
if want dqb1; then
  # Game 1.0.0 and 1.0.1 (main build 93A84D948C179001...). Reads only; item names are copied from the running game, so nothing of
  # the game ships. min_runtime 22: the manifest uses the top-level "preload" key.
  # shellcheck disable=SC2046
  pkg DragonQuestBuilders DragonQuestBuilders "${DQB1_VERSION:-1.1.0}" --min-runtime 22 \
    --module "linux-x86_64=$DQB1_LINUX_SO" --module "android-arm64-v8a=$DQB1_ANDROID_SO" \
    $(build_ids DragonQuestBuilders)
fi
if want dqb2; then
  # Game 1.7.3 (main build 4F3D7E03666AF9B8...). Reads only; item names are copied from the running game, so nothing of
  # the game ships. min_runtime 22: the manifest uses the top-level "preload" key.
  # shellcheck disable=SC2046
  pkg DragonQuestBuilders2 DragonQuestBuilders2 "${DQB2_VERSION:-1.0.1}" --min-runtime 22 \
    --module "linux-x86_64=$DQB2_LINUX_SO" --module "android-arm64-v8a=$DQB2_ANDROID_SO" \
    $(build_ids DragonQuestBuilders2)
fi
if want ddv; then
  # Game 1.25.3 (main build 9A239D3DB569756D). Reads only; the map pictures and area names are read from the player's own
  # game files, so nothing of the game ships. min_runtime 22: the manifest uses the top-level "preload" key.
  # shellcheck disable=SC2046
  pkg DisneyDreamlightValley DisneyDreamlightValley "${DDV_VERSION:-1.1.0}" --min-runtime 22 \
    --module "linux-x86_64=$DDV_LINUX_SO" --module "android-arm64-v8a=$DDV_ANDROID_SO" \
    $(build_ids DisneyDreamlightValley)
fi
if want sos; then
  # Game 3.0.60151a, update v983040 (main build A98AED47B317106C...; the module compares all 32 bytes). Plain C module built,
  # tested and stripped by tools/sea-of-stars/package.py (Android arm64 only). The load plan
  # (dualscreen/guest/<build>/load-plan.json, from package.py load-plan) hooks RPGCamera.LateUpdate for the gear, lineup,
  # snack and relic actions. Pictures, charts and fonts come from the player's own files through the user folder; nothing of
  # the game ships. min_runtime 25: view_zoom_step.
  # shellcheck disable=SC2046
  pkg SeaOfStars SeaOfStars "${SOS_VERSION:-1.0.0}" --min-runtime 25 \
    --module "android-arm64-v8a=$SOS_ANDROID_SO" \
    $(build_ids SeaOfStars)
fi
if want w3; then
  # Game 4.04b (main build B151A224A429F9A7). Reads only; the map pictures, pins and their pictures are read from the
  # player's own game files, so nothing of the game ships. min_runtime 25: Whole map uses the view_zoom_step action.
  # shellcheck disable=SC2046
  pkg TheWitcher3 TheWitcher3 "${W3_VERSION:-1.0.0}" --min-runtime 25 \
    --module "linux-x86_64=$W3_LINUX_SO" --module "android-arm64-v8a=$W3_ANDROID_SO" \
    $(build_ids TheWitcher3)
fi
if want dq11; then
  # Game 1.0.3 (main build 1719AABFA5EAE42B). Pictures, font and texts are read at run time from the player's own pak files
  # (pinned by offset and CRC-32), so nothing of the game ships. min_runtime 22: read_romfs. The load plan for what is done by
  # touch (dualscreen/guest/<build>/load-plan.json) comes from tools/dragon-quest-xi-s/build_helper_plan.py.
  # shellcheck disable=SC2046
  pkg DragonQuestXIS DragonQuestXIS "${DQ11_VERSION:-1.1.0}" --min-runtime 22 \
    --module "linux-x86_64=$DQ11_LINUX_SO" --module "android-arm64-v8a=$DQ11_ANDROID_SO" \
    $(build_ids DragonQuestXIS)
fi
if want dkctf; then
  # Base v0 (0E7A480A50A0D3DD...) and Update v131072 (F48BD40D89B529C1...).
  # Art and fonts are decoded at runtime from the player's own UI/UIPak.pak; nothing of the game ships.
  # Read-only by default; includes opt-in cheats (all default Off). Android arm64-v8a only.
  # shellcheck disable=SC2046
  pkg DonkeyKongCountryTropicalFreeze DonkeyKongCountryTropicalFreeze "${DKCTF_VERSION:-1.0.0}" --min-runtime 18 \
    --module "android-arm64-v8a=$DKCTF_ANDROID_SO" \
    $(build_ids DonkeyKongCountryTropicalFreeze)
fi
if want p4g; then
  # Game 1.0.2; the all-zero build ID is the Russian translation's main, the module's code fingerprints decide.
  # shellcheck disable=SC2046
  pkg Persona4Golden Persona4Golden "${P4G_VERSION:-1.0.0}" --min-runtime 18 \
    --module "android-arm64-v8a=$P4G_ANDROID_SO" \
    $(build_ids Persona4Golden)
fi
if want spira; then
  # Collection 1.0.0. X and X-2 share the launcher ID and the module also checks the active program.
  # shellcheck disable=SC2046
  pkg Spira Spira "${SPIRA_VERSION:-1.1.0}" --min-runtime 25 \
    --module "android-arm64-v8a=$SPIRA_ANDROID_SO" \
    $(build_ids Spira)
fi
if want ot1; then
  # Game 1.0.5 (main build 67DACC049CEEE858). Art, fonts, tables and texts are read at run time from the player's own game, so
  # nothing of it ships. Items and gear by touch and the battle commands go through a helper in the package's patches. min_runtime 25.
  pkg OctopathTraveler OctopathTraveler "${OT1_VERSION:-1.0.0}" --min-runtime 25 \
    --module "linux-x86_64=$OT1_LINUX_SO" --module "android-arm64-v8a=$OT1_ANDROID_SO" \
    --build-id 67DACC049CEEE8585B1583336C565B4300000000000000000000000000000000
fi
if want hades; then
  # Base v0 (C7C02B758C0E1840) and update v589824 (D41357A3DA356B09). Read-only; art and texts come from the player's RomFS.
  # shellcheck disable=SC2046
  pkg Hades Hades "${HADES_VERSION:-1.0.0}" --min-runtime 25 \
    --module "linux-x86_64=$HADES_LINUX_SO" --module "android-arm64-v8a=$HADES_ANDROID_SO" \
    $(build_ids Hades)
fi
if want rhg; then
  # Base game (03FF4A3BEC96BDE3), data file and patches only.
  pkg RhythmHeavenGroove RhythmHeavenGroove "${RHG_VERSION:-1.0.0}" --min-runtime 17
fi
if want xcom2; then
  # XCOM 2 in the XCOM 2 Collection, update v131072 (program 0100D0B00FB74001, main build D76A84B068F61C70...). Art is the
  # companion's own and the font is Barlow Condensed (OFL), shipped with its licence; nothing of the game ships. The module reads
  # the game; its writes are the top-screen HUD switches (a HUD element's visible bit and opacity, and for the Avatar meter its
  # height) and the soldier and ability taps, which press the game's own buttons. min_runtime 25: canvas_alt (the AYN Thor's
  # layout) and the R3 button. Android only.
  # shellcheck disable=SC2046
  pkg XCOM2Tactical XCOM2Tactical "${XCOM2_VERSION:-1.3.16}" --min-runtime 25 \
    --module "android-arm64-v8a=$XCOM2_ANDROID_SO" \
    $(build_ids XCOM2Tactical)
fi
if want xcom2-wotc; then
  # XCOM 2: War of the Chosen in the XCOM 2 Collection, update v131072 (program 0100D0B00FB74002, main build 2AA620F5ACDA9754...).
  # The same module source as xcom2 (XCOM_TITLE_ID selects the game); the same notes.
  # shellcheck disable=SC2046
  pkg WaroftheChosenTactical WaroftheChosenTactical "${XCOM2_WOTC_VERSION:-1.3.16}" --min-runtime 25 \
    --module "android-arm64-v8a=$XCOM2_WOTC_ANDROID_SO" \
    $(build_ids WaroftheChosenTactical)
fi
(cd "$OUT" && sha256sum ./*.dsmod.zip)
