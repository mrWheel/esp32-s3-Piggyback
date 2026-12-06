<!--
fileVersion: [12] - 06-12-26 - 11:48
-->
# Hardware feedback checklist

Build `examples/basic/testProgram`, open the 115200-baud monitor, enter a number, then Enter.
The main menu groups every test into one of five submenus (1 position, 2 colour, 3 text - the
startup default, 4 SD card, 5 other); `9` always returns to the main menu.

- Position tests (main menu `1`, options `1`-`4` corners A-D): report which labeled corner
  block is visible, clipped, displaced, or missing.
- Color tests (main menu `2`) option `1` vertical stripes: report `V1..V8` from left to right
  and the observed color for each.
- Color tests option `2` horizontal stripes: report `H1..H8` from top to bottom and the
  observed color for each.
- Color tests options `3`-`6` (reference, background, inversion off/on): report the label and
  observed color, not only the raw hex value.
- Position tests option `6` rotation: report orientation number and which edge/corner is
  incorrect.
- Color tests option `8` partial update: confirm the surrounding checkerboard remains
  unchanged.
- Text tests (main menu `3`) option `6` overwrite: confirm `123456789` becomes only `99` (no
  old characters).
- Font scale test: in the text tests (main menu `3`) choose `5` (legacy text settings) and
  press `0` Enter to draw the standard
  overview: one line per scale step (scale 1, 2 and 3; cells 8, 16 and 24 px tall with advances
  6, 12 and 18 px), each line in its own scaled cell. The glyph ink is FreeType-rendered
  DejaVu Sans Mono fitted into these scaled cells. Then press `6` Enter to type your own text
  (drawn at the selected scale and at the selected x/y position). Check for clean strokes, no
  doubled or ragged lines, `g j p q y` and `, ; _` descending below the text baseline in the
  16 px and 24 px lines (lowercase is real lowercase on every line), clearly distinct
  `0`/`O`, `1`/`l`/`I` and `5`/`S`, real accent glyphs for `é ë` plus `° €`, and unknown bytes
  as hollow boxes.
  Glyph coverage is also provable without hardware via the host check
  `tools/font_check/font_check.c` (see "Host check" below; must report `0 failures`).
- Pixel-size browser (text tests = main menu `3`, the startup default): the screen must clear
  at boot and show every printable ASCII character (32..126) at the default pixel height
  (18 px), flowed over as many lines as fit below the title with a 2 px gap between the title
  and the rows and between the rows (the cells fill their whole cell height, so the browser
  adds its own line spacing), with an `18 PX` title (the size label on top is always drawn with
  the 16 px cell). **The text menu stays active while the sizes loop:** turning the rotary
  encoder redraws the characters one exposed pixel size larger (turning the other way one
  smaller); after 30 px it must wrap back to 16 px and vice versa, and the monitor must log the
  new height. Keyboard options `1`/`2`/`3` step and redraw the same page, proving the sizes are
  reachable both from the menu and from the knob. **Neither button may ever leave this
  default menu:** the aux button must be ignored, and the encoder button must do nothing while
  every height carries one source (released state); while a height registers more than one
  drawing source (development candidate review, fontsChoice.md decision D7) the title gains an
  `S:<n>/<m>` indicator and the encoder button only steps through the sources (source 1 is the
  shipping face). Typing `9` is the only way back to the main menu.
- Pixel-height text API (exposed heights 16, 17, 18, 19, 20, 22, 24, 26 and 30 px): from the
  text tests (main menu `3`) enter `4`
  Enter to open the pixel-height submenu (current height defaults to `18 px`, the recommended
  default; `9` returns to the text menu).
  Acceptance per height - press `1` Enter to cycle the height through the exposed sizes (wraps
  after 30 to 16), and at
  every height check:
  1. The metrics line reports the documented advance (16:11, 17:11, 18:10, 19:11, 20:12, 22:12,
     24:14, 26:15, 30:17 px) and cell height equal to the selected height
     (ascent + descent rows; Regular and Bold share the advance).
  2. `2` Enter pages through the complete printable ASCII sample (32..126 plus the legibility
     line) in regular weight: every glyph visible, nothing clipped, uniform advance, stable
     baselines, lowercase drawn as lowercase on every height, `g j p q y , ;` descending below
     the baseline and reaching the last descent row on every height (the underscore sits in the
     descent rows), unknown bytes as hollow boxes.
  3. `3` Enter repeats the sample in bold: this is the real DejaVu Sans Mono **Bold** face
     (not pixel doubling) - strokes read heavier while the small counters in `8`, `e` and `a`
     stay open (compare regular versus bold at normal viewing distance; record any
     size-specific observation).
  4. `4` Enter shows the comparison screen: solid reference blocks alternate with the sample
     line drawn normally and bold; every blue block must be exactly the selected cell height,
     the white text rows must have stable baselines and the descenders must fit the cell.
  5. `5` Enter demonstrates long-label replacement: after confirming the long label, the short
     label must appear with no stale pixels to its right (previous rectangle cleared via the
     metrics API and `tft_ec11_fill_rect()`).
  6. `6` Enter draws clipped text at the right and bottom edges (must clip, report OK), a
     fully-offscreen draw (must report INVALID_ARG) and a partially left-offscreen draw (must
     clip). Check screen edges in both rotations (rotation via the position tests, main menu
     `1` option `6`).
  7. Also check the Dutch sample: `é ë ° €` draw real glyphs (no accent folding), and the
     meter/counter style pages (pixel-height submenu options 2-4) refresh cleanly when
     values change length.
  Hardware items above are PENDING until reviewed on the actual ST7789 at normal viewing
  distance. Data-level coverage for every height and both styles is provable without hardware
  via the host check (see below).
- Font source demo (`examples/fontTest`): build and flash, then observe on serial and screen:
  phase 1 draws with the embedded (linked-in) assets; phase 2 mounts the provisioned `fonts`
  LittleFS partition read-only at `/fonts` and draws with both styles from the TTF files
  (metrics lines must match the embedded ones); phase 3 selects a missing file and the engine
  must keep drawing (embedded fallback of the same style while `CONFIG_TFT_EC11_FONT_EMBED=y`)
  and later draws must return to the embedded face after `tft_ec11_font_set_source(style,
  NULL)`. The filesystem is unmounted only after `tft_ec11_font_deinit()`. Also test the
  not-provisioned case: flash without the `fonts` partition image (`idf.py -B build
  partition-table-flash` only) and confirm the demo logs the mount failure and keeps drawing
  with the embedded assets.

## Host check (no hardware)

Run from the repository root (requires host FreeType, e.g. `brew install freetype`):

```sh
cc -std=c11 -DTFT_EC11_HOST_TEST -DCONFIG_TFT_EC11_FONT_EMBED=0 \
   -I tools/font_check/host_shim -I components/esp32_s3_piggyback/include \
   -I components/esp32_s3_piggyback tools/font_check/font_check.c \
   components/esp32_s3_piggyback/esp32_s3_piggyback_text.c \
   $(pkg-config --cflags --libs freetype2) -o font_check && ./font_check
```

Current result on the development machine: `103 checks, 0 failures` (the two `E:` log lines
around the missing-file test are the expected engine warnings). `./font_check -dump <height>
components/esp32_s3_piggyback/assets` prints ASCII art of one draw per style for visual review.

## Font engine test results (FreeType migration)

Measured on the development machine (ESP-IDF v6.0.2, `idf.py size`, host check above):

| Item                                                       | Result                       |
|------------------------------------------------------------|------------------------------|
| Host engine check                                          | 103 checks, 0 failures       |
| App binary before migration (factory app)                  | 329,104 B                    |
| App binary with FreeType + embedded DejaVu pair            | 1,393,168 B (root project)   |
| Smallest app partition (custom `partitions.csv`, 8 MiB flash) | 0x2d0000 = 2,949,120 B   |
| App partition headroom after migration                     | ~53% free                    |
| `examples/fontTest` app (+ LittleFS component)             | 1,358,608 B, ~54% free       |
| All examples (`testProgram`, `displayTest`, `inputTest`, `sdcardTest`, `fontTest`) | build clean |

Estimates pending on the physical board (need measurement, not estimates, before release):

- heap low-water marks with the engine loaded (FreeType library + two memory faces + the
  per-draw glyph/raster scratch buffers; PSRAM fallback is configured for the engine's
  allocations);
- first-draw and repeat-draw timings per height (calibration is cached per height/style, so
  expect one calibration cost per height after boot) at 16, 18, 24 and 30 px on a full
  meter-page refresh;
- embedded versus LittleFS draw timings (the file face streams from flash per glyph load);
- visual sweep at every height: `0O 1Il 5S gjpqy ,.;_ é ë ° €` (the `font_scale` 1..3
  sizes double as the legacy reference; the pixel-height API exposes 16..30 px, and requests
  of 12..15 px draw at the snapped 16 px);
- all four rotations with text, repeated `tft_ec11_init()`/`deinit()` cycles, and recovery
  after an unmounted filesystem, a missing asset and an allocation failure (no crash, errors
  reported, embedded source keeps working when `CONFIG_TFT_EC11_FONT_EMBED=y`).

- Events check (other tests, main menu `5` option `1`): press both buttons and turn the
  encoder; compare the monitor
  lines (`ENCODER`/`AUX` `Pressed`, `Released Short/Medium/Long` with measured duration,
  `Encoder turn left/right n steps`) against reality; press Enter to stop.

The program logs display dimensions and each operation result. Entering a number that is not
on the list prints the main menu again.
