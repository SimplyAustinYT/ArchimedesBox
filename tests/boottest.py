#!/usr/bin/env python3
"""Archimedes' Box boot test: starts a list of games one after another on a
virtual screen and checks each one still gets going, so a change that fixes
one game can't quietly break others.

For each game it:
  - starts the program on the game (as a front end would),
  - after a while, takes a picture of the screen,
  - closes the window the way a player would and times how long the
    program takes to end,
and then fails the game if the program crashed, froze, took too long to
close, showed an error box, or the picture is far from the one saved the
last time the game passed (tests/boot/refs/<id>.png).

Needs Linux with Xvfb, xdotool, ImageMagick's import and python-xlib, a
built program folder (ROMs in roms/) and your own game files. Nothing here
contains or downloads games.

  tests/boottest.py --program /path/to/program/folder --games games.txt
  tests/boottest.py ... --update     # save today's pictures as the references

games.txt: one game per line, "<id> <seconds> <path to the game file>".
"""
import argparse, os, re, shutil, signal, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REFS = os.path.join(HERE, 'boot', 'refs')


def close_window(display, title_part):
    """Asks the game window to close, like clicking its close button."""
    from Xlib import display as xd, X, protocol
    d = xd.Display(display)
    root = d.screen().root
    delete = d.intern_atom('WM_DELETE_WINDOW')
    protocols = d.intern_atom('WM_PROTOCOLS')
    netname = d.intern_atom('_NET_WM_NAME')

    def walk(w):
        for c in w.query_tree().children:
            yield c
            yield from walk(c)
    for w in walk(root):
        try:
            p = w.get_full_property(netname, 0)
            name = p.value.decode() if p else (w.get_wm_name() or '')
        except Exception:
            continue
        if title_part in str(name):
            w.send_event(protocol.event.ClientMessage(window=w, client_type=protocols,
                                                      data=(32, [delete, X.CurrentTime, 0, 0, 0])))
            d.flush()
            return True
    return False


def window_titles(display):
    out = subprocess.run(['xdotool', 'search', '--name', '.'], env=dict(os.environ, DISPLAY=display),
                         capture_output=True, text=True).stdout.split()
    names = []
    for w in out:
        n = subprocess.run(['xdotool', 'getwindowname', w], env=dict(os.environ, DISPLAY=display),
                           capture_output=True, text=True).stdout.strip()
        if n:
            names.append(n)
    return names


def difference(a, b):
    """0 = the same picture, 1 = completely different (small greyscale copies)."""
    from PIL import Image, ImageChops
    ia = Image.open(a).convert('L').resize((160, 120))
    ib = Image.open(b).convert('L').resize((160, 120))
    diff = ImageChops.difference(ia, ib)
    return sum(diff.getdata()) / (255.0 * 160 * 120)


def one_colour(path):
    from PIL import Image
    im = Image.open(path).convert('L').resize((160, 120))
    lo, hi = im.getextrema()
    return hi - lo < 8


def run_game(prog, display, gid, secs, path, update, tmp):
    log = os.path.join(prog, 'user', 'logs', 'archimedesbox.log')
    marker = os.path.join(prog, 'user', 'logs', 'last-run.txt')
    if os.path.exists(marker):
        os.remove(marker)  # no "last time" message in the way
    env = dict(os.environ, DISPLAY=display)
    log_start = os.path.getsize(log) if os.path.exists(log) else 0
    errfile = os.path.join(tmp, gid + '.stderr.txt')
    errf = open(errfile, 'w')
    p = subprocess.Popen([os.path.join(prog, 'archimedesbox'), '-w', path], cwd=prog, env=env,
                         stdout=subprocess.DEVNULL, stderr=errf)
    time.sleep(secs)
    problems = []
    # a popup from Archimedes' Box itself (the game needs a Risc PC, a
    # module that isn't in !System...): what it said, so the reason shows
    # rather than only "couldn't find the game window"
    if os.path.exists(log):
        with open(log, errors='replace') as lf:
            lf.seek(log_start if os.path.getsize(log) >= log_start else 0)
            for line in lf:
                if "Archimedes' Box: message " in line:
                    problems.append("Archimedes' Box said: " + line.split('": ', 1)[-1].strip())
                    break
    errf.flush()
    for line in open(errfile, errors='replace'):
        # the emulator reports each error box the game shows (but RISC OS's
        # own start-up banner also passes through there)
        # (the start-up banner is "RISC OS 3.11 (29 Sep 1992)"; a game's own
        # "needs RISC OS 3.50 or later" is a real error)
        if 'abox: game error:' in line and not re.search(r'game error: RISC OS [23]\.\d+ \(', line):
            problems.append('the game showed an error: ' + line.split('game error:', 1)[1].split(' (machine')[0].strip())
            break
    if p.poll() is not None:
        problems.append('ended by itself (code %d)' % p.returncode)
        return problems
    for t in window_titles(display):
        if t.startswith('Error') or 'Error from' in t:
            problems.append('an error box is open: %s' % t)
    shot = os.path.join(tmp, gid + '.png')
    subprocess.run(['import', '-window', 'root', shot], env=env)
    if one_colour(shot):
        problems.append('the screen is one colour (nothing shown)')
    ref = os.path.join(REFS, gid + '.png')
    if os.path.exists(ref) and not update:
        d = difference(shot, ref)
        if d > 0.25:
            problems.append('looks different from the reference (%.0f%%)' % (d * 100))
    t0 = time.time()
    if not close_window(display, "Archimedes' Box -"):
        problems.append("couldn't find the game window to close")
    try:
        code = p.wait(timeout=15)
        took = time.time() - t0
        if code not in (0,):
            problems.append('ended with code %d when closed' % code)
        if took > 5:
            problems.append('took %.1f s to close' % took)
    except subprocess.TimeoutExpired:
        # a message Archimedes' Box shows on the way out (what the game was
        # missing) waits for OK: that's the message, not a hang
        said = [t for t in window_titles(display)
                if t not in ('archimedesbox',) and not t.startswith("Archimedes' Box -")]
        if said:
            problems.append("Archimedes' Box said on closing: " + '; '.join(said))
        else:
            problems.append('still running 15 s after being closed')
        p.kill()
        said_on_close = bool(said)
    else:
        said_on_close = False
    if os.path.exists(marker) and not said_on_close:
        problems.append("didn't close properly (last-run.txt left behind)")
    if update and not problems:
        os.makedirs(REFS, exist_ok=True)
        shutil.copy(shot, ref)
    return problems


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--program', required=True)
    ap.add_argument('--games', required=True)
    ap.add_argument('--display', default=':97')
    ap.add_argument('--update', action='store_true')
    a = ap.parse_args()
    xvfb = subprocess.Popen(['Xvfb', a.display, '-screen', '0', '1600x1000x24'],
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(1.5)
    tmp = os.path.join(a.program, 'user', 'boottest')
    os.makedirs(tmp, exist_ok=True)
    failed = 0
    try:
        for line in open(a.games, encoding='utf-8'):
            line = line.strip()
            if not line or line.startswith('#'):
                continue
            gid, secs, path = line.split(' ', 2)
            problems = run_game(a.program, a.display, gid, int(secs), path, a.update, tmp)
            print('%-6s %s%s' % ('ok' if not problems else 'FAIL', gid,
                                 '' if not problems else ': ' + '; '.join(problems)), flush=True)
            failed += bool(problems)
    finally:
        xvfb.send_signal(signal.SIGTERM)
    print('%d failed' % failed)
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
