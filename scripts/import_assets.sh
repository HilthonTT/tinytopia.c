#!/usr/bin/env bash
# Extracts the Kenney asset packs (zip files) into the game's assets/ tree.
# Usage: scripts/import_assets.sh [ZIP_DIR]   (default: repository root)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
ZIPS="${1:-$ROOT}"
OUT="$ROOT/assets"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

unpack() { # zipname -> extracted dir
  local z="$ZIPS/$1.zip"
  if [ ! -f "$z" ]; then echo "  ! missing $1.zip (skipped)" >&2; return 1; fi
  mkdir -p "$TMP/$1"; unzip -qo "$z" -d "$TMP/$1" 2>/dev/null || true
  echo "$TMP/$1"
}

copy_lic() { [ -f "$1/License.txt" ] && cp "$1/License.txt" "$OUT/licenses/$2.txt" || { [ -f "$1/license.txt" ] && cp "$1/license.txt" "$OUT/licenses/$2.txt"; } || true; }

mkdir -p "$OUT/models" "$OUT/previews" "$OUT/licenses" "$OUT/ui" "$OUT/audio" "$OUT/fonts" "$OUT/skyboxes"

# ---- 3D packs: GLB models + texture atlas + 64px preview thumbnails ----
declare -A PACKS=(
  [kenney_car-kit]=cars
  [kenney_city-kit-commercial_2.1]=commercial
  [kenney_city-kit-industrial_2.0]=industrial
  [kenney_city-kit-roads]=roads
  [kenney_city-kit-suburban_20]=suburban
  [kenney_coaster-kit]=coaster
  [kenney_cube-pets_1.0]=pets
  [kenney_factory-kit_3.0]=factory
  [kenney_graveyard-kit_5.0]=graveyard
  [kenney_holiday-kit]=holiday
  [kenney_mini-arcade]=arcade
  [kenney_mini-arena]=arena
  [kenney_mini-characters]=characters
  [kenney_mini-dungeon]=dungeon
  [kenney_mini-forest_1.0]=forest
  [kenney_mini-skate]=skate
  [kenney_modular-cave-kit_1.0]=cave
  [kenney_modular-space-kit_1.0]=space
  [kenney_pirate-kit]=pirate
  [kenney_platformer-kit]=platformer
)
for zip in "${!PACKS[@]}"; do
  name="${PACKS[$zip]}"; echo "3D  $zip -> models/$name"
  d="$(unpack "$zip")" || continue
  rm -rf "$OUT/models/$name" "$OUT/previews/$name"
  mkdir -p "$OUT/models/$name" "$OUT/previews/$name"
  cp -r "$d/Models/GLB format/." "$OUT/models/$name/"
  [ -d "$d/Previews" ] && cp "$d/Previews/"*.png "$OUT/previews/$name/" || true
  copy_lic "$d" "$name"
done

# ---- Skyboxes ----
if d="$(unpack kenney_skyboxes)"; then echo "SKY kenney_skyboxes"; cp "$d/Skyboxes/"*.png "$OUT/skyboxes/"; copy_lic "$d" skyboxes; fi

# ---- 2D UI packs ----
twod() { # zip dest srcsub...
  local zip="$1" dest="$2"; shift 2
  local d; d="$(unpack "$zip")" || return 0
  echo "2D  $zip -> ui/$dest"
  rm -rf "$OUT/ui/$dest"; mkdir -p "$OUT/ui/$dest"
  for s in "$@"; do cp -r "$d/$s/." "$OUT/ui/$dest/"; done
  copy_lic "$d" "$dest"
}
twod kenney_ui-pack                uipack       "PNG"
twod kenney_game-icons             icons        "PNG/White/2x"
twod kenney_emotes-pack            emotes       "PNG/Vector/Style 1"
twod kenney_cursor-pack            cursors      "PNG/Outline/Default"
twod kenney_medals                 medals       "PNG"
twod kenney_ranks-pack             ranks        "PNG/Default size"
twod kenney_flag-pack              flags        "Default"
twod kenney_board-game-info        boardgame    "PNG/Default (128px)"
twod kenney_fantasy-ui-borders     borders      "PNG/Default"
twod kenney_ui-pack-rpg-expansion  rpg          "PNG"
twod kenney_ui-pack-pixel-adventure pixel       "Tiles/Small tiles"
twod mobile-controls-1             mobile       "Sprites/Style A/Default" "Sprites/Icons/Default"
twod kenney_input-prompts_1.5      prompts      "Keyboard & Mouse/Default"
twod kenney_input-prompts-pixel    prompts-pixel "Tiles"
twod kenney_input-prompts-pixel-1-bit prompts-1bit "Tiles (White)"
twod kenney_ui-pack-adventure      adventure    "PNG/Double"

# ---- Fonts & audio ----
if d="$(unpack kenney_ui-pack)"; then
  cp "$d/Font/"*.ttf "$OUT/fonts/"; mkdir -p "$OUT/audio/uipack"; cp "$d/Sounds/"*.ogg "$OUT/audio/uipack/"
fi
if d="$(unpack kenney_interface-sounds)"; then echo "SFX interface-sounds"; mkdir -p "$OUT/audio/interface"; cp "$d/Audio/"*.ogg "$OUT/audio/interface/"; copy_lic "$d" interface-sounds; fi
if d="$(unpack kenney_ui-audio)"; then echo "SFX ui-audio"; mkdir -p "$OUT/audio/ui"; cp "$d/Audio/"*.ogg "$OUT/audio/ui/"; copy_lic "$d" ui-audio; fi
if d="$(unpack kenney_impact-sounds)"; then echo "SFX impact-sounds"; mkdir -p "$OUT/audio/impact"; cp "$d/Audio/"*.ogg "$OUT/audio/impact/"; copy_lic "$d" impact-sounds; fi
if d="$(unpack kenney_rpg-audio)"; then echo "SFX rpg-audio"; mkdir -p "$OUT/audio/rpg"; cp "$d/Audio/"*.ogg "$OUT/audio/rpg/"; copy_lic "$d" rpg-audio; fi
if d="$(unpack kenney_music-jingles)"; then
  echo "SFX music-jingles"; mkdir -p "$OUT/audio/jingles"
  for style in "Pizzicato jingles" "Steel jingles"; do cp "$d/Audio/$style/"*.ogg "$OUT/audio/jingles/"; done
  copy_lic "$d" music-jingles
fi

echo "Done. Assets in $OUT ($(du -sh "$OUT" | cut -f1))"
