#!/usr/bin/env python3
"""The site's media (static/media, data/media.json: made by media.py, not in git) as one archive, for the machine that
builds the site. media.lock, which is in git, names it by its bytes, so a commit always gets the media it was made with.

    site/tools/media-archive.py pack       tmp/site-media/media-<hash>.tar and media.lock from what media.py made
    site/tools/media-archive.py publish    that, and the archive uploaded to this repository's release "media" (gh; public)
    site/tools/media-archive.py get        the archive media.lock names, checked and unpacked (the site's workflow)
"""
import hashlib, io, os, shutil, subprocess, sys, tarfile, tempfile, urllib.request

SITE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROOT = os.path.dirname(SITE)
LOCK = os.path.join(SITE, "media.lock")
REPO = os.environ.get("GITHUB_REPOSITORY", "yaibest/yremote")
MAX = 1 << 30      # of an archive: more is a mistake


def pack():
    if not os.path.exists(os.path.join(SITE, "data/media.json")): sys.exit("media-archive: no media (site/tools/media.py)")
    names = ["data/media.json"]
    for dp, ds, fs in os.walk(os.path.join(SITE, "static/media")):
        ds.sort()
        names += [os.path.relpath(os.path.join(dp, f), SITE) for f in fs if not f.startswith(".")]
    out = os.path.join(ROOT, "tmp/site-media")
    os.makedirs(out, exist_ok=True)
    tmp = os.path.join(out, "new.tar")
    with tarfile.open(tmp, "w", format=tarfile.USTAR_FORMAT) as t:      # (the same files, the same bytes: no dates, no owner)
        for n in sorted(names):
            i = tarfile.TarInfo(n)
            i.size, i.mode = os.path.getsize(os.path.join(SITE, n)), 0o644
            with open(os.path.join(SITE, n), "rb") as f: t.addfile(i, f)
    with open(tmp, "rb") as f: h = hashlib.file_digest(f, "sha256").hexdigest()
    path = os.path.join(out, "media-%s.tar" % h[:12])
    os.replace(tmp, path)
    with open(LOCK, "w") as f: f.write("%s  %s\n" % (h, os.path.basename(path)))
    print("media-archive: %s, %d files, %.1f MB" % (os.path.relpath(path, ROOT), len(names), os.path.getsize(path) / 1e6))
    return path


def publish():
    path = pack()
    if subprocess.run(["gh", "release", "view", "media", "-R", REPO], capture_output=True).returncode:
        subprocess.run(["gh", "release", "create", "media", "-R", REPO, "--title", "Website media", "--prerelease", "--latest=false",
                        "--notes", "The website's film and pictures; site/media.lock says which archive a commit uses. Not the program."], check=True)
    have = subprocess.run(["gh", "release", "view", "media", "-R", REPO, "--json", "assets", "-q", ".assets[].name"],
                          capture_output=True, text=True, check=True).stdout.split()
    if os.path.basename(path) in have: print("media-archive: it is there already")
    else: subprocess.run(["gh", "release", "upload", "media", path, "-R", REPO], check=True)
    print("media-archive: commit site/media.lock")


def get():
    want, name = open(LOCK).read().split()
    url = "https://github.com/%s/releases/download/media/%s" % (REPO, name)
    data = io.BytesIO()
    with urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": "site-build"}), timeout=60) as r:
        while b := r.read(1 << 20):
            data.write(b)
            if data.tell() > MAX: sys.exit("media-archive: %s is too large" % name)
    if hashlib.sha256(data.getbuffer()).hexdigest() != want: sys.exit("media-archive: %s is not what media.lock says" % name)
    data.seek(0)
    with tempfile.TemporaryDirectory(dir=SITE) as d:
        with tarfile.open(fileobj=data) as t: t.extractall(d, filter="data")
        shutil.rmtree(os.path.join(SITE, "static/media"), ignore_errors=True)
        os.makedirs(os.path.join(SITE, "data"), exist_ok=True)
        os.replace(os.path.join(d, "static/media"), os.path.join(SITE, "static/media"))
        os.replace(os.path.join(d, "data/media.json"), os.path.join(SITE, "data/media.json"))
    print("media-archive: %s" % name)


if __name__ == "__main__":
    what = sys.argv[1] if len(sys.argv) == 2 else ""
    {"pack": pack, "publish": publish, "get": get}.get(what, lambda: sys.exit(__doc__))()
