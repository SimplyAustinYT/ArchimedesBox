#!/bin/sh
# Puts the game database into gamedb/archimedes-games.json for packaging.
# The database lives in its own public repository, SimplyAustinYT/archimedes-gamedb.
# Uses the latest signed release (signature checked); if there's no release
# yet, builds an unnumbered copy from that repository's reviewed entries.
set -e
cd "$(dirname "$0")/.."
PY=$(command -v python3 || command -v python)
URL=https://github.com/SimplyAustinYT/archimedes-gamedb/releases/latest/download/archimedes-games.json
mkdir -p gamedb
tmp=$(mktemp -d)
if curl -fsSL -o "$tmp/db.json" "$URL" && curl -fsSL -o "$tmp/db.json.sig" "$URL.sig"; then
  "$PY" -m pip install --quiet pynacl
  "$PY" - "$tmp/db.json" "$tmp/db.json.sig" <<'PYEOF'
import base64, sys, nacl.signing
KEYS = ["48uhCzceDYRUlyl3hWujKAdjcel1HyOuWdVDDi/7rrM="]
data = open(sys.argv[1], "rb").read(); sig = open(sys.argv[2], "rb").read()
for k in KEYS:
    try:
        nacl.signing.VerifyKey(base64.b64decode(k)).verify(data, sig); break
    except Exception:
        pass
else:
    sys.exit("The downloaded game database's signature doesn't check: not packaging it.")
PYEOF
  cp "$tmp/db.json" gamedb/archimedes-games.json
  echo "Packaged the latest signed game database release."
else
  git clone --quiet --depth 1 https://github.com/SimplyAustinYT/archimedes-gamedb "$tmp/src"
  "$PY" "$tmp/src/tools/build.py"
  cp "$tmp/src/dist/archimedes-games.json" gamedb/archimedes-games.json
  echo "No signed release yet: packaged the reviewed entries (release 0)."
fi
rm -rf "$tmp"
