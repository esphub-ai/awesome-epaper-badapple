# awesome-epaper-badapple

How close can a 960 × 540 e-paper display get to 30 FPS video? This experiment runs the same differential refresh algorithm on three ESP32-S3 boards. It counts **video frames presented**, **full-panel scans** and **frames skipped** separately.

[Install from EspHub](https://esphub.ai/projects/e-paper-bad-apple) · [Refresh algorithm](projects/epaper-badapple/codec.h) · [Scan timing](projects/epaper-badapple/scan.c) · [Run the benchmark](#measure-a-run)

| ![Apple and moving dots](projects/epaper-badapple/images/cover.png) | ![Silhouettes crossing a reversed circle](projects/epaper-badapple/images/inversion.png) |
|---|---|
| Moving edges | Black and white reversal |

These are firmware framebuffer captures. The display model applies the drive commands to ideal pixels. It cannot show panel response time or residual images.

## Hardware results

One complete run per board with the same 6,572-frame, 30 FPS silent Bad Apple!! workload. The table uses the earlier device builds with the clip embedded. The public build shares the player and adds optional microSD input. Results for a new release should be measured again.

| Board | Active time | Frames skipped | Video FPS | Panel scans | Scans/s |
|---|---:|---:|---:|---:|---:|
| [LILYGO T5S3 Pro Lite](https://esphub.ai/boards/lilygo/t5s3-pro-lite) | 219.148 s | 11 | 29.939 | 8,830 | 40.292 |
| [M5Stack PaperS3](https://esphub.ai/boards/m5stack/papers3) | 219.147 s | 12 | 29.934 | 8,855 | 40.407 |
| [M5Stack PaperDIY](https://esphub.ai/boards/m5stack/paper-diy) | 219.136 s | 12 | 29.936 | 8,699 | 39.697 |

The 60 Hz setting is a scheduling target. At about 40 scans/s a changed pixel can receive four drive pulses over roughly 100 ms. A reversal during that interval changes the drive direction on the next scan. The FPS counter measures software presentation. Use a high-speed camera or a photodiode to test optical settling.

## Try it

Install the matching app on [EspHub](https://esphub.ai/projects/e-paper-bad-apple). The display starts with a black clear, holds for 300 ms on T5 and PaperS3 or 500 ms on PaperDIY and runs a 12-second original motion test at 30 FPS. The upper-left readout averages presentations over about one second. Playback ends on a static replay symbol with panel power off.

| Supported board ID | Pause / resume | Replay |
|---|---|---|
| `lilygo/t5s3-pro-lite` | Press BOOT | Press the S3 side key |
| `m5stack/papers3` | Tap the screen | Tap after playback ends |
| `m5stack/paper-diy` | Press A | Press B |

All three boards have 16 MB flash and 8 MB octal PSRAM. Send `{"action":"toggle"}` or `{"action":"replay"}` through EspHub for remote control. To return to EspHub Bootloader on any supported board, use the connected device's `bootloader_enter` action. The release contains only an app image. Keep the installed partition table and bootloader.

**Use short supervised runs.** These experimental timings trade contrast and ghosting for speed. Stop if the display shows persistent artifacts or unusual heating. The timings and pins apply only to the three listed boards.

### Play Bad Apple!! or another local clip

The public firmware includes the original test pattern. Supply your own video for the full benchmark. With Python 3 and FFmpeg on your computer, run

```sh
python3 tools/pack.py input.mp4 badapple.pmv --fps 30
```

Copy `badapple.pmv` to the root of a FAT32 microSD card and insert it before startup. The app preloads up to 4 MiB into PSRAM before enabling the panel. A missing file or unsupported header selects the built-in clip. A decode error stops playback and powers down the panel. The app does not format the card. Check the `motion.source` event for `"card":true`.

The packer preserves aspect ratio inside 320 × 180, thresholds to one bit per pixel, and discards audio. A 4:3 source fills a 720 × 540 area on the panel. Use 4:3 to keep the FPS label in the left bar. For a local embedded build, pass `projects/epaper-badapple/movie.pmv` as the output in a separate working copy. Keep private clips out of commits.

## How the algorithm works

1. **Decode against the previous frame.** Each PMV1 packet encodes the shortest of a raw frame, a frame XOR, or a row XOR, compressed with zlib. A zero-length packet repeats the frame. When late, decode all dependencies and present only the target frame.
2. **Isolate the overlay.** Draw FPS in a separate display buffer so digits never enter the next XOR reference.
3. **Drive only recent changes.** XOR each displayed image against the last scan. OR the last four change masks and use the newest pixel polarity. The central video area returns to neutral after four scans without a change. Every scan still shifts all 540 rows.
4. **Expand at the bus.** A lookup table expands four source pixels to twelve two-bit commands. DMA sends alternating row buffers over i80. LILYGO uses 240 bytes per row and both M5Stack boards pad to 256 with neutral commands.
5. **Reset the history after clearing.** On T5 and PaperS3 the boot clear uses the white-to-black endpoint of the reader waveform. Resume and replay clear to white. The scan loop estimates pulse duration from the endpoints and limits each direction to eight sweeps. It does not run the reader's full grayscale waveform for each frame.

### PaperDIY contrast test

![PaperDIY framebuffer with the enlarged FPS readout](projects/epaper-badapple/images/paperdiy.png)

PaperDIY uses two white conditioning scans followed by six black scans and one neutral scan. It starts playback and replay from black and leaves a white replay symbol on black. The readout occupies the top-left 120 × 138 pixels. Digits receive up to six scans after a change. The first two video scans also drive the outer 120 pixels on each side.

During longer runs, the driver spreads an extra pulse per edge pixel across 128 scans (about 3.2 seconds at 40 scans/s). It follows the current video color, so full-width clips retain their edges. This stops after 72 cycles per uninterrupted segment. Compare the side bars and digits about 20 seconds into a 4:3 clip to check for fading on the physical display.

## Measure a run

Capture `motion.progress` and `motion.complete` from a single boot with EspHub `logs_read`. Save the JSON response or plain event lines, then run

```sh
python3 tools/measure.py playback.log
```

The final counters give `video_fps = (frames - skipped) × 1000 / ms` and `scan_hz = scans × 1000 / ms`. Pauses are excluded. Compare runs with the same clip, frame rate, temperature and supply. Check the white background after the moving silhouette for residual edges. Change one variable at a time and record the firmware revision with each result.

## Build and verify

[One project](projects/epaper-badapple/project.json) targets all three boards. The EspHub project ID is `c9725585-554f-4558-8d85-cc7509acc1fe`. Use ESP-IDF v5.5.4 with the ESP32-S3 toolchain, Node.js 24, Python 3, a C compiler and zlib development headers.

```sh
npm run validate
npm test
bash tests/check.sh
python3 scripts/build.py --all --version 0.4.0
```

Each target writes a separate `dist/epaper-badapple/<vendor>_<board>/app.bin`, checksum and build descriptor. The default app slot is 8 MiB. The [pinned SDK](sdk.version) handles Wi-Fi and EspHub OTA. To regenerate the original demonstration, install NumPy and Pillow and run `python3 tools/demo.py` from the repository root.

## Credits

The scan loop builds on Wenting Zhang's PaperBoy / Modos Smooth Graphics. The clearing waveform comes from the PaperS3 reader. See [sources and licenses](projects/epaper-badapple/NOTICE.md) and the [MIT license](LICENSE).
