#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

#ifdef __cplusplus
extern "C"
{
#endif

#define TFT_EC11_RGB565(r, g, b)                                                                   \
  ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))
#define TFT_EC11_BLACK 0x0000
#define TFT_EC11_WHITE 0xFFFF
#define TFT_EC11_RED 0xF800
#define TFT_EC11_GREEN 0x07E0
#define TFT_EC11_BLUE 0x001F
#define TFT_EC11_CYAN 0x07FF
#define TFT_EC11_MAGENTA 0xF81F
#define TFT_EC11_YELLOW 0xFFE0

  typedef enum
  {
    TFT_EC11_PRESS_DOWN,
    TFT_EC11_PRESS_SHORT,
    TFT_EC11_PRESS_MEDIUM,
    TFT_EC11_PRESS_LONG
  } tft_ec11_press_t;

  //-- Compatibility font faces, named after their established character
  //-- cell. Prefer the TFT_EC11_FONT_<matrix> names. Every face renders
  //-- through the FreeType backend at its established cell height and
  //-- advance (6x8 -> 8 px, 8x12 -> 12 px, 9x16 -> 16 px); glyphs come from
  //-- the TrueType face rasterised hinted at that size and are never
  //-- stretched or interpolated to fit. The legacy size names are kept as
  //-- aliases of the same values and keep the original enum values for
  //-- backwards compatibility.
  typedef enum
  {
    TFT_EC11_FONT_6x8 = 0,
    TFT_EC11_FONT_8x12 = 1,
    TFT_EC11_FONT_9x16 = 2,
    TFT_EC11_FONT_SMALL = TFT_EC11_FONT_6x8,
    TFT_EC11_FONT_MEDIUM = TFT_EC11_FONT_8x12,
    TFT_EC11_FONT_LARGE = TFT_EC11_FONT_9x16
  } tft_ec11_font_t;
  typedef enum
  {
    TFT_EC11_EVENT_ROTATE,
    TFT_EC11_EVENT_ENCODER_BUTTON,
    TFT_EC11_EVENT_AUX_BUTTON
  } tft_ec11_event_type_t;
  typedef struct
  {
    tft_ec11_event_type_t type;
    int32_t steps;
    tft_ec11_press_t press;
    uint32_t duration_ms;
  } tft_ec11_event_t;
  typedef struct
  {
    uint16_t background;
    uint16_t foreground;
    uint8_t font_scale;
  } tft_ec11_text_style_t;

  esp_err_t tft_ec11_init(void);
  esp_err_t tft_ec11_deinit(void);
  esp_err_t tft_ec11_set_rotation(uint8_t rotation);
  esp_err_t tft_ec11_set_inversion(bool enabled);
  esp_err_t tft_ec11_set_backlight(bool enabled);
  uint16_t tft_ec11_width(void);
  uint16_t tft_ec11_height(void);
  void tft_ec11_set_background(uint16_t color);
  void tft_ec11_set_text_style(uint16_t foreground, uint8_t scale);
  tft_ec11_text_style_t tft_ec11_get_text_style(void);
  esp_err_t tft_ec11_clear(void);
  esp_err_t tft_ec11_refresh(const uint16_t* frame_rgb565);
  esp_err_t tft_ec11_fill_rect(int x, int y, int width, int height, uint16_t color);
  esp_err_t tft_ec11_draw_text_simple(int x, int y, const char* text);
  esp_err_t tft_ec11_draw_text_styled(int x, int y, const char* text, uint16_t background,
                                      uint8_t font_scale, uint16_t foreground);
  //-- Same as tft_ec11_draw_text_styled with a bold option: bold true draws
  //-- with the real Bold TrueType face of the reference family (glyph shapes
  //-- come from the font, not from pixel duplication). bold false keeps the
  //-- Regular rendering. The cell size and advance are unchanged.
  esp_err_t tft_ec11_draw_text_styled_bold(int x, int y, const char* text, uint16_t background,
                                           uint8_t font_scale, uint16_t foreground, bool bold);
  esp_err_t tft_ec11_draw_text(int x, int y, size_t slot_chars, const char* text);
  esp_err_t tft_ec11_draw_text_font(int x, int y, const char* text, tft_ec11_font_t font,
                                    uint16_t background, uint16_t foreground);
  //-- Same as tft_ec11_draw_text_font with a bold option: bold true draws
  //-- with the real Bold TrueType face of the reference family (glyph
  //-- shapes come from the font, not from pixel duplication). bold false
  //-- keeps the Regular rendering. The cell size and advance are unchanged.
  esp_err_t tft_ec11_draw_text_font_bold(int x, int y, const char* text, tft_ec11_font_t font,
                                         uint16_t background, uint16_t foreground, bool bold);

//-- Pixel-height text API (independent of the enum faces above). The
//-- requested height is the exact character cell height in physical TFT
//-- pixels, 12 through 22 px inclusive; 14 px is the example default size.
//-- All text is rendered by the FreeType backend from the DejaVu Sans Mono
//-- family: Regular and the real Bold face (see tft_ec11_font_style_t).
//-- Every character of one height shares its baseline, cell height and
//-- monospaced advance (the advance includes the spacing columns and is the
//-- same for both styles so style switches keep tables aligned). The cell
//-- includes room for ascents, accents and descenders: g j p q y and , ;
//-- reach below the shared baseline (the baseline sits at row ascent - 1,
//-- the descent rows lie below it). Valid UTF-8 decodes to Unicode code
//-- points; the declared repertoire covers printable ASCII plus the Dutch
//-- accented Latin letters, the degree sign and the euro sign, and anything
//-- unsupported or malformed renders the hollow-box fallback glyph.
#define TFT_EC11_FONT_MIN_HEIGHT_PX 12
#define TFT_EC11_FONT_MAX_HEIGHT_PX 22

  //-- FreeType styles of the reference monospaced family. Only Regular and
  //-- Bold exist; legacy bold flags on the compatibility entry points map
  //-- to TFT_EC11_FONT_STYLE_BOLD.
  typedef enum
  {
    TFT_EC11_FONT_STYLE_REGULAR = 0,
    TFT_EC11_FONT_STYLE_BOLD = 1,
    TFT_EC11_FONT_STYLE_COUNT = 2
  } tft_ec11_font_style_t;

  //-- Where one style's TrueType asset comes from. Exactly one source is
  //-- set: an absolute path on an already-mounted VFS (the application owns
  //-- mounting and unmounting; keep the filesystem mounted until every face
  //-- using it is closed; the path string must stay valid), or a
  //-- flash-mapped byte range (pass the original linker-provided bytes;
  //-- they must remain available until the style's face is closed - no RAM
  //-- copy of the TTF is made). A file source that cannot be opened falls
  //-- back to the embedded face of the same style when embedded fonts are
  //-- configured (CONFIG_TFT_EC11_FONT_EMBED); nothing ever substitutes
  //-- Regular for a requested Bold face.
  typedef struct
  {
    const char* vfs_path;
    const uint8_t* memory_bytes;
    size_t memory_length;
  } tft_ec11_font_source_t;

  //-- Configure one style's asset (NULL restores the default embedded
  //-- source). Validated immediately: returns ESP_ERR_INVALID_ARG for a bad
  //-- combination, ESP_ERR_NOT_FOUND when the asset cannot be opened and no
  //-- embedded fallback exists, ESP_ERR_NOT_SUPPORTED when the asset is not
  //-- a fixed-width TrueType family. Call before first use of the style;
  //-- reconfiguring a style that is already open closes and reopens it.
  esp_err_t tft_ec11_font_set_source(tft_ec11_font_style_t style,
                                     const tft_ec11_font_source_t* source);

  //-- Explicit lifecycle (optional: every other text call initialises the
  //-- font engine lazily, and tft_ec11_init() initialises it eagerly).
  esp_err_t tft_ec11_font_init(void);
  void tft_ec11_font_deinit(void);

  typedef struct
  {
    uint8_t advance_px;
    uint8_t cell_height_px;
    //-- Rows from the top of the cell through the baseline row (the
    //-- baseline row itself included), so the baseline sits at row
    //-- ascent_px - 1; descent_px is the number of rows below the
    //-- baseline reserved for descenders. ascent_px + descent_px ==
    //-- cell_height_px.
    uint8_t ascent_px;
    uint8_t descent_px;
  } tft_ec11_font_metrics_t;

  //-- Query the monospaced advance, cell height and vertical metrics of one
  //-- supported pixel height (Regular style). Works before tft_ec11_init().
  //-- Returns ESP_ERR_INVALID_ARG for
  //-- a height outside TFT_EC11_FONT_MIN_HEIGHT_PX..TFT_EC11_FONT_MAX_HEIGHT_PX
  //-- or a null metrics pointer; ESP_ERR_NOT_FOUND when the font asset of
  //-- the style cannot be opened.
  esp_err_t tft_ec11_get_font_metrics_px(int height_px, tft_ec11_font_metrics_t* metrics);

  //-- Same metrics for one explicit style. The advance is the value shared
  //-- by both styles of the height.
  esp_err_t tft_ec11_get_font_metrics_style_px(int height_px, tft_ec11_font_style_t style,
                                               tft_ec11_font_metrics_t* metrics);

  //-- Measure text: width in pixels = decoded glyph count times the cell
  //-- advance of the height/style (identical to the width the draw
  //-- functions clear and paint). Returns ESP_ERR_INVALID_ARG for null or
  //-- overflowing input, ESP_ERR_NOT_FOUND when the asset is unavailable.
  esp_err_t tft_ec11_measure_text_px(const char* text, int height_px, tft_ec11_font_style_t style,
                                     int* width_px, tft_ec11_font_metrics_t* metrics);

  //-- Draw text with the bitmap face of the requested pixel height. x, y is
  //-- the top-left corner of the first cell (one cell = ascent + descent
  //-- rows = height_px). The draw first clears exactly
  //-- the cells it occupies (decoded character count x advance) with the
  //-- background colour, then paints the lit glyph pixels with the foreground
  //-- colour. An empty string, a null text pointer and an unsupported height
  //-- return ESP_ERR_INVALID_ARG before any LCD transfer; text drawn entirely
  //-- outside the display returns ESP_ERR_INVALID_ARG like the existing
  //-- native entry points, and genuine LCD transfer failures are propagated.
  //-- Each draw clears only its own cells: to replace a longer label with a
  //-- shorter one, clear the previous bounding rectangle first using
  //-- tft_ec11_get_font_metrics_px() and tft_ec11_fill_rect().
  esp_err_t tft_ec11_draw_text_px(int x, int y, const char* text, int height_px,
                                  uint16_t background, uint16_t foreground);

  //-- Same as tft_ec11_draw_text_px with a bold option: bold true draws with
  //-- the real Bold TrueType face (glyph shapes come from the font, not
  //-- from pixel duplication); the advance and cell height stay identical to
  //-- the Regular rendering. bold false keeps the Regular rendering.
  esp_err_t tft_ec11_draw_text_px_bold(int x, int y, const char* text, int height_px,
                                       uint16_t background, uint16_t foreground, bool bold);

  //-- Pixel-height drawing with an explicit Regular/Bold style.
  esp_err_t tft_ec11_draw_text_style_px(int x, int y, const char* text, int height_px,
                                        tft_ec11_font_style_t style, uint16_t background,
                                        uint16_t foreground);

  //-- Development support for the on-screen pixel-size browser (fontsChoice.md
  //-- decision D7, candidate review). tft_ec11_font_px_source_count() reports
  //-- how many drawing sources a height offers right now (1 = only the
  //-- shipping face); tft_ec11_font_px_select_source() chooses the source used
  //-- by the next tft_ec11_draw_text_px()/_bold() calls (0 = shipping face,
  //-- the default; a source that is not registered falls back to 0). These
  //-- calls are inert once every height carries exactly one face again: the
  //-- released component ships one table per height.
  int tft_ec11_font_px_source_count(int height_px);
  void tft_ec11_font_px_select_source(int source_index);

  esp_err_t tft_ec11_inputs_start(size_t queue_length);
  void tft_ec11_inputs_stop(void);
  QueueHandle_t tft_ec11_event_queue(void);
  bool tft_ec11_get_event(tft_ec11_event_t* event, TickType_t wait);

#ifdef __cplusplus
}
#endif
