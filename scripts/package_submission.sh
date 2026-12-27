#!/usr/bin/env bash
# Package a program for upload. It never uploads anything.
#
#   scripts/package_submission.sh                     build/program.cpp as the next chuckN
#   scripts/package_submission.sh 12                  build/program.cpp as chuck12
#   scripts/package_submission.sh 12 path/to/file.cpp another program as chuck12
#
# Writes submissions/YYYYMMDD_HHMM_chuckN/ with program.cpp and submission.json.
# The time is Eastern on both machines.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT_DIR="$ROOT/submissions"

if [[ $# -gt 2 ]]; then
  echo "Usage: $0 [N] [PROGRAM.cpp]" >&2
  exit 1
fi

PROGRAM="${2:-$ROOT/build/program.cpp}"
if [[ ! -f "$PROGRAM" ]]; then
  echo "Error: $PROGRAM not found" >&2
  exit 1
fi

mkdir -p "$OUT_DIR"
if [[ $# -gt 0 ]]; then
  N="${1#chuck}"
  if [[ ! "$N" =~ ^[1-9][0-9]*$ ]]; then
    echo "Error: expected a number such as 12 or chuck12, got $1" >&2
    exit 1
  fi
else
  LATEST="$(
    find "$OUT_DIR" -maxdepth 1 -type d -name '*_chuck*' \
      | sed -nE 's/^.*_chuck([0-9]+)$/\1/p' \
      | sort -n \
      | tail -n 1
  )"
  N=$(( ${LATEST:-0} + 1 ))
fi
NAME="chuck$N"

EXISTING="$(find "$OUT_DIR" -maxdepth 1 -type d -name "*_$NAME")"
if [[ -n "$EXISTING" ]]; then
  echo "Error: $NAME is already packaged at $EXISTING" >&2
  exit 1
fi

TMP="$(mktemp -d "$OUT_DIR/.packaging.XXXXXX")"
trap 'rm -rf "$TMP"' EXIT
cp "$PROGRAM" "$TMP/program.cpp"
# Same JSON as the kit's "ants submission", which only runs inside its container.
python3 - "$TMP" "$NAME" <<'PYTHON'
import hashlib, json, pathlib, re, sys

folder, name = pathlib.Path(sys.argv[1]), sys.argv[2]
source = (folder / "program.cpp").read_bytes()
try:
    program = source.decode("utf-8")
except UnicodeDecodeError:
    sys.exit("Error: the program is not valid UTF-8")
def defines_step(text):
    return re.search(r"\bstep\s*\(", text) is not None

if not defines_step(program):
    # The short build may give step() another name with a #define, so look again after preprocessing.
    import shutil, subprocess
    cpp = shutil.which("clang") or shutil.which("cc") or shutil.which("cpp")
    expanded = None
    if cpp:
        done = subprocess.run([cpp, "-E", "-P", "-x", "c++", str(folder / "program.cpp")], capture_output=True, text=True)
        if done.returncode == 0:
            expanded = done.stdout
    if expanded is None or not defines_step(expanded):
        sys.exit("Error: the program does not define step()")
if len(source) > 100_000:
    sys.exit(f"Error: the program is {len(source)} bytes, over the 100000 limit")

data = {"language": "cpp", "program": program, "title": name}
packed = (json.dumps(data, ensure_ascii=False, separators=(",", ":")) + "\n").encode("utf-8")
if len(packed) > 4_000_000:
    sys.exit(f"Error: submission.json is {len(packed)} bytes, over the 4 MB limit")
target = folder / "submission.json"
target.write_bytes(packed)
if json.loads(target.read_bytes())["program"].encode("utf-8") != source:
    sys.exit("Error: the packaged program does not match the source file")
print(f"Program: {len(source)} of 100000 bytes")
print(f"SHA-256: {hashlib.sha256(packed).hexdigest()}")
PYTHON

DEST="$OUT_DIR/$(TZ=America/New_York date +%Y%m%d_%H%M)_$NAME"
chmod 755 "$TMP"
mv "$TMP" "$DEST"
trap - EXIT

echo "Packaged $NAME: $DEST/submission.json"
echo "Not uploaded. This does not compile the program, so pass a practice run first."
