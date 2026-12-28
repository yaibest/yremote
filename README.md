# YRemote

A native remote-control app written in C on [CUI](https://github.com/yaibest/CUI/tree/ycode): one program that is both the computer
being controlled and the one controlling it. Video with the system's hardware encoders, the network (hole punching,
relays, end-to-end encryption) with libnpf, accounts and devices with the YCode platform.

**Status** (2026-12-19): batches 1–6 built (macOS and Windows host and viewer, the service, files, sound, reconnecting);
batch 8 (daily use: the platform's number and temporary code, logging in with the browser, My devices, trusted
devices) built and tested on the test platform: [`docs/daily-use.md`](docs/daily-use.md). What is left and what waits
on someone: [`docs/blockers.md`](docs/blockers.md).

Build: `make` (debug) or `make release`; tests: `make test`; packages: `make package`, signed with this Mac's certificate
`make package-signed`, Windows `make package-win` ([`docs/packaging.md`](docs/packaging.md); `make help` lists all).
Releases and CI: [`docs/releasing.md`](docs/releasing.md).
After cloning: `git submodule update --init` (CUI, YKit and libnpf are submodules; libuv, yyjson and Monocypher are vendored, as in ycode).

The website and its film are in [`site/`](site/README.md).

## License

Apache-2.0, see [`LICENSE`](LICENSE).

## Third-party code

- Opus 1.5.2 (BSD 3-clause), vendored in `third_party/opus` (see its `README.yremote.md` and `COPYING`).
- zstd 1.5.6 (BSD; dual BSD or GPLv2, taken under BSD), the library only, vendored in `third_party/zstd` (see its `README.yremote.md` and `LICENSE`).
- From the ycode checkout: CUI, libnpf, libuv (MIT), yyjson (MIT), Monocypher (BSD-2-Clause / CC0); ybase (strings, UTF-8, SHA-256, files, waking the UI thread: third_party/ybase, shared with ycode).

## Acknowledgements

Products studied for their public documentation only (no source code read): Sunshine and Moonlight, Parsec, Apple
Screen Sharing, Microsoft Remote Desktop, Chrome Remote Desktop, RustDesk, TeamViewer, UU Remote.
