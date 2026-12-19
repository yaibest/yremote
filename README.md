# YRemote

A native remote-control app written in C on [CUI](https://github.com/yaibest/CUI/tree/ycode): one program that is both the computer
being controlled and the one controlling it. Video with the system's hardware encoders, the network (hole punching,
relays, end-to-end encryption) with libnpf, accounts and devices with the YCode platform.

**Status** (2026-12-19): batches 1–4 built (macOS and Windows host and viewer, the lab), batch 5 in progress (the
service), batch 6 in progress (files, sound, reconnecting). What is left and what waits on someone: [`docs/blockers.md`](docs/blockers.md).
Start at [`docs/design/README.md`](docs/design/README.md) and [`docs/plans/README.md`](docs/plans/README.md).

Build: `cmake -S . -B build-rel -DCMAKE_BUILD_TYPE=Release && cmake --build build-rel -j8` (after `git submodule update --init`:
CUI, cui-kit, libnpf, libuv, yyjson and Monocypher are submodules in `third_party/`). Tests: `tests/run.sh`.

## License

Apache-2.0, see [`LICENSE`](LICENSE).

## Third-party code

- Opus 1.5.2 (BSD 3-clause), vendored in `third_party/opus` (see its `README.yremote.md` and `COPYING`).
- From the ycode checkout: CUI, libnpf, libuv (MIT), yyjson (MIT), Monocypher (BSD-2-Clause / CC0); SHA-256 ported from ycode.

## Acknowledgements

Products studied for their public documentation only (no source code read): Sunshine and Moonlight, Parsec, Apple
Screen Sharing, Microsoft Remote Desktop, Chrome Remote Desktop, RustDesk, TeamViewer, UU Remote.
