"""Checks the game database entries in gamedb/games/*.json and combines them
into gamedb/archimedes-games.json, the single file Archimedes' Box (and any
other emulator) reads. Run from the repository root:

    python3 tools/build_gamedb.py          # check and rebuild
    python3 tools/build_gamedb.py --check  # check only; fail if the combined file is out of date

The format is described in docs/GAMEDB.md."""
import json, os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GAMES = os.path.join(ROOT, "gamedb", "games")
OUT = os.path.join(ROOT, "gamedb", "archimedes-games.json")

PAD_BUTTONS = {"a", "b", "x", "y", "back", "guide", "start", "leftstick", "rightstick",
               "leftshoulder", "rightshoulder", "dpup", "dpdown", "dpleft", "dpright",
               "lefttrigger", "righttrigger"}
RESERVED = {"back", "guide"}  # on-screen keyboard, menu and quit
PAD_OTHER = {"mode", "mouse_stick", "mouse_speed"}
MODES = {"keys", "rtfm", "serial_port", "a3010", "gamespad"}
KEYS = set("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789") | {
    "'", "/", ";", ",", ".", "-", "=", "[", "]", "\\", "`", "#",
    "Space", "Return", "Escape", "Tab", "Backspace", "Delete", "Insert", "Home", "Copy",
    "PageUp", "PageDown", "Up", "Down", "Left", "Right", "Shift", "Ctrl", "Alt",
    "Right Shift", "Right Ctrl", "Right Alt", "CapsLock", "Break", "Print"} | {"F%d" % n for n in range(1, 13)}
ACTIONS = {"Mouse Select", "Mouse Menu", "Mouse Adjust", "Joy Up", "Joy Down", "Joy Left", "Joy Right"} | \
          {"Joy Fire %d" % n for n in range(1, 9)}
STATUS = {"tested", "from-manual", "from-reference", "unverified"}
REQUIRED = {"id", "title", "input", "controls", "pad", "match", "sources", "status"}

def problems(entry, filename):
    p = []
    missing = REQUIRED - entry.keys()
    if missing:
        p.append("missing " + ", ".join(sorted(missing)))
    gid = entry.get("id", "")
    if not re.fullmatch(r"[a-z0-9]+(-[a-z0-9]+)*", gid):
        p.append("id must be lower-case words joined by hyphens")
    if filename != gid + ".json":
        p.append("file name must be <id>.json")
    if entry.get("status") not in STATUS:
        p.append("status must be one of " + ", ".join(sorted(STATUS)))
    pad = entry.get("pad", {})
    for k, v in pad.items():
        if k in PAD_OTHER:
            continue
        if k not in PAD_BUTTONS:
            p.append("unknown pad button '%s'" % k)
        elif k in RESERVED:
            p.append("pad button '%s' is reserved" % k)
        elif v not in KEYS and v not in ACTIONS and v != "none":
            p.append("unknown key or action '%s' for %s" % (v, k))
    if pad.get("mode", "keys") not in MODES:
        p.append("pad mode must be one of " + ", ".join(sorted(MODES)))
    if pad.get("mouse_stick", "right") not in ("left", "right", "none"):
        p.append("mouse_stick must be left, right or none")
    for d in entry.get("match", {}).get("dumps", []):
        if "sha1" in d and not re.fullmatch(r"[0-9a-f]{40}", d["sha1"]):
            p.append("sha1 must be 40 lower-case hex digits")
        if "crc32" in d and not re.fullmatch(r"[0-9a-f]{8}", d["crc32"]):
            p.append("crc32 must be 8 lower-case hex digits")
    if not entry.get("sources"):
        p.append("at least one source is needed")
    return p

def main():
    check_only = "--check" in sys.argv
    games, bad = [], False
    for name in sorted(os.listdir(GAMES)):
        if not name.endswith(".json"):
            continue
        with open(os.path.join(GAMES, name), encoding="utf-8") as f:
            try:
                entry = json.load(f)
            except json.JSONDecodeError as e:
                print("%s: not valid JSON: %s" % (name, e))
                bad = True
                continue
        for msg in problems(entry, name):
            print("%s: %s" % (name, msg))
            bad = True
        games.append(entry)
    ids = [g.get("id") for g in games]
    for gid in set(ids):
        if ids.count(gid) > 1:
            print("duplicate id %s" % gid)
            bad = True
    if bad:
        sys.exit(1)
    combined = {
        "format": "archimedes-game-db",
        "version": 1,
        "description": "Acorn Archimedes games: how to recognise them, their original controls, "
                       "a suggested game-controller layout and how to start them. See docs/GAMEDB.md.",
        "licence": "CC0-1.0",
        "homepage": "https://github.com/SimplyAustinYT/ArchimedesBox",
        "games": games,
    }
    text = json.dumps(combined, indent=1, ensure_ascii=False) + "\n"
    if check_only:
        current = open(OUT, encoding="utf-8").read() if os.path.exists(OUT) else ""
        if current != text:
            print("gamedb/archimedes-games.json is out of date: run python3 tools/build_gamedb.py")
            sys.exit(1)
        print("Game database OK: %d games" % len(games))
        return
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    print("Wrote %s: %d games" % (os.path.relpath(OUT, ROOT), len(games)))

if __name__ == "__main__":
    main()
