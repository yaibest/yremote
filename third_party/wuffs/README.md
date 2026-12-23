# Wuffs (header only here)

`wuffs-v0.4.c` from google/wuffs at commit `7411f488fe2e2c205c3d3b3d28638b7356522930`
(`WUFFS_VERSION_STRING` 0.4.0-alpha.10+3966.20260623), the copy libghostty-vt
`vt-1.0.1` pins. MIT or Apache-2.0.

ycode includes it **without** `WUFFS_IMPLEMENTATION`, with the modules
libghostty-vt builds (`src/ui/png.c` lists them), so the declarations match
the implementation already inside `libghostty-vt.a`. When libghostty-vt is
updated, copy the `wuffs-v0.4.c` its `pkg/wuffs` pins over this one.
