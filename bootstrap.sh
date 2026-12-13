#!/bin/sh
# Toolchain and stock-firmware checks. Prints TOOLCHAIN_OK and STOCK_OK.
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
EXPECT=3b6848b0f041bcf23c73d4b0357d2f3d6dc9e7e03752b32ff7322e91e6814e53
for tool in gcc as ld objcopy objdump nm readelf; do
  test -x "$BIN/tic6x-elf-$tool"
done
"$BIN/tic6x-elf-gcc" --version | head -1
echo TOOLCHAIN_OK
"$PY" -B - "$STOCK" "$EXPECT" "$ROOT/tools" << 'PY'
import hashlib, sys
sys.path.insert(0, sys.argv[3])
from pathlib import Path
from build import read_source
data = read_source(Path(sys.argv[1]))
digest = hashlib.sha256(data).hexdigest()
assert digest == sys.argv[2], digest
assert len(data) == 0x1DCF91, hex(len(data))
print("sha256", digest)
print("size", hex(len(data)))
PY
echo STOCK_OK
