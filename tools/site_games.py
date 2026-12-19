#!/usr/bin/env python3
"""Writes site/games.json, the compatibility list on archimedesbox.com, from the
game database's latest signed release. Run by .github/workflows/site.yml every
hour, so the website follows the database as games are tested."""
import json, urllib.request

def get(u):
    return urllib.request.urlopen(u, timeout=60).read()

db = json.loads(get('https://github.com/SimplyAustinYT/archimedes-gamedb/releases/latest/download/archimedes-games.json'))
games = [g for g in db['games'] if g.get('category') in ('game', 'game-demo')]

def run_state(g):
    w = g.get('works')
    return w if w in ('plays', 'starts', 'problems') else 'untested'

def pad_state(g):
    s = g.get('status')
    return 'confirmed' if s == 'tested' else 'worked' if s in ('from-manual', 'from-reference') else 'unchecked'

rows = [dict(t=g.get('title', g['id']), y=g.get('year') or '', p=g.get('publisher') or '',
             k=1 if g['category'] == 'game-demo' else 0, r=run_state(g), c=pad_state(g),
             n=g.get('notes', '')[:600], g=','.join(g.get('genre') or [])) for g in games]
rows.sort(key=lambda r: r['t'].lower())
for i, r in enumerate(rows):
    r['i'] = i
json.dump(rows, open('site/games.json', 'w'), ensure_ascii=False, separators=(',', ':'))
print(len(rows), 'games')
