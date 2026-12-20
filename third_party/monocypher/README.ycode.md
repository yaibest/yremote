# Monocypher in ycode

Monocypher 4.0.3 (https://monocypher.org, tag `4.0.3` = `ab2b16dd619ad5f6979a4fbe69cfa324a6fcc35f`), dual-licensed
BSD-2-Clause or CC0-1.0; ycode uses it under the BSD-2-Clause license. Files copied unchanged from the release tarball
`monocypher-4.0.3.tar.gz`: `src/monocypher.{c,h}`, `src/optional/monocypher-ed25519.{c,h}`, `LICENCE.md`.

What ycode uses: Ed25519 signature checks (`crypto_ed25519_check`, the optional SHA-512 module) and BLAKE2b, to verify
minisign signatures of the update manifests (`src/core/update/`, `docs/releasing.md`). Nothing signs or encrypts.

Built as its own C99 static target (`ycode_monocypher` in `CMakeLists.txt`) without warnings. To update: replace the
five files from a new release, update the version above, and run `tools/gen-third-party-licenses.py`.
