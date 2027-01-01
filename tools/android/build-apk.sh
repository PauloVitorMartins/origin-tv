#!/bin/bash
# The Android APK (Linux or WSL), after tools/android/build-deps.sh and tools/build-engine.sh android-<abi>:
#   tools/android/build-apk.sh            release: <appid>_<ver>_android-arm64.apk and _android-armv7.apk, one per CPU type,
#                                         and _android.apk with both, the only file that installed 2.1.2 and older apps recognise
#   tools/android/build-apk.sh --dev      dev build (SB_* test settings from the launch intent), + x86 for the emulator
#   --clean                               compile everything again (always for a release)
# Every build is signed with the release key ($ORIGIN_BUILD/keys/android-release.jks, made on the first run): an
# update only installs over an APK signed with the same key, so that file must never be lost.
set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/../paths.sh"
OB="$ORIGIN_BUILD"; SDK="${ANDROID_HOME:-$HOME/android-sdk}"; BA="$BUILD_ROOT/android"
DEV=0; CLEAN=""; for a in "$@"; do case "$a" in --dev) DEV=1;; --clean) CLEAN=--clean;; esac; done
if [ $DEV = 1 ]; then ABIS="${ABIS:-arm64-v8a armeabi-v7a x86}"; else ABIS="${ABIS:-arm64-v8a armeabi-v7a}"; fi
VER="${SB_VERSION:-$(cat "$ROOT/VERSION")}"   # SB_VERSION=x.y.z: another version (the updater test builds a newer one)
APPID="${APPID:-io.github.paulovitormartins.origin}"; mkdir -p "$BA"; APPINFO="$BA/appinfo.json"
sed "s/\"version\": \"0.0.0\"/\"version\": \"$VER\"/" "$ROOT/packaging/webos/appinfo.json" > "$APPINFO"

bash "$ROOT/tools/build.sh" android $ABIS $CLEAN

# ---- the Gradle project, staged outside the repo ----
G="$BA/gradle"; mkdir -p "$G"
rm -rf "$G/app/src" "$G/app/build/sdl-java"; mkdir -p "$G/app"
P="$ROOT/packaging/android"; cp -r "$P/settings.gradle" "$P/build.gradle" "$P/gradle.properties" "$G/"
cp "$P/app/build.gradle" "$P/app/proguard-rules.pro" "$G/app/"; cp -r "$P/app/src" "$G/app/"
mkdir -p "$G/app/build"; cp -r "$AB/deps/sdl-java" "$G/app/build/sdl-java"
for ABI in $ABIS; do J="$G/app/src/main/jniLibs/$ABI"; mkdir -p "$J"; cp "$BA/out/$ABI"/{libmain.so,libSDL2.so,libcurl.so} "$J/"
  BUILD_ROOT="$BUILD_ROOT" bash "$ROOT/tools/build-seek-preview.sh" "android-$ABI" "$J"
  [ -f "$BA/out/$ABI/libsbengine.so" ] && cp "$BA/out/$ABI/libsbengine.so" "$J/"; done
mkdir -p "$G/app/src/main/assets/licenses"
cp "$ROOT/third_party/licenses/"{seek-preview-SOURCE,ffmpeg-LGPL-2.1}.txt "$G/app/src/main/assets/licenses/"
A="$G/app/src/main/assets/app"; mkdir -p "$A"; python3 "$ROOT/tools/i18n-check.py" --stage-assets "$A/assets"; cp "$APPINFO" "$A/appinfo.json"
# the launcher icon (from the app's 256 px icon, as on Windows and the Mac: every size a reduction, never an enlargement)
# and the TV banner (the logo)
python3 - "$ROOT" "$G/app/src/main/res" <<'PY'
import sys, os, math
from PIL import Image, ImageDraw
root, res = sys.argv[1], sys.argv[2]

def obsidian_canvas(w, h):
    """Full-bleed studio obsidian canvas with subtle zenith spotlight bloom (zero transparent edges for Fire TV)."""
    b = Image.new('RGBA', (w, h), (5, 5, 7, 255))
    px = b.load()
    for yy in range(h):
        dy = (yy - h * 0.14) / (h * 0.88)
        for xx in range(w):
            dx = (xx - w * 0.50) / (w * 0.52)
            g = math.exp(-(dx * dx + dy * dy) * 1.40)
            r = min(255, int(5 + 22 * g))
            gr = min(255, int(5 + 22 * g))
            bl = min(255, int(8 + 29 * g))
            px[xx, yy] = (r, gr, bl, 255)
    return b

orb = Image.open(os.path.join(root, 'assets/splashicon.png')).convert('RGBA')
orb = orb.crop(orb.getchannel('A').getbbox())

# 1) Full-bleed square launcher icons (Fire TV / legacy Android TV tiles — generous safe margin so CP is never cropped!)
#    and circular roundIcon variants
for d, s in (('mdpi', 48), ('hdpi', 72), ('xhdpi', 96), ('xxhdpi', 144), ('xxxhdpi', 192)):
    os.makedirs(f'{res}/mipmap-{d}', exist_ok=True)
    sq = obsidian_canvas(s, s)
    o = max(1, round(s * 0.56))
    k_fit = min(o / orb.width, o / orb.height)
    rw, rh = max(1, round(orb.width * k_fit)), max(1, round(orb.height * k_fit))
    sq.alpha_composite(orb.resize((rw, rh), Image.LANCZOS), ((s - rw) // 2, (s - rh) // 2))
    sq.convert('RGB').save(f'{res}/mipmap-{d}/ic_launcher.png')

    # Circular roundIcon
    rnd = obsidian_canvas(s, s)
    o_r = max(1, round(s * 0.54))
    k_r = min(o_r / orb.width, o_r / orb.height)
    rrw, rrh = max(1, round(orb.width * k_r)), max(1, round(orb.height * k_r))
    rnd.alpha_composite(orb.resize((rrw, rrh), Image.LANCZOS), ((s - rrw) // 2, (s - rrh) // 2))
    mask = Image.new('L', (s * 4, s * 4), 0)
    ImageDraw.Draw(mask).ellipse((0, 0, s * 4 - 1, s * 4 - 1), fill=255)
    rnd.putalpha(mask.resize((s, s), Image.LANCZOS))
    rnd.save(f'{res}/mipmap-{d}/ic_launcher_round.png')

# 2) Android 8+ / Fire OS 7 & 8 adaptive icons:
#    - Full obsidian zenith radial background PNG (matches legacy square icon 1:1!)
#    - Foreground CP monogram at 44/108 (61% of the visible 72dp tile viewport -> generous breathing room, zero corner clipping!)
for d, k in (('mdpi', 1), ('hdpi', 1.5), ('xhdpi', 2), ('xxhdpi', 3), ('xxxhdpi', 4)):
    s, o = round(108 * k), round(44 * k)
    bg = obsidian_canvas(s, s)
    bg.convert('RGB').save(f'{res}/mipmap-{d}/ic_launcher_background.png')
    f = Image.new('RGBA', (s, s))
    k_fit = min(o / orb.width, o / orb.height)
    rw, rh = max(1, round(orb.width * k_fit)), max(1, round(orb.height * k_fit))
    f.alpha_composite(orb.resize((rw, rh), Image.LANCZOS), ((s - rw) // 2, (s - rh) // 2))
    f.save(f'{res}/mipmap-{d}/ic_launcher_foreground.png')

os.makedirs(f'{res}/values', exist_ok=True)
os.makedirs(f'{res}/mipmap-anydpi-v26', exist_ok=True)
open(f'{res}/values/ic_launcher_background.xml', 'w').write('<resources><color name="ic_launcher_background">#050507</color></resources>\n')
adaptive_xml = ('<adaptive-icon xmlns:android="http://schemas.android.com/apk/res/android">'
    '<background android:drawable="@mipmap/ic_launcher_background"/>'
    '<foreground android:drawable="@mipmap/ic_launcher_foreground"/></adaptive-icon>\n')
open(f'{res}/mipmap-anydpi-v26/ic_launcher.xml', 'w').write(adaptive_xml)
open(f'{res}/mipmap-anydpi-v26/ic_launcher_round.xml', 'w').write(adaptive_xml)

# 3) Exact Android TV / Fire TV Leanback 160dp x 90dp banner across EVERY density bucket
#    (matching exact dp scaling so Fire TV / Leanback NEVER over-scales or crops the banner!)
logo = Image.open(os.path.join(root, 'assets/logo.png')).convert('RGBA')
logo = logo.crop(logo.getchannel('A').getbbox())
banner_specs = (
    ('drawable',         160,  90),
    ('drawable-mdpi',    160,  90),
    ('drawable-tvdpi',   213, 120),
    ('drawable-hdpi',    240, 135),
    ('drawable-xhdpi',   320, 180),
    ('drawable-xxhdpi',  480, 270),
    ('drawable-xxxhdpi', 640, 360),
)
for folder, bw, bh in banner_specs:
    os.makedirs(f'{res}/{folder}', exist_ok=True)
    b = obsidian_canvas(bw, bh)
    mw, mh = int(bw * 0.78), int(bh * 0.52)
    k_fit = min(mw / logo.width, mh / logo.height)
    lw, lh = max(1, int(logo.width * k_fit)), max(1, int(logo.height * k_fit))
    b.alpha_composite(logo.resize((lw, lh), Image.LANCZOS), ((bw - lw) // 2, (bh - lh) // 2))
    b.convert('RGB').save(f'{res}/{folder}/banner.png')
PY

# ---- the signing key (once) ----
mkdir -p "$OB/keys"; KS="$OB/keys/android-release.jks"; KP="$OB/keys/android-release.pass"
if [ ! -f "$KS" ]; then
  head -c 24 /dev/urandom | base64 | tr -d '/+=' > "$KP"; chmod 600 "$KP"
  keytool -genkeypair -keystore "$KS" -storetype PKCS12 -alias stremioorigin -keyalg RSA -keysize 4096 -validity 36500 \
    -storepass "$(cat "$KP")" -keypass "$(cat "$KP")" -dname "CN=Stremio Origin" >/dev/null 2>&1
  echo "== new release key: $KS (back it up: updates need it)"
fi

# ---- Gradle ----
GV=9.9.4; GH="$AB/gradle-$GV"
if [ ! -x "$GH/bin/gradle" ]; then curl -fsSL --retry 5 --retry-all-errors --retry-delay 10 -o "$AB/gradle.zip" "https://services.gradle.org/distributions/gradle-$GV-bin.zip"
  echo "b2e9488498a2495d12f499d55c9a16fc48b1961ef051d384e13276e333de9f9b  $AB/gradle.zip" | sha256sum -c - >/dev/null; (cd "$AB" && unzip -qo gradle.zip); fi
echo "sdk.dir=$SDK" > "$G/local.properties"
cd "$G"; rm -rf app/build/outputs/apk
SB_ABIS="$ABIS" SB_APPINFO="$APPINFO" SB_KEYSTORE="$KS" SB_KEYSTORE_PASS="$(cat "$KP")" \
  "$GH/bin/gradle" --no-daemon -q assembleRelease $([ $DEV = 1 ] && echo -Pdev)
OUTS="$G/app/build/outputs/apk/release"; mkdir -p "$BA/apk"
one() {   # the Gradle output, the suffix in its release name
  [ -f "$OUTS/$1" ] || { echo "APK FAILED: no $1"; exit 1; }
  "$SDK/build-tools/37.0.0/apksigner" verify "$OUTS/$1"
  echo "signed ok"
  local n="${APPID}_${VER}_$2.apk"; cp "$OUTS/$1" "$BA/apk/$n"
  ls -l "$BA/apk/$n" | awk '{printf "%s  %.1f MB\n", $NF, $5/1048576}'; sha256sum "$BA/apk/$n" | cut -c1-64
}
if [ $DEV = 1 ]; then one app-release.apk android_dev
else
  for ABI in $ABIS; do case "$ABI" in arm64-v8a) k=arm64;; armeabi-v7a) k=armv7;; *) k=$ABI;; esac; one "app-$ABI-release.apk" "android-$k"; done
  one app-universal-release.apk android
fi
echo APK_OK
