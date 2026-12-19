#!/usr/bin/env python3
"""Gives each page of archimedesbox.com its own address.

site/index.html holds the whole site; its script shows one page at a time
(archimedesbox.com/faq/ shows the FAQ). GitHub Pages needs a file at each
address, so this writes site/<page>/index.html for every page: the same
site, opened on that page, with that page's own title, description and
canonical address, so search engines list each page on its own. It also
writes 404.html and sitemap.xml.

Run by the Website workflow before it publishes site/; the copies are not
kept in git. Run it locally to check: python3 tools/site_pages.py
"""
import html
import os
import re
import sys

SITE = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'site')
BASE = 'https://archimedesbox.com/'

PAGES = {
    'home': ("Archimedes' Box – Acorn Archimedes games, ready to play", None),
    'features': ("Features – Archimedes' Box",
                 "Everything Archimedes' Box does: games start by themselves on the right Acorn machine, "
                 "controller layouts for every game, save states, rewind, CRT shaders, a reactive bezel "
                 "and real disc sounds."),
    'screenshots': ("Screenshots – Archimedes' Box",
                    "Archimedes' Box in action: the game library, the A3010 bezel, save states, rewind, "
                    "the disc light and disc sounds, captured from the emulator playing real Acorn "
                    "Archimedes games."),
    'games': ("Game compatibility list – Archimedes' Box",
              "Which Acorn Archimedes games run in Archimedes' Box, which have a checked controller "
              "layout, and notes for each one. Updated every hour as games are tested."),
    'free-games': ("Free games to download – Archimedes' Box",
                   "Free and public-domain Acorn Archimedes games you can download and play in "
                   "Archimedes' Box, shared unaltered under each author's own terms."),
    'guide': ("How to play Archimedes games – Archimedes' Box",
              "Play Acorn Archimedes games on Windows or Linux in four steps: unzip Archimedes' Box, "
              "add a RISC OS ROM, point it at your games, pick one and play."),
    'archimedes': ("The Acorn Archimedes: history and games – Archimedes' Box",
                   "The story of the Acorn Archimedes, the 1987 British home computer that gave the "
                   "world the ARM chip, from the classroom to its classic games."),
    'faq': ("FAQ – Archimedes' Box",
            "Answers about Archimedes' Box: what it is, which ROM and games you need, controllers, "
            "save states, stable releases and nightly builds, and how it differs from other "
            "Archimedes emulators."),
    'about': ("Why I made Archimedes' Box",
              "Why Simply Austin made Archimedes' Box: click and play the Acorn Archimedes, no PhD "
              "in RISC OS required. Free and open source, given back to the community."),
    'credits': ("Credits – Archimedes' Box",
                "The people and projects behind Archimedes' Box: Arculator, the shaders, the "
                "libraries and the game archives it builds on."),
    'help': ("Help out – Archimedes' Box",
             "Help make Archimedes' Box better: report how a game runs, check its controls, and "
             "add to the open Archimedes game database."),
}


def meta(s, attr, name, value):
    pat = re.compile(r'(<meta %s="%s" content=")[^"]*(")' % (attr, re.escape(name)))
    s, n = pat.subn(lambda m: m.group(1) + value + m.group(2), s, count=1)
    return s


def page(src, key):
    title, desc = PAGES[key]
    url = BASE if key == 'home' else BASE + key + '/'
    s = src
    t = html.escape(title, quote=True)
    s = re.sub(r'<title>[^<]*</title>', '<title>' + t + '</title>', s, count=1)
    s = re.sub(r'<link rel="canonical" href="[^"]*">', '<link rel="canonical" href="%s">' % url, s, count=1)
    s = meta(s, 'property', 'og:url', url)
    s = meta(s, 'property', 'og:title', t)
    s = meta(s, 'name', 'twitter:title', t)
    if desc:
        d = html.escape(desc, quote=True)
        for a, n in (('name', 'description'), ('property', 'og:description'), ('name', 'twitter:description')):
            s = meta(s, a, n, d)
    # shown before the script runs, for readers and crawlers without it
    s = s.replace('<section class="page on" id="home">', '<section class="page" id="home">', 1)
    s = s.replace('<section class="page" id="%s">' % key, '<section class="page on" id="%s">' % key, 1)
    return s


def main():
    src = open(os.path.join(SITE, 'index.html'), encoding='utf-8').read()
    if '<base href="/">' not in src:
        sys.exit('site/index.html has no <base href="/">: page copies would break its links')
    for key in PAGES:
        if not re.search(r'<section class="page( on)?" id="%s">' % key, src):
            sys.exit('site/index.html has no %s page' % key)
        if key == 'home':
            continue
        os.makedirs(os.path.join(SITE, key), exist_ok=True)
        open(os.path.join(SITE, key, 'index.html'), 'w', encoding='utf-8').write(page(src, key))
    # 404: the home page, saying the address wasn't found, and not to be listed
    nf = page(src, 'home')
    nf = nf.replace('<head>', '<head><meta name="robots" content="noindex">', 1)
    nf = re.sub(r'<title>[^<]*</title>', "<title>Page not found – Archimedes' Box</title>", nf, count=1)
    nf = nf.replace('<section class="page on" id="home">',
                    '<section class="page on" id="home"><div class="win" style="padding:12px 16px;margin-bottom:18px">'
                    '<b>That page doesn&#8217;t exist.</b> It may have moved: here&#8217;s the home page, '
                    'and the icon bar at the bottom has everything else.</div>', 1)
    open(os.path.join(SITE, '404.html'), 'w', encoding='utf-8').write(nf)
    with open(os.path.join(SITE, 'sitemap.xml'), 'w', encoding='utf-8') as f:
        f.write('<?xml version="1.0" encoding="UTF-8"?>\n<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">\n')
        for key in PAGES:
            url = BASE if key == 'home' else BASE + key + '/'
            pri = '1.0' if key == 'home' else '0.8'
            freq = 'hourly' if key in ('home', 'games') else 'weekly'
            f.write('<url><loc>%s</loc><changefreq>%s</changefreq><priority>%s</priority></url>\n' % (url, freq, pri))
        f.write('</urlset>\n')
    print('site pages: %d pages, 404.html, sitemap.xml' % len(PAGES))


if __name__ == '__main__':
    main()
