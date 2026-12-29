#!/usr/bin/env bash
# Builds the mod on Linux, macOS or WSL and packs the zip players install.
#   pip install ziglang            (the compiler)
#   ./build.sh [folder of DirtTownModLoader]     (cloned into build/ when left out)
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build/obj
LOADER="${1:-build/DirtTownModLoader}"
if [ ! -d "$LOADER" ]; then
  git clone -q https://github.com/veilednet/DirtTownModLoader.git "$LOADER"
  git -C "$LOADER" checkout -q 472522c17e86c8c0b9f26bf5428319e346b4a37b   # the version 1.0.0 was built with
fi
LOADER="$(cd "$LOADER" && pwd)"; I="$LOADER/third_party/imgui-1.92.9-docking"
CC=(python3 -m ziglang c++ -target x86_64-windows-gnu -O2 -DNDEBUG -std=c++20 -w "-I$I" "-I$LOADER/sdk" "-DIMGUI_USER_CONFIG=\"$LOADER/sdk/imconfig_game.h\"")
for f in imgui imgui_draw imgui_tables imgui_widgets; do
  [ -f "build/obj/$f.o" ] || "${CC[@]}" -c "$I/$f.cpp" -o "build/obj/$f.o"
done
rm -rf build/pkg build/chat_window.zip; mkdir -p build/pkg/mods/chat_window
"${CC[@]}" -shared -s src/chat_window.cpp build/obj/*.o -luser32 -o build/chat_window.dll
cp build/chat_window.dll mod/* build/pkg/mods/chat_window/
python3 -c "import shutil; shutil.make_archive('build/chat_window', 'zip', 'build/pkg', 'mods')"
echo "build/chat_window.zip is ready"
