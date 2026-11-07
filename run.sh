#!/usr/bin/env bash
set -e

DIR="$(cd "$(dirname "$0")" && pwd)"

cmake -S "$DIR" -B "$DIR/build" -DCMAKE_BUILD_TYPE=Release
cmake --build "$DIR/build" -j"$(nproc)"

echo ""
echo "--- ProceduralRT ---"
echo "WASD=move  Mouse=look  Space=jump  F=flashlight  Tab=editor  F5=playtest"
echo ""

cd "$DIR"
exec "$DIR/build/ProceduralRT" "$@"
