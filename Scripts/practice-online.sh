#!/usr/bin/env bash
# Starts a room server on this computer and a CPU opponent in a room, for trying online play alone.
# Then press O in the game, 2, and type the code this prints. Ctrl+C stops both.
#   Scripts/practice-online.sh          No delay.
#   Scripts/practice-online.sh 60 10    60 ms each way, plus up to 10 ms at random.
set -euo pipefail

project_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build="${TMPDIR:-/tmp}/duel-practice-$UID"
sim="$project_dir/Source/DuelSim"

mkdir -p "$build"
"${CXX:-c++}" -std=c++20 -O2 -I"$sim/Public" -o "$build/room_bot" "$project_dir/Tests/RoomBot.cpp" \
	"$sim"/Private/Duel{Room,Online,Lockstep,Sim,Cpu}.cpp

python3 "$project_dir/Server/room_server.py" --host 127.0.0.1 --delay-ms "${1:-0}" --jitter-ms "${2:-0}" &
server=$!
trap 'kill "$server" 2>/dev/null || true' EXIT
sleep 0.5
kill -0 "$server" 2>/dev/null || { echo "The room server did not start. Is one already running?" >&2; exit 1; }

"$build/room_bot" new
