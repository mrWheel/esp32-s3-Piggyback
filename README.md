fileVersion: [11] - 06-12-2026 - 09:23

# esp32_s3_piggyback

Native ESP-IDF component and hardware test projects for the ESP32-S3 Piggyback board.

## Requirements

- ESP-IDF 6.0.2 or newer (the component pins `espressif/freetype` 2.15.0 via its
  `idf_component.yml`; the font sources live in `components/esp32_s3_piggyback/assets/`)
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

Every menu choice is a number followed by Enter. The main menu groups every test into one of
five submenus (1 position, 2 colour, 3 text - the startup default, 4 SD card, 5 other) and `9`
always returns to the main menu. In the text tests the menu stays constantly active while the
rotary encoder loops through the all-characters pages of every pixel size; neither button can
leave that default menu. Entering no digit redraws the main menu. See
`examples/basic/testProgram/README.md` for the submenu layouts.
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

## Font engine

All text drawing runs through a FreeType engine (`espressif/freetype` 2.15.0) that renders
**DejaVu Sans Mono Regular and Bold** monochrome with hinting on the ST7789 panel. Every public
text entry point keeps its established cells and advances; only the glyph shapes became real
TrueType outlines: lowercase is always lowercase, accented letters get real accent glyphs and
"bold" is the real Bold face (glyph shapes come from the font, never from pixel duplication).

## Native faces

The three legacy faces keep their cell sizes and fixed advances, so existing layouts stay
pixel-aligned. Faces are named after their character cell (matrix); ask the engine for the
DejaVu cell that fits each fixed advance:

| Face                 | Cell height | Character advance | Notes                                    |
|----------------------|-------------|-------------------|------------------------------------------|
| `TFT_EC11_FONT_6x8`  | 8 px        | 6 px              | legacy 5x7 slot; real lowercase now      |
| `TFT_EC11_FONT_8x12` | 12 px       | 8 px              | real descenders (g j p q y and , ; _)    |
| `TFT_EC11_FONT_9x16` | 16 px       | 9 px              | real descenders and full punctuation     |

The legacy size names `TFT_EC11_FONT_SMALL`, `TFT_EC11_FONT_MEDIUM` and `TFT_EC11_FONT_LARGE` are
kept as aliases of the matrix names with identical enum values; new code should prefer the
`TFT_EC11_FONT_<matrix>` names. Real Bold ink in the same cell comes from
`tft_ec11_draw_text_font_bold()` (see the API Reference below).

```c
// 6x8 face:  DejaVu ink inside a 6 px advance, 8 px cell
tft_ec11_draw_text_font(10, 10, "Temp 21.5 C", TFT_EC11_FONT_6x8, TFT_EC11_BLACK, TFT_EC11_WHITE);

// 8x12 face
tft_ec11_draw_text_font(10, 30, "Temp 21.5 C", TFT_EC11_FONT_8x12, TFT_EC11_BLACK, TFT_EC11_WHITE);

// 9x16 face
tft_ec11_draw_text_font(10, 60, "Temp 21.5 C", TFT_EC11_FONT_9x16, TFT_EC11_BLACK, TFT_EC11_WHITE);
```

Text is UTF-8. See "Declared character repertoire" below for what every face can draw; bytes
without a dedicated glyph render as a hollow box.

The `font_scale` (1-3) of `tft_ec11_set_text_style()` and `tft_ec11_draw_text_styled()` integer
scales the 6x8 cell (cell `8 x scale` px tall, advance `6 x scale` px); the glyph shapes stay
crisp because they are rasterised at the scaled size. `tft_ec11_draw_text_styled_bold()` adds a
`bold` flag that switches the rasterised face to the real Bold one at the same scaled geometry.
For sizes in between, use `tft_ec11_draw_text_font()` with a larger matrix or the pixel-height
API below.

## Pixel-height text (12-22 px)

The **pixel-height text API** takes an integer cell height in physical TFT pixels and calibrates
FreeType to a pixel size whose rendered ink of the declared repertoire fits *exactly* into that
cell. Supported heights are **12 through 22 px inclusive**; **14 px is the recommended default**
(the examples' default). Heights outside the public range return `ESP_ERR_INVALID_ARG`. Every
character of one height shares its baseline, cell height and monospaced advance; the advance
includes the spacing column and the cell height is exactly the requested height (add your own
line spacing). The cell splits into `ascent_px` rows (from the top of the cell through the
baseline row, so the baseline sits at row `ascent_px - 1`) and `descent_px` descender rows below
it; `ascent_px + descent_px == cell_height_px`.

Measured with the embedded DejaVu Sans Mono pair (Regular and Bold share the advance of every
height, so switching styles keeps tables aligned):

| Height (px) | Advance (px) | Ascent (px) | Descent (px) |
| ---: | ---: | ---: | ---: |
| 12 | 8  | 10 | 2 |
| 13 | 8  | 11 | 2 |
| 14 (default) | 9  | 11 | 3 |
| 15 | 10 | 12 | 3 |
| 16 | 11 | 13 | 3 |
| 17 | 11 | 14 | 3 |
| 18 | 10 | 14 | 4 |
| 19 | 11 | 15 | 4 |
| 20 | 12 | 16 | 4 |
| 21 | 12 | 17 | 4 |
| 22 | 12 | 18 | 4 |

```c
tft_ec11_font_metrics_t metrics;
esp_err_t err = tft_ec11_get_font_metrics_px(14, &metrics);
if (err == ESP_OK)
{
    err = tft_ec11_draw_text_px(8, 12, "Energy 1234 W", 14,
                                TFT_EC11_BLACK, TFT_EC11_WHITE);
}
```

- `tft_ec11_get_font_metrics_px()` returns the monospaced advance, the cell height and the
  vertical metrics (`ascent_px`, `descent_px`, see above) and works before `tft_ec11_init()`.
  Unsupported heights (outside 12..22), null pointers and an empty string return
  `ESP_ERR_INVALID_ARG` (same empty-string convention as the other native text entry points)
  before any LCD transfer.
- `tft_ec11_draw_text_px()` draws with the Regular face;
  `tft_ec11_draw_text_px_bold()` with `bold = true` draws with the real Bold face. The advance
  and cell height are identical between styles.
- The draw first clears exactly its own cells (decoded character count x advance, ascent plus
  descent rows deep) with the background colour, so the descent rows below the baseline are
  cleared and repainted like the rest of the cell. To replace a longer label with a shorter one,
  clear the previous bounding rectangle with the metrics and `tft_ec11_fill_rect()` first (see
  the text submenu `3` of the test program, option `4`).
- Text entirely outside the display returns `ESP_ERR_INVALID_ARG` (existing transfer-path
  behaviour); partially clipped text clips and returns `ESP_OK`; genuine LCD transfer failures
  are propagated. Pixels are pushed through the same chunked DMA transfer path as `refresh` and
  `fill_rect`.
- Descenders g j p q y , ; and the underscore carry lit pixels in the descent rows below the
  shared baseline; m n o e s x stop at the baseline.

### Declared character repertoire

Every height and both styles can draw:

- printable ASCII 32..126 (space..tilde), including the space glyph (blank cell);
- the Dutch Latin-1 accented letters in UTF-8: `À Á Â Ã Ä Å È É Ê Ë Ì Í Î Ï Ñ Ò Ó Ô Õ Ö Ø Ù Ú Û Ü
  Ý` and their lowercase equivalents (the rarely used `Æ Ð × Þ ß` are deliberately outside the
  declared set and render as the hollow-box fallback);
- the degree sign `°` (U+00B0) and the euro sign `€` (U+20AC).

Decoding is UTF-8 for 1-, 2- and 3-byte sequences; malformed bytes and 4-byte sequences render
one hollow-box fallback glyph per byte (legacy parity). The engine checks at calibration time
that the configured face can render every declared code point; a face that cannot is rejected
with `ESP_ERR_NOT_SUPPORTED` instead of silently dropping glyphs at draw time.

### Font sources and license

By default the engine draws with the **DejaVu Sans Mono Regular and Bold TTF pair embedded in
the firmware** (linked binary data, opened with `FT_New_Memory_Face` - no RAM copy of the font
is made; Kconfig `TFT_EC11_FONT_EMBED`, default `y`).

`tft_ec11_font_set_source()` overrides one style at runtime with either a VFS path
(`FT_New_Face`) or a memory buffer you keep alive until the next source change:

```c
tft_ec11_font_source_t source;
memset(&source, 0, sizeof(source));
source.vfs_path = "/fonts/DejaVuSansMono.ttf";
ESP_ERROR_CHECK(tft_ec11_font_set_source(TFT_EC11_FONT_STYLE_REGULAR, &source));
```

Contract:

- the **application owns VFS mount and unmount**; the engine never mounts, creates or formats a
  filesystem. Keep the filesystem mounted while any face opened from it is alive (release the
  faces with `tft_ec11_font_deinit()` or a new source change before unmounting);
- a file source that cannot be opened is reported at configuration time; with embedded fonts
  enabled the embedded face of the **same style** answers as a fallback (a requested Bold is
  never served by Regular), and with embedded fonts disabled the previous source is retained
  and `ESP_ERR_NOT_FOUND` is returned;
- the version of the assets you provision yourself should match the embedded pair (the engine
  validates monospacing and the declared repertoire either way).

The shipped assets are DejaVu Sans Mono 2.37 (Regular and Bold) with the Bitstream Vera license
text in `components/esp32_s3_piggyback/assets/DejaVuSansMono-LICENSE.txt`.

### Provisioning fonts on LittleFS

`examples/fontTest` is the reference flow: a `fonts` LittleFS partition provisioned at flash
time with the component's asset directory, mounted read-only at `/fonts` by the application,
and both styles pointed at the files with `tft_ec11_font_set_source()`:

```text
fonts,      data, littlefs, 0x5C0000, 0x200000,
```

```cmake
littlefs_create_partition_image(fonts
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../components/esp32_s3_piggyback/assets
    FLASH_IN_PROJECT)
```

See `examples/fontTest/main/main.c` for the mount/register order and the unmount-after-
font_deinit rule.

### Verifying the engine on the host

The host checker compiles the real engine against FreeType (no hardware) and verifies the
exact-cell calibration, the shared advance across styles, the declared repertoire ink per
height, UTF-8 decoding parity, the legacy face/scale compatibility, clipping, argument
validation and the source rollback rules (run from the repository root):

```sh
cc -std=c11 -DTFT_EC11_HOST_TEST -DCONFIG_TFT_EC11_FONT_EMBED=0 \
   -I tools/font_check/host_shim -I components/esp32_s3_piggyback/include \
   -I components/esp32_s3_piggyback tools/font_check/font_check.c \
   components/esp32_s3_piggyback/esp32_s3_piggyback_text.c \
   $(pkg-config --cflags --libs freetype2) -o font_check && ./font_check
```

`./font_check -dump <height>` prints ASCII art of one draw for visual review.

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

#### `esp_err_t tft_ec11_draw_text_styled_bold(int x, int y, const char *text, uint16_t background, uint8_t font_scale, uint16_t foreground, bool bold)`

Same as `tft_ec11_draw_text_styled()` with a bold option: `bold = true` draws with the real Bold
TrueType face (glyph shapes come from the font, not from pixel duplication); `bold = false` keeps
the Regular rendering. The cell (`8 x scale` px tall) and advance (`6 x scale` px) are unchanged;
`font_scale = 0` returns `ESP_ERR_INVALID_ARG`.

```c
tft_ec11_draw_text_styled_bold(5, 30, "FONT CYAN SIZE 2", TFT_EC11_BLACK, 2, TFT_EC11_CYAN, true);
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

Draws `text` in one of the three legacy cells (see "Native faces" above). The cleared area is
exactly (decoded glyph count x advance) x cell height, and the advance includes the normal
1 px inter-character gap. Glyph shapes are FreeType-rendered DejaVu Sans Mono ink fitted into
the fixed cell; text entirely outside the display returns `ESP_ERR_INVALID_ARG`, partially
clipped text clips, and genuine LCD transfer failures are propagated.

```c
// 6x8 face: DejaVu ink inside the 6x8 legacy cell
tft_ec11_draw_text_font(10, 10, "Temp 21.5 C", TFT_EC11_FONT_6x8, TFT_EC11_BLACK, TFT_EC11_WHITE);

// 8x12 face
tft_ec11_draw_text_font(10, 30, "Temp 21.5 C", TFT_EC11_FONT_8x12, TFT_EC11_BLACK, TFT_EC11_WHITE);

// 9x16 face
tft_ec11_draw_text_font(10, 60, "Temp 21.5 C", TFT_EC11_FONT_9x16, TFT_EC11_BLACK, TFT_EC11_WHITE);
```

#### `esp_err_t tft_ec11_draw_text_font_bold(int x, int y, const char *text, tft_ec11_font_t font, uint16_t background, uint16_t foreground, bool bold)`

Same as `tft_ec11_draw_text_font()` with a bold option: `bold = true` draws with the real Bold
TrueType face of the reference family (glyph shapes come from the font, not from pixel
duplication); `bold = false` keeps the Regular rendering. The cell size and fixed advance of the
selected face are unchanged. A null `text` or a `font` value outside the three faces returns
`ESP_ERR_INVALID_ARG`.

```c
// 9x16 face in real Bold
tft_ec11_draw_text_font_bold(10, 60, "Temp 21.5 C", TFT_EC11_FONT_9x16, TFT_EC11_BLACK, TFT_EC11_WHITE, true);
```

#### `esp_err_t tft_ec11_get_font_metrics_px(int height_px, tft_ec11_font_metrics_t *metrics)`

Returns the monospaced `advance_px`, `cell_height_px` and the vertical split (`ascent_px` +
`descent_px == cell_height_px`) of one supported pixel height (12..22 px, see "Pixel-height
text" above); the advance is shared by Regular and Bold. Works before `tft_ec11_init()`.
Returns `ESP_ERR_INVALID_ARG` for an unsupported height or a null `metrics` pointer.

```c
tft_ec11_font_metrics_t metrics;
if (tft_ec11_get_font_metrics_px(14, &metrics) == ESP_OK) {
    printf("advance %u px, cell %u px (ascent %u descent %u)\n",
           metrics.advance_px, metrics.cell_height_px,
           metrics.ascent_px, metrics.descent_px);
}
```

#### `esp_err_t tft_ec11_get_font_metrics_style_px(int height_px, tft_ec11_font_style_t style, tft_ec11_font_metrics_t *metrics)`

Same metrics query for one explicit style (`TFT_EC11_FONT_STYLE_REGULAR` or
`TFT_EC11_FONT_STYLE_BOLD`). The advance is identical for both styles at the same height.

#### `esp_err_t tft_ec11_measure_text_px(const char *text, int height_px, tft_ec11_font_style_t style, int *width_px, tft_ec11_font_metrics_t *metrics)`

Decodes `text` (UTF-8, one hollow-box glyph per malformed byte or 4-byte lead byte) and
reports the decoded glyph count and `width_px = glyph count x advance` without touching the
display; `metrics` may be `NULL`. Returns `ESP_ERR_INVALID_ARG` for null `text`, an empty
string, an unsupported height or an invalid style.

#### `esp_err_t tft_ec11_draw_text_px(int x, int y, const char *text, int height_px, uint16_t background, uint16_t foreground)`

Draws `text` with the Regular face rasterised at the requested pixel height (12..22 px).
`x, y` is the top-left corner of the first cell; the draw clears exactly its own cells
(decoded character count x advance) with `background` first, then paints the lit glyph pixels
with `foreground`. Unsupported heights, null `text` and an empty string return
`ESP_ERR_INVALID_ARG` before any LCD transfer; fully offscreen text returns
`ESP_ERR_INVALID_ARG` like the existing native entry points and genuine LCD transfer failures
are propagated. To replace a longer label with a shorter one, clear the previous bounding
rectangle with the metrics and `tft_ec11_fill_rect()` first.

```c
// recommended default size
tft_ec11_draw_text_px(8, 12, "Energy 1234 W", 14, TFT_EC11_BLACK, TFT_EC11_WHITE);
```

#### `esp_err_t tft_ec11_draw_text_px_bold(int x, int y, const char *text, int height_px, uint16_t background, uint16_t foreground, bool bold)`

Same as `tft_ec11_draw_text_px()` with a bold option: `bold = true` draws with the real Bold
TrueType face (glyph shapes come from the font, not from pixel duplication); the advance and
cell height stay identical to the Regular rendering. `bold = false` keeps the Regular rendering.

```c
tft_ec11_draw_text_px_bold(8, 30, "ALARM 230 V", 14, TFT_EC11_BLACK, TFT_EC11_YELLOW, true);
```

#### `esp_err_t tft_ec11_draw_text_style_px(int x, int y, const char *text, int height_px, tft_ec11_font_style_t style, uint16_t background, uint16_t foreground)`

Pixel-height drawing with an explicit `tft_ec11_font_style_t` (`REGULAR`/`BOLD`) instead of the
`bold` flag; same clearing, clipping and error rules as `tft_ec11_draw_text_px()`.

#### `esp_err_t tft_ec11_font_set_source(tft_ec11_font_style_t style, const tft_ec11_font_source_t *source)`

Selects the font asset of one style: `source->vfs_path` for a file on a VFS filesystem the
application has mounted, or `source->memory_bytes`/`source->memory_length` for a buffer the
caller keeps alive until the style's source changes again (exactly one of the two is set).
Passing `NULL` restores the default (the embedded face when `TFT_EC11_FONT_EMBED` is enabled).
The source is validated eagerly (the face opens once as a probe); on failure the previous
source is retained and the error (`ESP_ERR_NOT_FOUND`, `ESP_ERR_NOT_SUPPORTED` for a
non-monospaced asset, `ESP_ERR_INVALID_ARG` for a malformed request) is returned. See "Font
sources and license" above for the ownership and fallback contract.

```c
tft_ec11_font_source_t source;
memset(&source, 0, sizeof(source));
source.vfs_path = "/fonts/DejaVuSansMono-Bold.ttf";
ESP_ERROR_CHECK(tft_ec11_font_set_source(TFT_EC11_FONT_STYLE_BOLD, &source));
```

#### `esp_err_t tft_ec11_font_init(void)` / `void tft_ec11_font_deinit(void)`

Explicit engine lifecycle; both are optional because `tft_ec11_init()` initialises the engine
and draw calls re-initialise it lazily after a `tft_ec11_font_deinit()` or a failed panel
startup. Call `tft_ec11_font_deinit()` before unmounting a filesystem that still serves an
active font source (an open `FT_New_Face` borrows the file).

### Development helpers

#### `int tft_ec11_font_px_source_count(int height_px)`

Returns how many drawing sources the height offers right now (1 = only the configured face).
Development support for the on-screen pixel-size browser (fontsChoice.md decision D7).

#### `void tft_ec11_font_px_select_source(int source_index)`

Selects the source used by subsequent `tft_ec11_draw_text_px()`/`_bold()` calls
(0 = configured face). Inert while the engine offers a single source per height.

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

The interactive test program's main-menu option `4` opens a numbered SD card submenu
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
- `examples/fontTest`: FreeType font-source walkthrough (embedded default, LittleFS-provisioned
  files on a `fonts` partition, missing-file fallback)
- `examples/sdcardTest`: standalone SD card diagnostic, structured like the two examples above
  (own `main/` project), independent of the `esp32_s3_piggyback` component. Same menu and pins as
  the testProgram SD card diagnostic submenu above.
- `examples/basic/testProgram`: complete menu covering every public component operation, plus the
  SD card diagnostic submenu above

See [projectPrompt.md](projectPrompt.md), [TESTING.md](TESTING.md), and the public API in
`components/esp32_s3_piggyback/include/esp32_s3_piggyback.h`.
