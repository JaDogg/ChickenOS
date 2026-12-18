#!/usr/bin/env python3
"""Chicken OS: build the toolchain and the firmware, update the patcher page."""
from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

BUILD_START = "<!-- BUILD:START -->"
BUILD_END = "<!-- BUILD:END -->"


def _repo_root(arg: str | None) -> Path:
    if arg:
        return Path(arg).resolve()
    return Path(__file__).resolve().parent


def _chicken_build_tag(launcher_c: Path) -> str:
    text = launcher_c.read_text(encoding="utf-8")
    m = re.search(r'#define\s+CHICKEN_BUILD\s+"([^"]+)"', text)
    if not m:
        raise SystemExit(f"CHICKEN_BUILD not found in {launcher_c}")
    return m.group(1)


def cmd_toolchain(root: Path) -> int:
    for script in ("build_tic6x_binutils.sh", "build_tic6x_gcc.sh"):
        subprocess.run(["bash", str(root / "toolchain" / "scripts" / script)], check=True)
    return 0


def cmd_build(root: Path, stock: str | None) -> int:
    env = dict(os.environ)
    if stock:
        env["STOCK"] = str(Path(stock).resolve())
    for script in ("bootstrap.sh", "build_payload.sh"):
        subprocess.run(["sh", str(root / script)], cwd=root, env=env, check=True)
    shutil.copyfile(root / "build" / "patch.recipe.json", root / "ui" / "recipe.json")
    return cmd_ui(root)


def cmd_ui(root: Path) -> int:
    recipe_path = root / "ui" / "recipe.json"
    patcher_path = root / "ui" / "index.html"
    launcher_path = root / "src" / "app" / "launcher_state.h"

    recipe = json.loads(recipe_path.read_text(encoding="utf-8"))
    try:
        out = recipe["output"]
        length = out["length"]
        sha = out["sha256"]
    except (KeyError, TypeError) as exc:
        raise SystemExit(f"ui/recipe.json missing output.length / output.sha256: {exc}") from exc

    tag = _chicken_build_tag(launcher_path)
    line = (
        f'<p class="build" id="build">Chicken OS {tag} · for stock 3.2.174 · '
        f'output {length} bytes · sha256 <code>{sha}</code> · <a href="../ChickenOS_Manual.PDF">Manual (PDF)</a></p>'
    )

    html = patcher_path.read_text(encoding="utf-8")
    if BUILD_START not in html or BUILD_END not in html:
        raise SystemExit(f"{patcher_path}: missing {BUILD_START} or {BUILD_END} markers")

    pattern = re.compile(
        re.escape(BUILD_START) + r".*?" + re.escape(BUILD_END),
        re.DOTALL,
    )
    replacement = f"{BUILD_START}\n{line}\n{BUILD_END}"
    if not pattern.search(html):
        raise SystemExit(f"{patcher_path}: could not locate build marker region")

    new_html = pattern.sub(replacement, html, count=1)
    if new_html != html:
        patcher_path.write_text(new_html, encoding="utf-8")

    print(f"UI_OK {tag}")
    return 0


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Chicken OS")
    parser.add_argument("--root", metavar="DIR", help="repository root (default: script directory)")
    sub = parser.add_subparsers(dest="command", required=True)

    sub.add_parser("toolchain", help="download and build the TI C6x GCC toolchain (10-30 minutes)")
    build_p = sub.add_parser("build", help="build build/patched.bin and update the patcher page")
    build_p.add_argument("--stock", metavar="FILE", help="stock 3.2.174 .zip or .bin (default: firmware/)")
    sub.add_parser("ui", help="refresh the build line in ui/index.html")

    args = parser.parse_args(argv)
    root = _repo_root(args.root)

    try:
        if args.command == "toolchain":
            return cmd_toolchain(root)
        if args.command == "build":
            return cmd_build(root, args.stock)
        return cmd_ui(root)
    except subprocess.CalledProcessError as error:
        return error.returncode or 1


if __name__ == "__main__":
    raise SystemExit(main())