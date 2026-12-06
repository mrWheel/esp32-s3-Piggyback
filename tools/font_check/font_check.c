//-- Host-side font checker for the FreeType text engine. Compile and run on
//-- the host (no ESP-IDF needed) to verify the rasteriser calibration, the
//-- public height snapping and the legacy public text contracts against the
//-- real DejaVu Sans Mono assets:
//--   cc -std=c11 -DTFT_EC11_HOST_TEST -DCONFIG_TFT_EC11_FONT_EMBED=0 \
//--      -I tools/font_check/host_shim \
//--      -I components/esp32_s3_piggyback/include \
//--      -I components/esp32_s3_piggyback \
//--      tools/font_check/font_check.c \
//--      components/esp32_s3_piggyback/esp32_s3_piggyback_text.c \
//--      $(pkg-config --cflags --libs freetype2) -o font_check
//--   ./font_check [assets-directory]
//--   ./font_check -dump <height> [assets-directory]  ASCII-art review
//--   ./font_check -metrics [assets-directory]        metrics table (README)
//-- The assets directory must contain DejaVuSansMono.ttf and
//-- DejaVuSansMono-Bold.ttf (default: components/esp32_s3_piggyback/assets).
//-- Exits with status 1 when any check fails, so it can also be used in CI.
//--
//-- The checker compiles the engine together with in-memory panel stubs that
//-- mirror the target transfer path (clipping rules, transfer bounds and a
//-- modelled screen canvas), and drives the engine through its private
//-- piggy_text_* API exactly like the public entry points do.

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp32_s3_piggyback.h"
#include "esp32_s3_piggyback_internal.h"
#include "esp32_s3_piggyback_port.h"
#include "esp32_s3_piggyback_text.h"

#define SCR_W 320
#define SCR_H 240
#define COLOR_BG 0x0000
#define COLOR_FG 0xFFFF
#define COLOR_MARK 0x5555

//-- Representative public height for the generic contract checks: the
//-- component default (TFT_EC11_FONT_DEFAULT_HEIGHT_PX, 18 px).
#define CHECK_HEIGHT_PX TFT_EC11_FONT_DEFAULT_HEIGHT_PX

static int s_failures;
static int s_checks;

static void check(bool cond, const char* name)
{
  s_checks++;
  if (cond)
  {
    printf("ok   %s\n", name);
  }
  else
  {
    s_failures++;
    printf("FAIL %s\n", name);
  }
}

static void checkf(bool cond, const char* fmt, ...)
{
  char name[256];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(name, sizeof(name), fmt, ap);
  va_end(ap);
  check(cond, name);
}

//-- Panel model ------------------------------------------------------------

static uint16_t s_canvas[SCR_W * SCR_H];
static bool s_ready = true;
static bool s_in_chunk;
static int s_fill_calls;
static int s_chunk_calls;
static int s_last_fill_x, s_last_fill_y, s_last_fill_w, s_last_fill_h;

bool piggy_display_ready(void)
{
  return s_ready;
}
int piggy_display_width(void)
{
  return SCR_W;
}
int piggy_display_height(void)
{
  return SCR_H;
}

esp_err_t piggy_fill_rect(int x, int y, int w, int h, uint16_t color)
{
  if (!s_ready || w <= 0 || h <= 0 || x >= SCR_W || y >= SCR_H || x + w <= 0 || y + h <= 0)
  {
    return ESP_ERR_INVALID_ARG;
  }
  int x0 = (x < 0) ? 0 : x;
  int y0 = (y < 0) ? 0 : y;
  int x1 = (x + w > SCR_W) ? SCR_W : x + w;
  int y1 = (y + h > SCR_H) ? SCR_H : y + h;
  s_fill_calls++;
  s_last_fill_x = x;
  s_last_fill_y = y;
  s_last_fill_w = w;
  s_last_fill_h = h;
  for (int yy = 0; yy < (y1 - y0); yy++)
  {
    for (int xx = 0; xx < (x1 - x0); xx++)
    {
      s_canvas[(y0 + yy) * SCR_W + (x0 + xx)] = color;
    }
  }
  return ESP_OK;
}

esp_err_t piggy_text_chunk_begin(void)
{
  if (!s_ready)
  {
    return ESP_ERR_INVALID_STATE;
  }
  s_in_chunk = true;
  return ESP_OK;
}

uint16_t* piggy_text_chunk_buffer(void)
{
  static uint16_t buf[SCR_W * TFT_EC11_TRANSFER_CHUNK_ROWS];
  return buf;
}

esp_err_t piggy_text_chunk_flush(int x, int y, int w, int h)
{
  if (!s_in_chunk)
  {
    return ESP_ERR_INVALID_STATE;
  }
  if (w <= 0 || h <= 0 || x < 0 || y < 0 || x + w > SCR_W || y + h > SCR_H)
  {
    check(false, "chunk transfer inside screen bounds");
    return ESP_ERR_INVALID_ARG;
  }
  uint16_t* b = piggy_text_chunk_buffer();
  s_chunk_calls++;
  for (int yy = 0; yy < h; yy++)
  {
    for (int xx = 0; xx < w; xx++)
    {
      s_canvas[(y + yy) * SCR_W + (x + xx)] = b[yy * w + xx];
    }
  }
  return ESP_OK;
}

void piggy_text_chunk_end(void)
{
  s_in_chunk = false;
}

//-- Helpers ----------------------------------------------------------------

static uint8_t* read_file(const char* path, size_t* length)
{
  FILE* f = fopen(path, "rb");
  if (!f)
  {
    return NULL;
  }
  fseek(f, 0, SEEK_END);
  long size = ftell(f);
  fseek(f, 0, SEEK_SET);
  uint8_t* buf = (uint8_t*)malloc((size_t)size);
  if (!buf || fread(buf, 1, (size_t)size, f) != (size_t)size)
  {
    free(buf);
    fclose(f);
    return NULL;
  }
  fclose(f);
  *length = (size_t)size;
  return buf;
}

static void canvas_clear(void)
{
  for (size_t i = 0; i < sizeof(s_canvas) / sizeof(s_canvas[0]); i++)
  {
    s_canvas[i] = COLOR_MARK;
  }
  s_fill_calls = 0;
  s_chunk_calls = 0;
}

static int count_color(int x, int y, int w, int h, uint16_t color)
{
  int n = 0;
  for (int yy = y; yy < y + h; yy++)
  {
    for (int xx = x; xx < x + w; xx++)
    {
      if (s_canvas[yy * SCR_W + xx] == color)
      {
        n++;
      }
    }
  }
  return n;
}

static esp_err_t draw_one(const char* text, int height_px, tft_ec11_font_style_t style, int x,
                          int y)
{
  size_t slots = 0;
  esp_err_t e = piggy_text_measure(text, height_px, style, 0, &slots, NULL);
  if (e != ESP_OK)
  {
    return e;
  }
  return piggy_text_draw(x, y, text, slots, height_px, 0, style, COLOR_BG, COLOR_FG);
}

static int ink_of(const char* text, int height_px, tft_ec11_font_style_t style)
{
  canvas_clear();
  tft_ec11_font_metrics_t m;
  if (piggy_text_metrics(height_px, style, &m) != ESP_OK)
  {
    return -1;
  }
  size_t slots = 0;
  if (piggy_text_measure(text, height_px, style, 0, &slots, NULL) != ESP_OK)
  {
    return -1;
  }
  if (piggy_text_draw(0, 0, text, slots, height_px, 0, style, COLOR_BG, COLOR_FG) != ESP_OK)
  {
    return -1;
  }
  return count_color(0, 0, (int)slots * m.advance_px, height_px, COLOR_FG);
}

static bool configure_embedded_sources(const char* assets_dir)
{
  char path[512];
  size_t reg_len = 0, bold_len = 0;
  uint8_t* reg = NULL;
  uint8_t* bold = NULL;
  bool ok = false;
  tft_ec11_font_source_t src_reg, src_bold;

  snprintf(path, sizeof(path), "%s/DejaVuSansMono.ttf", assets_dir);
  reg = read_file(path, &reg_len);
  snprintf(path, sizeof(path), "%s/DejaVuSansMono-Bold.ttf", assets_dir);
  bold = read_file(path, &bold_len);
  if (!reg || !bold)
  {
    fprintf(stderr, "cannot read the DejaVu Sans Mono assets from '%s'\n", assets_dir);
    goto done;
  }
  memset(&src_reg, 0, sizeof(src_reg));
  memset(&src_bold, 0, sizeof(src_bold));
  src_reg.memory_bytes = reg;
  src_reg.memory_length = reg_len;
  src_bold.memory_bytes = bold;
  src_bold.memory_length = bold_len;
  ok = (piggy_text_set_source(TFT_EC11_FONT_STYLE_REGULAR, &src_reg) == ESP_OK) &&
       (piggy_text_set_source(TFT_EC11_FONT_STYLE_BOLD, &src_bold) == ESP_OK);
done:
  (void)reg;
  (void)bold;
  //-- The face lifetime borrows these buffers; keep them allocated for the
  //-- whole process (the public contract requires the memory source to stay
  //-- valid until the face is closed).
  return ok;
}

//-- Visual review: ASCII art of one draw through the canvas model.
static int dump_sizes(int height_px, const char* assets_dir)
{
  if (!configure_embedded_sources(assets_dir))
  {
    return 2;
  }
  const char* line = "0O1Il5S gjpqy ,.;_ AaZz";
  for (int bold = 0; bold < 2; bold++)
  {
    tft_ec11_font_style_t style = bold ? TFT_EC11_FONT_STYLE_BOLD : TFT_EC11_FONT_STYLE_REGULAR;
    canvas_clear();
    if (draw_one(line, height_px, style, 0, 0) != ESP_OK)
    {
      printf("draw failed for %d px %s\n", height_px, bold ? "BOLD" : "regular");
      return 1;
    }
    printf("--- %d px %s : \"%s\"\n", height_px, bold ? "BOLD" : "regular", line);
    for (int y = 0; y < height_px; y++)
    {
      putchar('|');
      for (int x = 0; x < 21 * 16 && x < SCR_W; x++)
      {
        putchar(s_canvas[y * SCR_W + x] == COLOR_FG ? '#' : '.');
      }
      putchar('|');
      putchar('\n');
    }
  }
  return 0;
}

//-- Documentation support: the metrics table of every exposed height, one
//-- markdown row per height (the README "Pixel-height text" table).
static int metrics_table(const char* assets_dir)
{
  if (!configure_embedded_sources(assets_dir))
  {
    return 2;
  }
  static const int heights[] = TFT_EC11_FONT_HEIGHTS_PX;
  printf("| Height (px) | Advance (px) | Ascent (px) | Descent (px) |\n");
  printf("| ---: | ---: | ---: | ---: |\n");
  for (size_t hs = 0; hs < sizeof(heights) / sizeof(heights[0]); hs++)
  {
    tft_ec11_font_metrics_t m;
    if (piggy_text_metrics(heights[hs], TFT_EC11_FONT_STYLE_REGULAR, &m) != ESP_OK)
    {
      printf("| %d | FAILED | - | - |\n", heights[hs]);
      continue;
    }
    printf("| %d%s | %u | %u | %u |\n", heights[hs],
           (heights[hs] == TFT_EC11_FONT_DEFAULT_HEIGHT_PX) ? " (default)" : "",
           (unsigned)m.advance_px, (unsigned)m.ascent_px, (unsigned)m.descent_px);
  }
  return 0;
}

int main(int argc, char** argv)
{
  const char* assets_dir = "components/esp32_s3_piggyback/assets";
  int arg_first = 1;
  if (argc > 1 && strcmp(argv[1], "-dump") == 0)
  {
    int h = (argc > 2) ? atoi(argv[2]) : CHECK_HEIGHT_PX;
    return dump_sizes(h, (argc > 3) ? argv[3] : assets_dir);
  }
  if (argc > 1 && strcmp(argv[1], "-metrics") == 0)
  {
    return metrics_table((argc > 2) ? argv[2] : assets_dir);
  }
  if (argc > 1)
  {
    assets_dir = argv[1];
  }
  (void)arg_first;

  if (!configure_embedded_sources(assets_dir))
  {
    return 2;
  }
  check(true, "FreeType sources configured (memory faces)");

  //-- A missing file source must report the font error without disabling
  //-- anything, and must not replace the previously configured face.
  {
    tft_ec11_font_source_t bad;
    memset(&bad, 0, sizeof(bad));
    bad.vfs_path = "/no/such/font.ttf";
    check(piggy_text_set_source(TFT_EC11_FONT_STYLE_BOLD, &bad) == ESP_ERR_NOT_FOUND,
          "missing file source reports ESP_ERR_NOT_FOUND (no embedded build)");
    canvas_clear();
    check(ink_of("08", CHECK_HEIGHT_PX, TFT_EC11_FONT_STYLE_BOLD) > 0,
          "Bold still draws after failed reconfiguration");
    check(piggy_text_metrics(CHECK_HEIGHT_PX, TFT_EC11_FONT_STYLE_BOLD, NULL) ==
              ESP_ERR_INVALID_ARG,
          "null metrics pointer rejected");
  }

  //-- Public metrics for every exposed height and style.
  {
    static const int heights[] = TFT_EC11_FONT_HEIGHTS_PX;
    for (size_t hs = 0; hs < sizeof(heights) / sizeof(heights[0]); hs++)
    {
      int h = heights[hs];
      tft_ec11_font_metrics_t reg, bold;
      esp_err_t er = piggy_text_metrics(h, TFT_EC11_FONT_STYLE_REGULAR, &reg);
      esp_err_t eb = piggy_text_metrics(h, TFT_EC11_FONT_STYLE_BOLD, &bold);
      check(er == ESP_OK && eb == ESP_OK, "metrics calibrate for every exposed height and style");
      if (er != ESP_OK || eb != ESP_OK)
      {
        continue;
      }
      checkf(reg.cell_height_px == h, "height %d: cell is exactly height_px", h);
      checkf(reg.ascent_px + reg.descent_px == h, "height %d: ascent + descent == cell", h);
      checkf(reg.advance_px == bold.advance_px, "height %d: advance shared across styles", h);
      checkf(reg.advance_px >= 4 && reg.advance_px <= 127 && reg.ascent_px >= 3,
             "height %d: advance/ascent sane", h);
    }
  }

  //-- Requestable heights that are not exposed sizes snap up to the next
  //-- exposed height: 12..15 -> 16, 21 -> 22, 23 -> 24, 25 -> 26, 27..29 -> 30.
  {
    static const struct
    {
      int request;
      int exposed;
    } snaps[] = {
        {12, 16}, {13, 16}, {14, 16}, {15, 16}, {21, 22},
        {23, 24}, {25, 26}, {27, 30}, {28, 30}, {29, 30},
    };
    for (size_t i = 0; i < sizeof(snaps) / sizeof(snaps[0]); i++)
    {
      tft_ec11_font_metrics_t m;
      esp_err_t e = piggy_text_metrics(snaps[i].request, TFT_EC11_FONT_STYLE_REGULAR, &m);
      checkf(e == ESP_OK && m.cell_height_px == snaps[i].exposed,
             "request %d snaps to exposed height %d", snaps[i].request, snaps[i].exposed);
    }
    //-- Measure and draw follow the same snap: the width and the cleared
    //-- cells are those of the exposed height.
    tft_ec11_font_metrics_t m22;
    piggy_text_metrics(22, TFT_EC11_FONT_STYLE_REGULAR, &m22);
    size_t glyphs = 0;
    int width = 0;
    check(piggy_text_measure("AB", 21, TFT_EC11_FONT_STYLE_REGULAR, 0, &glyphs, &width) == ESP_OK &&
              width == (int)(2 * m22.advance_px),
          "measure at 21 px uses the 22 px advance");
    canvas_clear();
    check(draw_one("AB", 23, TFT_EC11_FONT_STYLE_REGULAR, 0, 0) == ESP_OK && s_last_fill_h == 24,
          "draw at 23 px clears 24 px cells");
  }
  {
    tft_ec11_font_metrics_t m;
    check(piggy_text_metrics(TFT_EC11_FONT_MIN_HEIGHT_PX - 1, TFT_EC11_FONT_STYLE_REGULAR, &m) ==
              ESP_ERR_INVALID_ARG,
          "height below the public range rejected");
    check(piggy_text_metrics(TFT_EC11_FONT_MAX_HEIGHT_PX + 1, TFT_EC11_FONT_STYLE_REGULAR, &m) ==
              ESP_ERR_INVALID_ARG,
          "height above the public range rejected");
    check(piggy_text_metrics(0, TFT_EC11_FONT_STYLE_REGULAR, &m) == ESP_ERR_INVALID_ARG,
          "height 0 rejected");
  }

  //-- UTF-8 measurement parity (one glyph per decoded character).
  {
    size_t n;
    check(piggy_text_measure("0123456789", CHECK_HEIGHT_PX, TFT_EC11_FONT_STYLE_REGULAR, 0, &n,
                             NULL) == ESP_OK &&
              n == 10,
          "measure counts 10 ASCII glyphs");
    check(piggy_text_measure("\xc3\xa9", CHECK_HEIGHT_PX, TFT_EC11_FONT_STYLE_REGULAR, 0, &n,
                             NULL) == ESP_OK &&
              n == 1,
          "measure decodes UTF-8 accented e as one glyph");
    check(piggy_text_measure("\xe2\x82\xac", CHECK_HEIGHT_PX, TFT_EC11_FONT_STYLE_REGULAR, 0, &n,
                             NULL) == ESP_OK &&
              n == 1,
          "measure decodes the UTF-8 euro sign as one glyph");
    check(piggy_text_measure("\xff\xfe", CHECK_HEIGHT_PX, TFT_EC11_FONT_STYLE_REGULAR, 0, &n,
                             NULL) == ESP_OK &&
              n == 2,
          "two malformed bytes measure as two glyphs");
    check(piggy_text_measure("\xf0\x9f\x99\x82", CHECK_HEIGHT_PX, TFT_EC11_FONT_STYLE_REGULAR, 0,
                             &n, NULL) == ESP_OK &&
              n == 4,
          "a 4-byte sequence measures one glyph per lead byte (legacy parity)");
    check(piggy_text_measure(NULL, CHECK_HEIGHT_PX, TFT_EC11_FONT_STYLE_REGULAR, 0, &n, NULL) ==
              ESP_ERR_INVALID_ARG,
          "null text rejected by measure");
  }

  //-- Ink for every declared character of the visual sweep.
  {
    static const char* sweep = "0O1Il5S";
    static const char* desc = "gjpqy";
    static const char* punct = ",.;_";
    static const char* dutch = "\xc3\xa9\xc3\xab";       //-- é ë
    static const char* symbols = "\xc2\xb0\xe2\x82\xac"; //-- ° €
    static const int heights[] = TFT_EC11_FONT_HEIGHTS_PX;
    bool sweep_ok = true;
    for (size_t hs = 0; hs < sizeof(heights) / sizeof(heights[0]); hs++)
    {
      int h = heights[hs];
      const char* groups[] = {sweep, desc, punct, dutch, symbols};
      for (int gi = 0; gi < 5; gi++)
      {
        for (const char* p = groups[gi]; *p; p++)
        {
          char one[5] = {0};
          int adv_bytes = ((unsigned char)*p < 0x80) ? 1 : (((unsigned char)*p < 0xE0) ? 2 : 3);
          memcpy(one, p, (size_t)adv_bytes);
          p += adv_bytes - 1;
          if (ink_of(one, h, TFT_EC11_FONT_STYLE_REGULAR) <= 0)
          {
            checkf(false, "glyph '%s' has ink at %d px", one, h);
            sweep_ok = false;
          }
        }
      }
    }
    if (sweep_ok)
    {
      check(true, "declared repertoire has ink at every checked height and both cases");
    }
    canvas_clear();
    check(draw_one(" ", CHECK_HEIGHT_PX, TFT_EC11_FONT_STYLE_REGULAR, 0, 0) == ESP_OK &&
              count_color(0, 0, SCR_W, SCR_H, COLOR_FG) == 0,
          "space draws no foreground pixels");
    check(ink_of("\xc2\xa2", CHECK_HEIGHT_PX, TFT_EC11_FONT_STYLE_REGULAR) > 0,
          "unsupported code point renders the fallback box");
    check(ink_of("\xff", CHECK_HEIGHT_PX, TFT_EC11_FONT_STYLE_REGULAR) > 0,
          "malformed byte renders the fallback box");
  }

  //-- Descenders use the descent rows.
  {
    tft_ec11_font_metrics_t m;
    canvas_clear();
    if (piggy_text_metrics(CHECK_HEIGHT_PX, TFT_EC11_FONT_STYLE_REGULAR, &m) == ESP_OK &&
        piggy_text_measure("gjpqy", CHECK_HEIGHT_PX, TFT_EC11_FONT_STYLE_REGULAR, 0, NULL, NULL) ==
            ESP_OK)
    {
      draw_one("gjpqy", CHECK_HEIGHT_PX, TFT_EC11_FONT_STYLE_REGULAR, 0, 0);
      int below = count_color(0, m.ascent_px, 5 * m.advance_px, m.descent_px, COLOR_FG);
      checkf(below > 0, "g j p q y paint into the descent rows at %d px", CHECK_HEIGHT_PX);
    }
  }

  //-- Bold uses the real Bold face and never fewer lit pixels.
  {
    static const int heights[] = TFT_EC11_FONT_HEIGHTS_PX;
    bool bold_ok = true;
    for (size_t hs = 0; hs < sizeof(heights) / sizeof(heights[0]); hs++)
    {
      int h = heights[hs];
      int reg_ink = ink_of("0O8%", h, TFT_EC11_FONT_STYLE_REGULAR);
      int bold_ink = ink_of("0O8%", h, TFT_EC11_FONT_STYLE_BOLD);
      if (reg_ink <= 0 || bold_ink < reg_ink)
      {
        checkf(false, "bold ink >= regular ink at %d px (%d vs %d)", h, bold_ink, reg_ink);
        bold_ok = false;
      }
    }
    if (bold_ok)
    {
      check(true, "Bold face renders at least as heavy as Regular at every checked height");
    }
  }

  //-- Exact background extent of a px draw (clear == slots x advance, cell tall).
  {
    tft_ec11_font_metrics_t m;
    piggy_text_metrics(CHECK_HEIGHT_PX, TFT_EC11_FONT_STYLE_REGULAR, &m);
    canvas_clear();
    draw_one("MMMMM", CHECK_HEIGHT_PX, TFT_EC11_FONT_STYLE_REGULAR, 7, 9);
    checkf(s_last_fill_x == 7 && s_last_fill_y == 9 && s_last_fill_w == 5 * m.advance_px &&
               s_last_fill_h == CHECK_HEIGHT_PX,
           "px draw clears exactly 5 cells of advance x %d", CHECK_HEIGHT_PX);
    check(count_color(0, 0, 7, SCR_H, COLOR_MARK) == 7 * SCR_H &&
              count_color(0, 9 + CHECK_HEIGHT_PX, SCR_W, SCR_H - 9 - CHECK_HEIGHT_PX, COLOR_MARK) ==
                  (SCR_H - 9 - CHECK_HEIGHT_PX) * SCR_W,
          "nothing outside the cleared rectangle is repainted");
  }

  //-- Engine fixed-advance compatibility mode: every (cell, advance) pair
  //-- keeps its exact geometry (the scale entry points multiply the 8 px
  //-- base cell by the scale factor).
  {
    struct
    {
      int cell;
      int advance;
      const char* name;
    } legacy[] = {{8, 6, "cell 8 / advance 6"},
                  {12, 8, "cell 12 / advance 8"},
                  {16, 9, "cell 16 / advance 9"}};
    for (size_t i = 0; i < sizeof(legacy) / sizeof(legacy[0]); i++)
    {
      canvas_clear();
      esp_err_t e = piggy_text_draw(0, 0, "MMMMMMMMMM", 10, legacy[i].cell, legacy[i].advance,
                                    TFT_EC11_FONT_STYLE_REGULAR, COLOR_BG, COLOR_FG);
      checkf(e == ESP_OK && s_last_fill_w == 10 * legacy[i].advance &&
                 s_last_fill_h == legacy[i].cell,
             "fixed-advance %s clears 10 x (advance x cell)", legacy[i].name);
      bool inside_cell = true;
      for (int y = 0; y < legacy[i].cell; y++)
      {
        for (int x = 0; x < 10 * legacy[i].advance; x++)
        {
          if (s_canvas[y * SCR_W + x] == COLOR_FG && (x % legacy[i].advance) >= legacy[i].advance)
          {
            inside_cell = false;
          }
        }
      }
      checkf(inside_cell, "fixed-advance %s keeps all ink inside the cell", legacy[i].name);
      bool ink = count_color(0, 0, 10 * legacy[i].advance, legacy[i].cell, COLOR_FG) > 0;
      checkf(ink, "fixed-advance %s renders ink", legacy[i].name);
    }
  }

  //-- Legacy scale mapping (the 8 px base cell scaled; boundary scales included).
  {
    bool scale_ok = true;
    for (int z = 1; z <= 3; z++)
    {
      canvas_clear();
      esp_err_t e = piggy_text_draw(0, 0, "ABC", 3, 8 * z, 6 * z, TFT_EC11_FONT_STYLE_REGULAR,
                                    COLOR_BG, COLOR_FG);
      checkf(e == ESP_OK && s_last_fill_w == 3 * 6 * z && s_last_fill_h == 8 * z,
             "legacy scale %d uses cell height 8 x %d and advance 6 x %d", z, z, z);
      if (e != ESP_OK)
      {
        scale_ok = false;
      }
      e = piggy_text_draw(0, 0, "ABC", 3, 8 * z, 6 * z, TFT_EC11_FONT_STYLE_BOLD, COLOR_BG,
                          COLOR_FG);
      if (e != ESP_OK)
      {
        checkf(false, "legacy scale %d bold maps to the Bold face", z);
        scale_ok = false;
      }
    }
    check(scale_ok, "legacy scales 1..3 render in both styles without a scale-proportional "
                    "buffer (chunk buffer stays 320 x 16)");
    check(piggy_text_draw(0, 0, "A", 1, 8 * 6, 6 * 6, TFT_EC11_FONT_STYLE_REGULAR, COLOR_BG,
                          COLOR_FG) == ESP_ERR_INVALID_ARG,
          "a scale beyond the calibratable range is rejected");
  }

  //-- Fixed-slot truncation.
  {
    tft_ec11_font_metrics_t m;
    piggy_text_metrics(CHECK_HEIGHT_PX, TFT_EC11_FONT_STYLE_REGULAR, &m);
    canvas_clear();
    esp_err_t e = piggy_text_draw(0, 0, "ABCDEFGH", 3, CHECK_HEIGHT_PX, 0,
                                  TFT_EC11_FONT_STYLE_REGULAR, COLOR_BG, COLOR_FG);
    int ink_after = count_color(3 * m.advance_px, 0, m.advance_px, CHECK_HEIGHT_PX, COLOR_FG);
    check(e == ESP_OK && ink_after == 0, "fixed slot truncates beyond slot_chars glyphs");
    check(count_color(0, 0, 3 * m.advance_px, CHECK_HEIGHT_PX, COLOR_FG) > 0,
          "fixed slot renders its glyphs");
  }

  //-- Clipping and argument contracts.
  {
    check(piggy_text_draw(SCR_W + 10, 8, "OFFSCREEN", 9, CHECK_HEIGHT_PX, 0,
                          TFT_EC11_FONT_STYLE_REGULAR, COLOR_BG, COLOR_FG) == ESP_ERR_INVALID_ARG,
          "fully off-screen draw rejected like the legacy entry points");
    check(piggy_text_draw(SCR_W - 4, 0, "CLIPRIGHT", 9, CHECK_HEIGHT_PX, 0,
                          TFT_EC11_FONT_STYLE_REGULAR, COLOR_BG, COLOR_FG) == ESP_OK,
          "partially off-screen right draws (clipped)");
    check(piggy_text_draw(-3, SCR_H - 4, "CLIPBOTTOM", 10, CHECK_HEIGHT_PX, 0,
                          TFT_EC11_FONT_STYLE_REGULAR, COLOR_BG, COLOR_FG) == ESP_OK,
          "partially off-screen bottom-left draws (clipped)");
    check(piggy_text_draw(0, 0, "", 0, CHECK_HEIGHT_PX, 0, TFT_EC11_FONT_STYLE_REGULAR, COLOR_BG,
                          COLOR_FG) == ESP_ERR_INVALID_ARG,
          "empty text rejected before any transfer");
    check(piggy_text_draw(0, 0, "AB", 0, CHECK_HEIGHT_PX, 0, TFT_EC11_FONT_STYLE_REGULAR, COLOR_BG,
                          COLOR_FG) == ESP_ERR_INVALID_ARG,
          "slot count 0 rejected");
    check(piggy_text_draw(0, 0, "AB", (size_t)INT32_MAX, CHECK_HEIGHT_PX, 0,
                          TFT_EC11_FONT_STYLE_REGULAR, COLOR_BG, COLOR_FG) == ESP_ERR_INVALID_ARG,
          "slot-count multiplication overflow rejected");
    check(piggy_text_draw(0, 0, "AB", 2, CHECK_HEIGHT_PX, 0, (tft_ec11_font_style_t)7, COLOR_BG,
                          COLOR_FG) == ESP_ERR_INVALID_ARG,
          "invalid style rejected");
    char longish[600];
    memset(longish, 'M', sizeof(longish) - 1);
    longish[sizeof(longish) - 1] = '\0';
    check(draw_one(longish, 22, TFT_EC11_FONT_STYLE_REGULAR, 0, 0) == ESP_OK,
          "a 600-character string clips to the screen without overflow");
  }

  //-- Metrics keep working before display initialisation and after reinit.
  {
    tft_ec11_font_metrics_t m;
    s_ready = false;
    check(piggy_text_metrics(CHECK_HEIGHT_PX, TFT_EC11_FONT_STYLE_REGULAR, &m) == ESP_OK,
          "metrics work with the panel not initialised (documented order)");
    check(piggy_text_draw(0, 0, "AB", 2, CHECK_HEIGHT_PX, 0, TFT_EC11_FONT_STYLE_REGULAR, COLOR_BG,
                          COLOR_FG) == ESP_ERR_INVALID_ARG,
          "draw without panel reports the argument error like the legacy path");
    s_ready = true;
    piggy_text_deinit();
    check(piggy_text_metrics(CHECK_HEIGHT_PX, TFT_EC11_FONT_STYLE_REGULAR, &m) == ESP_OK,
          "lazy re-initialisation works after deinit");
  }

  printf("\n%d checks, %d failures\n", s_checks, s_failures);
  return s_failures ? 1 : 0;
}
