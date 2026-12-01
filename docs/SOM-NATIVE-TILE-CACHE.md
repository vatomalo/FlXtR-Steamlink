# Native Snes9x tile cache experiment

The pinned libretro/snes9x2005 revision already has per-depth address-based
tile caches. The new patch adds a content-addressed second level ONLY on
ConvertTile misses. 256 two-way sets store raw planar bytes and decoded
64-byte index images (about 65 KiB). Exact byte comparisons include depth.
No palette or compositing state is cached. Original native invalidation
and blank-tile results are unchanged.

The Steam Link build script applies the patch automatically to both SNES
variants. Other packaging paths need separate verification.

A/B: launch the same rebuilt core with FLXTR_SNES_TILE_CACHE=0 and =1 in
separate processes. Compare same save, input sequence, frame hashes, audio
and frame-time percentiles. Include animated tiles, palette changes,
2/4/8bpp, direct color, state loads and map transitions. The optimization
is experimental: no measured improvement or compilation is claimed yet.

Rollback: set FLXTR_SNES_TILE_CACHE=0 before process launch or remove the
patch and rebuild.
