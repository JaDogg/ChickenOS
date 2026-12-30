#!/bin/sh
# Compile the combined payload and patch stock 3.2.174.
set -eu
ROOT=$(cd "$(dirname "$0")" && pwd)
TIC6X=${TIC6X:-$ROOT/toolchain/tic6x}
export TIC6X
BIN=$TIC6X/bin
if [ ! -x "$BIN/tic6x-elf-gcc" ]; then
  echo "no tic6x toolchain: build it (see README.md) or set TIC6X" >&2
  exit 1
fi
PY=${PY:-python3}
command -v "$PY" >/dev/null
SRC=$ROOT/src
BUILD=$ROOT/build
VENDOR=$SRC/vendor/enaga
# Stock 3.2.174 update (.zip or .bin): $STOCK, else ./firmware/.
if [ -z "${STOCK:-}" ]; then
  for f in "$ROOT"/firmware/*.zip "$ROOT"/firmware/*.bin; do
    if [ -f "$f" ]; then STOCK=$f; break; fi
  done
fi
if [ ! -f "${STOCK:-}" ]; then
  echo "no stock firmware: put the 3.2.174 .zip or .bin in firmware/" >&2
  exit 1
fi
LIBGCC=$("$BIN/tic6x-elf-gcc" -print-libgcc-file-name)
# The CODE region is nearly full: these make -Os noticeably smaller.
SIZE_FLAGS="-fno-caller-saves -fno-tree-dominator-opts -fno-optimize-sibling-calls"
CFLAGS="-march=c674x -mlittle-endian -Os $SIZE_FLAGS \
    -Werror=frame-larger-than=16384 -Werror=vla -Werror=alloca \
    -ffreestanding -fno-builtin -nostdlib -fno-asynchronous-unwind-tables \
    -fno-exceptions -ffunction-sections -fdata-sections -msdata=none -fno-zero-initialized-in-bss \
    -Wall -Wextra -Werror"
CFLAGS_UI="-fno-tree-dse -fno-inline-small-functions -finline-limit=1 -fno-jump-tables -fweb -march=c674x -mlittle-endian -Os $SIZE_FLAGS \
    -Werror=frame-larger-than=16384 -Werror=vla -Werror=alloca \
    -ffreestanding -fno-builtin -nostdlib -fno-asynchronous-unwind-tables \
    -fno-exceptions -ffunction-sections -fdata-sections -msdata=none -fno-zero-initialized-in-bss \
    -Wall -Wextra -Werror"
INC_SRC="-I $SRC -I $SRC/core -I $SRC/ui -I $SRC/synth -I $SRC/app -I $SRC/io"
INC_VEN="$INC_SRC -I $VENDOR/include"
mkdir -p "$BUILD"
rm -f "$BUILD"/*.o "$BUILD"/*.elf "$BUILD"/payload.bin "$BUILD"/payload.dis \
      "$BUILD"/symbols.txt "$BUILD"/patched.bin "$BUILD"/patch.recipe.json \
      "$BUILD"/replayed.bin
"$BIN/tic6x-elf-as" -mlittle-endian -march=c674x -o "$BUILD/stubs.o" "$SRC/stubs.s"
# shellcheck disable=SC2086
"$BIN/tic6x-elf-gcc" $CFLAGS_UI $INC_VEN \
    -c -o "$BUILD/str.o" "$SRC/core/str.c"
for uimod in ui_gfx ui_pics ui_list ui_synth ui_style ui_icons ui_synth_tab ui_pic ui_pic_env ui_pic_filter ui_pic_lfomix; do
  # shellcheck disable=SC2086
  "$BIN/tic6x-elf-gcc" $CFLAGS_UI $INC_VEN \
      -c -o "$BUILD/$uimod.o" "$SRC/ui/$uimod.c"
done
# shellcheck disable=SC2086
"$BIN/tic6x-elf-gcc" $CFLAGS_UI $INC_VEN \
    -c -o "$BUILD/synth_factory_presets.o" "$SRC/synth/synth_factory_presets.c"
# shellcheck disable=SC2086
# Launcher is control flow. -Os keeps room for the slot pages.
# shellcheck disable=SC2086
"$BIN/tic6x-elf-gcc" $CFLAGS_UI $INC_VEN \
    -c -o "$BUILD/name_edit.o" "$SRC/ui/name_edit.c"
for lmod in launcher_state screen_preset screen_kit screen_smf screen_util screen_gen screen_corner screen_skip screen_bounce screen_settings screen_diag launcher; do
  # shellcheck disable=SC2086
  "$BIN/tic6x-elf-gcc" $CFLAGS_UI $INC_VEN \
      -c -o "$BUILD/$lmod.o" "$SRC/app/$lmod.c"
done
# shellcheck disable=SC2086
for smod in synth_config synth_voice synth_vector synth_render wv_bank wv_dsp chip_dsp; do
  # shellcheck disable=SC2086
  "$BIN/tic6x-elf-gcc" $CFLAGS -Wno-unused-parameter $INC_VEN \
      -c -o "$BUILD/$smod.o" "$SRC/synth/$smod.c"
done
# shellcheck disable=SC2086
"$BIN/tic6x-elf-gcc" $CFLAGS_UI $INC_VEN \
    -c -o "$BUILD/fx_audition.o" "$SRC/io/fx_audition.c"
# shellcheck disable=SC2086
"$BIN/tic6x-elf-gcc" $CFLAGS_UI $INC_SRC -c -o "$BUILD/smf.o" "$SRC/io/smf.c"
# shellcheck disable=SC2086
"$BIN/tic6x-elf-gcc" $CFLAGS_UI $INC_SRC -c -o "$BUILD/smf_format.o" "$SRC/io/smf_format.c"
"$BIN/tic6x-elf-gcc" $CFLAGS_UI $INC_SRC -c -o "$BUILD/smf_seq.o" "$SRC/io/smf_seq.c"
"$BIN/tic6x-elf-gcc" $CFLAGS_UI $INC_SRC -c -o "$BUILD/smf_edit.o" "$SRC/io/smf_edit.c"
"$BIN/tic6x-elf-gcc" $CFLAGS_UI $INC_SRC -c -o "$BUILD/smf_util.o" "$SRC/io/smf_util.c"
"$BIN/tic6x-elf-gcc" $CFLAGS_UI $INC_SRC -c -o "$BUILD/smf_gen.o" "$SRC/io/smf_gen.c"
# shellcheck disable=SC2086
"$BIN/tic6x-elf-gcc" $CFLAGS_UI $INC_VEN -c -o "$BUILD/preset_file.o" "$SRC/io/preset_file.c"
# shellcheck disable=SC2086
"$BIN/tic6x-elf-gcc" $CFLAGS_UI $INC_VEN -c -o "$BUILD/wav_kit.o" "$SRC/io/wav_kit.c"
"$BIN/tic6x-elf-gcc" $CFLAGS_UI $INC_VEN -c -o "$BUILD/file_browse.o" "$SRC/io/file_browse.c"
"$BIN/tic6x-elf-gcc" $CFLAGS_UI $INC_VEN -c -o "$BUILD/skipback.o" "$SRC/io/skipback.c"
"$BIN/tic6x-elf-gcc" $CFLAGS_UI $INC_VEN -c -o "$BUILD/settings.o" "$SRC/io/settings.c"
"$BIN/tic6x-elf-gcc" $CFLAGS_UI $INC_VEN -c -o "$BUILD/normalise.o" "$SRC/io/normalise.c"
for bmod in bounce bounce_logic bounce_stream; do
  # shellcheck disable=SC2086
  "$BIN/tic6x-elf-gcc" $CFLAGS_UI $INC_SRC -c -o "$BUILD/$bmod.o" "$SRC/io/$bmod.c"
done
"$BIN/tic6x-elf-gcc" $CFLAGS_UI $INC_SRC -c -o "$BUILD/slice.o" "$SRC/io/slice.c"
"$BIN/tic6x-elf-gcc" $CFLAGS_UI $INC_VEN -c -o "$BUILD/slice_ui.o" "$SRC/io/slice_ui.c"
OBJS="$BUILD/stubs.o \
    $BUILD/str.o $BUILD/ui_gfx.o $BUILD/ui_pics.o $BUILD/synth_factory_presets.o $BUILD/ui_list.o $BUILD/ui_synth.o $BUILD/ui_style.o $BUILD/ui_icons.o $BUILD/ui_synth_tab.o $BUILD/ui_pic.o $BUILD/ui_pic_env.o $BUILD/ui_pic_filter.o $BUILD/ui_pic_lfomix.o \
    $BUILD/launcher_state.o $BUILD/name_edit.o $BUILD/screen_preset.o $BUILD/screen_kit.o \
    $BUILD/screen_smf.o $BUILD/screen_util.o $BUILD/screen_gen.o $BUILD/screen_corner.o $BUILD/screen_skip.o $BUILD/screen_bounce.o \
    $BUILD/screen_diag.o $BUILD/screen_settings.o $BUILD/launcher.o $BUILD/synth_config.o $BUILD/synth_voice.o \
    $BUILD/synth_vector.o $BUILD/synth_render.o $BUILD/wv_bank.o $BUILD/wv_dsp.o $BUILD/chip_dsp.o $BUILD/fx_audition.o \
    $BUILD/smf.o $BUILD/smf_format.o $BUILD/smf_seq.o $BUILD/smf_edit.o $BUILD/smf_util.o $BUILD/smf_gen.o $BUILD/preset_file.o $BUILD/wav_kit.o $BUILD/file_browse.o $BUILD/skipback.o $BUILD/settings.o $BUILD/normalise.o $BUILD/bounce.o $BUILD/bounce_logic.o $BUILD/bounce_stream.o $BUILD/slice.o $BUILD/slice_ui.o"
for mod in oscillator filter envelope dynamics buffer; do
  # shellcheck disable=SC2086
  "$BIN/tic6x-elf-gcc" $CFLAGS -I "$VENDOR/include" -c -o "$BUILD/$mod.o" "$VENDOR/runtime/dsp/$mod.c"
  OBJS="$OBJS $BUILD/$mod.o"
done
# shellcheck disable=SC2086
"$BIN/tic6x-elf-ld" -EL -T "$SRC/payload.ld" -nostdlib \
    --no-warn-rwx-segments --orphan-handling=error --gc-sections \
    -o "$BUILD/payload.elf" $OBJS "$LIBGCC"
"$BIN/tic6x-elf-objcopy" -O binary "$BUILD/payload.elf" "$BUILD/payload.bin"
"$BIN/tic6x-elf-objdump" -d "$BUILD/payload.elf" > "$BUILD/payload.dis"
"$BIN/tic6x-elf-nm" "$BUILD/payload.elf" | tee "$BUILD/symbols.txt"
echo "payload bytes: $(wc -c < "$BUILD/payload.bin")"
"$PY" -B "$ROOT/tools/build.py" build --features launcher,smf \
    "$STOCK" "$BUILD/payload.bin" "$ROOT/patches.json" \
    "$BUILD/patched.bin" "$BUILD/patch.recipe.json"
"$PY" -B "$ROOT/tools/build.py" verify "$STOCK" "$BUILD/patch.recipe.json" "$BUILD/patched.bin"
"$PY" -B "$ROOT/tools/build.py" replay "$STOCK" "$BUILD/patch.recipe.json" "$BUILD/replayed.bin"
cmp "$BUILD/replayed.bin" "$BUILD/patched.bin"
echo BUILD_OK