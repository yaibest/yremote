#!/usr/bin/env python3
"""Checks a built site (public/) before it is deployed:
  - every page has its other language (en at /, zh at /zh/), so the language switch never lands on a 404;
  - every link and resource inside the site resolves (media under params.mediaBase are checked against data/media.json);
  - the home page's first load (HTML, CSS, JS, no media) stays within FIRST_LOAD bytes;
  - no file over 25 MiB (Cloudflare Pages takes none);
  - no Chinese in an English page outside the language names.

    scripts/check.py [public]
"""
import json, os, re, sys
from html.parser import HTMLParser
from urllib.parse import urlparse, unquote

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FIRST_LOAD = 300_000
CJK = re.compile(r'[一-鿿]')
LANG_NAMES = ('简体中文', '中文')


class Links(HTMLParser):
    def __init__(self):
        super().__init__()
        self.refs, self.text, self.skip = [], [], 0

    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        for k in ('href', 'src', 'poster', 'data-src', 'data-poster'):
            if a.get(k):
                self.refs.append(a[k])
        if a.get('srcset'):
            self.refs += [p.strip().split(' ')[0] for p in a['srcset'].split(',') if p.strip()]
        if tag in ('script', 'style', 'pre', 'code'):
            self.skip += 1

    def handle_endtag(self, tag):
        if tag in ('script', 'style', 'pre', 'code') and self.skip:
            self.skip -= 1

    def handle_data(self, d):
        if not self.skip:
            self.text.append(d)


def main():
    pub = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, 'public'))
    media = json.load(open(os.path.join(HERE, 'data', 'media.json'))) if os.path.exists(os.path.join(HERE, 'data', 'media.json')) else {}
    known_media = {f['path'] for l in media.values() for t in l.values() for e in t.values() for f in e['files'].values()}
    pages = [os.path.relpath(os.path.join(dp, f), pub) for dp, _, fs in os.walk(pub) for f in fs if f == 'index.html' and not dp.endswith('pagefind')]
    errors = []
    for p in pages:
        html = open(os.path.join(pub, p), encoding='utf-8').read()
        if re.search(r'http-equiv=["\']?refresh', html):
            continue   # (Hugo's redirect, /en/ to /)
        zh = p.startswith('zh/')
        other = p[3:] if zh else 'zh/' + p
        if not os.path.exists(os.path.join(pub, other)):
            errors.append('%s: no %s version (%s)' % (p, 'English' if zh else 'Chinese', other))
        L = Links()
        L.feed(html)
        for ref in L.refs:
            u = urlparse(ref)
            if u.scheme or u.netloc or ref.startswith(('#', 'mailto:', 'data:')):
                continue
            path = unquote(u.path)
            if path.startswith('/media/'):
                if known_media and path[len('/media/'):] not in known_media:
                    errors.append('%s: media %s not in data/media.json' % (p, path))
                elif not os.path.isfile(os.path.join(pub, path.lstrip('/'))):
                    errors.append('%s: missing media file %s' % (p, path))
                continue
            target = os.path.join(pub, path.lstrip('/')) if path.startswith('/') else os.path.join(pub, os.path.dirname(p), path)
            if os.path.isdir(target):
                target = os.path.join(target, 'index.html')
            if not os.path.exists(target):
                errors.append('%s: broken link %s' % (p, ref))
        if not zh:
            text = ''.join(L.text)
            for n in LANG_NAMES:
                text = text.replace(n, '')
            m = CJK.search(text)
            if m:
                errors.append('%s: Chinese in an English page: ...%s...' % (p, text[max(0, m.start() - 30):m.end() + 30].strip()))
    home = open(os.path.join(pub, 'index.html'), encoding='utf-8').read()
    first = len(home.encode())
    for ref in re.findall(r'(?:href|src)=["\']?(/[^"\' >]+\.(?:css|js))', home):
        f = os.path.join(pub, ref.lstrip('/'))
        if os.path.exists(f):
            first += os.path.getsize(f)
    if first > FIRST_LOAD:
        errors.append('home: first load %d KB, budget %d KB' % (first // 1024, FIRST_LOAD // 1024))
    for dp, _, fs in os.walk(pub):
        errors += ['%s: over 25 MiB' % f for f in fs if os.path.getsize(os.path.join(dp, f)) > 25 << 20]
    for e in errors:
        print('check: ' + e)
    print('check: %d pages, first load of the home page %d KB, %d problems' % (len(pages), first // 1024, len(errors)))
    sys.exit(1 if errors else 0)


if __name__ == '__main__':
    main()
