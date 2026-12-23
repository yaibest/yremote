# XZ Embedded

- Version: tag `v2024-12-30` (commit `ae63ae3a36ed01724674e8f3d750dc47bf125410`) of https://github.com/tukaani-project/xz-embedded.
- License: 0BSD (`LICENSE`, upstream's `COPYING`).
- What is here: the decoder only, as upstream lays it out for userspace: `linux/include/linux/xz.h`, `userspace/xz_config.h`
  and `linux/lib/xz/` (`xz_private.h`, `xz_stream.h`, `xz_lzma2.h`, `xz_crc32.c`, `xz_crc64.c`, `xz_dec_stream.c`,
  `xz_dec_lzma2.c`, `xz_dec_bcj.c`), all in `src/`. Not edited. Built with `XZ_USE_CRC64`, `XZ_DEC_X86`, `XZ_DEC_ARM64`
  (CMakeLists.txt's `ycode_xz`).
- Used by `src/media/unxz.c`: the SSH hosts' builds are released as `ycoded-<machine>.xz` (xz -9e with the x86 or ARM64
  filter, `tools/pack-hostbuild.sh`); this computer checks a downloaded one by unpacking it, and unpacks it for a host
  that has no xz able to (docs/remote.md "主机的构建").
- To update: check out the new tag, copy the same files, update the version above, run `tools/gen-third-party-licenses.py`.
