#!/usr/bin/env python3
"""Writes THIRD-PARTY-LICENSES.txt: the license text of everything built into the YRemote executable and
the phone apps, gathered from the vendored copies (the way ycode's tool of the same name does it). The packages carry it (tools/package.sh).

    tools/gen-third-party-licenses.py           rewrite the file
    tools/gen-third-party-licenses.py --check   exit 1 if it is out of date (tests/run.sh)

Adding a library to the build: add it to PARTS, with the files of its license as vendored."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "THIRD-PARTY-LICENSES.txt"

# (name, what of it is in YRemote, [license files relative to ROOT])
PARTS = [
    ("libyremote", "YRemote's engine (third_party/libyremote, YRemote's own, Apache-2.0: the text of LICENSE)", ["LICENSE"]),
    ("yremote-kit", "the phone apps' screen and files pages (third_party/yremote-kit, YRemote's own, Apache-2.0: the text of LICENSE)", ["LICENSE"]),
    ("CUI", "the UI library (third_party/cui, modified)", ["third_party/cui/LICENSE"]),
    ("Inter", "font embedded by CUI (a subset)", ["third_party/cui/assets/fonts/LICENSE-Inter.txt"]),
    ("Geist and Geist Mono", "fonts embedded by CUI (subsets)", ["third_party/cui/assets/fonts/LICENSE-Geist.txt"]),
    ("Lucide", "icon font embedded by CUI", ["third_party/cui/assets/fonts/LICENSE-Lucide.txt"]),
    ("Unicode data", "tables generated from the Unicode Character Database (CUI, uucode)",
     ["third_party/cui/third_party/LICENSE-Unicode.txt"]),
    ("stb_truetype, stb_image, stb_image_write, stb_rect_pack", "used by CUI", ["@stb"]),
    ("YKit", "the interface's components (third_party/ykit, Apache-2.0)", ["third_party/ykit/NOTICE"]),
    ("ybase", "the headless base (third_party/ybase, Apache-2.0); its NOTICE lists what it translated from Winc",
     ["third_party/ybase/NOTICE"]),
    ("Opus", "the sound (third_party/libyremote/third_party/opus)", ["third_party/libyremote/third_party/opus/COPYING"]),
    ("Zstandard (zstd)", "compression of files on their way; used under the BSD license of its dual license",
     ["third_party/libyremote/third_party/zstd/LICENSE"]),
    ("libuv", "event loop, processes, pipes", ["third_party/libuv/LICENSE", "third_party/libuv/LICENSE-extra"]),
    ("yyjson", "JSON", ["third_party/yyjson/LICENSE"]),
    ("Monocypher", "Ed25519 and BLAKE2b; used under the BSD-2-Clause license of its dual license",
     ["third_party/monocypher/LICENCE.md"]),
    ("libghostty-vt", "terminal emulation (Ghostty)", ["third_party/libghostty-vt/LICENSE"]),
    ("Zig standard library and compiler_rt", "compiled into libghostty-vt",
     ["third_party/libghostty-vt/licenses/LICENSE-zig"]),
    ("uucode", "compiled into libghostty-vt", ["third_party/libghostty-vt/licenses/LICENSE-uucode.md"]),
    ("UTF-8 decoder by Bjoern Hoehrmann", "in uucode, compiled into libghostty-vt",
     ["third_party/libghostty-vt/licenses/LICENSE-Bjoern_Hoehrmann"]),
    ("Wuffs", "image decoding (in libghostty-vt); used under the MIT license of its dual license",
     ["third_party/wuffs/LICENSE-MIT"]),
    ("XZ Embedded", "the .xz decoder ybase uses", ["third_party/xz-embedded/LICENSE"]),
    ("libnpf", "P2P sessions: direct, relayed, hole punching (third_party/libnpf, patched)",
     ["third_party/libnpf/LICENSE"]),
    ("AnLiu", "the encrypted UDP transport in libnpf", ["third_party/libnpf/third_party/anliu/LICENSE"]),
    ("Mbed TLS", "TLS for libnpf's WebSocket relay and HTTPS (third_party/libnpf/third_party/mbedtls)",
     ["third_party/libnpf/third_party/mbedtls/LICENSE"]),
    ("SwiftTerm", "the terminals of the iPhone and iPad app (1.99.6, fetched by Xcode)", ["apps/ios/licenses/SwiftTerm.txt"]),
    # the Android app's, fetched by Gradle at the versions of apps/android/gradle/libs.versions.toml
    ("AndroidX, Jetpack Compose, Material Components, Kotlin and its libraries, Guava, Dagger",
     "the Android app's interface, and what CameraX and termlib use (Apache-2.0)", ["apps/android/licenses/apache-2.0.txt"]),
    ("CameraX core", "the Android app's camera, for QR codes (Apache-2.0 and BSD-3-Clause parts)", ["apps/android/licenses/camera-core.txt"]),
    ("ZXing", "reading QR codes in the Android app (core 3.5.4)", ["apps/android/licenses/zxing.txt"]),
    ("termlib", "the terminals of the Android app (connectbot/termlib 0.4.0)", ["apps/android/licenses/termlib.txt"]),
    ("libvterm", "in termlib", ["apps/android/licenses/libvterm.txt"]),
    ("SLF4J API", "used by termlib", ["apps/android/licenses/slf4j.txt"]),
    ("Checker Framework qualifiers", "annotations used by Guava", ["apps/android/licenses/checker-qual.txt"]),
]


def stb_license():
    text = (ROOT / "third_party/cui/third_party/stb_truetype.h").read_text(encoding="utf-8", errors="replace")
    start = text.rfind("This software is available under 2 licenses")
    if start < 0:
        sys.exit("stb_truetype.h: license block not found")
    block = text[start:].rstrip().rstrip("*/").rstrip()
    return "\n".join(line.rstrip() for line in block.splitlines())


def build():
    out = ["Third-party software in YRemote",
           "",
           "YRemote is licensed under the Apache License 2.0 (LICENSE). It includes the works below; their",
           "licenses apply to those parts. Generated by tools/gen-third-party-licenses.py; do not edit.",
           ""]
    out += [f"  - {name}: {what}" for name, what, _ in PARTS]
    for name, what, files in PARTS:
        out += ["", "=" * 78, name, "=" * 78, ""]
        for f in files:
            body = stb_license() if f == "@stb" else (ROOT / f).read_text(encoding="utf-8").rstrip()
            out += [body, ""]
    return "\n".join(out).rstrip() + "\n"


def main():
    text = build()
    if "--check" in sys.argv:
        if not OUT.exists() or OUT.read_text(encoding="utf-8") != text:
            print("THIRD-PARTY-LICENSES.txt is out of date: run tools/gen-third-party-licenses.py")
            return 1
        return 0
    OUT.write_text(text, encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
