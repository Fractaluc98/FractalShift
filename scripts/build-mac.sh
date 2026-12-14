#!/bin/bash
# FractalShift: build and install on this Mac (VST3), then open Ableton.
# Nothing is deleted: old plugin versions and old build folders go to the Trash.
set -euo pipefail

WORK="$HOME/Library/Caches/FractalShiftBuild"
VST3_DIR="$HOME/Library/Audio/Plug-Ins/VST3"
STAMP=$(date +%Y%m%d-%H%M%S)
mkdir -p "$WORK" "$VST3_DIR"
cd "$WORK"

echo "== 1/5 Xcode Command Line Tools"
if ! xcode-select -p >/dev/null 2>&1; then
  xcode-select --install || true
  echo ">> Bitte die Installation im Fenster bestaetigen und danach den Befehl noch einmal ausfuehren."
  exit 1
fi

echo "== 2/5 CMake"
if command -v cmake >/dev/null 2>&1; then
  CMAKE=cmake
else
  if [ ! -x "$WORK/cmake/CMake.app/Contents/bin/cmake" ]; then
    curl -fL# -o cmake.tar.gz https://github.com/Kitware/CMake/releases/download/v3.31.6/cmake-3.31.6-macos-universal.tar.gz
    mkdir -p cmake && tar -xzf cmake.tar.gz -C cmake --strip-components 1
  fi
  CMAKE="$WORK/cmake/CMake.app/Contents/bin/cmake"
fi

echo "== 3/5 Quellcode holen"
if [ ! -f JUCE/CMakeLists.txt ]; then
  git clone --depth 1 --branch 8.0.4 https://github.com/juce-framework/JUCE.git JUCE
fi
if [ -d src ]; then mv src "$HOME/.Trash/FractalShift-src-$STAMP"; fi
git clone --depth 1 https://github.com/Fractaluc98/FractalShift.git src

echo "== 4/5 Bauen (dauert ein paar Minuten)"
"$CMAKE" -S src -B src/build -DJUCE_DIR="$WORK/JUCE" -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="$(uname -m)" >/dev/null
"$CMAKE" --build src/build --target FractalShift_VST3 --parallel "$(sysctl -n hw.ncpu)"
NEW="src/build/FractalShift_artefacts/Release/VST3/FractalShift.vst3"
test -d "$NEW"

echo "== 5/5 Installieren"
if [ -d "$VST3_DIR/FractalShift.vst3" ]; then
  mv "$VST3_DIR/FractalShift.vst3" "$HOME/.Trash/FractalShift-alt-$STAMP.vst3"
  echo "   alte Version liegt im Papierkorb"
fi
cp -R "$NEW" "$VST3_DIR/"
xattr -dr com.apple.quarantine "$VST3_DIR/FractalShift.vst3" 2>/dev/null || true
echo ">> FractalShift installiert: $VST3_DIR/FractalShift.vst3"

APP=$(ls -d /Applications/Ableton\ Live\ 12*.app 2>/dev/null | head -1 || true)
if [ -n "$APP" ]; then open "$APP"; fi
