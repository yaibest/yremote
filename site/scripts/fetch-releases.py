#!/usr/bin/env python3
"""The newest YRemote release from GitHub, as data/releases.json: {version, date, url, prerelease, assets: [{name, url,
size, sha256}]}; the SHA-256 from the release's SHA256SUMS file. No release yet (or no network): {}, and the download
page says to build from source.

    scripts/fetch-releases.py [--repo owner/yremote] [--strict]    GITHUB_TOKEN, when set, lifts the API's rate limit;
                                                                   --strict: no answer is an error (a deployment)
"""
import argparse, json, os, urllib.request

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def get(url, token):
    req = urllib.request.Request(url, headers={'Accept': 'application/vnd.github+json', 'User-Agent': 'site-build'})
    if token:
        req.add_header('Authorization', 'Bearer ' + token)
    with urllib.request.urlopen(req, timeout=30) as r:
        return r.read()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--repo', default=os.environ.get('YREMOTE_REPO', 'yaibest/yremote'))
    ap.add_argument('--strict', action='store_true')
    a = ap.parse_args()
    token = os.environ.get('GITHUB_TOKEN')
    out = {}
    try:
        rels = json.loads(get('https://api.github.com/repos/%s/releases?per_page=10' % a.repo, token))
        rel = next((r for r in rels if not r.get('draft') and r['tag_name'].startswith('v')), None)   # ("media" is the site's own)
        if rel:
            sums = {}
            for asset in rel.get('assets', []):
                if asset['name'] == 'SHA256SUMS':
                    for line in get(asset['browser_download_url'], token).decode().splitlines():
                        parts = line.split()
                        if len(parts) == 2:
                            sums[parts[1].lstrip('*')] = parts[0]
            out = {'version': rel['tag_name'].lstrip('v'), 'date': rel.get('published_at', '')[:10], 'url': rel['html_url'],
                   'prerelease': rel.get('prerelease', False),
                   'assets': [{'name': x['name'], 'url': x['browser_download_url'], 'size': x['size'], 'sha256': sums.get(x['name'], '')}
                              for x in rel.get('assets', []) if x['name'] != 'SHA256SUMS']}
    except Exception as e:   # (no network, no repository yet: the page says to build from source)
        print('fetch-releases: %s' % e)
        if a.strict:
            raise SystemExit(1)
    os.makedirs(os.path.join(HERE, 'data'), exist_ok=True)
    with open(os.path.join(HERE, 'data', 'releases.json'), 'w') as f:
        json.dump(out, f, indent=1)
    print('fetch-releases: %s' % (out.get('version') or 'none'))


if __name__ == '__main__':
    main()
