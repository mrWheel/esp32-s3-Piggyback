fileVersion: [6] - 04-12-2026 - 11:53

# esp32_s3_piggyback

Native ESP-IDF component and hardware test projects for the ESP32-S3 Piggyback board.

## Requirements

- ESP-IDF 5.1 or newer
- ESP32-S3 target
- USB serial/JTAG or UART monitor at 115200 baud

## Build the interactive test program

Open the repository root in VS Code, or use:

```sh
idf.py set-target esp32s3
idf.py menuconfig
idf.py build flash monitor
```

The root project builds the same source as `examples/basic/testProgram`, so it is immediately useful
after extracting the ZIP. The example directory can also be built as an independent ESP-IDF project.

Every menu choice is a letter A-Z (case-insensitive) followed by Enter. Pressing Enter on an
empty line redraws the menu. `M` opens the SD card diagnostic submenu (see below).
The visual tests print stable labels in the monitor, so observations can be reported without ambiguity.

## Initializing the component

Every application must call `tft_ec11_init()` before any other component function, and
`tft_ec11_inputs_start()` before it can receive encoder/button events. A minimal `app_main()`
looks like this:

```c
#include "esp32_s3_piggyback.h"
#include "esp_log.h"

void app_main(void)
{
    //-- Bring up SPI, GPIO, the ST7789 panel, and apply the Kconfig defaults (rotation, inversion)
    ESP_ERROR_CHECK(tft_ec11_init());

    //-- Start the encoder ISR and the button polling task; queue holds up to 32 pending events
    ESP_ERROR_CHECK(tft_ec11_inputs_start(32));

    tft_ec11_set_background(TFT_EC11_BLACK);
    tft_ec11_set_text_style(TFT_EC11_WHITE, 1);
    tft_ec11_clear();
    tft_ec11_draw_text_simple(10, 10, "Ready");

    tft_ec11_event_t event;

    while (true)
    {
        if (tft_ec11_get_event(&event, portMAX_DELAY))
        {
            if (event.type == TFT_EC11_EVENT_ROTATE)
            {
                ESP_LOGI("app", "rotate steps=%ld", (long)event.steps);
            }
            else
            {
                ESP_LOGI("app", "button=%d press=%d duration=%lums",
                          event.type, event.press, (unsigned long)event.duration_ms);
            }
        }
    }
}
```

## Font sizes

There are three **native bitmap font sizes** (faces). Faces are named after their character cell
(matrix): the glyph bitmap is 1 px narrower than the cell, the extra column is the inter-character
gap. Each face stores its own glyph bitmaps and is drawn pixel-accurate at its own size - glyphs
are never scaled, stretched or interpolated. Pick the face with `tft_ec11_draw_text_font()`:

| Face                   | Glyph  | Character advance | Line height (cleared area) |
|------------------------|--------|-------------------|----------------------------|
| `TFT_EC11_FONT_6x8`    | 5x7    | 6 px (1 px gap)   | 8 px                       |
| `TFT_EC11_FONT_8x12`   | 7x12   | 8 px (1 px gap)   | 12 px                      |
| `TFT_EC11_FONT_9x16`   | 8x16   | 9 px (1 px gap)   | 16 px                      |

The legacy size names `TFT_EC11_FONT_SMALL`, `TFT_EC11_FONT_MEDIUM` and `TFT_EC11_FONT_LARGE` are
kept as aliases of the matrix names with identical enum values; new code should prefer the
`TFT_EC11_FONT_<matrix>` names.

```c
// 6x8 face:  5x7 glyphs, 6 px per character, 8 px tall
tft_ec11_draw_text_font(10, 10, "Temp 21.5 C", TFT_EC11_FONT_6x8, TFT_EC11_BLACK, TFT_EC11_WHITE);

// 8x12 face: 7x12 glyphs, 8 px per character, 12 px tall
tft_ec11_draw_text_font(10, 30, "Temp 21.5 C", TFT_EC11_FONT_8x12, TFT_EC11_BLACK, TFT_EC11_WHITE);

// 9x16 face:  8x16 glyphs, 9 px per character, 16 px tall
tft_ec11_draw_text_font(10, 60, "Temp 21.5 C", TFT_EC11_FONT_9x16, TFT_EC11_BLACK, TFT_EC11_WHITE);
```

All three faces cover printable ASCII 32..126 (space..tilde), with real descenders (g j p q y , ;)
in all faces except the 5x7 one. The 7x12 face and larger draw lowercase as lowercase; the 5x7 face
folds lowercase to uppercase like the legacy API. Text is UTF-8; accented Latin-1 letters fold onto
their base glyph, unknown bytes render as a hollow box.

The `font_scale` (1-3) of `tft_ec11_set_text_style()` and `tft_ec11_draw_text_styled()` only
integer-scales the 5x7 face. To get sizes in between without stretched strokes, use
`tft_ec11_draw_text_font()` with `TFT_EC11_FONT_8x12` or larger instead.

## Pixel-height text (10-18 px)

Beside the three native faces there is a **pixel-height text API**: you ask for an integer
glyph-canvas height in physical TFT pixels and the component picks the matching bitmap strike.
Supported heights are **10 through 18 px inclusive**; **11 px is the recommended starting size**
(50% above the reviewed 5x7 design). Every character of one face shares its baseline, canvas
height and monospaced advance; the advance includes the spacing columns and the cell height is
exactly the requested height (add your own line spacing). The cell splits into `ascent_px`
rows (from the top of the cell through the baseline row, so the baseline sits at row
`ascent_px - 1`) and `descent_px` descender rows below it; `ascent_px + descent_px ==
cell_height_px`.

| Height (px) | Bitmap width (px) | Monospaced advance (px) |
| ---: | ---: | ---: |
| 10 | 7 | 8 |
| 11 (recommended) | 8 | 9 |
| 12 | 9 | 10 |
| 13 | 9 | 10 |
| 14 | 10 | 12 |
| 15 | 10 | 12 |
| 16 | 10 | 12 |
| 17 | 10 | 12 |
| 18 | 10 | 12 |

```c
tft_ec11_font_metrics_t metrics;
esp_err_t err = tft_ec11_get_font_metrics_px(11, &metrics);
if (err == ESP_OK)
{
    err = tft_ec11_draw_text_px(8, 12, "Energy 1234 W", 11,
                                TFT_EC11_BLACK, TFT_EC11_WHITE);
}
```

- `tft_ec11_get_font_metrics_px()` returns the monospaced advance, the cell height and the
  vertical metrics (`ascent_px`, `descent_px`, see above) and works before `tft_ec11_init()`.
  Unsupported heights (outside 10..18), null pointers and an empty
  string return `ESP_ERR_INVALID_ARG` (same empty-string convention as the other native text
  entry points) before any LCD transfer.
- `tft_ec11_draw_text_px()` delegates to `tft_ec11_draw_text_px_bold()` with `bold = false`.
  Bold extends every lit run one pixel to the right, confined to the cell including its
  spacing columns; the advance and height stay stable.
- The draw first clears exactly its own cells (decoded character count x advance, ascent plus
  descent rows deep) with the background colour, so the descent rows below the baseline are
  cleared and repainted like the rest of the cell. To replace a longer label with a shorter one,
  clear the previous
  bounding rectangle with the metrics and `tft_ec11_fill_rect()` first (see the `10` submenu
  of the test program, option `5`).
- Text entirely outside the display returns `ESP_ERR_INVALID_ARG` (existing transfer-path
  behaviour); partially clipped text clips and returns `ESP_OK`; genuine LCD transfer failures
  are propagated.
- Coverage and decoding are identical to the native faces: printable ASCII 32..126, UTF-8
  accented Latin-1 letters folded onto their base glyph, unknown bytes as the dedicated
  hollow-box fallback glyph. All nine faces draw lowercase as lowercase with real descenders:
  g j p q y and , ; carry lit pixels in the descent rows below the shared baseline on every
  face (the underscore also sits in the descent rows on the 14 through 18 px faces), while
  m n o e s x stop at the baseline.

### Face provenance and regeneration

All nine pixel-height faces are **original bitmap strikes authored for this component** (no
licensed outline font is rasterized, so no Reserved Font Name or license text applies). The
14 px face repartitions the reviewed 5x7 design into a six-row cap band plus one dedicated
descender row (every lit band pixel is still a solid 2x2 block and the one-column spacing of
the source is still two columns; digits and uppercase letters are the reviewed strikes with one
redundant band row dropped, lowercase letters are re-drawn at x-height inside the same band,
and g j p q y , ; _ carry ink in the descender row), the 15 px face adds one deliberate blank
top row to that grid, the 13 px
face deepens the descender tails of the 12 px strike with one extra row, the 10-12 px faces are
hand-authored with two-pixel stems where the glyph has room, and the 16/17/18 px faces are
nearest-neighbour row enlargements of the 14 px face (every output row is the 14 px row closest
to it, so each face fills its whole cell and the sizes grow strictly larger in 1 px steps, inheriting
the descender rows of the 14 px face). The deterministic host generator holds the artwork
and the self checks (metrics, coverage, fallback, unused bits, advance uniformity, monotonic
widths, the 14 px 2x2 block check, the shared-baseline checks (digits/uppercase touch the
baseline, the descender set has ink on every descent row, the x-height letters stop at the
baseline), the lowercase-not-folding and x-height band checks,
the 16/17/18 px row-enlargement checks and the flash budget):

```sh
python3 -E tools/font_gen/generate_font_sizes.py --in-place \
    components/esp32_s3_piggyback/esp32_s3_piggyback_font.c
python3 -E tools/font_gen/generate_font_sizes.py --contact tools/font_gen/out   # PNG review
cc -I components/esp32_s3_piggyback/include -o font_check \
   tools/font_check/font_check.c components/esp32_s3_piggyback/esp32_s3_piggyback_font.c && ./font_check
```

The generated `static const` tables (96 entries per face: 95 printable ASCII + fallback) live
between the `BEGIN/END GENERATED-PX-TABLES` markers in `esp32_s3_piggyback_font.c` and are
linked into `.rodata` (flash only - no PSRAM, internal RAM or heap). Budgeted bitmap data:
21,945 bytes of glyph rows + 231 bytes of dedicated fallback glyphs = 22,176 bytes; the link
map measures exactly 0x3c0+0x420+0x900+0x9c0+0xa80+0xb40+0xc00+0xcc0+0xd80 = 22,176 bytes plus
a 72-byte descriptor table. Contact sheets for 1:1 and enlarged review are in
`tools/font_gen/out/` (regenerate with the command above).

## API Reference

All functions are declared in `components/esp32_s3_piggyback/include/esp32_s3_piggyback.h`.

### Lifecycle

#### `esp_err_t tft_ec11_init(void)`

Initializes the SPI bus, backlight GPIO, and the ST7789 panel driver. Applies the default
rotation and inversion settings from Kconfig, turns the backlight on, and clears the screen.
Must be called once before any other component function.

```c
ESP_ERROR_CHECK(tft_ec11_init());
```

#### `esp_err_t tft_ec11_deinit(void)`

Stops input handling (equivalent to `tft_ec11_inputs_stop()`), turns off the backlight, and
releases the panel, SPI bus, and DMA buffers.

```c
tft_ec11_deinit();
```

### Display properties

#### `esp_err_t tft_ec11_set_rotation(uint8_t rotation)`

Sets the display rotation (`0`-`3`). Swaps `tft_ec11_width()`/`tft_ec11_height()` for the
odd rotations (`1` and `3`).

```c
tft_ec11_set_rotation(3);
printf("Now %ux%u\n", tft_ec11_width(), tft_ec11_height());
```

#### `esp_err_t tft_ec11_set_inversion(bool enabled)`

Turns the ST7789 color inversion on or off.

```c
tft_ec11_set_inversion(true);
```

#### `esp_err_t tft_ec11_set_backlight(bool enabled)`

Switches the backlight GPIO on or off.

```c
tft_ec11_set_backlight(false);
vTaskDelay(pdMS_TO_TICKS(1000));
tft_ec11_set_backlight(true);
```

#### `uint16_t tft_ec11_width(void)` / `uint16_t tft_ec11_height(void)`

Return the current logical display size in pixels, taking the active rotation into account.

```c
printf("Display is %u x %u\n", tft_ec11_width(), tft_ec11_height());
```

### Text style

#### `void tft_ec11_set_background(uint16_t color)`

Sets the global background color (RGB565), used by `tft_ec11_clear()` and by the text
functions that use the global style.

```c
tft_ec11_set_background(TFT_EC11_BLUE);
tft_ec11_clear();
```

#### `void tft_ec11_set_text_style(uint16_t foreground, uint8_t scale)`

Sets the global foreground color and monospace font scale (`1`-`3`) used by
`tft_ec11_draw_text_simple()` and `tft_ec11_draw_text()`.

```c
tft_ec11_set_text_style(TFT_EC11_YELLOW, 2);
```

#### `tft_ec11_text_style_t tft_ec11_get_text_style(void)`

Returns the current global style (`background`, `foreground`, `font_scale`).

```c
tft_ec11_text_style_t style = tft_ec11_get_text_style();
printf("bg=%04X fg=%04X scale=%u\n", style.background, style.foreground, style.font_scale);
```

### Drawing

#### `esp_err_t tft_ec11_clear(void)`

Fills the entire screen with the current global background color.

```c
tft_ec11_set_background(TFT_EC11_BLACK);
tft_ec11_clear();
```

#### `esp_err_t tft_ec11_refresh(const uint16_t *frame_rgb565)`

Pushes a full-screen framebuffer (`width * height` RGB565 pixels, row-major) to the panel in
one call. Useful for pre-rendered or animated content.

```c
uint16_t *fb = malloc((size_t)tft_ec11_width() * tft_ec11_height() * sizeof(uint16_t));
for (int i = 0; i < tft_ec11_width() * tft_ec11_height(); i++)
{
    fb[i] = TFT_EC11_GREEN;
}
tft_ec11_refresh(fb);
free(fb);
```

#### `esp_err_t tft_ec11_fill_rect(int x, int y, int width, int height, uint16_t color)`

Draws a solid rectangle, clipped to the screen bounds.

```c
tft_ec11_fill_rect(10, 10, 40, 40, TFT_EC11_RED);
```

#### `esp_err_t tft_ec11_draw_text_simple(int x, int y, const char *text)`

Draws `text` at `(x, y)` using the current global style. The exact pixel area the text
occupies is erased with the background color first, so redrawing shorter text at the same
position never leaves stale characters behind.

```c
tft_ec11_set_text_style(TFT_EC11_WHITE, 1);
tft_ec11_draw_text_simple(0, 0, "RPM: 12345");
// later, overwrites the old text cleanly
tft_ec11_draw_text_simple(0, 0, "RPM: 800");
```

#### `esp_err_t tft_ec11_draw_text_styled(int x, int y, const char *text, uint16_t background, uint8_t font_scale, uint16_t foreground)`

Draws `text` with an explicit background, font scale, and foreground color for this single
call, without changing the global style.

```c
tft_ec11_draw_text_styled(5, 30, "FONT CYAN SIZE 2", TFT_EC11_BLACK, 2, TFT_EC11_CYAN);
```

#### `esp_err_t tft_ec11_draw_text(int x, int y, size_t slot_chars, const char *text)`

Draws `text` using the global style inside a fixed-width slot of `slot_chars` characters.
The whole slot is cleared with the background color first, so it is safe for values whose
length changes between updates, and text is clipped rather than wrapped past the slot.

```c
tft_ec11_set_text_style(TFT_EC11_WHITE, 2);
tft_ec11_draw_text(10, 80, 12, "123456789");
tft_ec11_draw_text(10, 80, 12, "99"); // clears the whole 12-character slot first
```

#### `esp_err_t tft_ec11_draw_text_font(int x, int y, const char *text, tft_ec11_font_t font, uint16_t background, uint16_t foreground)`

Draws `text` in one of three **native bitmap faces**. Each face stores its own glyph bitmaps and is
drawn pixel-accurate at its own size; glyphs are never scaled, blended, or interpolated. The cleared
area is exactly (glyph count × advance width) × cell height, and the advance includes the normal
1 px inter-character gap. Text is UTF-8; accented Latin-1 letters fold onto their base glyph, and
bytes without a dedicated glyph render as a hollow box (same rules as `tft_ec11_draw_text_styled()`).

| Face (preferred) | Legacy alias | Glyph size | Cell (glyph + 1 px gap) | Notes |
|------|------|------------|--------------------------|-------|
| `TFT_EC11_FONT_6x8` | `TFT_EC11_FONT_SMALL` | 5x7 | 6x8 | the built-in 5x7 font, identical to the legacy API at scale 1; lowercase folds to uppercase |
| `TFT_EC11_FONT_8x12` | `TFT_EC11_FONT_MEDIUM` | 7x12 | 8x12 | hand-tuned intermediate face with real descenders (g j p q y) and comma/quotes below the baseline |
| `TFT_EC11_FONT_9x16` | `TFT_EC11_FONT_LARGE` | 8x16 | 9x16 | classic public-domain IBM VGA 8x16 ASCII font with true descenders and full punctuation |

All three faces cover printable ASCII 32..126; their `static const` tables live in
`esp32_s3_piggyback_font.c` and are verified by the host check `tools/font_check/font_check.c`.
The legacy `font_scale` API (`tft_ec11_set_text_style`, `tft_ec11_draw_text_styled`) keeps working
unchanged and only ever scales the 5x7 face; use `tft_ec11_draw_text_font()` to get intermediate
sizes without stretching, or the pixel-height API (10-18 px) for exact heights.

```c
// 6x8 face: 5x7 glyphs in a 6x8 cell
tft_ec11_draw_text_font(10, 10, "Temp 21.5 C", TFT_EC11_FONT_6x8, TFT_EC11_BLACK, TFT_EC11_WHITE);

// 8x12 face: 7x12 glyphs in an 8x12 cell
tft_ec11_draw_text_font(10, 30, "Temp 21.5 C", TFT_EC11_FONT_8x12, TFT_EC11_BLACK, TFT_EC11_WHITE);

// 9x16 face: 8x16 glyphs in a 9x16 cell
tft_ec11_draw_text_font(10, 60, "Temp 21.5 C", TFT_EC11_FONT_9x16, TFT_EC11_BLACK, TFT_EC11_WHITE);
```

#### `esp_err_t tft_ec11_get_font_metrics_px(int height_px, tft_ec11_font_metrics_t *metrics)`

Returns the monospaced `advance_px` and `cell_height_px` of one supported pixel height
(10..18 px, see "Pixel-height text" above). Works before `tft_ec11_init()`. Returns
`ESP_ERR_INVALID_ARG` for an unsupported height or a null `metrics` pointer.

```c
tft_ec11_font_metrics_t metrics;
if (tft_ec11_get_font_metrics_px(11, &metrics) == ESP_OK) {
    printf("advance %u px, cell %u px\n", metrics.advance_px, metrics.cell_height_px);
}
```

#### `esp_err_t tft_ec11_draw_text_px(int x, int y, const char *text, int height_px, uint16_t background, uint16_t foreground)`

Draws `text` with the bitmap strike of the requested pixel height (10..18 px). `x, y` is the
top-left corner of the first cell; the draw clears exactly its own cells (decoded character
count × advance) with `background` first, then paints the lit glyph pixels with `foreground`.
Delegates to `tft_ec11_draw_text_px_bold()` with `bold = false`. Unsupported heights, null
`text` and an empty string return `ESP_ERR_INVALID_ARG` before any LCD transfer; fully
offscreen text returns `ESP_ERR_INVALID_ARG` like the existing native entry points and genuine
LCD transfer failures are propagated. To replace a longer label with a shorter one, clear the
previous bounding rectangle with the metrics and `tft_ec11_fill_rect()` first.

```c
// recommended default size
tft_ec11_draw_text_px(8, 12, "Energy 1234 W", 11, TFT_EC11_BLACK, TFT_EC11_WHITE);
```

#### `esp_err_t tft_ec11_draw_text_px_bold(int x, int y, const char *text, int height_px, uint16_t background, uint16_t foreground, bool bold)`

Same as `tft_ec11_draw_text_px()` with a bold option: every run of lit glyph pixels is also
drawn one pixel to the right; the extra pixel stays inside the cell including its spacing
columns, and the advance and cell height stay stable. `bold = false` keeps the plain rendering.

```c
tft_ec11_draw_text_px_bold(8, 30, "ALARM 230 V", 13, TFT_EC11_BLACK, TFT_EC11_YELLOW, true);
```

### Input events

#### `esp_err_t tft_ec11_inputs_start(size_t queue_length)`

Starts the encoder interrupt handler and the button-polling task, and creates the event
queue (`queue_length` entries). Must be called before `tft_ec11_get_event()`.

```c
ESP_ERROR_CHECK(tft_ec11_inputs_start(32));
```

#### `void tft_ec11_inputs_stop(void)`

Stops the button task, removes the encoder ISR handlers, and deletes the event queue.

```c
tft_ec11_inputs_stop();
```

#### `QueueHandle_t tft_ec11_event_queue(void)`

Returns the raw FreeRTOS queue handle, for use with `xQueueReceive()` directly (for example
inside a `select`-style wait on multiple queues).

```c
QueueHandle_t q = tft_ec11_event_queue();
tft_ec11_event_t event;
if (xQueueReceive(q, &event, pdMS_TO_TICKS(100)) == pdTRUE)
{
    // handle event
}
```

#### `bool tft_ec11_get_event(tft_ec11_event_t *event, TickType_t wait)`

Convenience wrapper that waits up to `wait` ticks for the next event and returns `true` if
one was received. Use `portMAX_DELAY` to block indefinitely, or `0` to poll.

```c
tft_ec11_event_t event;

if (tft_ec11_get_event(&event, pdMS_TO_TICKS(500)))
{
    if (event.type == TFT_EC11_EVENT_ROTATE)
    {
        printf("rotate %+ld\n", (long)event.steps);
    }
    else if (event.press == TFT_EC11_PRESS_DOWN)
    {
        printf("button pressed\n");
    }
    else if (event.press == TFT_EC11_PRESS_LONG)
    {
        printf("button held LONG (duration=%lums)\n", (unsigned long)event.duration_ms);
    }
}
```

`tft_ec11_event_t` fields:

| Field         | Meaning                                                                 |
|---------------|--------------------------------------------------------------------------|
| `type`        | `TFT_EC11_EVENT_ROTATE`, `TFT_EC11_EVENT_ENCODER_BUTTON`, or `TFT_EC11_EVENT_AUX_BUTTON` |
| `steps`       | Signed rotation step count (`TFT_EC11_EVENT_ROTATE` only)                |
| `press`       | `TFT_EC11_PRESS_DOWN`, `_SHORT`, `_MEDIUM`, or `_LONG` (button events only) |
| `duration_ms` | Elapsed press time in ms; `0` for `TFT_EC11_PRESS_DOWN`                  |

`TFT_EC11_PRESS_DOWN` is reported immediately when a button is pressed. `TFT_EC11_PRESS_LONG`
is reported as soon as the long-press threshold elapses, without waiting for release; `_SHORT`
and `_MEDIUM` are reported on release, based on how long the button was held.

## SD card diagnostic submenu

The interactive test program's `M` command opens a numbered SD card submenu
(`examples/basic/testProgram/main/sd_card_test.c`). This is a test-program-only diagnostic; it is
not part of the `esp32_s3_piggyback` component's public API, which deliberately excludes SD card
support (see `projectPrompt.md`). It uses its own SPI bus (`SPI3_HOST`) so it does not conflict
with the TFT panel's `SPI2_HOST`:

```text
SD_DTCT  GPIO 7
SD_CS    GPIO 13
SD_SCLK  GPIO 14
SD_MISO  GPIO 18
SD_MOSI  GPIO 21
```

The submenu header reports live card presence (`SDcard detected` / `No SDcard detected`) via
`SD_DTCT`. Options: Initialize SDcard, Format SDcard, Write Testfile, Append Testfile,
Read TestFile, Return to main menu.

## Other examples

- `examples/displayTest`: phase-1 low-level display diagnostics
- `examples/inputTest`: encoder and both push-button event diagnostics
- `examples/sdcardTest`: standalone SD card diagnostic, structured like the two examples above
  (own `main/` project), independent of the `esp32_s3_piggyback` component. Same menu and pins as
  the testProgram SD card diagnostic submenu above.
- `examples/basic/testProgram`: complete menu covering every public component operation, plus the
  SD card diagnostic submenu above

See [projectPrompt.md](projectPrompt.md), [TESTING.md](TESTING.md), and the public API in
`components/esp32_s3_piggyback/include/esp32_s3_piggyback.h`.
