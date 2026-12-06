fileVersion: [5] - 06-12-2026 - 09:23

# esp32-s3-Piggyback - projectPrompt

## Goal

This is a reference for building this reusable ESP-IDF component from scratch for the hardware defined by:

	●	https://github.com/mrWheel/TFT_LCD_Display_EC11_ESP32S3_Board

The component provides a clean, hardware-specific abstraction for:

	●	the 2.4 inch SPI TFT LCD display with ST7789 controller,
	●	the EC11 rotary encoder,
	●	the EC11 push button,
	●	the additional push button on the board.

The component is specific to this board/display combination. It is not a generic display
framework for arbitrary TFT panels.

The purpose is to encapsulate all difficult, board-specific display and input handling in one
reusable ESP-IDF component so applications no longer need to know about ST7789 initialization
details, panel inversion quirks, SPI transfers, quadrature decoding, button debouncing, or
press-duration classification.

The component must remain suitable for publication in the Espressif Component Registry.

Development environment:

	●	VSCode
	●	ESP-IDF
	●	ESP32-S3

All source-code comments, documentation, API documentation, menuconfig descriptions, log
messages, and example documentation must be written in English.

- Use Allman brace style.
- Use 2 space indents.
- Use "//-- " for comments (2 slashes, 2 dashes).
- Never use "/* .. */" for comments.
- Place comments above the code they describe.
- Use native ESP-IDF APIs only; no Arduino framework, 
  no Adafruit_GFX/Adafruit_ST7789, no PlatformIO.

## Component Version

The component version is maintained in `components/esp32_s3_piggyback/idf_component.yml` ánd in PROG_VERSION in `components/esp32_s3_piggyback/esp32_s3_piggyback.c`.

<!--
Whenever I ask for a commit message, increment the patch version number by 1 in both files.
-->

## Hardware reference

	●	https://github.com/mrWheel/TFT_LCD_Display_EC11_ESP32S3_Board

This repository defines the physical ESP32-S3 board and hardware connections. The proven
Groovebox (https://github.com/mrWheel/TheGrooveboxProject) and Ultimate Timer
(https://github.com/mrWheel/ultimateTimer) projects contain prior working implementations for
the same display and board generation and document hard-earned hardware knowledge (ST7789
initialization, inverted panel behavior, quadrature handling, press classification). Consult
them before changing low-level display or input behavior; do not replace proven hardware-specific
behavior with a theoretically "standard" ST7789 implementation without verifying it on the
actual board.



## Critical hardware fact: inverted TFT panel

The TFT panel used on this board behaves as an inverted ST7789 panel. This is a hardware
characteristic, not an optional theme setting.

The component must normalize this internally so application code can use normal RGB565 color
values: requesting black displays black, white displays white, red/green/blue display correctly.
Any required inversion, byte swapping, RGB/BGR manipulation, or panel command is an implementation
detail hidden inside the component. Application code must never need to "fix" colors itself.

Relevant hardware-level concerns that the component's low-level driver must get right:

	●	ST7789 SWRESET / SLPOUT / COLMOD / MADCTL / INVON-INVOFF / DISPON sequence;
	●	RGB/BGR ordering and RGB565 byte order;
	●	rotation-dependent MADCTL values;
	●	CASET / RASET / RAMWR addressing for arbitrary rectangles;
	●	no mirrored coordinate system and no one-pixel offset errors at any rotation.



## Board GPIO reference (defaults)

These are the default Kconfig pin assignments for the physical board, defined in
`components/esp32_s3_piggyback/Kconfig`. They must not be hardcoded/scattered through the source;
every pin below is a `CONFIG_TFT_EC11_PIN_*` (or similarly named) menuconfig option so it can be
changed when required.

### TFT LCD

```text
Backlight   GPIO 2   (CONFIG_TFT_EC11_PIN_BL)
Reset       GPIO 4   (CONFIG_TFT_EC11_PIN_RST)
Chip Select GPIO 5   (CONFIG_TFT_EC11_PIN_CS)
SPI SCLK    GPIO 12  (CONFIG_TFT_EC11_PIN_SCLK)
SPI MOSI    GPIO 11  (CONFIG_TFT_EC11_PIN_MOSI)
D/C         GPIO 15  (CONFIG_TFT_EC11_PIN_DC)
```

The TFT does not require MISO. Uses `SPI2_HOST`.

### EC11 rotary encoder

```text
A           GPIO 16  (CONFIG_TFT_EC11_PIN_ENC_A)
B           GPIO 17  (CONFIG_TFT_EC11_PIN_ENC_B)
Push button GPIO 6   (CONFIG_TFT_EC11_PIN_ENC_BUTTON)
```

### Additional push button

```text
KEY0        GPIO 1   (CONFIG_TFT_EC11_PIN_AUX_BUTTON)
```

### Display dimensions

```text
320 x 240 pixels
```

See "Kconfig options" below for the complete list, including SPI clock, default rotation,
inversion/BGR defaults, and input timing thresholds.


## Component name and API prefix

Component name: `esp32_s3_piggyback`. Public API prefix: `tft_ec11_`, used consistently across
all public functions, types, and constants (declared in
`components/esp32_s3_piggyback/include/esp32_s3_piggyback.h`).

The component is a plain ESP-IDF C API using a singleton hardware instance; there is no opaque
handle and no C++ class, since there is exactly one display/input instance per board.


## Project structure (as built)

```text
esp32-s3-Piggyback/
├── CMakeLists.txt
├── projectPrompt.md
├── README.md
├── main/                            (builds the same sources as examples/basic/testProgram,
│                                      so opening the repo root in VS Code is immediately useful)
├── components/
│   └── esp32_s3_piggyback/
│       ├── CMakeLists.txt
│       ├── Kconfig
│       ├── idf_component.yml
│       ├── include/
│       │   └── esp32_s3_piggyback.h
│       ├── assets/                  DejaVu Sans Mono Regular/Bold TTF + Bitstream Vera license
│       │                             (embedded into the firmware by default via CMake)
│       └── (implementation sources: display/ST7789 driving, FreeType text engine, input handling)
├── tools/
│   └── font_check/                  host-side engine check (calibration, repertoire, contracts)
└── examples/
    ├── displayTest/                 low-level display diagnostics
    ├── inputTest/                   encoder and push-button event diagnostics
    ├── sdcardTest/                  standalone SD card diagnostic menu (own main/, no
    │                                 dependency on the esp32_s3_piggyback component)
    ├── fontTest/                    FreeType font-source walkthrough (embedded default,
    │                                 LittleFS-provisioned /fonts partition, missing-file
    │                                 fallback)
    └── basic/
        └── testProgram/             full interactive menu covering every public API function,
                                      plus a testProgram-only SD card diagnostic submenu
```

Keep low-level ST7789 code separate from high-level text/drawing primitives, input handling
separate from display handling, and the public header free of private implementation details.


## Public API

All functions are declared in `components/esp32_s3_piggyback/include/esp32_s3_piggyback.h`.

### Lifecycle

`tft_ec11_init(void)` initializes the SPI bus, backlight GPIO, and the ST7789 panel driver,
applies the default rotation/inversion from Kconfig, turns the backlight on, and clears the
screen. Must be called once before any other component function.

`tft_ec11_deinit(void)` stops input handling, turns off the backlight, and releases the panel,
SPI bus, and DMA buffers.

### Display properties

`tft_ec11_set_rotation(uint8_t rotation)` sets rotation `0`-`3` and swaps
`tft_ec11_width()`/`tft_ec11_height()` for the odd rotations. The component applies the correct
MADCTL value internally; application code must never manipulate MADCTL directly.

`tft_ec11_set_inversion(bool enabled)` toggles ST7789 color inversion.

`tft_ec11_set_backlight(bool enabled)` switches the backlight GPIO.

`tft_ec11_width(void)` / `tft_ec11_height(void)` return the current logical display size,
already accounting for the active rotation.

### Text style

`tft_ec11_set_background(uint16_t color)` sets the global background color (RGB565), used by
`tft_ec11_clear()` and by the global-style text functions. Changing it does not repaint the
screen; a full clear/refresh is a separate explicit operation.

`tft_ec11_set_text_style(uint16_t foreground, uint8_t scale)` sets the global foreground color
and monospace font scale (`1`-`3`).

`tft_ec11_get_text_style(void)` returns the current global style
(`background`, `foreground`, `font_scale`) as `tft_ec11_text_style_t`.

### Drawing

`tft_ec11_clear(void)` fills the entire screen with the current global background color. This
is the only operation allowed to repaint the full screen; normal text/drawing operations must
never do so implicitly.

`tft_ec11_refresh(const uint16_t *frame_rgb565)` pushes a full-screen framebuffer
(`width * height` RGB565 pixels, row-major) in one call.

`tft_ec11_fill_rect(int x, int y, int width, int height, uint16_t color)` draws a solid
rectangle, clipped to the screen bounds.

`tft_ec11_draw_text_simple(int x, int y, const char *text)` draws `text` at `(x, y)` using the
current global style. The exact pixel area the text occupies is erased with the background color
first, so redrawing shorter text at the same position leaves no stale characters.

`tft_ec11_draw_text_styled(int x, int y, const char *text, uint16_t background,
uint8_t font_scale, uint16_t foreground)` draws with an explicit one-off style, without touching
the global style.

`tft_ec11_draw_text_styled_bold(int x, int y, const char *text, uint16_t background,
uint8_t font_scale, uint16_t foreground, bool bold)` is the same call with a bold option:
`bold = true` draws with the real Bold face of the reference family (glyph shapes come from the
font, not from pixel duplication), `bold = false` keeps the Regular rendering; the scaled cell
and advance geometry are unchanged.

`tft_ec11_draw_text(int x, int y, size_t slot_chars, const char *text)` draws using the global
style inside a fixed-width slot of `slot_chars` characters. The whole slot is cleared with the
background color first, so it is safe for values whose length changes between updates.

`tft_ec11_draw_text_font(int x, int y, const char *text, tft_ec11_font_t font, uint16_t background,
uint16_t foreground)` draws in one of three fixed cells selected by `font`
(preferred cell-matrix names `TFT_EC11_FONT_6x8`, `TFT_EC11_FONT_8x12`, `TFT_EC11_FONT_9x16`;
the legacy aliases `TFT_EC11_FONT_SMALL`, `TFT_EC11_FONT_MEDIUM` and `TFT_EC11_FONT_LARGE`
map to the same values and must keep working) instead of a scale factor.
Semantics mirror `tft_ec11_draw_text_styled()`: the cleared area is exactly
(glyph count x advance width) x cell height, the advance includes the normal 1 px
inter-character gap, and the glyph ink comes from the FreeType-rendered declared font
(hinted monochrome, fitted into the fixed cell; never stretched or interpolated).

`tft_ec11_draw_text_font_bold(int x, int y, const char *text, tft_ec11_font_t font, uint16_t background,
uint16_t foreground, bool bold)` mirrors `tft_ec11_draw_text_styled_bold()` for the fixed-cell
faces: `bold = true` draws with the real Bold face at the same cell height and advance,
`bold = false` keeps the Regular rendering.

Invariants that apply to every drawing function:

	●	text wrapping never occurs; text that does not fit is clipped at the right boundary,
		never wrapped or scrolled;
	●	replacing text never redraws more than the bounding rectangle of the text being replaced,
		and never triggers a full-screen clear;
	●	all drawing is clipped to the screen (or slot) boundary and never writes outside the
		visible display RAM area.

### Input events

`tft_ec11_inputs_start(size_t queue_length)` starts the encoder ISR and the button-polling task
and creates the event queue. Must be called before `tft_ec11_get_event()`.

`tft_ec11_inputs_stop(void)` stops the button task, removes the encoder ISR handlers, and
deletes the event queue.

`tft_ec11_event_queue(void)` returns the raw FreeRTOS queue handle for direct
`xQueueReceive()` use (e.g. inside a `select`-style wait on multiple queues).

`tft_ec11_get_event(tft_ec11_event_t *event, TickType_t wait)` waits up to `wait` ticks for the
next event; `portMAX_DELAY` blocks indefinitely, `0` polls.

`tft_ec11_event_t` fields:

| Field         | Meaning                                                                    |
|---------------|------------------------------------------------------------------------------|
| `type`        | `TFT_EC11_EVENT_ROTATE`, `TFT_EC11_EVENT_ENCODER_BUTTON`, or `TFT_EC11_EVENT_AUX_BUTTON` |
| `steps`       | Signed rotation step count (`TFT_EC11_EVENT_ROTATE` only); positive = clockwise |
| `press`       | `TFT_EC11_PRESS_DOWN`, `_SHORT`, `_MEDIUM`, or `_LONG` (button events only)  |
| `duration_ms` | Elapsed press time in ms; `0` for `TFT_EC11_PRESS_DOWN`                      |

Quadrature decoding must not lose steps at normal human rotation speed and must accumulate
signed steps when the consumer reads slower than the encoder turns.

`TFT_EC11_PRESS_DOWN` is reported immediately on press. `_LONG` is reported as soon as the long
threshold elapses, without waiting for release, and a second event must not be emitted on
release afterward. `_SHORT`/`_MEDIUM` are reported on release, classified by held duration.
Both the encoder button and the auxiliary button use the same classification model with
independently configurable thresholds and use proper debounce handling.


## Text engine (FreeType)

Documented here as the current source of truth for character/text behavior (implemented in
`esp32_s3_piggyback_text.c`/.h plus the public wrappers in `esp32_s3_piggyback.c`).

All drawing runs through the `espressif/freetype` component (pinned `==2.15.0` in
`idf_component.yml`) rendering **DejaVu Sans Mono Regular and Bold**, hinted and monochrome
(`FT_LOAD_TARGET_MONO` / `FT_RENDER_MODE_MONO`). The public entry points and their established
geometry are unchanged; only the glyph shapes come from the font now.

	●	`tft_ec11_draw_text_font()` keeps the three legacy cells with their fixed advances:
	  6x8 (advance 6), 8x12 (advance 8) and 9x16 (advance 9). The engine calibrates a pixel
	  size whose rendered ink of the declared repertoire fits the cell and advance exactly.
	●	`tft_ec11_get_font_metrics_px()`, `tft_ec11_get_font_metrics_style_px()`,
	  `tft_ec11_measure_text_px()`, `tft_ec11_draw_text_px()`, `tft_ec11_draw_text_px_bold()`
	  and `tft_ec11_draw_text_style_px()` form the pixel-height API: integer cell heights
	  **12..22 px inclusive, 14 px example/recommended default**; heights outside the public
	  range return `ESP_ERR_INVALID_ARG`. The cell splits into `ascent_px + descent_px ==
	  cell_height_px` with the baseline on row `ascent_px - 1`; descenders (g j p q y , ; _)
	  use the descent rows. Regular and Bold share one advance per height so mixed-style
	  tables stay aligned. Metrics queries work before `tft_ec11_init()`.
	●	Bold is the real Bold face (`TFT_EC11_FONT_STYLE_BOLD`, `bold = true`); a requested
	  Bold is never served by Regular. The bold flags live on
	  `tft_ec11_draw_text_styled_bold()`, `tft_ec11_draw_text_font_bold()` and
	  `tft_ec11_draw_text_px_bold()`; `tft_ec11_draw_text_style_px()` takes the style
	  explicitly, and the plain entry points are thin Regular wrappers.
	●	The legacy scale API (`tft_ec11_set_text_style`, `tft_ec11_draw_text_styled` and
	  friends) keeps its established geometry: cell height `8 x scale`, advance `6 x scale`
	  (scale 1..3); glyph ink comes from the engine at the scaled size.
	●	`tft_ec11_font_px_source_count()` / `tft_ec11_font_px_select_source()` are inert
	  development hooks of the retired pixel-size browser (fontsChoice.md decision D7): the
	  released component ships exactly one drawing source per height (the configured face),
	  the count returns 1 for a public pixel height (12..22) and 0 otherwise, and the select
	  call is a no-op.

Declared character repertoire (enforced at calibration time; a face that cannot render any of
it is rejected with `ESP_ERR_NOT_SUPPORTED` instead of silently dropping glyphs):

	●	printable ASCII 32..126, space included (blank cell);
	●	the Dutch Latin-1 accented letters (À Á Â Ã Ä Å È É Ê Ë Ì Í Î Ï Ñ Ò Ó Ô Õ Ö Ø Ù Ú Û Ü Ý
	  and their lowercase equivalents) as **real accent glyphs** - the old fold-onto-base
	  behaviour is gone; `Æ Ð × Þ ß` stay outside the declared set;
	●	`°` (U+00B0) and `€` (U+20AC).

Text encoding (identical to the drawing path of every entry point):

	●	text passed to the drawing API is UTF-8; 1-, 2- and 3-byte sequences decode to one
	  code point (so accents and `€` draw real glyphs);
	●	malformed bytes and 4-byte sequences render as the hollow-box fallback glyph, one box
	  per byte (legacy parity);
	●	the decoded glyph count (not the raw byte length) determines the cleared/redrawn
	  width, so accented text does not clear more background than necessary.

Font sources (contract):

	●	default: the DejaVu Sans Mono TTF pair linked into the firmware
	  (`components/esp32_s3_piggyback/assets/`, Kconfig `TFT_EC11_FONT_EMBED` default `y`,
	  `target_add_binary_data`, opened with `FT_New_Memory_Face` - no RAM copy);
	●	`tft_ec11_font_set_source(style, source)` overrides one style with a VFS path
	  (`FT_New_Face`) or a caller-owned memory buffer; `NULL` restores the default;
	●	the **application owns VFS mount/unmount**; the engine never mounts, creates or
	  formats a filesystem; faces opened from a file borrow it until the source changes or
	  `tft_ec11_font_deinit()` releases them (unmount only afterwards);
	●	a failed source change is rolled back: the previous source stays active; with
	  embedding enabled the embedded face of the same style is the fallback, otherwise
	  `ESP_ERR_NOT_FOUND` propagates;
	●	assets are validated (monospaced flag, declared repertoire) when first opened.

`tools/font_check/font_check.c` is the host-side check: it compiles the real engine
(`-DTFT_EC11_HOST_TEST`, host shims in `tools/font_check/host_shim/`) against FreeType and
verifies exact-cell calibration per height/style, the shared advance, repertoire ink per
height, UTF-8 parity, the legacy face/scale geometry, clipping, argument validation and the
source-rollback rules. `font_check -dump <height>` prints ASCII art for visual review.

## Kconfig options

Defined in `components/esp32_s3_piggyback/Kconfig`, menu "TFT LCD Display EC11":

```text
TFT_EC11_PIN_CS               TFT CS GPIO                        default 5
TFT_EC11_PIN_DC                TFT DC GPIO                        default 15
TFT_EC11_PIN_RST               TFT reset GPIO                     default 4
TFT_EC11_PIN_BL                TFT backlight GPIO                 default 2
TFT_EC11_PIN_SCLK              TFT SCLK GPIO                       default 12
TFT_EC11_PIN_MOSI              TFT MOSI GPIO                       default 11
TFT_EC11_PIN_ENC_A             Encoder A GPIO                      default 16
TFT_EC11_PIN_ENC_B             Encoder B GPIO                      default 17
TFT_EC11_PIN_ENC_BUTTON        Encoder push GPIO                   default 6
TFT_EC11_PIN_AUX_BUTTON        Auxiliary push GPIO                 default 1
TFT_EC11_SPI_CLOCK_HZ          Display SPI clock (Hz)              default 40000000  (1e6-80e6)
TFT_EC11_DEFAULT_ROTATION      Default rotation (0-3)              default 3
TFT_EC11_DEFAULT_INVERT        Enable ST7789 panel inversion       default n
TFT_EC11_BGR                   Use BGR color order                 default n
TFT_EC11_ENCODER_TRANSITIONS   Quadrature transitions per detent    default 4  (1-4)
TFT_EC11_DEBOUNCE_MS           Button debounce (ms)                default 30  (5-200)
TFT_EC11_MEDIUM_MS             Medium press boundary (ms)          default 450  (100-3000)
TFT_EC11_LONG_MS               Long press boundary (ms)            default 900  (200-10000)
TFT_EC11_FONT_EMBED            Embed the DejaVu Sans Mono assets   default y
```

Do not expose fixed ST7789 protocol constants (opcodes, mandatory init sequence values) as
menuconfig options; only board-specific and tunable values belong here.


## Logging and error handling

Use ESP-IDF logging (`ESP_LOGE`/`ESP_LOGW`/`ESP_LOGI`/`ESP_LOGD`). Normal operation must not spam
the console: `ERROR` for hardware/API failure, `WARN` for unexpected encoder state or queue
overflow, `INFO` for initialization summary, `DEBUG` for ST7789 init and input diagnostics.

Public functions that can fail return `esp_err_t` and must check underlying ESP-IDF return
values (SPI init/device registration, GPIO configuration, queue/mutex creation). Drawing that
falls partially outside the screen is clipped rather than treated as an error. SPI display
operations are protected by a mutex so multiple application tasks cannot corrupt one another's
transfers.


## Thread safety

Public display APIs share a mutex around SPI transfers, so calls from multiple tasks are safe
with respect to each other. Input events are delivered through a FreeRTOS queue, which is safe
for one or more consumers.


## Examples

### displayTest

Low-level display diagnostics, independent of the reusable component's text/input layer. Proves
ST7789 initialization, inversion/color correctness, rotation/geometry, and partial-rectangle
writes directly against the SPI driver. Remains in the repository as the primary hardware
diagnostic example.

### inputTest

Prints encoder and button events to UART (e.g. `ENCODER steps=+1`, `ENCODER_BUTTON SHORT`,
`BUTTON LONG`). The display is not required beyond optional visual feedback.

### sdcardTest

Standalone SD card diagnostic, structured like `displayTest`/`inputTest` (own `main/`,
`CMakeLists.txt`, `sdkconfig.defaults`), independent of the `esp32_s3_piggyback` component and
its own project. Presents the same numbered menu as testProgram's SD card submenu (Initialize
SDcard, Format SDcard, Write Testfile, Append Testfile, Read TestFile, Exit), built from its own
copy of `sd_card_test.c`/`sd_card_test.h`. Uses the same board SD card pins/SPI bus documented
under the testProgram SD card diagnostic submenu below.

### basic/testProgram

Demonstrates every public component function through an interactive USB Serial/JTAG menu.
Commands are numbers, executed only after Enter; the prompt and every typed character are
echoed immediately and flushed so the prompt stays visible while waiting for input. Entering
no digit redraws the menu instead of exiting. The main menu is in English and groups the tests
into submenus; all output text is English as well.

Menu layout (inside every submenu `9` always returns to the main menu): `1` position submenu
(corner blocks A-D individually or all four, rotation step that reports the new width/height);
`2` colour submenu (vertical stripes `V1..V8`, horizontal stripes `H1..H8`, colour reference
with expected order, background color cycle + clear, raw panel inversion off/on for diagnosing
incorrect panel behavior - expected production setting inversion on - full-screen framebuffer
refresh and the partial-update test); `3` text submenu - the startup default - a live mode in
which the serial menu stays constantly active while the rotary encoder loops through the
all-characters pages of every pixel height (size label drawn top-left in 15 px, every
printable ASCII character below it, wrapping through 12..22 px); keyboard options `1`/`2`/`3`
step and redraw the same page (the sizes are reachable from the menu and from the knob
alike), `4` opens the pixel-height API tests (full ASCII samples regular/bold, exact-cell
reference blocks, label replacement, edge clipping) and `5` the legacy text-settings submenu
(faces, background, font size, font color, x/y position, enter text, show settings); neither
the aux button nor the encoder button can ever leave this default menu - the encoder button
only steps through the registered drawing sources when one height has several, the aux button
is ignored, and typing `9` is the only way back; `4` SD card submenu; `5` other submenu
(events check: a live monitor until Enter that prints `Pressed`, `Released Short/Medium/Long`
with the measured duration for both buttons and `Encoder turn left/right n steps`; backlight
off/on (5 s); clear screen; dimensions and current text style; combined self-test). The text
menu demonstrates that changing one field never redraws the entire screen.

#### SD card diagnostic submenu (testProgram-only)

Main-menu option `4` opens a numbered SD card submenu (`sd_card_test.c`/`sd_card_test.h`). This is a
deliberate, explicitly requested exception scoped to the test program only: SD card handling
remains a non-goal of the reusable `esp32_s3_piggyback` component and is not exposed through its
public header.

Board SD card pins (SPI mode), as provided for this board revision:

```text
SD_DTCT  GPIO 7
SD_CS    GPIO 13
SD_SCLK  GPIO 14
SD_MISO  GPIO 18
SD_MOSI  GPIO 21
```

The SD card uses its own SPI bus (`SPI3_HOST`); the TFT panel keeps `SPI2_HOST`. Card presence is
read directly from `SD_DTCT` (active-low, internal pull-up) and shown in the submenu header
(`SDcard detected` / `No SDcard detected`), independently of whether the card has been mounted
yet. Submenu operations: Initialize SDcard, Format SDcard, Write Testfile, Append Testfile, Read
TestFile, Return to main menu.

Because the repository root also builds the same test-program sources through its own
`main/CMakeLists.txt` (for the VSCode ESP-IDF extension), any future change to this submenu's
source files or component requirements must be mirrored into both
`examples/basic/testProgram/main/CMakeLists.txt` and the root `main/CMakeLists.txt`.


## Test strategy

Where hardware-independent logic exists, use unit tests where practical: RGB888-to-RGB565
conversion, clipping calculations, text bounding boxes, text-slot replacement calculations,
press-duration classification, quadrature transition table, encoder detent accumulation.
Hardware-dependent behavior must be tested with the actual board.


## Documentation

Keep `README.md` and this file in sync with the actual implementation — the code is the single
source of truth. Document: supported board revision, display controller, resolution, default
GPIO map, inversion behavior, RGB565 color model, initialization, rotation, text API, no-wrap
behavior, partial updates, event API, press thresholds, menuconfig options, examples, and known
limitations. Explain why the panel requires inverted-display handling and that this is
deliberately normalized inside the component, so users of the component never rediscover the
issue themselves.


## Component Registry readiness

Keep the component structured for later publication through the Espressif Component Registry:
a correct `idf_component.yml`, a clean and stable public header, and no exposed private ESP-IDF
driver objects or internal ST7789 state. Do not publish anything automatically.


## Coding style

Use clean, maintainable C: descriptive names, no magic GPIO numbers in source, no unexplained
ST7789 magic values (document every initialization command), small focused functions, avoid
unnecessary global mutable state, always check ESP-IDF return values, no Arduino APIs, no
application-specific UI logic in the component itself.


## Non-goals

The component is not intended to provide:

	●	LVGL integration;
	●	touch screen support;
	●	arbitrary display controller support;
	●	arbitrary board support;
	●	animation framework;
	●	menu system;
	●	Groovebox-specific or Ultimate-Timer-specific UI;
	●	image decoder / JPEG/PNG rendering;
	●	SD card handling (see the testProgram-only exception under Examples above);
	●	Wi-Fi handling;
	●	audio handling.

Keep the component focused.
