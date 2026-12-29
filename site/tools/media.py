#!/usr/bin/env python3
"""The takes and the film as the site's media: site/tools/media.py   (from the repository's root or anywhere)
tmp/site-takes/<lang>/*.mkv, *.png and tmp/site-film/<lang>.mp4 -> site/static/media/<lang>/<name>-<hash>.<ext> and
site/data/media.json. A file's name carries its bytes' hash, so it may be cached forever; a source that has not changed
is not encoded again (tmp/site-takes/media-cache.json)."""
import hashlib, json, os, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
TAKES, FILM, OUT = (os.path.join(ROOT, p) for p in ("tmp/site-takes", "tmp/site-film", "site/static/media"))
STILLS = {"session": "session", "home": "home", "home-light": "home-light", "ports": "ports", "tools": "tools"}
# name: (AV1's width, H.264's); a phone held upright is shown small
CLIPS = {"connect": (1920, 1600), "switch": (1920, 1600), "files": (1920, 1600), "terminal": (1920, 1600), "control": (1920, 1600),
         "phone-pad": (780, 620), "phone-keys": (780, 620), "phone-wide": (1920, 1600)}
HOW = {"still": "-2", "clip": "-2", "film": "-3"}      # changed with an encoder's settings: all of those are made again
CACHE = os.path.join(TAKES, "media-cache.json")
os.environ.setdefault("SVT_LOG", "1")     # errors only
BT709 = ["-colorspace", "bt709", "-color_primaries", "bt709", "-color_trc", "bt709", "-color_range", "tv"]
YUV = "scale=%d:-2:flags=lanczos:out_color_matrix=bt709:out_range=tv,format=%s"


def run(*a): subprocess.run([str(x) for x in a], check=True, stdin=subprocess.DEVNULL)
def sha(p):
    h = hashlib.sha256()
    with open(p, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""): h.update(b)
    return h.hexdigest()
def probe(p):
    s = json.loads(subprocess.check_output(["ffprobe", "-v", "error", "-select_streams", "v:0", "-show_entries",
                                            "stream=width,height:format=duration", "-of", "json", p]))
    return s["streams"][0]["width"], s["streams"][0]["height"], round(float(s["format"].get("duration", 0)), 2)


def keep(lang, name, ext, tmp):
    """a made file under its final name"""
    rel = "%s/%s-%s.%s" % (lang, name, sha(tmp)[:10], ext)
    os.makedirs(os.path.join(OUT, lang), exist_ok=True)
    os.replace(tmp, os.path.join(OUT, rel))
    return {"path": rel, "bytes": os.path.getsize(os.path.join(OUT, rel))}


def still(lang, name, src, d):
    w, h, _ = probe(src)
    f = {}
    for want in (800, 1600, 2400):
        if want > w and want != 800 and "avif-%d" % (want - 800) in f and w <= want - 800: continue
        t = os.path.join(d, "%s-%d.avif" % (name, want)); p = t + ".png"
        run("magick", src, "-resize", "%dx>" % want, "-strip", p)
        subprocess.run(["avifenc", "-q", "62", "-s", "5", "-j", "2", p, t], check=True, stdout=subprocess.DEVNULL)
        f["avif-%d" % want] = keep(lang, "%s-%d" % (name, want), "avif", t)
    t = os.path.join(d, name + ".jpg")
    run("magick", src, "-resize", "1600x>", "-strip", "-quality", 84, t)
    f["jpg-1600"] = keep(lang, name, "jpg", t)
    return {"w": w, "h": h, "files": f}


CUT = {"connect": (1.69, 2.29)}     # the wait for the first picture, longer in a take than it is (README.md)


def clip(lang, name, src, d):
    w, h, s = probe(src)
    fine, plain = CLIPS[name]
    cut = CUT.get(name)
    skip = "select='not(between(t,%g,%g))',setpts=N/60/TB," % cut if cut else ""
    if cut: s = round(s - (cut[1] - cut[0]), 2)
    f = {}
    a, m, j = (os.path.join(d, name + e) for e in ("-av1.mp4", ".mp4", ".png"))
    run("ffmpeg", "-y", "-v", "error", "-i", src, "-an", "-vf", skip + YUV % (fine, "yuv420p10le"), "-c:v", "libsvtav1", "-preset", 6, "-crf", 42, "-g", 120,
        "-svtav1-params", "lp=3:tune=0", *BT709, "-movflags", "+faststart", a)
    run("ffmpeg", "-y", "-v", "error", "-i", src, "-an", "-vf", skip + YUV % (plain, "yuv420p"), "-c:v", "libx264", "-threads", 4, "-preset", "slow", "-crf", 23, "-g", 120,
        *BT709, "-movflags", "+faststart", m)
    run("ffmpeg", "-y", "-v", "error", "-i", src, "-frames:v", 1, "-vf", "scale=%d:-2:flags=lanczos" % plain, "-pix_fmt", "rgb24", j)
    t = os.path.join(d, name + ".avif")
    subprocess.run(["avifenc", "-q", "62", "-s", "5", j, t], check=True, stdout=subprocess.DEVNULL)
    f["av1.mp4"] = keep(lang, name + "-av1", "mp4", a)
    f["mp4"] = keep(lang, name, "mp4", m)
    f["avif"] = keep(lang, name + "-poster", "avif", t)
    return {"w": plain, "h": round(plain * h / w / 2) * 2, "seconds": s, "files": f}


def film(lang, name, src, d):     # (under 25 MiB, the most the site's host takes for one file: scripts/check.py)
    w, h, s = probe(src)
    m, j = os.path.join(d, "film.mp4"), os.path.join(d, "film.jpg")
    run("ffmpeg", "-y", "-v", "error", "-i", src, "-c:v", "libx264", "-threads", 6, "-preset", "slow", "-crf", 23.5, "-pix_fmt", "yuv420p", *BT709,
        "-c:a", "aac", "-b:a", "192k", "-movflags", "+faststart", m)
    run("ffmpeg", "-y", "-v", "error", "-ss", 7.6, "-i", src, "-frames:v", 1, "-q:v", 3, j)
    return {"w": w, "h": h, "seconds": s, "files": {"mp4": keep(lang, "film", "mp4", m), "jpg": keep(lang, "film", "jpg", j)}}


def main():
    cache = json.load(open(CACHE)) if os.path.exists(CACHE) else {}
    jobs = []
    for lang in ("en", "zh"):
        for n, s in STILLS.items(): jobs.append((still, lang, n, os.path.join(TAKES, lang, s + ".png")))
        for n in CLIPS: jobs.append((clip, lang, n, os.path.join(TAKES, lang, n + ".mkv")))
        jobs.append((film, lang, "film", os.path.join(FILM, lang + ".mp4")))
    media = {"en": {"dark": {}}, "zh": {"dark": {}}}

    def one(job):
        fn, lang, name, src = job
        if not os.path.exists(src): return job, None
        key = "%s %s %s" % (fn.__name__, lang, name); h = sha(src) + HOW[fn.__name__]; c = cache.get(key)
        if c and c["src"] == h and all(os.path.exists(os.path.join(OUT, f["path"])) for f in c["entry"]["files"].values()): return job, c["entry"]
        with tempfile.TemporaryDirectory(dir=TAKES) as d: e = fn(lang, name, src, d)
        cache[key] = {"src": h, "entry": e}
        return job, e
    with ThreadPoolExecutor(3) as ex:
        for (fn, lang, name, src), e in ex.map(one, jobs):
            if e: media[lang]["dark"][name] = e
            else: print("media: nothing for %s %s (%s)" % (lang, name, os.path.relpath(src, ROOT)))
    json.dump(cache, open(CACHE, "w"))
    os.makedirs(os.path.join(ROOT, "site/data"), exist_ok=True)
    json.dump(media, open(os.path.join(ROOT, "site/data/media.json"), "w"), indent=1, ensure_ascii=False)
    used = {f["path"] for l in media.values() for e in l["dark"].values() for f in e["files"].values()}
    for dp, _, fs in os.walk(OUT):      # what an earlier run made and nothing names any more
        for f in fs:
            p = os.path.join(dp, f)
            if os.path.relpath(p, OUT) not in used: os.remove(p)
    total = sum(os.path.getsize(os.path.join(OUT, p)) for p in used)
    print("media: %d files, %.1f MB" % (len(used), total / 1e6))


if __name__ == "__main__": main()
