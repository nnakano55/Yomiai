#!/usr/bin/env bash
# Builds the project and opens the duel in its own window, without the editor.
# Run it again after a code change: it closes the window it opened last time.
# Extra arguments go to the build. Set UE_ROOT if the engine is somewhere else.
set -euo pipefail

project_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
project="$project_dir/Yomiai.uproject"
engine="${UE_ROOT:-/media/Unreal/5.9.0}/Engine"
pid_file="$project_dir/Saved/play.pid"
log="$project_dir/Saved/Logs/play.log"

command_line() { { tr '\0' ' ' < "/proc/$1/cmdline"; } 2>/dev/null || true; }

# Close the last duel window, but only if that process is still ours.
if [[ -f "$pid_file" ]]; then
	old="$(cat "$pid_file")"
	if [[ "$old" =~ ^[0-9]+$ && "$(command_line "$old")" == *"$project"*" -game "* ]]; then
		kill "$old" || true
		for _ in {1..50}; do
			kill -0 "$old" 2>/dev/null || break
			sleep 0.1
		done
		if kill -0 "$old" 2>/dev/null; then
			echo "The last duel window did not close. Close it, then run this again." >&2
			exit 1
		fi
	fi
	rm -f "$pid_file"
fi

# Building while the editor uses the project can break the open editor.
for pid in $(pgrep -f UnrealEditor || true); do
	if [[ "$(command_line "$pid")" == *Yomiai.uproject* ]]; then
		echo "Unreal has this project open (process $pid). Close it first." >&2
		exit 1
	fi
done

# -NoUBA: Unreal Build Accelerator can fail on Linux with "cross-process rename-while-open".
"$engine/Build/BatchFiles/Linux/Build.sh" YomiaiEditor Linux Development \
	-Project="$project" -WaitMutex -NoUBA "$@"

mkdir -p "$(dirname "$log")"
setsid "$engine/Binaries/Linux/UnrealEditor" "$project" -game -windowed -ResX=1600 -ResY=900 \
	> "$log" 2>&1 < /dev/null &
echo $! > "$pid_file"
echo "The duel is opening. Log: $log"
