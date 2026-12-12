# NwDoom textures

Put your own pictures here, then run `build.sh` in the repo root to copy them
into the OS root filesystem and rebuild the ISO.

| File | Slot | Used for |
|------|------|----------|
| `floor.png` | 0 | reserved floor texture |
| `grass.png` | 1 | the floor / ground band |
| `wall.png` | 2 | optional wall texture (if missing, walls are solid colour) |

Baseline PNG or JPEG, any size — NwDoom resamples them to 64x64. Only
`grass.png` is required for the classic look; `floor.png` and `wall.png` are
optional. The files are copied to `/sys/doom/` inside NwOS.
