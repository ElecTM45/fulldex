#!/usr/bin/env bash
# Builds FullDex Lite for Android: the GBA player and the game list only, with the fewest
# permissions (tools/android/lite/AndroidManifest.xml). It needs no ROM: the DS games' tables are
# the synthetic ones of tests/native_smoke.py, so DS games are not supported in this app.
#
#   tools/android/build_lite.sh
#
# Needs what tools/android/build_all.sh needs (Android SDK in $ANDROID_SDK, SDL2 in
# build-android-deps/), and in ~/pokemon-gba-wide (or $GBAW_WORK) mGBA at gba/patches/mgba.commit with
# gba/patches/mgba-wide.patch applied (mgba/) and gba/wide-patches (build/patches/).
# SSR_ANDROID_KEY: the signing key, made on the first build. Keep it, and never commit it.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../.."
HERE="$PWD"
SDK="${ANDROID_SDK:-$HOME/android-sdk}"
NDK="$SDK/ndk/27.2.12479018"
BT="$SDK/build-tools/34.0.0"
JAR="$SDK/platforms/android-34/android.jar"
KEY="${SSR_ANDROID_KEY:-$HOME/.config/pokemon-ds-wide/android-signing-key.json}"
ICON="${SSR_ANDROID_ICON:-$HERE/tools/appimage/ssrecomp-setup.png}"
PACKAGE="${SSR_ANDROID_PACKAGE:-io.github.electm45.fulldexlite}"
export GBAW_WORK="${GBAW_WORK:-$HOME/pokemon-gba-wide}"
# JDK 17 when it is there: build-tools 34's d8 fails on newer javac's classes (MethodParameters).
if [ -x /usr/lib/jvm/java-17-openjdk-amd64/bin/javac ]; then
    export JAVA_HOME=/usr/lib/jvm/java-17-openjdk-amd64
    export PATH="$JAVA_HOME/bin:$PATH"
fi
ABI="${SSR_ANDROID_ABI:-arm64-v8a}"   # x86_64: for the Android emulator
DEPS="$HERE/build-android-deps"
SDL="$DEPS/SDL2-2.32.10"
OUT="$HERE/build-android-lite"
[ "$ABI" = arm64-v8a ] || OUT="$OUT-$ABI"
mkdir -p "$OUT/lib" "$(dirname "$KEY")"

python3 tests/native_smoke.py --build-dir "$OUT/tables" --fixture-only
GEN="$OUT/tables/generated fixtures with spaces"
ARGS=(-G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake"
      -DANDROID_ABI="$ABI" -DANDROID_PLATFORM=android-24 -DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON
      -DCMAKE_SHARED_LINKER_FLAGS="-Wl,-z,max-page-size=16384 -Wl,-z,common-page-size=16384")
cmake -S "$SDL" -B "$DEPS/build-sdl2-$ABI" "${ARGS[@]}" -DCMAKE_INSTALL_PREFIX="$DEPS/sdl2-$ABI" -DSDL_STATIC=OFF -DSDL_TEST=OFF >/dev/null
ninja -C "$DEPS/build-sdl2-$ABI" install >/dev/null
cmake -S . -B "$OUT/native" "${ARGS[@]}" -DSDL2_DIR="$DEPS/sdl2-$ABI/lib/cmake/SDL2" \
    -DSSR_JIT=ON -DSSR_PC_ALL_GAMES=ON -DSSR_PNG=OFF -DSSR_GPU3D=ON -DSSR_PORTABLE_X86=ON -DSSR_GENERATED_DIR="$GEN" \
    -DSSR_GBA_DIR="$HERE/gba" -DGBAW_WORK="$GBAW_WORK" >/dev/null
ninja -C "$OUT/native" ssrecomp
STRIP="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip"
"$STRIP" -o "$OUT/lib/libmain.so" "$OUT/native/libmain.so"
"$STRIP" -o "$OUT/lib/libSDL2.so" "$DEPS/sdl2-$ABI/lib/libSDL2.so"

W="$OUT/skeleton"
rm -rf "$W"
mkdir -p "$W/classes" "$W/dex" "$W/java"
# The app's Java code, with Lite's own Updates and NowPlaying and without the notification listener.
cp -r tools/android/allgames/java/. "$W/java/"
rm "$W/java/io/github/mamesj/pokemonds/NowPlayingListener.java"
cp -r tools/android/lite/java/. "$W/java/"
# The icon: the picture as it is for Android 7 and older, and an adaptive icon for Android 8 on
# (mipmap-anydpi-v26), whose launchers cut it to their own shape (a circle on a Pixel). Without
# one, the square picture was shrunk inside a white circle. Its one layer is the picture at 70% of
# the layer's width with its edges carried outwards, so the shape is filled and the middle of the
# picture is what shows (SSR_ANDROID_ICON_FILL to change the 70%).
for d in mdpi:48:108 hdpi:72:162 xhdpi:96:216 xxhdpi:144:324 xxxhdpi:192:432; do
    IFS=: read -r dens legacy layer <<< "$d"
    mkdir -p "$W/res/mipmap-$dens"
    python3 - "$ICON" "$W/res/mipmap-$dens" "$legacy" "$layer" "${SSR_ANDROID_ICON_FILL:-0.7}" <<'PY'
import sys
from PIL import Image
src, out, legacy, layer, fill = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4]), float(sys.argv[5])
im = Image.open(src).convert('RGB')
side = min(im.size)   # the middle square of the picture
im = im.crop(((im.width - side) // 2, (im.height - side) // 2, (im.width + side) // 2, (im.height + side) // 2))
im.resize((legacy, legacy), Image.LANCZOS).save(out + '/ic_launcher.png', optimize=True)
s = max(1, round(layer * fill))
# (Its outer 4% left out: a picture's own rounded corners or border would be carried outwards.)
i = side * 4 // 100
pic = im.crop((i, i, side - i, side - i)).resize((s, s), Image.LANCZOS)
o = (layer - s) // 2
bg = Image.new('RGB', (layer, layer))
# The edges carried outwards: each row's end pixels to the sides, then the top and bottom rows.
for y in range(s):
    bg.paste(pic.getpixel((0, y)), (0, o + y, o, o + y + 1))
    bg.paste(pic.getpixel((s - 1, y)), (o + s, o + y, layer, o + y + 1))
bg.paste(pic, (o, o))
top, bottom = bg.crop((0, o, layer, o + 1)), bg.crop((0, o + s - 1, layer, o + s))
for y in range(o):
    bg.paste(top, (0, y))
for y in range(o + s, layer):
    bg.paste(bottom, (0, y))
bg.save(out + '/ic_launcher_background.png', optimize=True)
PY
done
mkdir -p "$W/res/mipmap-anydpi-v26"
cat > "$W/res/mipmap-anydpi-v26/ic_launcher.xml" <<'XML'
<?xml version="1.0" encoding="utf-8"?>
<adaptive-icon xmlns:android="http://schemas.android.com/apk/res/android">
    <background android:drawable="@mipmap/ic_launcher_background" />
    <foreground android:drawable="@android:color/transparent" />
</adaptive-icon>
XML
"$BT/aapt2" compile --dir "$W/res" -o "$W/res.zip"
"$BT/aapt2" link -o "$W/base.apk" -I "$JAR" --manifest tools/android/lite/AndroidManifest.xml \
    --rename-manifest-package "$PACKAGE" --min-sdk-version 24 --target-sdk-version 34 "$W/res.zip"
javac -encoding UTF-8 -nowarn --release 11 -cp "$JAR" -d "$W/classes" $(find "$SDL/android-project/app/src/main/java" "$W/java" -name '*.java')
"$BT/d8" --release --min-api 24 --lib "$JAR" --output "$W/dex" $(find "$W/classes" -name '*.class')
(cd "$W/dex" && zip -q -X "$W/base.apk" classes.dex)

APK="$OUT/fulldex-lite-android.apk"
python3 - "$W/base.apk" "$KEY" "$APK" "lib/$ABI/libSDL2.so=$OUT/lib/libSDL2.so" "lib/$ABI/libmain.so=$OUT/lib/libmain.so" \
    "assets/LICENSE.txt=$HERE/LICENSE" "assets/LICENSE-Noto.txt=$HERE/LICENSE-Noto.txt" \
    "assets/FONT-LICENSES.txt=$HERE/frontend/fonts/FONT-LICENSES.txt" "assets/LICENSE-mGBA.txt=$GBAW_WORK/mgba/LICENSE" <<'PY'
import sys
sys.path.insert(0, 'tools/android')
import apk
apk.build_files(sys.argv[1], [tuple(a.split('=', 1)) for a in sys.argv[4:]], sys.argv[2], sys.argv[3])
PY
python3 tools/android/check_native_alignment.py "$APK"
"$BT/apksigner" verify "$APK" && echo "signature: ok"
"$BT/aapt2" dump permissions "$APK"
ls -l "$APK"
