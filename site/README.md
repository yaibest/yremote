# YRemote's website and film

The site is [Hugo](https://gohugo.io), English at `/` and Chinese at `/zh/`; its film and pictures are made here too,
from the real program. `.github/workflows/site.yml` builds and deploys it ([docs/releasing.md](../docs/releasing.md)).

```
cmake -S . -B build-rel -DCMAKE_BUILD_TYPE=Release && cmake --build build-rel -j8     # the program and the lab
site/tools/desks.sh             # the other computers' desktops, drawn (site/film/desk.c)          -> tmp/site-takes/desks
site/tools/takes.sh             # the window recorded, both languages, about ten minutes           -> tmp/site-takes/<lang>
site/tools/phone.sh en          # the iPhone app's pictures, on a simulator (and zh)               -> the same
site/film/render.sh             # the film, both languages                                         -> tmp/site-film/<lang>.mp4
site/tools/media.py             # all of it encoded for the site                                   -> site/static/media, site/data/media.json
site/tools/media-archive.py publish    # them for the machine that deploys: uploaded (public), site/media.lock to commit
site/build.sh --serve           # the site, checked, at http://127.0.0.1:1777
```

Needs Hugo, ffmpeg (libx264, libsvtav1), ImageMagick, avifenc; the desktops also use ycode's recording of itself
(`desks.sh`). `static/media`, `data/*.json` and `public` are made, and not kept in git.

## What is real in the pictures

The window, the connections, transfers, terminals and forwarded ports are the program's own, against real hosts of the
lab through a simulated network. The other computers' desktops, the names, the files and the render script's output are
made up; nothing of the person's is shown. The hosts' privacy screen and power commands are the lab's fakes
(`--privacy fake --power fake`): a take cannot lock or restart the Mac it runs on.

A window being recorded runs slower than one being used. Its clock is fixed (1/60 s a frame, `src/app/take.h`), and the
hosts' desktops go by the same clock (`YREMOTE_LAB_CLOCK`), so motion on both has its true speed. Transfers and shells go
by the computer's clock and look up to twice as fast; the film also speeds them up. No figure is claimed from them.
The wait for the first picture after a click (half a second in a take, less in use) is cut from the film and the clip.

## Where things are

| | |
|---|---|
| `tools/scenes.txt` | the takes, step by step; places in the window depend on the language (`{zh\|en}`) |
| `film/film.c`, `scenes.h`, `score.c` | the film: drawing, scenes by the clock, the music. `render.sh --look en` makes one picture of it all |
| `film/numbers.h`, `i18n/*.toml` (`num_*`), `layouts/index.html` | the measured numbers: change all three together, from `docs/lab.md` |
| `i18n`, `content` | the words, both languages with the same keys |
| `scripts/fetch-releases.py` | GitHub's newest release for the download page; until there is one, the page says to build from source |
| `scripts/check.py` | links, both languages, the first page's size |

The address is https://remote.yai.best (`baseURL` in `hugo.toml`).
