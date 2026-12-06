#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "esp32_s3_piggyback.h"
#include "sd_card_test.h"

static const uint16_t colors[] = {TFT_EC11_RED,   TFT_EC11_GREEN,   TFT_EC11_BLUE,
                                  TFT_EC11_CYAN,  TFT_EC11_MAGENTA, TFT_EC11_YELLOW,
                                  TFT_EC11_WHITE, TFT_EC11_BLACK};

static const char* names[] = {"RED",     "GREEN",  "BLUE",  "CYAN",
                              "MAGENTA", "YELLOW", "WHITE", "BLACK"};

//-- Current display rotation, shared by the main menu and the position
//-- submenu that steps through it.
static uint8_t s_rotation = CONFIG_TFT_EC11_DEFAULT_ROTATION;

static void menu(void)
{
  printf("\n=== TFT LCD DISPLAY EC11 TEST PROGRAM ===\n"
         "Enter a number and finish with [Enter]; 9 always returns to this main menu\n"
         "1  position tests (corner blocks and rotation)\n"
         "2  colour tests (stripes, reference, background, inversion, refresh)\n"
         "3  text tests (startup default: all characters at every pixel size,\n"
         "   the rotary encoder steps the sizes while the menu stays active)\n"
         "4  SD card tests\n"
         "5  other tests (events check, backlight, clear, dimensions, self-test)\n"
         "Current rotation %u, display %ux%u\n",
         s_rotation, tft_ec11_width(), tft_ec11_height());
}

//-- Console characters are collected by a dedicated reader task into this
//-- queue. Polling stdin with O_NONBLOCK is not an option: the USB-Serial-
//-- JTAG console (and the plain uart vfs) in their default no-driver mode
//-- only hand out characters from the ROM receive buffer on a plain read()
//-- call, so an O_NONBLOCK read always reports "no data". The reader task
//-- does the plain read() instead, and the menu loops consume from the
//-- queue: read_line() waits on it, poll_menu_line() checks it without
//-- waiting so the encoder keeps working while the menu stays active.
#define CONSOLE_QUEUE_LENGTH 64

static QueueHandle_t s_console_queue = NULL;

//-- Shared line state for the non-blocking reader (file scope so
//-- drain_events() can reset it together with the pending characters).
static char s_line_buffer[64];
static size_t s_line_length = 0;
static bool s_skip_lf = false;

static void console_rx_task(void* arg)
{
  (void)arg;

  while (true)
  {
    char character;

    if (read(STDIN_FILENO, &character, 1) == 1)
    {
      xQueueSend(s_console_queue, &character, 0);
      continue;
    }

    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

static bool read_line(char* line, size_t line_size)
{
  static bool skip_lf = false;
  size_t length = 0;

  while (true)
  {
    char character;

    if (xQueueReceive(s_console_queue, &character, portMAX_DELAY) != pdTRUE)
    {
      continue;
    }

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
  }
}

//-- Read one console line and return its first digit (the menu choice).
//-- Returns 0 when the line had no digit.
static int read_menu_choice(const char* prompt)
{
  char line[64];

  write(STDOUT_FILENO, prompt, strlen(prompt));
  fsync(STDOUT_FILENO);

  if (!read_line(line, sizeof(line)))
  {
    return EOF;
  }

  for (char* p = line; *p; p++)
  {
    if (isdigit((unsigned char)*p))
    {
      return *p;
    }
  }
  return 0;
}

//-- Drop every event and console character queued while a serial menu owned
//-- the console, so the next encoder-driven interaction only reacts to
//-- fresh input.
static void drain_events(void)
{
  tft_ec11_event_t stale_event;
  char stale_character;

  while (tft_ec11_get_event(&stale_event, 0))
  {
  }

  if (s_console_queue != NULL)
  {
    while (xQueueReceive(s_console_queue, &stale_character, 0) == pdTRUE)
    {
    }
  }
  s_line_length = 0;
  s_skip_lf = false;
}

//-- Non-blocking console line reader for the menus that must watch the
//-- event queue at the same time (the text tests menu and the events
//-- check). Returns true only when a complete line is available; typed
//-- characters are echoed and kept in s_line_buffer between calls.
static bool poll_menu_line(char* line, size_t line_size)
{
  char character;

  while (xQueueReceive(s_console_queue, &character, 0) == pdTRUE)
  {
    if (s_skip_lf)
    {
      s_skip_lf = false;
      if (character == '\n')
      {
        continue;
      }
    }

    if (character == '\r' || character == '\n')
    {
      s_skip_lf = character == '\r';
      write(STDOUT_FILENO, "\n", 1);
      fsync(STDOUT_FILENO);
      s_line_buffer[s_line_length] = '\0';
      snprintf(line, line_size, "%s", s_line_buffer);
      s_line_length = 0;
      return true;
    }

    write(STDOUT_FILENO, &character, 1);
    fsync(STDOUT_FILENO);
    if (s_line_length + 1 < sizeof(s_line_buffer))
    {
      s_line_buffer[s_line_length++] = character;
    }
  }
  return false;
}

static void corner(int n)
{
  int z = 40;
  static const int positions[][2] = {{0, 0}, {0, 1}, {1, 0}, {1, 1}};
  static const int color_indices[] = {0, 1, 2, 3};
  int x = positions[n][0] ? tft_ec11_width() - z : 0;
  int y = positions[n][1] ? tft_ec11_height() - z : 0;

  tft_ec11_fill_rect(x, y, z, z, colors[color_indices[n]]);
  printf("Corner %c drawn at x=%d y=%d, expect %s\n", 'A' + n, x, y, names[color_indices[n]]);
}

//-- Position submenu: the corner blocks (report which block is visible,
//-- clipped, displaced or missing) and the rotation step that moves them
//-- with the display orientation.
static void position_menu(void)
{
  while (true)
  {
    printf("\n=== POSITION TESTS === (rotation %u, display %ux%u)\n"
           "1  corner A top-left\n"
           "2  corner B top-right\n"
           "3  corner C bottom-left\n"
           "4  corner D bottom-right\n"
           "5  all four corners\n"
           "6  rotation: next (report the wrong edge/corner)\n"
           "9  return to main menu\n",
           s_rotation, tft_ec11_width(), tft_ec11_height());

    int choice = read_menu_choice("Position choice => ");
    if (choice == EOF)
    {
      return;
    }

    switch (choice)
    {
    case '1':
    case '2':
    case '3':
    case '4':
      corner(choice - '1');
      break;
    case '5':
      for (int i = 0; i < 4; i++)
      {
        corner(i);
      }
      break;
    case '6':
      s_rotation = (s_rotation + 1) & 3;
      tft_ec11_set_rotation(s_rotation);
      tft_ec11_clear();
      printf("Rotation %u, size %ux%u\n", s_rotation, tft_ec11_width(), tft_ec11_height());
      break;
    case '9':
      return;
    default:
      puts("Use 1, 2, 3, 4, 5, 6 or 9");
      break;
    }
  }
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
  puts("Expect left->right: RED GREEN BLUE CYAN MAGENTA YELLOW WHITE BLACK");
}

static void full_refresh(void)
{
  size_t n = (size_t)tft_ec11_width() * tft_ec11_height();
  uint16_t* fb = malloc(n * sizeof(uint16_t));

  if (!fb)
  {
    puts("No memory");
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
  puts("Explicit full-screen framebuffer refresh done");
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

  puts("Only the rectangle x100 y90 80x40 may have changed");
}

//-- Colour submenu: the vertical and horizontal stripe tests, the colour
//-- reference with its expected order, the background colour step plus
//-- clear, the inversion settings, the full-framebuffer refresh and the
//-- partial-update test.
static void color_menu(void)
{
  static const uint16_t background_colors[] = {TFT_EC11_BLACK, TFT_EC11_BLUE, TFT_EC11_WHITE,
                                               TFT_EC11_YELLOW};

  while (true)
  {
    printf("\n=== COLOUR TESTS ===\n"
           "1  vertical colour stripes V1-V8 (left to right)\n"
           "2  horizontal colour stripes H1-H8 (top to bottom)\n"
           "3  colour reference (stripes + expected order)\n"
           "4  background colour next + clear (current %04X)\n"
           "5  inversion off\n"
           "6  inversion on\n"
           "7  full-screen framebuffer refresh (colour checkerboard)\n"
           "8  partial update (surroundings must stay unchanged)\n"
           "9  return to main menu\n",
           tft_ec11_get_text_style().background);

    int choice = read_menu_choice("Colour choice => ");
    if (choice == EOF)
    {
      return;
    }

    switch (choice)
    {
    case '1':
      stripes(true);
      break;
    case '2':
      stripes(false);
      break;
    case '3':
      color_reference();
      break;
    case '4':
    {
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
      printf("Background %04X\n", tft_ec11_get_text_style().background);
      break;
    }
    case '5':
      tft_ec11_set_inversion(false);
      puts("INVERSION OFF");
      break;
    case '6':
      tft_ec11_set_inversion(true);
      puts("INVERSION ON");
      break;
    case '7':
      full_refresh();
      break;
    case '8':
      partial();
      break;
    case '9':
      return;
    default:
      puts("Use 1, 2, 3, 4, 5, 6, 7, 8 or 9");
      break;
    }
  }
}

//-- Events check (other tests option 1): live monitor for the encoder
//-- (turns and button) and the auxiliary button. Prints "Pressed" on the
//-- press edge, "Released" with the Short/Medium/Long classification and
//-- the measured duration on the release edge, and "Turn left/right n
//-- steps" for the encoder. Press [Enter] on the console to stop.
static void events_check(void)
{
  tft_ec11_event_t event;
  char line[8];

  drain_events();
  puts("Listening; turn the encoder and press both buttons; press [Enter] to stop.");

  while (!poll_menu_line(line, sizeof(line)))
  {
    while (tft_ec11_get_event(&event, 0))
    {
      if (event.type == TFT_EC11_EVENT_ROTATE)
      {
        if (event.steps != 0)
        {
          printf("Encoder turn %s %ld steps\n", event.steps > 0 ? "right" : "left",
                 (long)abs(event.steps));
        }
      }
      else if (event.press == TFT_EC11_PRESS_DOWN)
      {
        printf("%s Pressed\n", event.type == TFT_EC11_EVENT_ENCODER_BUTTON ? "ENCODER" : "AUX");
      }
      else
      {
        printf("%s Released %s (%lu ms)\n",
               event.type == TFT_EC11_EVENT_ENCODER_BUTTON ? "ENCODER" : "AUX",
               event.press == TFT_EC11_PRESS_SHORT    ? "Short"
               : event.press == TFT_EC11_PRESS_MEDIUM ? "Medium"
                                                      : "Long",
               (unsigned long)event.duration_ms);
      }
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }

  puts("Events check stopped");
}

static void text_overwrite(void)
{
  tft_ec11_set_background(TFT_EC11_BLUE);
  tft_ec11_set_text_style(TFT_EC11_WHITE, 2);
  tft_ec11_draw_text(10, 80, 12, "123456789");
  vTaskDelay(pdMS_TO_TICKS(1200));
  tft_ec11_draw_text(10, 80, 12, "99");
  puts("Expect only 99; old characters cleared; no wrapping");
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

#define FONT_SAMPLE_MAX_SEGMENTS 32

//-- The legacy scale steps of the compatibility API (cell 8 x scale px tall,
//-- advance 6 x scale px) with one legibility sample per step sized to fit
//-- the 240 px width.
static const uint8_t overview_scales[] = {1, 2, 3};
static const char* overview_samples[] = {"0123456789 0O 1Il 5S", "0123456789 0O 1Il", "0123456789"};

//-- Standard overview screen: one line per scale step, each line drawn at
//-- its own scale in the fixed-advance compatibility mode.
static void draw_scale_overview(void)
{
  tft_ec11_text_style_t style = tft_ec11_get_text_style();
  int y = 0;

  tft_ec11_clear();
  for (size_t i = 0; i < sizeof(overview_scales) / sizeof(overview_scales[0]); i++)
  {
    tft_ec11_draw_text_styled(0, y, overview_samples[i], style.background, overview_scales[i],
                              style.foreground);
    y += 8 * overview_scales[i];
  }
}

//-- Pixel-height text API demo (exposed sizes 16..30 px). The demo always
//-- draws with a high-contrast white-on-black pair so the small counters in
//-- 8, e and a can be judged fairly, regular versus bold.
#define PX_SAMPLE_LINE "0123456789 0O 1Il 5S 8B gjpqy ,.:;!? _@"

//-- The size label on top of the pixel-size browser is always drawn with
//-- the 16 px face (the smallest exposed height), whatever size the sample
//-- below it uses.
#define PX_BROWSER_TITLE_HEIGHT_PX 16

//-- Every pixel-height face fills its whole cell (descenders reach the
//-- last row), so the browser adds its own spacing between the title and
//-- the character rows and between rows.
#define PX_BROWSER_LINE_SPACING_PX 2

//-- The pixel heights the component exposes; the browser and the height menu
//-- step through this list (TFT_EC11_FONT_HEIGHTS_PX from the public header).
static const int px_supported_heights[] = TFT_EC11_FONT_HEIGHTS_PX;

//-- One step through the exposed heights (wrapping at both ends), used by the
//-- encoder browser and the height menu alike. An unknown current height
//-- restarts the walk at the first exposed size.
static int px_step_height(int height_px, int direction)
{
  const int count = (int)(sizeof(px_supported_heights) / sizeof(px_supported_heights[0]));
  int index = -1;
  for (int i = 0; i < count; i++)
  {
    if (px_supported_heights[i] == height_px)
    {
      index = i;
      break;
    }
  }
  if (index < 0)
  {
    return px_supported_heights[0];
  }
  index = (index + direction) % count;
  if (index < 0)
  {
    index += count;
  }
  return px_supported_heights[index];
}

static void draw_px_sample(int height_px, bool bold)
{
  tft_ec11_font_metrics_t metrics;
  if (tft_ec11_get_font_metrics_px(height_px, &metrics) != ESP_OK)
  {
    puts("Unsupported pixel height");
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
      printf("Page %d/%d (%d px %s) - [Enter] for the next page\n", page + 1, page_count, height_px,
             bold ? "BOLD" : "regular");
      fflush(stdout);
      if (!read_line(next_line, sizeof(next_line)))
      {
        break;
      }
    }
  }
  printf("Full ASCII sample %d px %s done (advance %u px, cell %u px)\n", height_px,
         bold ? "BOLD" : "regular", (unsigned)metrics.advance_px, (unsigned)metrics.cell_height_px);
}

//-- Cell-height ruler: a solid reference rectangle per cell row with the
//-- comparison line drawn on top of it, so the exact cell height, the
//-- baseline stability and the descender room can be checked visually.
static void px_reference_demo(int height_px)
{
  tft_ec11_font_metrics_t metrics;
  if (tft_ec11_get_font_metrics_px(height_px, &metrics) != ESP_OK)
  {
    puts("Unsupported pixel height");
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
  printf("Reference %d px: blue blocks are exactly %u px tall; white lines regular and bold\n",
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
    puts("Unsupported pixel height");
    return;
  }
  const uint16_t background = TFT_EC11_BLACK;
  const uint16_t foreground = TFT_EC11_WHITE;
  const int x = 8;
  const int y = tft_ec11_height() / 2 - metrics.cell_height_px;
  const char* long_label = "Power 123456789 W";
  const char* short_label = "Ready 5 W";

  tft_ec11_clear();
  tft_ec11_draw_text_px(x, y, long_label, height_px, background, foreground);
  printf("Long label drawn at x=%d y=%d (%d px); press [Enter] after checking\n", x, y, height_px);
  fflush(stdout);
  char wait_line[8];
  if (!read_line(wait_line, sizeof(wait_line)))
  {
    return;
  }
  tft_ec11_fill_rect(x, y, (int)strlen(long_label) * metrics.advance_px, metrics.cell_height_px,
                     background);
  tft_ec11_draw_text_px(x, y, short_label, height_px, background, foreground);
  printf("Short label set; expect no leftover pixels right of 'Ready 5 W'\n");
}

//-- Clipping test: partially offscreen draws must clip (ESP_OK), a draw
//-- entirely outside the display must report the usual
//-- ESP_ERR_INVALID_ARG, and nothing may wrap or corrupt the screen.
static void px_clipping_demo(int height_px)
{
  tft_ec11_font_metrics_t metrics;
  if (tft_ec11_get_font_metrics_px(height_px, &metrics) != ESP_OK)
  {
    puts("Unsupported pixel height");
    return;
  }
  const uint16_t background = TFT_EC11_BLACK;
  const uint16_t foreground = TFT_EC11_WHITE;
  const int screen_width = tft_ec11_width();
  const int screen_height = tft_ec11_height();
  const int advance = metrics.advance_px;

  tft_ec11_clear();
  esp_err_t right = tft_ec11_draw_text_px(screen_width - 3 * advance, 8, "CLIP RIGHT 0123456789",
                                          height_px, background, foreground);
  esp_err_t bottom =
      tft_ec11_draw_text_px(0, screen_height - metrics.cell_height_px / 2, "CLIP BOTTOM 0123456789",
                            height_px, background, foreground);
  esp_err_t offscreen = tft_ec11_draw_text_px(screen_width + 10, 8, "FULLY OFFSCREEN", height_px,
                                              background, foreground);
  esp_err_t negative = tft_ec11_draw_text_px(-2 * advance, screen_height - advance, "LEFT PARTIAL",
                                             height_px, background, foreground);
  printf("Clip right=%s, clip bottom=%s, fully offscreen=%s, left partial=%s\n",
         esp_err_to_name(right), esp_err_to_name(bottom), esp_err_to_name(offscreen),
         esp_err_to_name(negative));
  puts("Expect: partial = OK and clipped, fully offscreen = INVALID_ARG");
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

//-- One step of the all-characters pixel-size browser: the size label is
//-- drawn top-left with the 16 px cell and every printable character below
//-- it at the new height. The exposed heights wrap (after the largest comes
//-- the smallest and vice versa) and a new height starts at the shipping
//-- source again. Used by both the rotary encoder and the menu, so the
//-- font sizes can be reviewed from the console and from the knob alike.
static void px_browser_step(int* height_px, int* source_index, int direction)
{
  *height_px = px_step_height(*height_px, direction);
  *source_index = 0;
  draw_px_browser_page(*height_px, *source_index);
  printf("Pixel height: %d px (source 1/%d)\n", *height_px,
         tft_ec11_font_px_source_count(*height_px));
}

//-- Height selector for the pixel-height API: defaults to 18 px (the
//-- recommended starting size) and cycles through the exposed heights
//-- 16 -> 17 -> ... -> 30 -> 16.
static void px_height_menu(void)
{
  static int px_height = TFT_EC11_FONT_DEFAULT_HEIGHT_PX;
  const int height_count = (int)(sizeof(px_supported_heights) / sizeof(px_supported_heights[0]));

  while (true)
  {
    tft_ec11_font_metrics_t metrics;
    bool metrics_ok = (tft_ec11_get_font_metrics_px(px_height, &metrics) == ESP_OK);
    printf("\n=== PIXEL HEIGHT TEXT API %d..%d px (current %d px) ===\n"
           "1  next pixel height (%d..%d, default %d)\n"
           "2  full ASCII sample regular\n"
           "3  full ASCII sample BOLD\n"
           "4  comparison lines + reference blocks (cell height check)\n"
           "5  replace a long label with a short one (metrics + fill_rect)\n"
           "6  text clipped at the screen edges\n"
           "9  return to the text menu\n",
           px_supported_heights[0], px_supported_heights[height_count - 1], px_height,
           px_supported_heights[0], px_supported_heights[height_count - 1],
           TFT_EC11_FONT_DEFAULT_HEIGHT_PX);
    if (metrics_ok)
    {
      printf("Metrics %d px: advance %u px, cell height %u px\n", px_height,
             (unsigned)metrics.advance_px, (unsigned)metrics.cell_height_px);
    }

    int choice = read_menu_choice("Pixel choice => ");
    if (choice == EOF)
    {
      return;
    }

    switch (choice)
    {
    case '1':
      px_height = px_step_height(px_height, 1);
      printf("Pixel height: %d px\n", px_height);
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
    case '9':
      return;
    default:
      puts("Use 1, 2, 3, 4, 5, 6 or 9");
      break;
    }
  }
}

//-- Legacy text settings (colours, scale and position) plus the
//-- custom-text draw. The selection is static, so it stays active across
//-- the text menu visits (also while the browser owns the encoder).
static void text_settings_menu(void)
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
  static int text_x = 0;
  static int text_y = 0;
  char line[64];

  while (true)
  {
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
    printf("\n0  standard overview (scale 1-3 samples)\n"
           "1  background: %s\n"
           "2  font size: %u\n"
           "3  font color: %s\n"
           "4  x-position: %d\n"
           "5  y-position: %d\n"
           "6  enter text\n"
           "7  show selected settings\n"
           "9  return to the text menu\n",
           background_names[background_index], style.font_scale, text_color_names[text_color_index],
           text_x, text_y);

    int choice = read_menu_choice("Text choice => ");
    if (choice == EOF)
    {
      return;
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
      snprintf(prompt, sizeof(prompt), "%c pos: ", position_choice);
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
        tft_ec11_draw_text_simple(text_x, text_y, line);
      }
      break;
    }
    case '7':
      printf("Selected: background=%s size=%u foreground=%s x=%d y=%d\n",
             background_names[background_index], style.font_scale,
             text_color_names[text_color_index], text_x, text_y);
      break;
    case '0':
      draw_scale_overview();
      puts("Standard overview: one sample per scale step (1-3), each line in its own scaled cell");
      break;
    case '9':
      return;
    default:
      puts("Use 0, 1, 2, 3, 4, 5, 6, 7 or 9");
      break;
    }
  }
}

//-- Text submenu (startup default): a live mode in which the serial menu
//-- stays constantly active while the rotary encoder loops through the
//-- all-characters pages of every exposed pixel height (16..30 px). A turn
//-- steps to the next/previous height (wrapping at the ends); the same
//-- stepping is available from the menu, so the font sizes can be reviewed
//-- from the console and from the knob alike. Neither physical button can
//-- ever leave this default menu: the encoder button only steps through the
//-- registered sources when one height has several (development candidate
//-- review, fontsChoice.md D7) and does nothing otherwise, and the aux
//-- button is ignored here. Typing 9 is the only way back to the main menu.
static void text_tests_menu(bool draw_on_entry)
{
  static int px_height = TFT_EC11_FONT_DEFAULT_HEIGHT_PX;
  static int source_index = 0;
  bool show_menu = true;

  drain_events();
  if (draw_on_entry)
  {
    draw_px_browser_page(px_height, source_index);
    printf("Pixel height: %d px (source 1/%d)\n", px_height,
           tft_ec11_font_px_source_count(px_height));
  }

  while (true)
  {
    int choice = 0;

    if (show_menu)
    {
      printf("\n=== TEXT TESTS === (current pixel height %d px)\n"
             "1  pixel height next + show all characters (16..30 px)\n"
             "2  pixel height previous + show all characters\n"
             "3  show all characters at the current pixel height\n"
             "4  pixel-height API tests (samples, blocks, replace, clipping)\n"
             "5  legacy text settings and custom text (scale 1-3)\n"
             "6  text overwrite / no-wrap test\n"
             "7  right-edge clipping test\n"
             "8  font size 2 sample\n"
             "9  return to main menu\n"
             "The rotary encoder steps the same sizes while this menu stays active; the\n"
             "buttons never leave this menu.\n",
             px_height);
      show_menu = false;
    }

    //-- Console and event queue are watched together: the menu keeps
    //-- working while the encoder browses the font sizes.
    while (true)
    {
      tft_ec11_event_t event;
      char line[64];

      while (tft_ec11_get_event(&event, 0))
      {
        if (event.type == TFT_EC11_EVENT_ROTATE && event.steps != 0)
        {
          px_browser_step(&px_height, &source_index, (event.steps > 0) ? 1 : -1);
        }
        else if (event.type == TFT_EC11_EVENT_ENCODER_BUTTON && event.press == TFT_EC11_PRESS_DOWN)
        {
          int source_count = tft_ec11_font_px_source_count(px_height);
          if (source_count > 1)
          {
            source_index = (source_index + 1) % source_count;
            draw_px_browser_page(px_height, source_index);
            printf("Pixel height: %d px (source %d/%d)\n", px_height, source_index + 1,
                   source_count);
          }
        }
      }

      if (poll_menu_line(line, sizeof(line)))
      {
        for (char* p = line; *p; p++)
        {
          if (isdigit((unsigned char)*p))
          {
            choice = (unsigned char)*p;
            break;
          }
        }
        break;
      }

      vTaskDelay(pdMS_TO_TICKS(10));
    }

    switch (choice)
    {
    case '1':
      px_browser_step(&px_height, &source_index, 1);
      break;
    case '2':
      px_browser_step(&px_height, &source_index, -1);
      break;
    case '3':
      draw_px_browser_page(px_height, source_index);
      printf("Pixel height: %d px (source %d/%d)\n", px_height, source_index + 1,
             tft_ec11_font_px_source_count(px_height));
      break;
    case '4':
      px_height_menu();
      drain_events();
      break;
    case '5':
      text_settings_menu();
      drain_events();
      break;
    case '6':
      text_overwrite();
      break;
    case '7':
      tft_ec11_draw_text(tft_ec11_width() - 24, 10, 20, "NO WRAP PAST EDGE");
      puts("Text must clip at the right edge and must not wrap");
      break;
    case '8':
      tft_ec11_set_text_style(TFT_EC11_CYAN, 2);
      tft_ec11_draw_text(5, 30, 20, "FONT CYAN SIZE 2");
      break;
    case '9':
      return;
    default:
      puts("Use 1, 2, 3, 4, 5, 6, 7, 8 or 9");
      break;
    }
    show_menu = true;
  }
}

static void sd_card_menu(void)
{
  char line[128];

  while (true)
  {
    printf("\n=== SD card === (%s)\n"
           "1  Initialize SD card\n"
           "2  Format SD card\n"
           "3  Write test file\n"
           "4  Append test file\n"
           "5  Read test file\n"
           "9  Return to main menu\n",
           sd_card_test_is_present() ? "SD card detected" : "No SD card detected");

    int choice = read_menu_choice("SD card choice => ");
    if (choice == EOF)
    {
      return;
    }

    switch (choice)
    {
    case '1':
      if (sd_card_test_init() == ESP_OK)
      {
        puts("SD card initialized");
      }
      break;
    case '2':
      if (sd_card_test_format() == ESP_OK)
      {
        puts("SD card formatted");
      }
      break;
    case '3':
    {
      const char* prompt = "Enter text: ";
      write(STDOUT_FILENO, prompt, strlen(prompt));
      fsync(STDOUT_FILENO);
      if (read_line(line, sizeof(line)) && sd_card_test_write(line) == ESP_OK)
      {
        puts("Test file written");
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
        puts("Test file appended");
      }
      break;
    }
    case '5':
      sd_card_test_read();
      break;
    case '9':
      return;
    default:
      puts("Use 1, 2, 3, 4, 5 or 9");
      break;
    }
  }
}

//-- Other tests submenu: everything that does not belong to the position,
//-- colour, text or SD card groups.
static void other_menu(void)
{
  while (true)
  {
    printf("\n=== OTHER TESTS ===\n"
           "1  events check (encoder and aux button live; [Enter] stops)\n"
           "2  backlight off for 5 seconds and on again\n"
           "3  clear the screen\n"
           "4  dimensions and current text style\n"
           "5  combined self-test (corners, colours, overwrite, partial)\n"
           "9  return to main menu\n");

    int choice = read_menu_choice("Other choice => ");
    if (choice == EOF)
    {
      return;
    }

    switch (choice)
    {
    case '1':
      events_check();
      break;
    case '2':
      tft_ec11_set_backlight(false);
      vTaskDelay(pdMS_TO_TICKS(5000));
      tft_ec11_set_backlight(true);
      puts("Backlight back on");
      break;
    case '3':
      tft_ec11_clear();
      break;
    case '4':
    {
      tft_ec11_text_style_t s = tft_ec11_get_text_style();
      printf("%ux%u bg=%04X fg=%04X scale=%u\n", tft_ec11_width(), tft_ec11_height(), s.background,
             s.foreground, s.font_scale);
      break;
    }
    case '5':
      for (int i = 0; i < 4; i++)
      {
        corner(i);
      }
      color_reference();
      text_overwrite();
      partial();
      puts("Combined self-test done");
      break;
    case '9':
      return;
    default:
      puts("Use 1, 2, 3, 4, 5 or 9");
      break;
    }
  }
}

void app_main(void)
{
  setvbuf(stdout, NULL, _IONBF, 0);
  ESP_ERROR_CHECK(tft_ec11_init());
  ESP_ERROR_CHECK(tft_ec11_inputs_start(32));

  //-- All console input flows through the reader task and its queue, so the
  //-- text tests menu can watch console and event queue together without
  //-- ever blocking on stdin (see console_rx_task).
  s_console_queue = xQueueCreate(CONSOLE_QUEUE_LENGTH, sizeof(char));
  ESP_ERROR_CHECK(s_console_queue != NULL ? ESP_OK : ESP_ERR_NO_MEM);
  xTaskCreate(console_rx_task, "console_rx", 3072, NULL, 5, NULL);

  menu();

  //-- Startup default: the text tests with the all-characters page shown
  //-- (size label in 16 px top-left, every character below it). The rotary
  //-- encoder loops through the font sizes while the menu keeps working;
  //-- neither the aux button nor the encoder button can ever leave this
  //-- default menu - typing 9 is the way back to the main menu.
  text_tests_menu(true);
  menu();

  while (true)
  {
    int choice = read_menu_choice("Choice => ");
    if (choice == EOF)
    {
      break;
    }

    switch (choice)
    {
    case '1':
      position_menu();
      break;
    case '2':
      color_menu();
      break;
    case '3':
      text_tests_menu(false);
      break;
    case '4':
      sd_card_menu();
      break;
    case '5':
      other_menu();
      break;
    default:
      menu();
      continue;
    }

    //-- A submenu was left (every submenu returns on 9): show the main menu
    //-- again so it is visible, not only implied by the prompt.
    menu();
  }
}
