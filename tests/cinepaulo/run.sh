#!/bin/bash
# CUSTOM_FORK: CinePaulo automated test & integrity audit suite
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
mkdir -p "$ROOT/build"

echo "== 1/4: CinePaulo C unit tests (History + Autoplay + Audio-VAD SubSync + SubTrans + >=73% Approval) =="
cc -std=c11 -D_GNU_SOURCE -DSB_BEST_PURE -DSB_SUBSYNC_VAD_PURE -DSB_SUBTRANS_PURE -Wall -Wextra -Wno-unused-parameter -O1 -g \
  -I"$ROOT/src" -I"$ROOT/third_party/cjson" \
  "$ROOT/tests/cinepaulo/cinepaulo_test.c" \
  "$ROOT/src/core/best.c" \
  "$ROOT/src/core/recs_core.c" \
  "$ROOT/src/core/subsync.c" \
  "$ROOT/src/core/subtrans.c" \
  "$ROOT/third_party/cjson/cJSON.c" \
  -lm -o "$ROOT/build/cinepaulo_test"
"$ROOT/build/cinepaulo_test"

echo "== 1b: Worker TypeScript undefined store* static guard =="
node -e '
const fs = require("fs");
const src = fs.readFileSync(process.argv[1], "utf8");
const calls = new Set([...src.matchAll(/\b(store[A-Za-z0-9_]*)\b/g)].map(m => m[1]));
for (const c of calls) {
  if (c === "store") continue;
  if (!new RegExp(`function\\s+${c}\\b`).test(src)) {
    console.error("FAIL: undefined Worker helper:", c);
    process.exit(1);
  }
}
console.log("ok   worker/src/index.ts store* helpers verified:", [...calls].filter(x => x !== "store").join(", "));
' "$ROOT/worker/src/index.ts"

echo "== 2/4: OTA Catalog (catalogs/sagas.json) integrity & sync check =="
python3 - "$ROOT" <<'PY'
import json, re, sys
from pathlib import Path

root = Path(sys.argv[1])
data = json.loads((root / "catalogs/sagas.json").read_text(encoding="utf-8"))
assert isinstance(data.get("version"), int) and data["version"] >= 470, "bad OTA version"
sagas = data.get("sagas", [])
assert len(sagas) >= 71, f"expected >= 71 sagas, got {len(sagas)}"
seen_saga_ids = set()
total = 0
for s in sagas:
    sid = s["id"]
    assert sid and sid not in seen_saga_ids, f"duplicate saga id {sid}"
    seen_saga_ids.add(sid)
    assert re.match(r"^tt\d+$", s["heroImdb"]), f"bad heroImdb in {sid}"
    assert s["category"] in (1, 2, 3, 4, 5), f"bad category in {sid}"
    seen_imdb = set()
    for t in s["titles"]:
        assert re.match(r"^tt\d+$", t["imdb"]), f"bad imdb {t['imdb']} in {sid}"
        assert t["type"] in ("movie", "series"), f"bad type {t['type']} in {sid}"
        assert t["title"].strip(), f"empty title in {sid}"
        assert t["imdb"] not in seen_imdb, f"duplicate {t['imdb']} inside saga {sid}"
        seen_imdb.add(t["imdb"])
        total += 1
barbie = next(s for s in sagas if s["id"] == "barbie")
assert len(barbie["titles"]) >= 48, f"expected >= 48 barbie titles, got {len(barbie['titles'])}"
flanagan = next(s for s in sagas if s["id"] == "flanagan")
assert len(flanagan["titles"]) >= 10, f"expected >= 10 flanagan titles, got {len(flanagan['titles'])}"
horror_n = sum(1 for s in sagas if s["category"] == 5)
assert horror_n >= 19, f"expected >= 19 horror sagas, got {horror_n}"
print(f"ok   catalogs/sagas.json v{data['version']}: {len(sagas)} sagas ({horror_n} horror), {total} titles, barbie={len(barbie['titles'])}, flanagan={len(flanagan['titles'])}, 0 duplicates")
PY

echo "== 3/4: i18n integrity =="
python3 "$ROOT/tools/i18n-check.py"

echo "== 4/4: Core regression suites (best, subs, stprof, addons, reviews, history) =="
bash "$ROOT/tests/best/rank.sh" >/dev/null
bash "$ROOT/tests/best/tags.sh" >/dev/null
bash "$ROOT/tests/best/lang.sh" >/dev/null
bash "$ROOT/tests/best/first.sh" >/dev/null
bash "$ROOT/tests/best/early.sh" >/dev/null
bash "$ROOT/tests/subs/run.sh" >/dev/null
bash "$ROOT/tests/stprof/run.sh" >/dev/null
bash "$ROOT/tests/addons/run.sh" >/dev/null
bash "$ROOT/tests/reviews/run.sh" >/dev/null
bash "$ROOT/tests/history/run.sh" >/dev/null
echo "ALL CINEPAULO & CORE TESTS PASSED!"
