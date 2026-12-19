# YRemote: the usual ways in (`make help`). The real work is CMake's, tests/run.sh's and tools/package.sh's.
#
#   make                 debug build with ASan / UBSan (build/), the app included
#   make release         release build (build-rel/)
#   make run             the app from the debug build (YREMOTE_DATA_DIR etc. as you set them)
#   make test            tests/run.sh (unit, the lab's checks: service, reconnect, files, sound, displays)
#   make unit            only the unit tests          make fuzz      the fuzz corpora once    make check   layers
#   make package         macOS: ad hoc signed zip + dmg in dist/ (runs on this Mac)
#   make package-signed  macOS: signed with this Mac's certificate (SIGN_ID=auto: Developer ID first, else Apple
#                        Development; or SIGN_ID="name or SHA-1"), hardened runtime, checked
#   make notarize        package-signed, then Apple's notary (NOTARY_PROFILE, made once with
#                        `xcrun notarytool store-credentials NAME`; this uploads the package to Apple)
#   make package-win     builds on WIN_HOST (default 102windev) over ssh, zips dist/YRemote-<ver>-windows.zip;
#                        WIN_SIGN=<certificate SHA-1 in that machine's store> signs it there with signtool
#   make identities      the code signing identities in this Mac's keychain
#   make clean           the build directories (not dist/)    make distclean   and dist/
#
# Variables: JOBS (8), SIGN_ID (auto), NOTARY_PROFILE, WIN_HOST, WIN_DIR, WIN_SIGN.

JOBS          ?= 8
SIGN_ID       ?= auto
NOTARY_PROFILE ?=
WIN_HOST      ?= 102windev
WIN_DIR       ?= yr/yremote2
WIN_SIGN      ?=
VERSION       := $(shell tools/package.sh version)

.PHONY: all debug release run test unit fuzz check package package-signed notarize package-win identities clean distclean help version

all: debug

debug:
	cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DYREMOTE_ASAN=ON -DYREMOTE_UI=ON >/dev/null
	cmake --build build -j$(JOBS)

release:
	cmake -S . -B build-rel -DCMAKE_BUILD_TYPE=Release >/dev/null
	cmake --build build-rel -j$(JOBS)

run: debug
	build/YRemote.app/Contents/MacOS/YRemote

test:
	tests/run.sh

unit: debug
	build/yremote_unit

fuzz:
	tools/fuzz.sh replay

check:
	tools/check-deps.sh

package:
	tools/package.sh mac

package-signed:
	tools/package.sh mac --sign "$(SIGN_ID)"

notarize:
	@test -n "$(NOTARY_PROFILE)" || { echo "make notarize NOTARY_PROFILE=<name>  (once: xcrun notarytool store-credentials <name>)"; exit 2; }
	tools/package.sh mac --sign "$(SIGN_ID)" --notarize "$(NOTARY_PROFILE)"

package-win:
	WIN_HOST=$(WIN_HOST) WIN_DIR=$(WIN_DIR) tools/win-build.sh $(if $(WIN_SIGN),--sign $(WIN_SIGN))
	tools/package.sh win dist/win-build

identities:
	@security find-identity -v -p codesigning

version:
	@echo $(VERSION)

clean:
	rm -rf build build-rel build-fuzz tmp/uibuild

distclean: clean
	rm -rf dist

help:
	@sed -n '2,20p' Makefile | sed 's/^# \{0,1\}//'
