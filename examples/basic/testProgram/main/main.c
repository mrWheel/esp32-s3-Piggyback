#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "esp32_s3_piggyback.h"
#include "sd_card_test.h"

static const uint16_t colors[] = {TFT_EC11_RED,   TFT_EC11_GREEN,   TFT_EC11_BLUE,
                                  TFT_EC11_CYAN,  TFT_EC11_MAGENTA, TFT_EC11_YELLOW,
                                  TFT_EC11_WHITE, TFT_EC11_BLACK};

static const char* names[] = {"RED",     "GREEN",  "BLUE",  "CYAN",
                              "MAGENTA", "YELLOW", "WHITE", "BLACK"};

static void menu(uint8_t rotation)
{
  tft_ec11_text_style_t style = tft_ec11_get_text_style();
  printf("\n=== TFT LCD DISPLAY EC11 TESTPROGRAM ===\n"
         "Letters A t/m Z of keuze 10, case insensitive, altijd afsluiten met [Enter]\n"
         "A-D  hoekblok linksboven/rechtsboven/linksonder/rechtsonder\n"
         "E    verticale kleurstroken V1-V8 (links naar rechts)\n"
         "F    horizontale kleurstroken H1-H8 (boven naar onder)\n"
         "G    kleur/inversie-referentie\n"
         "H    rotatie volgende stand (actueel %u)\n"
         "I    achtergrondkleur instellen + clear (actueel %04X)\n"
         "J    tekstinstellingen en tekst schrijven\n"
         "K    fontgrootte 2 en tekst\n"
         "L    tekstslot overwrite/no-wrap test\n"
         "M    SDcard submenu (init/format/write/append/read)\n"
         "N    expliciete volledige refresh (framebuffer)\n"
         "O    partial-update test (omgeving moet gelijk blijven)\n"
         "P    inversion UIT\n"
         "Q    inversion AAN\n"
         "R    backlight UIT (5 seconden) en AAN\n"
         "S    scherm expliciet leegmaken\n"
         "T    afmetingen en huidige tekststijl tonen\n"
         "U    encoder-events volgen (10 seconden)\n"
         "V    encoderknop-events volgen (10 seconden)\n"
         "W    extra-knop-events volgen (10 seconden)\n"
         "X    alle input-events volgen (30 seconden)\n"
         "Y    clipping/no-wrap rechterrand\n"
         "Z    gecombineerde self-test\n"
         "10   pixelhoogte-tekstapij 11..20 px (standaard 11)\n",
         rotation, style.background);
}

static bool read_line(char* line, size_t line_size)
{
  static bool skip_lf = false;
  size_t length = 0;

  while (true)
  {
    char character;
    ssize_t result = read(STDIN_FILENO, &character, 1);

    if (result == 1)
    {
      if (skip_lf)
      {
        skip_lf = false;
        if (character == '\n')
        {
          continue;
        }
      }

      if (character == '\r' || character == '\n')
      {
        skip_lf = character == '\r';
        write(STDOUT_FILENO, "\n", 1);
        fsync(STDOUT_FILENO);
        line[length] = '\0';
        return true;
      }

      write(STDOUT_FILENO, &character, 1);
      fsync(STDOUT_FILENO);

      if (length + 1 < line_size)
      {
        line[length++] = character;
      }
      continue;
    }

    if (result == 0 || (result < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)))
    {
      vTaskDelay(pdMS_TO_TICKS(10));
      continue;
    }

    return false;
  }
}

static void corner(int n)
{
  int z = 40;
  static const int positions[][2] = {{0, 0}, {0, 1}, {1, 0}, {1, 1}};
  static const int color_indices[] = {0, 1, 2, 3};
  int x = positions[n][0] ? tft_ec11_width() - z : 0;
  int y = positions[n][1] ? tft_ec11_height() - z : 0;

  tft_ec11_fill_rect(x, y, z, z, colors[color_indices[n]]);
  printf("Hoek %c getekend op x=%d y=%d, verwacht %s\n", 'A' + n, x, y, names[color_indices[n]]);
}

static void stripes(bool vertical)
{
  tft_ec11_set_background(TFT_EC11_BLACK);
  tft_ec11_clear();

  for (int i = 0; i < 8; i++)
  {
    int x = vertical ? i * tft_ec11_width() / 8 : 0;
    int y = vertical ? 0 : i * tft_ec11_height() / 8;
    int w = vertical ? (i + 1) * tft_ec11_width() / 8 - x : tft_ec11_width();
    int h = vertical ? tft_ec11_height() : (i + 1) * tft_ec11_height() / 8 - y;

    tft_ec11_fill_rect(x, y, w, h, colors[i]);
    printf("%c%d = %s\n", vertical ? 'V' : 'H', i + 1, names[i]);
  }
}

static void color_reference(void)
{
  stripes(true);
  tft_ec11_set_text_style(TFT_EC11_WHITE, 1);
  tft_ec11_set_background(TFT_EC11_BLACK);
  puts("Verwacht links->rechts: RED GREEN BLUE CYAN MAGENTA YELLOW WHITE BLACK");
}

static void events(int seconds, int filter)
{
  printf("Luistert %d seconden; draai/druk nu...\n", seconds);

  TickType_t until = xTaskGetTickCount() + pdMS_TO_TICKS(seconds * 1000);
  tft_ec11_event_t e;

  while ((int32_t)(until - xTaskGetTickCount()) > 0)
  {
    if (tft_ec11_get_event(&e, pdMS_TO_TICKS(100)) && (filter < 0 || e.type == filter))
    {
      until = xTaskGetTickCount() + pdMS_TO_TICKS(seconds * 1000);

      if (e.type == TFT_EC11_EVENT_ROTATE)
      {
        printf("ROTATE signed steps=%ld\n", (long)e.steps);
      }
      else if (e.press == TFT_EC11_PRESS_DOWN)
      {
        printf("%s pressed\n",
               e.type == TFT_EC11_EVENT_ENCODER_BUTTON ? "ENCODER_BUTTON" : "AUX_BUTTON");
      }
      else
      {
        printf("%s press=%s duration=%lums\n",
               e.type == TFT_EC11_EVENT_ENCODER_BUTTON ? "ENCODER_BUTTON" : "AUX_BUTTON",
               e.press == TFT_EC11_PRESS_SHORT    ? "SHORT"
               : e.press == TFT_EC11_PRESS_MEDIUM ? "MEDIUM"
                                                  : "LONG",
               (unsigned long)e.duration_ms);
      }
    }
  }
}

static void full_refresh(void)
{
  size_t n = (size_t)tft_ec11_width() * tft_ec11_height();
  uint16_t* fb = malloc(n * sizeof(uint16_t));

  if (!fb)
  {
    puts("Geen geheugen");
    return;
  }

  for (int y = 0; y < tft_ec11_height(); y++)
  {
    for (int x = 0; x < tft_ec11_width(); x++)
    {
      fb[(size_t)y * tft_ec11_width() + x] = colors[((x / 20) + (y / 20)) & 7];
    }
  }

  ESP_ERROR_CHECK(tft_ec11_refresh(fb));
  vTaskDelay(pdMS_TO_TICKS(50));
  free(fb);
  puts("Expliciete full-screen framebuffer refresh gereed");
}

static void partial(void)
{
  for (int y = 0; y < tft_ec11_height(); y += 20)
  {
    for (int x = 0; x < tft_ec11_width(); x += 20)
    {
      tft_ec11_fill_rect(x, y, 20, 20, ((x + y) / 20) & 1 ? TFT_EC11_BLUE : TFT_EC11_GREEN);
    }
  }

  for (int i = 0; i < 6; i++)
  {
    tft_ec11_fill_rect(100, 90, 80, 40, (i & 1) ? TFT_EC11_RED : TFT_EC11_YELLOW);
    vTaskDelay(pdMS_TO_TICKS(300));
  }

  puts("Alleen rechthoek x100 y90 80x40 mocht veranderen");
}

static void text_overwrite(void)
{
  tft_ec11_set_background(TFT_EC11_BLUE);
  tft_ec11_set_text_style(TFT_EC11_WHITE, 2);
  tft_ec11_draw_text(10, 80, 12, "123456789");
  vTaskDelay(pdMS_TO_TICKS(1200));
  tft_ec11_draw_text(10, 80, 12, "99");
  puts("Verwacht alleen 99; oude tekens gewist; geen wrapping");
}

//-- The first four lines together cover the complete printable ASCII range
//-- (32..126) and the fifth line is a legibility sample for baseline,
//-- descenders, punctuation, spacing and easy-to-confuse glyphs (0/O, 1/l/I,
//-- 5/S, 8/B); the pixel-height demo draws them with tft_ec11_draw_text_px
//-- so glyph coverage can be checked on the display itself. Lines wider than
//-- the screen are split into chunks and the chunks are paginated, so even
//-- the widest faces can be inspected without clipping.
static const char* font_sample_lines[] = {" !\"#$%&'()*+,-./012345678", ":;<=>?@ABCDEFGHIJKLMNO",
                                          "PQRSTUVWXYZ[\\]^_`abcdefgh", "ijklmnopqrstuvwxyz{|}~",
                                          "0123456789 0O 1Il 5S 8B gjpqy ,.:;!? _@"};

static const uint8_t font_face_cell_heights[] = {8, 12, 16};

#define FONT_SAMPLE_MAX_SEGMENTS 32

//-- Standard overview screen: one line per native face, each drawn in its
//-- own face, listing the cell matrix codes from top to bottom.
static void draw_font_matrix_overview(void)
{
  static const char* matrix_names[] = {"6x8", "8x12", "9x16"};
  tft_ec11_text_style_t style = tft_ec11_get_text_style();
  int y = 0;

  tft_ec11_clear();
  for (size_t i = 0; i < sizeof(matrix_names) / sizeof(matrix_names[0]); i++)
  {
    tft_ec11_draw_text_font(0, y, matrix_names[i], (tft_ec11_font_t)i, style.background,
                            style.foreground);
    y += font_face_cell_heights[i];
  }
}

//-- Pixel-height text API demo (11..20 px). The demo always draws with a
//-- high-contrast white-on-black pair so the small counters in 8, e and a
//-- can be judged fairly, regular versus bold.
#define PX_SAMPLE_LINE "0123456789 0O 1Il 5S 8B gjpqy ,.:;!? _@"

//-- The size label on top of the pixel-size browser is always drawn with
//-- the 15 px face, whatever size the sample below it uses.
#define PX_BROWSER_TITLE_HEIGHT_PX 15

//-- Every pixel-height face fills its whole cell (descenders reach the
//-- last row), so the browser adds its own spacing between the title and
//-- the character rows and between rows.
#define PX_BROWSER_LINE_SPACING_PX 2

static void draw_px_sample(int height_px, bool bold)
{
  tft_ec11_font_metrics_t metrics;
  if (tft_ec11_get_font_metrics_px(height_px, &metrics) != ESP_OK)
  {
    puts("Onondersteunde pixelhoogte");
    return;
  }
  const uint16_t background = TFT_EC11_BLACK;
  const uint16_t foreground = TFT_EC11_WHITE;
  const int cell_height = metrics.cell_height_px;
  const int advance = metrics.advance_px;
  const int screen_width = tft_ec11_width();
  const int screen_height = tft_ec11_height();
  const char* segment_text[FONT_SAMPLE_MAX_SEGMENTS];
  int segment_length[FONT_SAMPLE_MAX_SEGMENTS];
  int segment_count = 0;
  int chars_per_chunk = screen_width / advance;
  int rows_per_page = screen_height / cell_height;

  if (chars_per_chunk < 1)
  {
    chars_per_chunk = 1;
  }
  if (rows_per_page < 1)
  {
    rows_per_page = 1;
  }

  //-- Split every sample line into chunks that fit the screen width, so
  //-- every printable glyph is fully visible on narrow displays and in
  //-- both rotations (same pagination idea as the native font sample).
  for (size_t line = 0; line < sizeof(font_sample_lines) / sizeof(font_sample_lines[0]); line++)
  {
    const char* text = font_sample_lines[line];
    int length = (int)strlen(text);
    int offset = 0;
    while (offset < length)
    {
      int chunk = length - offset;
      if (chunk > chars_per_chunk)
      {
        chunk = chars_per_chunk;
      }
      if (segment_count < FONT_SAMPLE_MAX_SEGMENTS)
      {
        segment_text[segment_count] = text + offset;
        segment_length[segment_count] = chunk;
        segment_count++;
      }
      offset += chunk;
    }
  }

  const int page_count = (segment_count + rows_per_page - 1) / rows_per_page;
  const int page_top = screen_height - rows_per_page * cell_height;
  for (int page = 0; page < page_count; page++)
  {
    tft_ec11_fill_rect(0, page_top, screen_width, rows_per_page * cell_height, background);
    for (int row = 0; row < rows_per_page; row++)
    {
      int segment = page * rows_per_page + row;
      char chunk[64];
      if (segment >= segment_count)
      {
        break;
      }
      memcpy(chunk, segment_text[segment], (size_t)segment_length[segment]);
      chunk[segment_length[segment]] = '\0';
      tft_ec11_draw_text_px_bold(0, page_top + row * cell_height, chunk, height_px, background,
                                 foreground, bold);
    }
    if (page + 1 < page_count)
    {
      char next_line[8];
      printf("Pagina %d/%d (%d px %s) - [Enter] voor volgende pagina\n", page + 1, page_count,
             height_px, bold ? "VET" : "normaal");
      fflush(stdout);
      if (!read_line(next_line, sizeof(next_line)))
      {
        break;
      }
    }
  }
  printf("Volledige ASCII-proef %d px %s klaar (advance %u px, cel %u px)\n", height_px,
         bold ? "VET" : "normaal", (unsigned)metrics.advance_px, (unsigned)metrics.cell_height_px);
}

//-- Cell-height ruler: a solid reference rectangle per cell row with the
//-- comparison line drawn on top of it, so the exact cell height, the
//-- baseline stability and the descender room can be checked visually.
static void px_reference_demo(int height_px)
{
  tft_ec11_font_metrics_t metrics;
  if (tft_ec11_get_font_metrics_px(height_px, &metrics) != ESP_OK)
  {
    puts("Onondersteunde pixelhoogte");
    return;
  }
  const uint16_t background = TFT_EC11_BLACK;
  const uint16_t foreground = TFT_EC11_WHITE;
  const int cell_height = metrics.cell_height_px;
  const int screen_width = tft_ec11_width();
  const int screen_height = tft_ec11_height();
  int rows = screen_height / (cell_height * 2);

  if (rows < 1)
  {
    rows = 1;
  }
  tft_ec11_clear();
  for (int row = 0; row < rows; row++)
  {
    int y = row * cell_height * 2;
    //-- Solid reference block exactly one cell tall, full width.
    tft_ec11_fill_rect(0, y, screen_width, cell_height, TFT_EC11_BLUE);
    tft_ec11_draw_text_px(0, y, PX_SAMPLE_LINE, height_px, background, foreground);
    tft_ec11_fill_rect(0, y + cell_height, screen_width, cell_height, TFT_EC11_BLUE);
    tft_ec11_draw_text_px_bold(0, y + cell_height, PX_SAMPLE_LINE, height_px, background,
                               foreground, true);
  }
  printf("Referentie %d px: blauwe blokken zijn exact %u px hoog; witte regels normaal en vet\n",
         height_px, (unsigned)metrics.cell_height_px);
}

//-- Replacement test: the draw only clears its own cells, so a shorter
//-- label needs the previous bounding rectangle (decoded character count x
//-- advance from the metrics API) cleared with tft_ec11_fill_rect() first.
static void px_replace_demo(int height_px)
{
  tft_ec11_font_metrics_t metrics;
  if (tft_ec11_get_font_metrics_px(height_px, &metrics) != ESP_OK)
  {
    puts("Onondersteunde pixelhoogte");
    return;
  }
  const uint16_t background = TFT_EC11_BLACK;
  const uint16_t foreground = TFT_EC11_WHITE;
  const int x = 8;
  const int y = tft_ec11_height() / 2 - metrics.cell_height_px;
  const char* long_label = "Vermogen 123456789 W";
  const char* short_label = "Klaar 5 W";

  tft_ec11_clear();
  tft_ec11_draw_text_px(x, y, long_label, height_px, background, foreground);
  printf("Lange label getekend op x=%d y=%d (%d px); [Enter] na controle\n", x, y, height_px);
  fflush(stdout);
  char wait_line[8];
  if (!read_line(wait_line, sizeof(wait_line)))
  {
    return;
  }
  tft_ec11_fill_rect(x, y, (int)strlen(long_label) * metrics.advance_px, metrics.cell_height_px,
                     background);
  tft_ec11_draw_text_px(x, y, short_label, height_px, background, foreground);
  printf("Kort label gezet; verwachting: geen lossepixels rechts van 'Klaar 5 W'\n");
}

//-- Clipping test: partially offscreen draws must clip (ESP_OK), a draw
//-- entirely outside the display must report the usual
//-- ESP_ERR_INVALID_ARG, and nothing may wrap or corrupt the screen.
static void px_clipping_demo(int height_px)
{
  tft_ec11_font_metrics_t metrics;
  if (tft_ec11_get_font_metrics_px(height_px, &metrics) != ESP_OK)
  {
    puts("Onondersteunde pixelhoogte");
    return;
  }
  const uint16_t background = TFT_EC11_BLACK;
  const uint16_t foreground = TFT_EC11_WHITE;
  const int screen_width = tft_ec11_width();
  const int screen_height = tft_ec11_height();
  const int advance = metrics.advance_px;

  tft_ec11_clear();
  esp_err_t right = tft_ec11_draw_text_px(screen_width - 3 * advance, 8, "CLIP RECHTS 0123456789",
                                          height_px, background, foreground);
  esp_err_t bottom =
      tft_ec11_draw_text_px(0, screen_height - metrics.cell_height_px / 2, "CLIP ONDER 0123456789",
                            height_px, background, foreground);
  esp_err_t offscreen = tft_ec11_draw_text_px(screen_width + 10, 8, "HELEMAAL BUITEN", height_px,
                                              background, foreground);
  esp_err_t negative =
      tft_ec11_draw_text_px(-2 * advance, screen_height - advance, "LINKSBUITEN DEELS", height_px,
                            background, foreground);
  printf("Clip rechts=%s, clip onder=%s, helemaal buiten=%s, links deels=%s\n",
         esp_err_to_name(right), esp_err_to_name(bottom), esp_err_to_name(offscreen),
         esp_err_to_name(negative));
  puts("Verwacht: deels = OK en afgeknipt, helemaal buiten = INVALID_ARG");
}

//-- One browser page: every printable ASCII character (32..126) at the
//-- selected pixel height, flowed over as many lines as fit below the
//-- title, plus the height as a title, on a clean high-contrast
//-- background.
static void draw_px_browser_page(int height_px, int source_index)
{
  tft_ec11_font_metrics_t metrics;
  if (tft_ec11_get_font_metrics_px(height_px, &metrics) != ESP_OK)
  {
    return;
  }
  const uint16_t background = TFT_EC11_BLACK;
  const uint16_t foreground = TFT_EC11_WHITE;
  const int screen_width = tft_ec11_width();
  const int screen_height = tft_ec11_height();
  int chars_per_row = (screen_width - 8) / (int)metrics.advance_px;
  int rows_available =
      (screen_height - 4 - PX_BROWSER_TITLE_HEIGHT_PX - PX_BROWSER_LINE_SPACING_PX) /
      ((int)metrics.cell_height_px + PX_BROWSER_LINE_SPACING_PX);
  int source_count = tft_ec11_font_px_source_count(height_px);
  char title[32];
  char row[96];

  //-- Development candidate review (fontsChoice.md D7): the title shows the
  //-- active source as S:<n>/<m>; source 1 is the shipping face, higher
  //-- numbers are the registered review candidates of this height.
  if (source_index >= source_count)
  {
    source_index = 0;
  }
  tft_ec11_font_px_select_source(source_index);
  tft_ec11_clear();
  if (source_count > 1)
  {
    snprintf(title, sizeof(title), "%d PX S:%d/%d", height_px, source_index + 1, source_count);
  }
  else
  {
    snprintf(title, sizeof(title), "%d PX", height_px);
  }
  tft_ec11_draw_text_px(4, 4, title, PX_BROWSER_TITLE_HEIGHT_PX, background, foreground);
  if (chars_per_row < 1)
  {
    chars_per_row = 1;
  }
  for (int line = 0; line < rows_available; line++)
  {
    int first_code = 32 + line * chars_per_row;
    int count;
    if (first_code > 126)
    {
      break;
    }
    count = chars_per_row;
    if (first_code + count > 127)
    {
      count = 127 - first_code;
    }
    for (int i = 0; i < count; i++)
    {
      row[i] = (char)(first_code + i);
    }
    row[count] = '\0';
    tft_ec11_draw_text_px(4,
                          4 + PX_BROWSER_TITLE_HEIGHT_PX + PX_BROWSER_LINE_SPACING_PX +
                              line * ((int)metrics.cell_height_px + PX_BROWSER_LINE_SPACING_PX),
                          row, height_px, background, foreground);
  }
}

//-- Pixel-size browser (text-settings option 9): clears the screen and
//-- starts at the smallest pixel height. Every rotary encoder turn moves to
//-- the next size (turning the other way goes to the previous one); after
//-- the largest height it wraps back to the smallest and vice versa. The
//-- encoder button steps through the registered sources of the current
//-- height (development candidate review, fontsChoice.md D7): source 1 is
//-- the shipping face, higher numbers are the review candidates; after the
//-- last source the button ends the browser and returns to the text menu.
static void px_size_browser(void)
{
  int height_px = TFT_EC11_FONT_MIN_HEIGHT_PX;
  int source_index = 0;
  int source_count = tft_ec11_font_px_source_count(height_px);

  puts("Encoder doorloopt de pixelgroottes 11..20 px (na de grootste terug naar de "
       "kleinste); encoderknop = één stap naar de volgende bron, na de laatste bron "
       "terug naar het tekstmenu.");
  //-- One physical button press queues two events (press + release), and
  //-- presses made while a serial menu owned the console are still queued.
  //-- Drop everything that is pending so the browser only reacts to fresh
  //-- input, and act on the press edge only: one click = one source step.
  {
    tft_ec11_event_t stale;
    while (tft_ec11_get_event(&stale, 0))
    {
    }
  }
  draw_px_browser_page(height_px, source_index);
  printf("Pixelhoogte: %d px (bron %d/%d)\n", height_px, source_index + 1, source_count);

  while (true)
  {
    tft_ec11_event_t event;
    if (!tft_ec11_get_event(&event, pdMS_TO_TICKS(100)))
    {
      continue;
    }
    if (event.type == TFT_EC11_EVENT_ENCODER_BUTTON && event.press == TFT_EC11_PRESS_DOWN)
    {
      source_index++;
      if (source_index < source_count)
      {
        draw_px_browser_page(height_px, source_index);
        printf("Pixelhoogte: %d px (bron %d/%d)\n", height_px, source_index + 1, source_count);
        continue;
      }
      //-- Leave the browser with the shipping face selected again so the
      //-- other demos keep using the production layout. The screen keeps
      //-- the last page as a reference, so add an on-screen hint that the
      //-- keyboard (pc console) owns the selection again.
      tft_ec11_font_px_select_source(0);
      tft_ec11_draw_text_px(4, 4, "TERUG NAAR TEKSTMENU - KEUZE OP DE PC",
                            PX_BROWSER_TITLE_HEIGHT_PX, TFT_EC11_BLACK, TFT_EC11_WHITE);
      printf("Pixelgrootte %d px; terug naar het tekstmenu\n", height_px);
      return;
    }
    if (event.type != TFT_EC11_EVENT_ROTATE || event.steps == 0)
    {
      continue;
    }
    height_px += (event.steps > 0) ? 1 : -1;
    if (height_px > TFT_EC11_FONT_MAX_HEIGHT_PX)
    {
      height_px = TFT_EC11_FONT_MIN_HEIGHT_PX;
    }
    else if (height_px < TFT_EC11_FONT_MIN_HEIGHT_PX)
    {
      height_px = TFT_EC11_FONT_MAX_HEIGHT_PX;
    }
    //-- A new height always starts at the shipping source again.
    source_index = 0;
    source_count = tft_ec11_font_px_source_count(height_px);
    draw_px_browser_page(height_px, source_index);
    printf("Pixelhoogte: %d px (bron %d/%d)\n", height_px, source_index + 1, source_count);
  }
}

//-- Height selector for the pixel-height API: defaults to 11 px (the
//-- recommended starting size) and cycles 11 -> 20 -> 11 in order.
static void px_height_menu(void)
{
  static int px_height = 11;
  char line[64];

  while (true)
  {
    tft_ec11_font_metrics_t metrics;
    bool metrics_ok = (tft_ec11_get_font_metrics_px(px_height, &metrics) == ESP_OK);
    printf("\n=== PIXELHOOGTE TEKENAPI %d..%d px (huidig %d px) ===\n"
           "1  pixelhoogte volgende (11..20, standaard 11)\n"
           "2  volledige ASCII-proef normaal\n"
           "3  volledige ASCII-proef VET\n"
           "4  vergelijkingsregels + referentieblokken (celhoogte-control)\n"
           "5  lang label door kort label vervangen (metrics + fill_rect)\n"
           "6  afgeknipte tekst bij de schermranden\n"
           "8  terug naar hoofdmenu\n",
           TFT_EC11_FONT_MIN_HEIGHT_PX, TFT_EC11_FONT_MAX_HEIGHT_PX, px_height);
    if (metrics_ok)
    {
      printf("Metrics %d px: advance %u px, celhoogte %u px\n", px_height,
             (unsigned)metrics.advance_px, (unsigned)metrics.cell_height_px);
    }
    write(STDOUT_FILENO, "Pixel keuze => ", 15);
    fsync(STDOUT_FILENO);

    if (!read_line(line, sizeof(line)))
    {
      return;
    }

    char choice = 0;
    for (char* p = line; *p; p++)
    {
      if (isdigit((unsigned char)*p))
      {
        choice = *p;
        break;
      }
    }

    switch (choice)
    {
    case '1':
      px_height =
          (px_height >= TFT_EC11_FONT_MAX_HEIGHT_PX) ? TFT_EC11_FONT_MIN_HEIGHT_PX : px_height + 1;
      printf("Pixelhoogte: %d px\n", px_height);
      break;
    case '2':
      draw_px_sample(px_height, false);
      break;
    case '3':
      draw_px_sample(px_height, true);
      break;
    case '4':
      px_reference_demo(px_height);
      break;
    case '5':
      px_replace_demo(px_height);
      break;
    case '6':
      px_clipping_demo(px_height);
      break;
    case '8':
      return;
    default:
      puts("Gebruik 1, 2, 3, 4, 5, 6 of 8");
      break;
    }
  }
}

//-- start_with_px_browser makes sub-option 9 (the pixel-size browser)
//-- active immediately on entry, before the text menu is shown; it is
//-- used for the startup default.
static void text_settings_menu(bool start_with_px_browser)
{
  static const uint16_t text_colors[] = {TFT_EC11_WHITE, TFT_EC11_YELLOW, TFT_EC11_CYAN,
                                         TFT_EC11_RED, TFT_EC11_GREEN};
  static const char* text_color_names[] = {"WHITE", "YELLOW", "CYAN", "RED", "GREEN"};
  static const uint16_t background_colors[] = {TFT_EC11_BLACK, TFT_EC11_BLUE, TFT_EC11_WHITE,
                                               TFT_EC11_YELLOW};
  static const char* background_names[] = {"BLACK", "BLUE", "WHITE", "YELLOW"};
  static size_t text_color_index = 0;
  static size_t background_index = 0;
  static uint8_t font_scale = 1;
  static tft_ec11_font_t font_face = TFT_EC11_FONT_6x8;
  static int text_x = 0;
  static int text_y = 0;
  char line[64];

  while (true)
  {
    if (start_with_px_browser)
    {
      start_with_px_browser = false;
      px_size_browser();
    }
    tft_ec11_text_style_t style = tft_ec11_get_text_style();
    for (size_t i = 0; i < sizeof(background_colors) / sizeof(background_colors[0]); i++)
    {
      if (background_colors[i] == style.background)
      {
        background_index = i;
        break;
      }
    }
    for (size_t i = 0; i < sizeof(text_colors) / sizeof(text_colors[0]); i++)
    {
      if (text_colors[i] == style.foreground)
      {
        text_color_index = i;
        break;
      }
    }
    printf("\n0  standaardoverzicht matrixgroottes (alle faces)\n"
           "1  background: %s\n"
           "2  font size: %u\n"
           "3  font color: %s\n"
           "4  x-position: %d\n"
           "5  y-position: %d\n"
           "6  enter text\n"
           "7  show selected settings\n"
           "8  return to main menu\n"
           "9  pixelgrootte-browser 11..20 px (draai = hoogte, knop = bron wisselen)\n",
           background_names[background_index], style.font_scale, text_color_names[text_color_index],
           text_x, text_y);
    write(STDOUT_FILENO, "Text choice => ", 15);
    fsync(STDOUT_FILENO);

    if (!read_line(line, sizeof(line)))
    {
      return;
    }

    char choice = 0;
    for (char* p = line; *p; p++)
    {
      if (isdigit((unsigned char)*p))
      {
        choice = *p;
        break;
      }
    }

    switch (choice)
    {
    case '1':
      background_index =
          (background_index + 1) % (sizeof(background_colors) / sizeof(background_colors[0]));
      tft_ec11_set_background(background_colors[background_index]);
      printf("Selected background: %s\n", background_names[background_index]);
      break;
    case '2':
      font_scale = font_scale == 3 ? 1 : font_scale + 1;
      tft_ec11_set_text_style(style.foreground, font_scale);
      printf("Selected font size: %u\n", font_scale);
      break;
    case '3':
      text_color_index = (text_color_index + 1) % (sizeof(text_colors) / sizeof(text_colors[0]));
      tft_ec11_set_text_style(text_colors[text_color_index], font_scale);
      printf("Selected foreground: %s\n", text_color_names[text_color_index]);
      break;
    case '4':
    case '5':
    {
      char position_choice = choice == '4' ? 'X' : 'Y';
      int* coordinate = choice == '4' ? &text_x : &text_y;
      int maximum = choice == '4' ? tft_ec11_width() - 1 : tft_ec11_height() - 1;
      char prompt[16];
      snprintf(prompt, sizeof(prompt), "%c-pos: ", position_choice);
      write(STDOUT_FILENO, prompt, strlen(prompt));
      fsync(STDOUT_FILENO);
      if (read_line(line, sizeof(line)))
      {
        int value = atoi(line);
        if (value >= 0 && value <= maximum)
        {
          *coordinate = value;
        }
        else
        {
          puts("Position outside the display");
        }
      }
      break;
    }
    case '6':
    {
      const char* prompt = "Enter text: ";
      write(STDOUT_FILENO, prompt, strlen(prompt));
      fsync(STDOUT_FILENO);
      if (read_line(line, sizeof(line)))
      {
        if (font_face == TFT_EC11_FONT_6x8)
        {
          tft_ec11_draw_text_simple(text_x, text_y, line);
        }
        else
        {
          tft_ec11_draw_text_font(text_x, text_y, line, font_face, style.background,
                                  style.foreground);
        }
      }
      break;
    }
    case '7':
      printf("Selected: background=%s size=%u foreground=%s x=%d y=%d\n",
             background_names[background_index], style.font_scale,
             text_color_names[text_color_index], text_x, text_y);
      break;
    case '0':
      draw_font_matrix_overview();
      puts("Standaardoverzicht: matrixcodes van boven naar beneden, elke regel in zijn eigen face");
      break;
    case '8':
      return;
    case '9':
      px_size_browser();
      break;
    default:
      puts("Use 0, 1, 2, 3, 4, 5, 6, 7, 8, or 9");
      break;
    }
  }
}

static void sd_card_menu(void)
{
  char line[128];

  while (true)
  {
    printf("\n=== SDcard === (%s)\n"
           "1  Initialize SDcard\n"
           "2  Format SDcard\n"
           "3  Write Testfile\n"
           "4  Append Testfile\n"
           "5  Read TestFile\n"
           "9  Return to main menu\n",
           sd_card_test_is_present() ? "SDcard detected" : "No SDcard detected");
    write(STDOUT_FILENO, "SDcard choice => ", 17);
    fsync(STDOUT_FILENO);

    if (!read_line(line, sizeof(line)))
    {
      return;
    }

    char choice = 0;
    for (char* p = line; *p; p++)
    {
      if (isdigit((unsigned char)*p))
      {
        choice = *p;
        break;
      }
    }

    switch (choice)
    {
    case '1':
      if (sd_card_test_init() == ESP_OK)
      {
        puts("SDcard initialized");
      }
      break;
    case '2':
      if (sd_card_test_format() == ESP_OK)
      {
        puts("SDcard formatted");
      }
      break;
    case '3':
    {
      const char* prompt = "Enter text: ";
      write(STDOUT_FILENO, prompt, strlen(prompt));
      fsync(STDOUT_FILENO);
      if (read_line(line, sizeof(line)) && sd_card_test_write(line) == ESP_OK)
      {
        puts("Testfile written");
      }
      break;
    }
    case '4':
    {
      const char* prompt = "Enter text: ";
      write(STDOUT_FILENO, prompt, strlen(prompt));
      fsync(STDOUT_FILENO);
      if (read_line(line, sizeof(line)) && sd_card_test_append(line) == ESP_OK)
      {
        puts("Testfile appended");
      }
      break;
    }
    case '5':
      sd_card_test_read();
      break;
    case '9':
      return;
    default:
      puts("Use 1, 2, 3, 4, 5, or 9");
      break;
    }
  }
}

void app_main(void)
{
  setvbuf(stdout, NULL, _IONBF, 0);
  ESP_ERROR_CHECK(tft_ec11_init());
  ESP_ERROR_CHECK(tft_ec11_inputs_start(32));

  char line[64];
  uint8_t rotation = CONFIG_TFT_EC11_DEFAULT_ROTATION;
  menu(rotation);

  //-- Startup/restart default: option J (text settings) with sub-option 9
  //-- (the pixel-size browser) active. The encoder button ends the browser
  //-- and lands in the text-settings menu, where 8 returns to the main
  //-- menu.
  text_settings_menu(true);

  while (true)
  {
    write(STDOUT_FILENO, "Choice => ", 10);
    fsync(STDOUT_FILENO);

    if (!read_line(line, sizeof(line)))
    {
      break;
    }

    //-- The pixel-height text API has the one numeric main-menu choice
    //-- (every A-Z letter is taken by the legacy display tests).
    if (strstr(line, "10") != NULL)
    {
      px_height_menu();
      continue;
    }

    char c = 0;

    for (char* p = line; *p; p++)
    {
      if (isalpha((unsigned char)*p))
      {
        c = toupper((unsigned char)*p);
        break;
      }
    }

    if (!c)
    {
      menu(rotation);
      continue;
    }

    if (c >= 'A' && c <= 'D')
    {
      corner(c - 'A');
    }
    else
    {
      switch (c)
      {
      case 'E':
        stripes(true);
        break;
      case 'F':
        stripes(false);
        break;
      case 'G':
        color_reference();
        break;
      case 'H':
        rotation = (rotation + 1) & 3;
        tft_ec11_set_rotation(rotation);
        tft_ec11_clear();
        printf("Rotatie %u, afmetingen %ux%u\n", rotation, tft_ec11_width(), tft_ec11_height());
        menu(rotation);
        break;
      case 'I':
      {
        static const uint16_t background_colors[] = {TFT_EC11_BLACK, TFT_EC11_BLUE, TFT_EC11_WHITE,
                                                     TFT_EC11_YELLOW};
        size_t current = 0;
        tft_ec11_text_style_t style = tft_ec11_get_text_style();
        for (size_t i = 0; i < sizeof(background_colors) / sizeof(background_colors[0]); i++)
        {
          if (background_colors[i] == style.background)
          {
            current = i;
            break;
          }
        }
        tft_ec11_set_background(background_colors[(current + 1) % (sizeof(background_colors) /
                                                                   sizeof(background_colors[0]))]);
        tft_ec11_clear();
        printf("Achtergrond %04X\n", tft_ec11_get_text_style().background);
        break;
      }
      case 'J':
        text_settings_menu(false);
        break;
      case 'K':
        tft_ec11_set_text_style(TFT_EC11_CYAN, 2);
        tft_ec11_draw_text(5, 30, 20, "FONT CYAN SIZE 2");
        break;
      case 'L':
        text_overwrite();
        break;
      case 'M':
        sd_card_menu();
        break;
      case 'N':
        full_refresh();
        break;
      case 'O':
        partial();
        break;
      case 'P':
        tft_ec11_set_inversion(false);
        puts("INV OFF");
        break;
      case 'Q':
        tft_ec11_set_inversion(true);
        puts("INV ON");
        break;
      case 'R':
        tft_ec11_set_backlight(false);
        vTaskDelay(pdMS_TO_TICKS(5000));
        tft_ec11_set_backlight(true);
        puts("Backlight weer aan");
        break;
      case 'S':
        tft_ec11_clear();
        break;
      case 'T':
      {
        tft_ec11_text_style_t s = tft_ec11_get_text_style();
        printf("%ux%u bg=%04X fg=%04X scale=%u\n", tft_ec11_width(), tft_ec11_height(),
               s.background, s.foreground, s.font_scale);
        break;
      }
      case 'U':
        events(10, TFT_EC11_EVENT_ROTATE);
        break;
      case 'V':
        events(10, TFT_EC11_EVENT_ENCODER_BUTTON);
        break;
      case 'W':
        events(10, TFT_EC11_EVENT_AUX_BUTTON);
        break;
      case 'X':
        events(30, -1);
        break;
      case 'Y':
        tft_ec11_draw_text(tft_ec11_width() - 24, 10, 20, "NO WRAP PAST EDGE");
        puts("Tekst moet aan rechterrand clippen en niet wrappen");
        break;
      case 'Z':
        for (int i = 0; i < 4; i++)
        {
          corner(i);
        }
        color_reference();
        text_overwrite();
        partial();
        puts("Gecombineerde self-test gereed");
        break;
      default:
        puts("Ongeldige keuze; A t/m Z + Enter");
        break;
      }
    }
  }
}
