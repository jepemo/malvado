# Indexed texture benchmark (milestone 1)

This standalone experiment compares an RGBA-expanded CPU palette cache with a
GPU index-and-coverage texture and a GLSL palette lookup. It does not add a
production API. The benchmark is in `tools/benchmarks/indexed_texture.c`.

## Run

Configure and build the desktop raylib target, then run it with a display:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build --target benchmark-indexed-texture --parallel
./build/benchmark-indexed-texture --frames 30
```

The default is 120 frames for each case. The first five frames are not included
in the reported percentiles. The hidden window uses the normal raylib desktop
OpenGL backend. The program logs the renderer and GLSL version at startup.

The source PNG is generated with four exact RGB colors and alpha values 0, 128,
and 255. The benchmark decodes it with `LoadImageFromMemory`, the same raylib
decoder used by `mv_image_from_png`. It checks each decoded RGB value against
the four source colors, then stores alpha in a separate coverage channel. This
keeps coverage independent from the palette index. Both render paths use point
filtering and alpha blending.

Each case uses 64, 256, or 1,024 actors; one shared palette or four actor
variants; and either a static palette or an update every frame. The CPU update
rewrites and uploads each used expanded texture. The GPU update changes the
palette uniform. For four GPU variants, the benchmark changes the uniform and
explicitly flushes the raylib batch between actors. This models the cost of a
per-actor uniform palette with raylib's current immediate draw path. The CPU
path changes texture when an actor changes palette.

`update_p50_ms` times the palette update work. `submit_p50_ms` times the CPU
draw submission portion of the frame. `frame_p50_ms` and `frame_p95_ms` include
`EndDrawing`, driver work, and present effects. These are CPU wall-clock
measurements, not isolated GPU timings. The reported batch changes are the
benchmark's expected texture/uniform transitions; they are not a GPU draw-call
counter.

## Results on this machine

Measured on macOS 26.6.2 (Darwin 25.6), Apple M2 Pro, raylib 6.2, GLFW desktop
backend, with a hidden 1280×800 window. raylib requested its OpenGL 3.3 profile;
the driver reported OpenGL 4.1 / GLSL 4.10, Apple M2 Pro renderer, and Metal
90.5. Command: `./build/benchmark-indexed-texture --frames 30`.

All times are milliseconds. CPU/GPU figures are p50 except frame p95.

| Actors | Palettes | Update | CPU update / submit / frame p95 | GPU update / submit / frame p95 |
| ---: | ---: | --- | ---: | ---: |
| 64 | 1 | static | 0.000 / 0.007 / 0.682 | 0.000 / 0.026 / 0.916 |
| 64 | 1 | every frame | 0.086 / 0.007 / 0.460 | 0.000 / 0.029 / 0.458 |
| 64 | 4 | static | 0.000 / 0.008 / 0.334 | 0.000 / 13.137 / 15.416 |
| 64 | 4 | every frame | 0.084 / 0.008 / 0.269 | 0.000 / 13.126 / 15.947 |
| 256 | 1 | static | 0.000 / 0.022 / 0.355 | 0.000 / 0.049 / 0.389 |
| 256 | 1 | every frame | 0.068 / 0.022 / 0.259 | 0.000 / 0.041 / 0.363 |
| 256 | 4 | static | 0.000 / 0.193 / 0.679 | 0.000 / 57.129 / 59.199 |
| 256 | 4 | every frame | 0.076 / 0.210 / 1.306 | 0.000 / 57.389 / 59.612 |
| 1,024 | 1 | static | 0.000 / 0.108 / 0.340 | 0.000 / 0.123 / 0.330 |
| 1,024 | 1 | every frame | 0.069 / 0.100 / 0.303 | 0.000 / 0.127 / 0.348 |
| 1,024 | 4 | static | 0.000 / 0.956 / 2.326 | 0.000 / 229.390 / 232.613 |
| 1,024 | 4 | every frame | 0.085 / 0.930 / 2.226 | 0.001 / 229.893 / 234.797 |

The generated PNG was 542 bytes. One decoded RGBA image is 4,096 bytes. One
expanded cache variant is 4,096 bytes; four variants are 16,384 bytes. The GPU
index-plus-coverage image is 2,048 bytes, plus 16 bytes per four-color palette
(64 bytes for four palettes). These are payload sizes, not measured allocator or
driver allocation totals. Dynamic CPU uploads transfer 4,096 bytes per used
variant per update; the single-palette GPU case sends a 64-byte uniform update.
With four GPU variants, the implementation also sends a 64-byte uniform per
actor to select that actor's colors. The program prints this uniform payload and
the CPU update payload estimate for each case.

For one shared palette, indexed rendering used more CPU submission time in this
small workload. The indexed update itself was cheaper, but total frame time was
not consistently lower than CPU expansion. With four per-actor palettes,
uniform changes forced one explicit batch flush per actor transition and made
the GPU case much slower. This is evidence against changing palettes through
one uniform per draw in the current raylib path. CPU-expanded variants performed
better in this experiment, but it does not measure a shared cache, lookup cost,
or lifetime. A cache shared by source and palette while in use remains a
candidate, not a measured result. A future GPU design would need to batch
palette identity with the sprite draw.

This is one desktop GPU and one 32×32 sprite. It does not isolate GPU time, count
actual GPU draw calls, test other GLSL versions, or represent mobile-class
hardware. The results are exploratory and do not set performance thresholds or
select a production API.

## Production scope

The first implementation uses a CPU-expanded cache. It reuses raylib's PNG
decoder and maps decoded opaque RGB values exactly against an explicit palette.
This works with ordinary PNG exports and adds no image decoder. Native indexed
PNG import could preserve duplicate color indices and per-entry transparency,
but raylib's RGBA output does not retain those indices. FPG already preserves
indices, but requiring FPG would add a conversion step to the PNG workflow.
Both native index import paths remain separate work.

The production cache retains one index byte and one coverage byte per pixel.
The default texture and each leased override use four bytes per pixel before
driver overhead. Unchanged palettes do not trigger uploads. On a change, the
cache expands and uploads a complete replacement for the affected texture;
the benchmark instead measures in-place uploads, so its update timings are
comparative evidence rather than production timings.
