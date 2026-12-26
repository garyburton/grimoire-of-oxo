#!/usr/bin/env bash
# Fidelity check: the firmware's host build vs the browser app's own engine and games
# (reference/grimoire-of-oxo-48k.html, run by app/tests/browser-engine.mjs under node).
#   ./app/tests/verify.sh            (needs node, python3, and a host build: ./build.sh --host)
# Scenarios: the defaults; every slider changed; Bind the Spell on; and the beeper's samples
# against the browser's Beeper for 23 steps.
set -euo pipefail
cd "$(dirname "$0")/../.."
HOST=app/build/host/oxo_host
[ -x "$HOST" ] || { echo "build the host first: ./build.sh --host"; exit 1; }
command -v node >/dev/null || { echo "node is needed for the browser engine"; exit 1; }
command -v python3 >/dev/null || { echo "python3 is needed"; exit 1; }
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
FAILS=0

scenario() {   # name, host script (with @LOG@), cfg JSON (without steps)
    local name=$1 script=$2 cfg=$3
    printf '%s\n' "$script" | sed "s#@LOG@#$TMP/${name}_c.txt#" > "$TMP/$name.txt"
    if ! "$HOST" "$TMP/$name.txt" "$TMP" > "$TMP/$name.out" 2>&1; then
        echo "FAIL $name: the host script failed"; grep -v '^  ok' "$TMP/$name.out" | tail -8; FAILS=$((FAILS + 1)); return
    fi
    local n
    n=$(wc -l < "$TMP/${name}_c.txt")
    python3 - "$cfg" "$TMP/$name.json" "$n" <<'EOF'
import json, sys
c = json.loads(sys.argv[1]); c['steps'] = int(sys.argv[3]); json.dump(c, open(sys.argv[2], 'w'))
EOF
    node app/tests/browser-engine.mjs "$TMP/$name.json" > "$TMP/${name}_js.txt"
    if diff -q "$TMP/${name}_c.txt" "$TMP/${name}_js.txt" > /dev/null; then
        echo "  ok $name: $n steps identical to the browser's engine and games"
    else
        echo "FAIL $name: differs from the browser's engine and games"
        diff "$TMP/${name}_c.txt" "$TMP/${name}_js.txt" | head -6
        FAILS=$((FAILS + 1))
    fi
}

scenario defaults '# defaults: tempo 112, cunning 60%, hits 10, mark 1, notes 8, disc 2
wait 600
seed 12345
logreset
tap PLAY
wait 27000
tap PLAY
wait 50
dumplog @LOG@' '{"seed":12345,"bpm":112,"skill":60,"keep":10,"rate":1,"keepm":8,"rate4":2,"locked":false}'

scenario sliders '# every slider changed: tempo 140, cunning 100, hits 6, mark 2, notes 4, disc 3
wait 600
turn SELECT 28
turn ALGO 40
turn K1 1
turn K2 1
turn K3 -4
turn K4 -4
seed 777
logreset
tap PLAY
wait 12000
tap PLAY
wait 50
dumplog @LOG@' '{"seed":777,"bpm":140,"skill":100,"keep":6,"rate":2,"keepm":4,"rate4":3,"locked":false}'

scenario bound '# Bind the Spell: the games go on, the pattern stays empty
wait 600
seed 424242
tap GLO
logreset
tap PLAY
wait 16000
tap PLAY
wait 50
dumplog @LOG@' '{"seed":424242,"bpm":112,"skill":60,"keep":10,"rate":1,"keepm":8,"rate4":2,"locked":true}'

# the beeper: the firmware's samples against the browser's Beeper.render for 23 steps (the first 3 s)
cat > "$TMP/audio.txt" <<EOF
wait 600
seed 12345
wav play.wav
tap PLAY
wait 3000
wavstop
tap PLAY
wait 50
EOF
if ! "$HOST" "$TMP/audio.txt" "$TMP" > "$TMP/audio.out" 2>&1; then
    echo "FAIL audio: the host script failed"; tail -5 "$TMP/audio.out"; FAILS=$((FAILS + 1))
else
    cat > "$TMP/audio.json" <<EOF
{"seed":12345,"bpm":112,"skill":60,"keep":10,"rate":1,"keepm":8,"rate4":2,"locked":false,"steps":23,"audio":"$TMP/js_aud.f32"}
EOF
    node app/tests/browser-engine.mjs "$TMP/audio.json" > /dev/null
    if python3 - "$TMP/play.wav" "$TMP/js_aud.f32" <<'EOF'
import struct, sys, wave
w = wave.open(sys.argv[1])
c = struct.unpack('<' + 'h' * (w.getnframes() * 2), w.readframes(w.getnframes()))[0::2]
data = open(sys.argv[2], 'rb').read()
j = struct.unpack('<' + 'f' * (len(data) // 4), data)
n = min(len(c), len(j))
c = c[:n]; j = j[:n]
scale = sum(a * b for a, b in zip(c, j)) / sum(b * b for b in j)
res = [abs(a - scale * b) for a, b in zip(c, j)]
maxv = max(abs(a) for a in c)
mean = sum(res) / n
within = sum(1 for r in res if r <= 2.0) / n
print(f"  ok audio: {n} samples vs the browser's Beeper: max {maxv:.0f} LSB, residual mean {mean:.2f} LSB, {within*100:.2f}% within 2 LSB")
sys.exit(0 if mean < 0.02 * maxv and within > 0.995 else 1)
EOF
    then :; else echo "FAIL audio: the firmware's samples differ from the browser's Beeper"; FAILS=$((FAILS + 1)); fi
fi

if [ "$FAILS" = 0 ]; then
    echo "verify: all good"
else
    echo "verify: $FAILS failed"
    exit 1
fi
