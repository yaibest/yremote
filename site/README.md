# YRemote's website and film

The site is [Hugo](https://gohugo.io), English at `/` and Chinese at `/zh/`; its film and pictures are made here too,
from the real program. `.github/workflows/site.yml` builds and deploys it ([docs/releasing.md](../docs/releasing.md)).

```
cmake -S . -B build-rel -DCMAKE_BUILD_TYPE=Release && cmake --build build-rel -j8     # the program and the lab
site/tools/desks.sh             # the other computers' desktops, drawn (site/film/desk.c)          -> tmp/site-takes/desks
site/tools/takes.sh             # the window recorded, both languages, about ten minutes           -> tmp/site-takes/<lang>
site/tools/phone.sh en          # the phone apps, on simulators (and zh), about six minutes each   -> the same
site/film/render.sh             # the film, both languages                                         -> tmp/site-film/<lang>.mp4
site/tools/media.py             # all of it encoded for the site                                   -> site/static/media, site/data/media.json
site/tools/media-archive.py publish    # them for the machine that deploys: uploaded (public), site/media.lock to commit
site/build.sh --serve           # the site, checked, at http://127.0.0.1:1777
```

Nothing of this shows on the screen or takes the keyboard: the window recorded is never shown (`take_unseen`,
`src/app/take.h`), at two pixels a point whatever display is there, and the simulators and the emulator have no window. The
computer can be used meanwhile; a busy one only makes the desktop takes slower. `phone.sh` one language at a time: two
simulators at once are too much, and the pictures stutter.

`phone.sh` wants the engine and the tests built first, again after a change of either:

```
tools/build-phone.sh ios && tools/build-phone.sh android
(cd apps/ios && xcodegen generate) && xcodebuild build-for-testing -project apps/ios/YRemote.xcodeproj -scheme YRemote \
    -destination "generic/platform=iOS Simulator" ARCHS=arm64 -skipPackagePluginValidation -skipMacroValidation -derivedDataPath build-phone/dd-ui
(cd apps/android && ./gradlew :app:assembleDebug :uitest:assembleDebug)
```

It takes parts too: `phone.sh en phone` (or `tablet`, `android`), `SCENES="wide term" phone.sh en phone`.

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

The phone's takes are the real app on a simulator of an iPhone 16 Pro, worked by a UI test (`apps/ios/UITests/SiteTests.swift`);
the tablet's and Android's pictures are stills. Its fingers are XCTest's events, several at once and along curves
(`Hand.swift`), and the dots under them are drawn by the app, in debug builds and only when asked (`Fingers.swift`). They are
recorded by the computer's clock, at their own speed; the film cuts the wait for the first picture and the menu's keyboard.
The app is not in the stores yet: the film and the page say that it is in testing.

A simulator's recording starts its clock at the first change on the screen, and its times jump. So the app makes the whole
screen magenta for a moment at the first touch and writes down when, and `tools/reel.m` reads the frames by the system's own
reader from there. The computers over there play a film of 22 seconds: `YREMOTE_LAB_AGAIN` starts it again with each
connection (without it a later one shows black).

## Where things are

| | |
|---|---|
| `tools/scenes.txt` | the takes, step by step; places in the window depend on the language (`{zh\|en}`) |
| `tools/phone.sh`, `../apps/ios/UITests/SiteTests.swift` | the phone's takes: where each begins (`mark`), how long it is (`phone.sh`), what of it the film shows (`OPEN` ... `TERM` in `scenes.h`) |
| `film/film.c`, `scenes.h`, `score.c` | the film: drawing, scenes by the clock, the music. `render.sh --look en` makes one picture of it all |
| `film/numbers.h`, `i18n/*.toml` (`num_*`), `layouts/index.html` | the measured numbers: change all three together, from `docs/lab.md` |
| `i18n`, `content` | the words, both languages with the same keys |
| `scripts/fetch-releases.py` | GitHub's newest release for the download page; until there is one, the page says to build from source |
| `scripts/check.py` | links, both languages, the first page's size |

The address is https://remote.yai.best (`baseURL` in `hugo.toml`).
