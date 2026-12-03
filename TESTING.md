fileVersion: [6] - 03-12-2026 - 18:58

# Hardware feedback checklist

Build `examples/basic/testProgram`, open the 115200-baud monitor, enter a letter, then Enter.

- Corner test A-D: report which labeled corner block is visible, clipped, displaced, or missing.
- Vertical stripes E: report `V1..V8` from left to right and the observed color for each.
- Horizontal stripes F: report `H1..H8` from top to bottom and the observed color for each.
- Color/inversion tests: report the label and observed color, not only the raw hex value.
- Rotation test: report orientation number and which edge/corner is incorrect.
- Partial-update test: confirm the surrounding checkerboard remains unchanged.
- Text overwrite test: confirm `123456789` becomes only `99` (no old characters).
- Font faces test: in the `J` text-settings submenu, press `0` Enter to draw the standard
  overview: one line per native face (6x8, 8x12, 9x16; all cells include the 1 px gap), each
  line in its own face. Then press `6` Enter to type your own text (drawn in the 6x8 face at the
  selected x/y position). Check for 1 px strokes, no doubled or ragged lines, `g j p q y` and
  `, ; _` descending below the text baseline in the 8x12 and 9x16 faces, clearly distinct
  `0`/`O`, `1`/`l`/`I` and `5`/`S`, and unknown bytes as hollow boxes.
  Glyph coverage is also provable without hardware via the host check
  `tools/font_check/font_check.c` (prints every glyph of every face; must report
  `FONT CHECK OK`).
- Pixel-size browser (text-settings option `9`): from the `J` submenu press `9` Enter. The
  screen must clear and show every printable ASCII character (32..126) at the smallest pixel
  height (10 px), flowed over as many lines as fit below the title with a 2 px gap between the
  title and the rows and between the rows (the 14..18 px faces fill their whole cell, so the
  browser adds its own line spacing), with a `10 PX` title (the
  size label on top is always drawn with the 15 px face). Turn the
  rotary encoder: every turn redraws the characters one pixel size larger (turning the other way
  one smaller); after 18 px it must wrap back to 10 px and vice versa, and the monitor must
  log the new height. Press the encoder button to return to the text menu.
- Pixel-height text API (heights 10..18 px): from the main menu enter `10` Enter to open the
  pixel-height submenu (current height defaults to `11 px`, the recommended starting size).
  Acceptance per height - press `1` Enter to cycle 10 -> 11 -> ... -> 18 -> 10, and at every height
  check:
  1. The metrics line reports the documented advance (10:8, 11:9, 12:10, 13:10, 14:12, 15:12,
     16:12, 17:12, 18:12 px) and cell height equal to the selected height.
  2. `2` Enter pages through the complete printable ASCII sample (32..126 plus the legibility
     line) in regular weight: every glyph visible, nothing clipped, uniform advance, stable
     baselines, `g j p q y , ;` descending below the baseline on 10..13 px, lowercase drawn
     as lowercase on 14..18 px (compact design: `g j p q y` end on the baseline, no
     descenders), unknown bytes as hollow boxes.
  3. `3` Enter repeats the sample in bold: strokes read one pixel heavier without merging the
     small counters in `8`, `e` and `a` (compare regular versus bold at normal viewing distance;
     record any size-specific design adjustment).
  4. `4` Enter shows the comparison screen: solid reference blocks alternate with the sample
     line drawn normally and bold; every blue block must be exactly the selected cell height,
     the white text rows must have stable baselines and the descenders must fit the cell.
  5. `5` Enter demonstrates long-label replacement: after confirming the long label, the short
     label must appear with no stale pixels to its right (previous rectangle cleared via the
     metrics API and `tft_ec11_fill_rect()`).
  6. `6` Enter draws clipped text at the right and bottom edges (must clip, report OK), a
     fully-offscreen draw (must report INVALID_ARG) and a partially left-offscreen draw (must
     clip). Check screen edges in both rotations (rotation via `H` Enter from the main menu).
  Hardware items above are PENDING until reviewed on the actual ST7789 at normal viewing
  distance. Data-level coverage for all nine heights is provable without hardware via the host
  check `tools/font_check/font_check.c` (must report `FONT CHECK OK`), and the bitmap artwork
  via the generated contact sheets `tools/font_gen/out/contact_<nn>px.png`.
- Input tests: compare monitor event type, signed step count, and measured press duration.

The program logs display dimensions and each operation result. Press `M` Enter to print the menu again.
