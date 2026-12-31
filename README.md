# YRemote

A native remote-control app written in C on [CUI](https://github.com/yaibest/CUI/tree/yaibest): one program that is both the computer
being controlled and the one controlling it. Video with the system's hardware encoders, the network (hole punching,
relays, end-to-end encryption) with libnpf, accounts and devices with the YCode platform. The engine is a library of its own,
[libyremote](https://github.com/yaibest/libyremote), which YCode's remote desktop uses too.

**Status**: 0.1.1 is out (2026-12-29): macOS 13 or later (Apple silicon) and 64-bit Windows 10 or later, each both ends,
and an Android app (8 or later) that controls; get them at [remote.yai.best](https://remote.yai.best/). The iPhone and
iPad app is in [`apps/ios`](apps/ios), not released yet. A platform of one's own must be v0.1.6 or later. How to use it:
[`docs/daily-use.md`](docs/daily-use.md); each version: [`changelog/`](changelog); what is left and what waits on someone:
[`docs/blockers.md`](docs/blockers.md).

Build: `make` (debug) or `make release`; tests: `make test`; packages: `make package`, signed with this Mac's certificate
`make package-signed`, Windows `make package-win` ([`docs/packaging.md`](docs/packaging.md); `make help` lists all).
Releases and CI: [`docs/releasing.md`](docs/releasing.md).
After cloning: `git submodule update --init` (libyremote, yremote-kit, CUI, YKit, ybase and libnpf are submodules, shared with ycode; the
other C libraries are vendored).

The phone apps are in [`apps/`](apps) (`tools/build-phone.sh`, then Xcode or Gradle); their screen and files pages are
[yremote-kit](https://github.com/yaibest/yremote-kit), for other apps too. The website and its film are in [`site/`](site/README.md).

## License

Apache-2.0, see [`LICENSE`](LICENSE).

## Third-party code

- Opus 1.5.2 (BSD 3-clause), vendored in libyremote's `third_party/opus` (see its `README.yremote.md` and `COPYING`).
- zstd 1.5.6 (BSD; dual BSD or GPLv2, taken under BSD), the library only, vendored in libyremote's `third_party/zstd` (see its `README.yremote.md` and `LICENSE`).
- Submodules: CUI and libnpf (MIT, yaibest's forks), YKit, ybase and yremote-kit (Apache-2.0).
- Vendored in `third_party/`, the same copies as ycode's: libuv (MIT, patched), yyjson (MIT), Monocypher (BSD-2-Clause / CC0), libghostty-vt (MIT), Wuffs (MIT) and XZ Embedded for the terminal.
- All of them, the phone apps' too, with their licenses: [`THIRD-PARTY-LICENSES.txt`](THIRD-PARTY-LICENSES.txt).

## Acknowledgements

Products studied for their public documentation only (no source code read): Sunshine and Moonlight, Parsec, Apple
Screen Sharing, Microsoft Remote Desktop, Chrome Remote Desktop, RustDesk, TeamViewer, UU Remote.
