#!/usr/bin/env bash
# Run ./build.sh first. The chat's own logic is tested directly; then the built DLL runs in a small stand-in for the
# game (real window, real Dear ImGui, simulated Steam and loader) under Wine.
#   needs g++, wine, xvfb and two TTF fonts (FONT and FONT_BOLD)
#   ./test/run.sh [folder of DirtTownModLoader]
set -euo pipefail
cd "$(dirname "$0")/.."
LOADER="$(cd "${1:-build/DirtTownModLoader}" && pwd)"; I="$LOADER/third_party/imgui-1.92.9-docking"
FONT="${FONT:-/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf}"
FONT_BOLD="${FONT_BOLD:-/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf}"
mkdir -p build/run
g++ -std=c++20 -g -fsanitize=address,undefined test/core_test.cpp -o build/core_test && build/core_test
CC=(python3 -m ziglang c++ -target x86_64-windows-gnu -O1 -std=c++20 -w "-I$I" "-I$LOADER/sdk" "-DIMGUI_USER_CONFIG=\"$LOADER/sdk/imconfig_game.h\"")
"${CC[@]}" -shared test/steam_mock.cpp -o build/run/steam_api64.dll -Wl,--out-implib,build/run/steam_api64.lib
"${CC[@]}" -shared test/loader_mock.cpp -o build/run/version.dll
"${CC[@]}" test/game.cpp build/obj/*.o build/run/steam_api64.lib -luser32 -limm32 -o build/run/game.exe
cp build/chat_window.dll build/run/; cp "$FONT" build/run/r.ttf; cp "$FONT_BOLD" build/run/b.ttf
cd build/run
for mode in "" late broken; do
  env -i HOME="$HOME" PATH="$PATH" WINEPREFIX="$PWD/wine" WINEDEBUG=-all "WINEDLLOVERRIDES=version=n,b;mscoree=;mshtml=" \
    timeout 180 xvfb-run -a wine game.exe $mode
done
