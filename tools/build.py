#!/usr/bin/env python3
"""Build one combined SmplTrek 3.2.174 image from a payload and patches.json.

Commands: build, verify, replay. Replay applies the recipe only. verify checks
replay equals the file and that the container CRCs match.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import sonicware_integrity as integrity  # noqa: E402

BIN = Path(os.environ.get("TIC6X") or HERE.parent / "toolchain" / "tic6x") / "bin"
FORMAT = "chicken-os-patch/1"
SOURCE_HASH = "3b6848b0f041bcf23c73d4b0357d2f3d6dc9e7e03752b32ff7322e91e6814e53"
SOURCE_SIZE = 0x1DCF91
CANDIDATE_START, CANDIDATE_END = 0xC16FFA98, 0xC4000000
SYSTEM_FLASH_CAPACITY = 0x400000
HEADER = (4, 8, 0x2C, 0x34, 0x38, 0x50)
require = integrity.require


def digest(data):
    return hashlib.sha256(data).hexdigest()


def integer(value, label):
    require(type(value) is int and 0 <= value < 2**32, f"invalid {label}")
    return value


def address(value):
    require(isinstance(value, str) and re.fullmatch(r"0x[0-9a-f]{8}", value), "bad address")
    return int(value, 16)


def hex_bytes(value):
    require(isinstance(value, str) and re.fullmatch(r"(?:[0-9a-f]{2})*", value), "bad hex")
    return bytes.fromhex(value)


def sections(data, image):
    pos = image.offset + 36
    out = []
    for _ in range(integrity.word(data, image.offset + 32)):
        base, size = struct.unpack_from("<II", data, pos + 4)
        require(base + size <= 2**32, "section address overflow")
        out.append((base, pos + 12, size))
        pos += 12 + size
    return out


def source_layout(source):
    require(len(source) == SOURCE_SIZE and digest(source) == SOURCE_HASH, "not stock 3.2.174")
    checks = integrity.verify(source, "smpltrek")
    require(all(stored == calculated for _, stored, calculated in checks), "invalid source CRC")
    images = [item[0] for item in checks]
    require(len(images) == 2 and images[1].tag == "mmtd", "requires a system-only container")
    system = images[1]
    require(system.offset == 0x30 and system.version == (3, 2, 174), "unexpected system layout")
    require(integrity.word(source, system.offset + 28) == 0xC1694580, "unexpected boot entry")
    parts = sections(source, system)
    require(len(parts) == 7, "expected seven source sections")
    return system, parts


def ram_to_file(parts, ram):
    hits = [off + ram - base for base, off, size in parts if base <= ram < base + size]
    require(len(hits) == 1, f"unmapped or ambiguous {ram:#x}")
    return hits[0]


def load_symbols(payload_path):
    text = (payload_path.parent / "symbols.txt").read_text()
    out = {}
    for line in text.splitlines():
        parts = line.split()
        if len(parts) >= 3 and re.fullmatch(r"[0-9a-fA-F]+", parts[0]):
            out[parts[-1]] = int(parts[0], 16)
    return out


def asm_word(source_line, link_addr, defines):
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        (tmp / "t.s").write_text(".text\n" + source_line + "\n")
        (tmp / "t.ld").write_text(f"SECTIONS {{ .text 0x{link_addr:X} : {{ *(.text) }} }}\n")
        subprocess.run([str(BIN / "tic6x-elf-as"), "-o", str(tmp / "t.o"), str(tmp / "t.s")],
                       check=True, capture_output=True)
        cmd = [str(BIN / "tic6x-elf-ld"), "-T", str(tmp / "t.ld"), "-o", str(tmp / "t.elf"), str(tmp / "t.o")]
        for name, addr in defines.items():
            cmd.append(f"--defsym={name}=0x{addr:X}")
        subprocess.run(cmd, check=True, capture_output=True)
        dump = subprocess.run([str(BIN / "tic6x-elf-objdump"), "-d", str(tmp / "t.elf")],
                              check=True, capture_output=True, text=True).stdout
        for line in dump.splitlines():
            parts = line.split()
            if len(parts) >= 2 and parts[0].endswith(":") and len(parts[1]) == 8:
                return int.from_bytes(bytes.fromhex(parts[1])[::-1], "little")
    raise RuntimeError(source_line)


def one_cave(cave_at, shim):
    lines = [
        "ADDK .S2 -8, B15",
        "STW .D2T2 B0, *+B15[1]",
        f"MVKL .S2 0x{shim & 0xFFFF:X}, B0",
        f"MVKH .S2 0x{shim & 0xFFFF0000:X}, B0",
        "B .S2 B0",
        "NOP 5",
    ]
    words = b""
    for index, line in enumerate(lines):
        word = asm_word(line, cave_at + 4 * index, {})
        words += word.to_bytes(4, "little")
    require(len(words) == 24, "cave size")
    return words + b"\x00" * 8


def enabled_hooks(spec, features):
    out = []
    for hook in spec["hooks"]:
        if hook["feature"] not in features or not hook.get("install", True):
            continue
        out.append(hook)
    return out


def apply_hooks(source, parts, hooks, symbols):
    edits = {}
    caves = []
    records = []
    for hook in hooks:
        ram = address(hook["ram"])
        off = ram_to_file(parts, ram)
        entry = symbols[hook["entry"]]
        kind = hook["kind"]
        if kind == "vtable_slot":
            old = address(hook["old"])
            require(integrity.word(source, off) == old, f"old pointer mismatch at {off:#x}")
            edits[off] = entry
            records.append({"kind": kind, "file_offset": off, "entry": f"0x{entry:08x}",
                            "symbol": hook["entry"], "reason": hook["note"]})
        elif kind == "branch_cave":
            olds = [address(w) for w in hook["old_words"]]
            for i, old in enumerate(olds):
                require(integrity.word(source, off + 4 * i) == old, f"detour site {off:#x}")
            cave = address(hook["cave"])
            fetch = ram & ~0x1F
            edits[off] = asm_word("B .S2 cave", fetch, {"cave": cave})
            if hook.get("keep_delay"):
                require(len(olds) >= 2, "keep_delay needs old_words[1] to verify")
                require(off + 4 not in edits, "delay word already edited")
            else:
                edits[off + 4] = asm_word("NOP 5", ram + 4, {})
            caves.append((cave, symbols[hook["entry"]]))
            records.append({"kind": kind, "file_offset": off, "entry": f"0x{entry:08x}",
                            "symbol": hook["entry"], "reason": hook["note"]})
        elif kind == "call_retarget":
            old = address(hook["old"])
            require(integrity.word(source, off) == old, f"call site {off:#x}")
            cave = address(hook["cave"])
            fetch = ram & ~0x1F
            branch = asm_word(hook.get("template", "B .S2 cave"), fetch, {"cave": cave})
            edits[off] = (branch & 0x0FFFFFFE) | (old & 0xF0000001)
            caves.append((cave, symbols[hook["entry"]]))
            records.append({"kind": kind, "file_offset": off, "entry": f"0x{entry:08x}",
                            "symbol": hook["entry"], "reason": hook["note"]})
        else:
            require(False, f"unknown hook kind {kind}")
    caves.sort()
    return edits, caves, records


def cave_blob(caves, base):
    if not caves:
        return b""
    blob = b""
    expect = base
    for cave_at, shim in caves:
        require(cave_at == expect, f"cave {cave_at:#x} is not packed at {expect:#x}")
        require(CANDIDATE_START <= cave_at and cave_at + 32 <= CANDIDATE_END, "cave outside gap")
        blob += one_cave(cave_at, shim)
        expect += 32
    return blob


def source_record():
    return {"sha256": SOURCE_HASH, "length": SOURCE_SIZE, "version": "3.2.174", "profile": "smpltrek"}


def build(source, payload, symbols, spec, features):
    system, parts = source_layout(source)
    load = address(spec["payload_load"])
    limit = address(spec["payload_limit"])
    require(symbols.get("_start") == load, "_start is not the load address")
    require(load % 32 == 0 and load <= load + len(payload) <= limit, "payload placement")
    for base, _, length in parts:
        require(load + len(payload) <= base or load >= base + length, "payload overlaps a section")
    hooks = enabled_hooks(spec, features)
    edits, caves, records = apply_hooks(source, parts, hooks, symbols)
    cave = cave_blob(caves, address(spec["cave_base"]))
    appended = struct.pack("<4sII", b"sect", load, len(payload)) + payload
    if cave:
        appended += struct.pack("<4sII", b"sect", address(spec["cave_base"]), len(cave)) + cave
    require(system.size + len(appended) <= SYSTEM_FLASH_CAPACITY, "image exceeds 4 MiB SYSTEM area")
    output = bytearray(source + appended)
    new_size = system.size + len(appended)
    struct.pack_into("<I", output, 4, len(output))
    struct.pack_into("<I", output, 0x2C, new_size)
    struct.pack_into("<I", output, 0x34, new_size)
    struct.pack_into("<I", output, 0x50, 8 if not cave else 9)
    string = spec.get("string")
    if string and string["feature"] in features:
        off = integer(string["offset"], "string")
        old, new = hex_bytes(string["old_hex"]), hex_bytes(string["new_hex"])
        require(bytes(source[off:off + len(old)]) == old, "menu string mismatch")
        output[off:off + len(new)] = new
    for off, word in edits.items():
        struct.pack_into("<I", output, off, word)
    output = bytearray(integrity.reseal(bytes(output), "smpltrek"))
    spans = []
    for off in HEADER:
        spans.append((off, 4, {
            4: "container size", 8: "container CRC", 0x2C: "system descriptor size",
            0x34: "system image size", 0x38: "system CRC", 0x50: "section count",
        }[off]))
    if string and string["feature"] in features:
        spans.append((string["offset"], len(hex_bytes(string["new_hex"])), string["reason"]))
    for off in sorted(edits):
        spans.append((off, 4, "hook"))
    # branch_cave writes off and off+4; both are in edits
    spans.sort()
    # merge adjacent duplicate offsets
    merged = []
    for off, length, reason in spans:
        if merged and merged[-1][0] == off:
            continue
        if merged and off < merged[-1][0] + merged[-1][1]:
            require(False, "overlapping edits")
        merged.append((off, length, reason))
    replacements = [{
        "offset": off,
        "old_hex": source[off:off + length].hex(),
        "new_hex": bytes(output[off:off + length]).hex(),
        "reason": reason,
    } for off, length, reason in merged]
    recipe = {
        "format": FORMAT,
        "source": source_record(),
        "features": sorted(features),
        "payload": {"sha256": digest(payload), "length": len(payload), "load": spec["payload_load"]},
        "hooks": records,
        "replacements": replacements,
        "append": {"offset": len(source), "old_hex": "", "new_hex": appended.hex()},
        "output": {"sha256": digest(output), "length": len(output)},
        "sections": 9 if cave else 8,
    }
    verify(source, recipe, bytes(output))
    return bytes(output), recipe


def replay(source, recipe):
    source_layout(source)
    require(recipe["format"] == FORMAT, "unsupported recipe")
    require(recipe["source"] == source_record(), "recipe source mismatch")
    output = bytearray(source)
    seen = []
    for edit in recipe["replacements"]:
        off = integer(edit["offset"], "offset")
        old, new = hex_bytes(edit["old_hex"]), hex_bytes(edit["new_hex"])
        require(len(old) == len(new), "replacement length")
        require(bytes(source[off:off + len(old)]) == old, "old-byte precondition failed")
        for prev, plen in seen:
            require(off >= prev + plen or off + len(old) <= prev, "overlapping replacement")
        output[off:off + len(new)] = new
        seen.append((off, len(old)))
    addition = recipe["append"]
    require(integer(addition["offset"], "append") == len(source) and addition["old_hex"] == "", "bad append")
    output.extend(hex_bytes(addition["new_hex"]))
    output = bytes(output)
    checks = integrity.verify(output, "smpltrek")
    require(all(a == b for _, a, b in checks), "invalid output CRC")
    system = checks[1][0]
    current = sections(output, system)
    require(len(current) == recipe["sections"], "section count")
    require(current[:7] == sections(source, source_layout(source)[0]), "prefix sections changed")
    cursor = 0
    for off, length in sorted(seen):
        require(output[cursor:off] == source[cursor:off], "change outside recipe")
        cursor = off + length
    require(output[cursor:len(source)] == source[cursor:], "change outside recipe")
    require(digest(output) == recipe["output"]["sha256"], "output hash")
    return output


def verify(source, recipe, output):
    require(replay(source, recipe) == output, "output differs from recipe replay")


def read_source(path):
    candidates = list(integrity.inputs([path]))
    require(len(candidates) == 1, "input must contain exactly one update")
    return candidates[0][1]


def write_new(files):
    for path, content in files:
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(content)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    build_cmd = commands.add_parser("build")
    build_cmd.add_argument("source", type=Path)
    build_cmd.add_argument("payload", type=Path)
    build_cmd.add_argument("patches", type=Path)
    build_cmd.add_argument("output", type=Path)
    build_cmd.add_argument("recipe", type=Path)
    build_cmd.add_argument("--features", default="launcher,smf")
    for name in ("verify", "replay"):
        cmd = commands.add_parser(name)
        cmd.add_argument("source", type=Path)
        cmd.add_argument("recipe", type=Path)
        cmd.add_argument("output", type=Path)
    args = parser.parse_args(argv)
    try:
        source = read_source(args.source)
        if args.command == "build":
            features = {item.strip() for item in args.features.split(",") if item.strip()}
            symbols = load_symbols(args.payload)
            output, recipe = build(source, args.payload.read_bytes(), symbols,
                                   json.loads(args.patches.read_text()), features)
            encoded = (json.dumps(recipe, indent=2) + "\n").encode()
            write_new([(args.output, output), (args.recipe, encoded)])
            print(f"features={','.join(sorted(features))} bytes={len(output)} sha256={recipe['output']['sha256']}")
        elif args.command == "verify":
            recipe = json.loads(args.recipe.read_text())
            verify(source, recipe, args.output.read_bytes())
            print("VERIFY_OK")
        else:
            recipe = json.loads(args.recipe.read_text())
            output = replay(source, recipe)
            write_new([(args.output, output)])
            print("REPLAY_OK")
    except (ValueError, OSError, KeyError, TypeError, struct.error, subprocess.CalledProcessError) as error:
        print(f"error: {error}", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main())
