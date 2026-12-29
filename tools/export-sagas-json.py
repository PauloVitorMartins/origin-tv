#!/usr/bin/env python3
"""Export compiled-in curated sagas from src/core/sagas_catalog.c to catalogs/sagas.json.

Usage:
  python3 tools/export-sagas-json.py
  python3 tools/export-sagas-json.py --version 461
"""
import argparse
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC_C = ROOT / "src" / "core" / "sagas_catalog.c"
OUT_JSON = ROOT / "catalogs" / "sagas.json"

CAT_MAP = {
    "SAGA_CAT_ALL": 0,
    "SAGA_CAT_FANTASY": 1,
    "SAGA_CAT_ACTION": 2,
    "SAGA_CAT_ANIMATION": 3,
    "SAGA_CAT_CLASSICS": 4,
}


def decode_c_string(raw: str) -> str:
    """Decode C string literal contents (including \\xNN UTF-8 escapes and \\" / \\\\)."""
    out = bytearray()
    i = 0
    n = len(raw)
    while i < n:
        ch = raw[i]
        if ch == "\\" and i + 1 < n:
            nxt = raw[i + 1]
            if nxt == "x" and i + 3 < n:
                out.append(int(raw[i + 2 : i + 4], 16))
                i += 4
                continue
            elif nxt == "n":
                out.append(0x0A)
                i += 2
                continue
            elif nxt == "t":
                out.append(0x09)
                i += 2
                continue
            elif nxt in ('"', "\\", "'"):
                out.append(ord(nxt))
                i += 2
                continue
        out.extend(ch.encode("utf-8"))
        i += 1
    return out.decode("utf-8")


def extract_strings(line: str) -> list[str]:
    return [decode_c_string(m.group(1)) for m in re.finditer(r'"((?:[^"\\]|\\.)*)"', line)]


def parse_sagas(src: str) -> tuple[int, list[dict]]:
    ver_m = re.search(r"#define\s+SAGAS_BUILTIN_VER\s+(\d+)", src)
    builtin_ver = int(ver_m.group(1)) if ver_m else 460

    # 1) Parse all static const SagaTitle S_XXX[] = { ... };
    arrays: dict[str, list[dict]] = {}
    arr_pat = re.compile(
        r"static\s+const\s+SagaTitle\s+(S_[A-Z0-9_]+)\s*\[\s*\]\s*=\s*\{(.*?)\};",
        re.DOTALL,
    )
    for m in arr_pat.finditer(src):
        arr_name = m.group(1)
        body = m.group(2)
        titles = []
        for entry_m in re.finditer(r"\{([^\{\}]+)\}", body):
            strs = extract_strings(entry_m.group(1))
            if len(strs) >= 5:
                titles.append(
                    {
                        "imdb": strs[0],
                        "type": strs[1],
                        "title": strs[2],
                        "year": strs[3],
                        "note": strs[4],
                    }
                )
        arrays[arr_name] = titles

    # 2) Parse static const SagaDef SAGAS[] = { ... };
    sagas_m = re.search(
        r"static\s+const\s+SagaDef\s+SAGAS\s*\[\s*\]\s*=\s*\{(.*?)\};",
        src,
        re.DOTALL,
    )
    if not sagas_m:
        raise RuntimeError("Could not locate SAGAS[] array in sagas_catalog.c")

    sagas: list[dict] = []
    for entry_m in re.finditer(r"\{([^\{\}]+)\}", sagas_m.group(1)):
        chunk = entry_m.group(1)
        strs = extract_strings(chunk)
        cat_m = re.search(r"(SAGA_CAT_[A-Z]+)", chunk)
        ref_m = re.search(r"ARR_LEN\((S_[A-Z0-9_]+)\)", chunk)
        if len(strs) < 4 or not cat_m or not ref_m:
            continue
        arr_name = ref_m.group(1)
        if arr_name not in arrays or not arrays[arr_name]:
            raise RuntimeError(f"Missing or empty title array {arr_name}")
        sagas.append(
            {
                "id": strs[0],
                "name": strs[1],
                "subtitle": strs[2],
                "heroImdb": strs[3],
                "category": CAT_MAP[cat_m.group(1)],
                "titles": arrays[arr_name],
            }
        )

    return builtin_ver, sagas


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--version", type=int, default=0, help="Override catalog version number")
    ap.add_argument("--out", type=Path, default=OUT_JSON)
    args = ap.parse_args()

    src = SRC_C.read_text(encoding="utf-8")
    builtin_ver, sagas = parse_sagas(src)
    ver = args.version if args.version > 0 else builtin_ver
    total_titles = sum(len(s["titles"]) for s in sagas)

    payload = {
        "version": ver,
        "sagas": sagas,
    }
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(
        json.dumps(payload, ensure_ascii=False, separators=(",", ":")) + "\n",
        encoding="utf-8",
    )
    barbie = next((s for s in sagas if s["id"] == "barbie"), None)
    print(
        f"Exported {args.out}: version={ver}, sagas={len(sagas)}, "
        f"total_titles={total_titles}, barbie={len(barbie['titles']) if barbie else 0}, "
        f"bytes={args.out.stat().st_size}"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
