#!/bin/bash
# Build the A-01 Generator on this Mac and install it.
#   ./build.sh          build app + VST3 + AU, install the plugins, put the app next to this script
# Needs (once): xcode-select --install   and   pip3 install cmake ninja
# The first build also downloads JUCE (about 100 MB) and takes 5-10 minutes; later builds take about a minute.
set -e
cd "$(dirname "$0")"

# pip puts cmake/ninja next to python3; make sure that folder is on PATH
PYBIN="$(dirname "$(python3 -c 'import sys; print(sys.executable)')")"
export PATH="$PATH:$PYBIN:$HOME/Library/Python/3.12/bin:/opt/homebrew/bin:/usr/local/bin"

xcode-select -p >/dev/null 2>&1 || { echo "Apple command-line tools missing. Run: xcode-select --install"; exit 1; }
command -v cmake >/dev/null || { echo "cmake missing. Run: pip3 install cmake ninja"; exit 1; }
GEN=()
command -v ninja >/dev/null && GEN=(-G Ninja)

echo "== configure"
cmake -B build "${GEN[@]}" ${A01_CMAKE_EXTRA:-} -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="$(uname -m)" >build-config.log 2>&1 \
  || { tail -30 build-config.log; echo "configure failed (full log: build-config.log)"; exit 1; }

echo "== build"
if ! cmake --build build --config Release --parallel --target ${A01_TARGETS:-A01_Standalone A01_VST3 A01_AU} >build.log 2>&1; then
  grep -E "error" build.log | head -20; echo "build failed (full log: build.log)"; exit 1
fi

ART=build/A01_artefacts/Release
echo "== install"
mkdir -p "$HOME/Library/Audio/Plug-Ins/VST3" "$HOME/Library/Audio/Plug-Ins/Components"
for pair in "VST3/A-01 Generator.vst3|$HOME/Library/Audio/Plug-Ins/VST3" "AU/A-01 Generator.component|$HOME/Library/Audio/Plug-Ins/Components" "Standalone/A-01 Generator.app|$PWD"; do
  src="$ART/${pair%%|*}"; dst="${pair##*|}/$(basename "${pair%%|*}")"
  [ -e "$src" ] || { echo "   (not built: $src)"; continue; }
  rm -rf "$dst"; cp -R "$src" "$dst"
  codesign --force --deep -s - "$dst" >/dev/null 2>&1 || true
  echo "   $dst"
done
killall -9 AudioComponentRegistrar >/dev/null 2>&1 || true   # make Logic/GarageBand rescan the AU
echo "== done. Open: \"$PWD/A-01 Generator.app\""
