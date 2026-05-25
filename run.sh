#!/usr/bin/env bash
set -e

DIR="$(cd "$(dirname "$0")" && pwd)"

mkdir -p "$DIR/build"
cd "$DIR/build"

cmake .. -DCMAKE_BUILD_TYPE=Release
make -j"$(nproc)"

echo ""
echo "--- ProceduralRT ---"
echo "WASD=move  Mouse=look  Space=jump  F=flashlight  Esc=cursor"
echo ""

./ProceduralRT "$@"
