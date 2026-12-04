#include <stdint.h>
#include <stdio.h>

//-- Host-side font coverage check. Compile and run on the host (no ESP-IDF
//-- needed) to print every glyph of every built-in face for ASCII 32..126:
//--   cc -I . -o font_check tools/font_check/font_check.c \
//--      components/esp32_s3_piggyback/esp32_s3_piggyback_font.c
//--   ./font_check
//-- Exits with status 1 if any face is missing glyph pixels for a printable
//-- ASCII character, if space is not blank, if an accented letter does not
//-- fold onto its base glyph, if an unknown byte does not render the box
//-- placeholder, or if a glyph has lit pixels outside its face width, so it
//-- can also be used in CI.

uint8_t tft_ec11_font_row(unsigned char c, uint8_t row);
uint8_t tft_ec11_font_medium_row(unsigned char c, uint8_t row);
uint8_t tft_ec11_font_large_row(unsigned char c, uint8_t row);

typedef struct
{
  const char* name;
  int width;
  int rows;
  uint16_t left_bit;
  uint16_t (*row_fn)(unsigned char, uint8_t);
} font_face_t;

//-- The three original faces return one byte per row; wrap them so every
//-- row function has the same uint16_t signature for the check below.
static uint16_t row_small(unsigned char c, uint8_t row)
{
  return tft_ec11_font_row(c, row);
}

static uint16_t row_medium(unsigned char c, uint8_t row)
{
  return tft_ec11_font_medium_row(c, row);
}

static uint16_t row_large(unsigned char c, uint8_t row)
{
  return tft_ec11_font_large_row(c, row);
}

static const font_face_t faces[] = {{"SMALL   5x7  (cell 6x8)", 5, 7, 1 << 4, row_small},
                                    {"MEDIUM  7x12 (cell 8x12)", 7, 12, 1 << 6, row_medium},
                                    {"LARGE   8x16 (cell 9x16)", 8, 16, 1 << 7, row_large}};

//-- Render one glyph as ASCII art; '#' marks a lit glyph pixel.
static void print_glyph(const font_face_t* face, unsigned char c)
{
  for (int row = 0; row < face->rows; row++)
  {
    uint16_t bits = face->row_fn(c, (uint8_t)row);
    putchar(' ');
    for (int col = 0; col < face->width; col++)
    {
      putchar((bits & (face->left_bit >> col)) ? '#' : '.');
    }
    putchar('\n');
  }
}

static int glyph_has_ink(const font_face_t* face, unsigned char c)
{
  for (int row = 0; row < face->rows; row++)
  {
    if (face->row_fn(c, (uint8_t)row) != 0)
    {
      return 1;
    }
  }
  return 0;
}

//-- Pixel-height faces (10..18 px). The face descriptor is private to
//-- esp32_s3_piggyback_font.c; the checker only sees the opaque pointer
//-- and the accessor functions, exactly like the renderer.
typedef struct tft_ec11_font_px_face_s tft_ec11_font_px_face_t;
const tft_ec11_font_px_face_t* tft_ec11_font_px_lookup(int height_px);
uint8_t tft_ec11_font_px_advance_px(const tft_ec11_font_px_face_t* face);
uint8_t tft_ec11_font_px_ascent_px(const tft_ec11_font_px_face_t* face);
uint8_t tft_ec11_font_px_descent_px(const tft_ec11_font_px_face_t* face);
uint8_t tft_ec11_font_px_glyph_width_px(const tft_ec11_font_px_face_t* face);
uint16_t tft_ec11_font_px_row(const tft_ec11_font_px_face_t* face, unsigned char c, uint8_t row);

typedef struct
{
  int height;
  int width;
  int advance;
  int base;
} px_expect_t;

//-- The documented monospaced widths, advances and baseline rows of the
//-- pixel-height API, kept independent from the generator so a wrong table
//-- cannot validate itself. The baseline row is shared by every glyph of
//-- the face; rows base+1..height-1 are the descent rows.
static const px_expect_t s_px_expect[] = {{10, 7, 8, 8},    {11, 8, 9, 9},    {12, 9, 10, 10},
                                          {13, 9, 10, 10},  {14, 10, 12, 11}, {15, 10, 12, 12},
                                          {16, 10, 12, 13}, {17, 10, 12, 13}, {18, 10, 12, 14}};

//-- Glyphs the documented geometry requires: the descender set carries lit
//-- pixels below the baseline, the x-height group stops at it.
static const unsigned char s_px_descenders[] = {'g', 'j', 'p', 'q', 'y', ',', ';'};
static const unsigned char s_px_xheight[] = {'m', 'n', 'o', 'e', 's', 'x'};

static int px_row_lit(const tft_ec11_font_px_face_t* face, unsigned char c, int row, int col)
{
  return (tft_ec11_font_px_row(face, c, (uint8_t)row) >> (15 - col)) & 1;
}

static void check_px_faces(int* failures)
{
  //-- Bounds: heights outside 10..18 must resolve to no face at all, and
  //-- must not crash: 9 and 19 are the neighbouring heights, 0 and
  //-- negative values and very large values are the wild inputs.
  static const int bad_heights[] = {9, 19, 0, -1, -1000000, 1000000};
  for (size_t b = 0; b < sizeof(bad_heights) / sizeof(bad_heights[0]); b++)
  {
    if (tft_ec11_font_px_lookup(bad_heights[b]) != NULL)
    {
      printf("FAIL px: height %d resolves to a face\n", bad_heights[b]);
      (*failures)++;
    }
  }

  for (size_t f = 0; f < sizeof(s_px_expect) / sizeof(s_px_expect[0]); f++)
  {
    int height = s_px_expect[f].height, width = s_px_expect[f].width;
    int advance = s_px_expect[f].advance;
    char name[32];
    snprintf(name, sizeof(name), "px %d (bitmap %dx%d, advance %d)", height, width, height,
             advance);

    const tft_ec11_font_px_face_t* face = tft_ec11_font_px_lookup(height);
    if (!face)
    {
      printf("FAIL %s: height does not resolve\n", name);
      (*failures)++;
      continue;
    }
    if (tft_ec11_font_px_advance_px(face) != (uint8_t)advance)
    {
      printf("FAIL %s: advance is %u\n", name, (unsigned)tft_ec11_font_px_advance_px(face));
      (*failures)++;
    }
    if (tft_ec11_font_px_glyph_width_px(face) != (uint8_t)width)
    {
      printf("FAIL %s: bitmap width is %u\n", name,
             (unsigned)tft_ec11_font_px_glyph_width_px(face));
      (*failures)++;
    }
    //-- The monospaced advance is a single value per face (uniform for
    //-- narrow letters, wide letters, space and fallback by design) and
    //-- must leave at least one spacing column free of regular ink.
    if (advance <= width)
    {
      printf("FAIL %s: advance does not exceed the bitmap width\n", name);
      (*failures)++;
    }

    //-- Vertical metrics: the face must report ascent + descent rows
    //-- that cover the cell exactly, with the baseline on the
    //-- documented row.
    int ascent = tft_ec11_font_px_ascent_px(face);
    int descent = tft_ec11_font_px_descent_px(face);
    int base = s_px_expect[f].base;
    if (ascent + descent != height)
    {
      printf("FAIL %s: ascent %u + descent %u != cell height %d\n", name, (unsigned)ascent,
             (unsigned)descent, height);
      (*failures)++;
    }
    if (ascent - 1 != base)
    {
      printf("FAIL %s: baseline is at row %d, expected row %d\n", name, ascent - 1, base);
      (*failures)++;
    }

    //-- Shared baseline: digits and uppercase letters touch it.
    for (int c = '0'; c <= '9'; c++)
    {
      if (tft_ec11_font_px_row(face, (unsigned char)c, (uint8_t)base) == 0)
      {
        printf("FAIL %s: digit %c does not touch the baseline row %d\n", name, c, base);
        (*failures)++;
      }
    }
    for (int c = 'A'; c <= 'Z'; c++)
    {
      if (tft_ec11_font_px_row(face, (unsigned char)c, (uint8_t)base) == 0)
      {
        printf("FAIL %s: letter %c does not touch the baseline row %d\n", name, c, base);
        (*failures)++;
      }
    }

    //-- Descenders must carry lit pixels below the baseline (in the
    //-- descent rows); x-height glyphs must stop at the baseline.
    for (size_t d = 0; d < sizeof(s_px_descenders); d++)
    {
      unsigned char c = s_px_descenders[d];
      int below = 0;
      for (int row = base + 1; row < height; row++)
      {
        if (tft_ec11_font_px_row(face, c, (uint8_t)row) != 0)
        {
          below = 1;
        }
      }
      if (!below)
      {
        printf("FAIL %s: '%c' has no lit pixel below the baseline row %d\n", name, c, base);
        (*failures)++;
      }
    }
    for (size_t d = 0; d < sizeof(s_px_xheight); d++)
    {
      unsigned char c = s_px_xheight[d];
      for (int row = base + 1; row < height; row++)
      {
        if (tft_ec11_font_px_row(face, c, (uint8_t)row) != 0)
        {
          printf("FAIL %s: '%c' has ink below the baseline row %d (row %d)\n", name, c, base, row);
          (*failures)++;
          break;
        }
      }
    }

    //-- The dedicated fallback glyph is drawn with the same full-cell
    //-- box on every face and defines the canvas: row 0 and the last
    //-- row carry ink, the first row after the canvas must be blank
    //-- (the row accessor clamps rows beyond the canvas to 0).
    if (!px_row_lit(face, 0xA7, 0, 0))
    {
      printf("FAIL %s: fallback glyph has no top row\n", name);
      (*failures)++;
    }
    if (!px_row_lit(face, 0xA7, height - 1, 0))
    {
      printf("FAIL %s: fallback glyph has no bottom row\n", name);
      (*failures)++;
    }
    for (int row = height; row < height + 3; row++)
    {
      if (tft_ec11_font_px_row(face, 0xA7, (uint8_t)row) != 0)
      {
        printf("FAIL %s: row %d beyond the canvas is not blank\n", name, row);
        (*failures)++;
      }
    }

    for (int c = 33; c <= 126; c++)
    {
      int ink = 0;
      for (int row = 0; row < height; row++)
      {
        uint16_t bits = tft_ec11_font_px_row(face, (unsigned char)c, (uint8_t)row);
        if (bits)
        {
          ink = 1;
        }
        //-- Unused row bits (everything right of the bitmap width)
        //-- must be 0 for every glyph.
        if (bits & ((1u << (16 - width)) - 1u))
        {
          printf("FAIL %s: glyph 0x%02X row %d has bits outside the width (0x%04X)\n", name, c, row,
                 bits);
          (*failures)++;
          break;
        }
      }
      if (!ink)
      {
        printf("FAIL %s: glyph 0x%02X '%c' is empty\n", name, c, c);
        (*failures)++;
      }
    }
    for (int row = 0; row < height + 3; row++)
    {
      if (tft_ec11_font_px_row(face, ' ', (uint8_t)row) != 0)
      {
        printf("FAIL %s: space glyph is not blank\n", name);
        (*failures)++;
        break;
      }
    }

    //-- Accent folding: 0xE9 (e-acute) renders the plain 'E' glyph.
    for (int row = 0; row < height; row++)
    {
      if (tft_ec11_font_px_row(face, 0xE9, (uint8_t)row) !=
          tft_ec11_font_px_row(face, 'E', (uint8_t)row))
      {
        printf("FAIL %s: 0xE9 does not fold onto 'E' at row %d\n", name, row);
        (*failures)++;
        break;
      }
    }

    printf("px %d px face OK (advance %d px, cell %d px, ascent %d px, descent %d px)\n", height,
           advance, height, ascent, descent);
  }

  //-- Monotonic widths and advances through the range (adjacent sizes
  //-- must offer a meaningful, non-shrinking choice).
  for (size_t f = 1; f < sizeof(s_px_expect) / sizeof(s_px_expect[0]); f++)
  {
    if (s_px_expect[f].width < s_px_expect[f - 1].width ||
        s_px_expect[f].advance < s_px_expect[f - 1].advance)
    {
      printf("FAIL px: %d px does not grow from %d px\n", s_px_expect[f].height,
             s_px_expect[f - 1].height);
      (*failures)++;
    }
  }

  //-- The 16, 17 and 18 px faces were generated as nearest-neighbour row
  //-- enlargements of the 14 px face: every row of those faces must equal
  //-- the 14 px row closest to it, so each glyph fills its whole cell and
  //-- the sizes grow strictly larger in 1 px steps (the dedicated
  //-- fallback glyph is a full-height box and is not part of this
  //-- relation).
  const tft_ec11_font_px_face_t* face14 = tft_ec11_font_px_lookup(14);
  if (!face14)
  {
    printf("FAIL px: 14 px face missing for the row-enlargement check\n");
    (*failures)++;
  }
  for (int t = 0; t < 3; t++)
  {
    int height = 16 + t;
    const tft_ec11_font_px_face_t* face = tft_ec11_font_px_lookup(height);
    if (!face || !face14)
    {
      printf("FAIL px: %d px face missing for the row-enlargement check\n", height);
      (*failures)++;
      continue;
    }
    for (int c = 32; c <= 126; c++)
    {
      for (int row = 0; row < height; row++)
      {
        int source_row = (2 * row * 14 + height) / (2 * height);
        if (tft_ec11_font_px_row(face, (unsigned char)c, (uint8_t)row) !=
            tft_ec11_font_px_row(face14, (unsigned char)c, (uint8_t)source_row))
        {
          printf("FAIL px %d: glyph 0x%02X row %d is not the enlarged 14 px "
                 "row %d\n",
                 height, c, row, source_row);
          (*failures)++;
          break;
        }
      }
    }
    printf("px %d face is a nearest-neighbour row enlargement of the 14 px face\n", height);
  }
}

int main(void)
{
  int failures = 0;

  for (size_t f = 0; f < sizeof(faces) / sizeof(faces[0]); f++)
  {
    const font_face_t* face = &faces[f];
    printf("\n=== face %s ===\n", face->name);

    for (int c = 32; c <= 126; c++)
    {
      printf("%c (0x%02X)\n", (c == 32) ? 'S' : c, c);
      print_glyph(face, (unsigned char)c);
    }

    //-- Coverage: every printable ASCII character except space must have
    //-- at least one lit pixel; space must be completely blank.
    for (int c = 33; c <= 126; c++)
    {
      if (!glyph_has_ink(face, (unsigned char)c))
      {
        printf("FAIL %s: glyph 0x%02X '%c' is empty\n", face->name, c, c);
        failures++;
      }
    }
    if (glyph_has_ink(face, ' '))
    {
      printf("FAIL %s: space glyph is not blank\n", face->name);
      failures++;
    }

    //-- No glyph row may light a pixel outside the face width (bits to
    //-- the right of the last column must be 0, the renderer masks them
    //-- but a stray bit would indicate bad table data).
    int high = 15;
    while (high > 0 && ((face->left_bit >> high) & 1u) == 0)
      high--;
    uint16_t valid_mask = (uint16_t)(((1u << face->width) - 1u) << (high - face->width + 1));
    uint16_t outside_mask = (uint16_t)~valid_mask;
    for (int c = 32; c <= 126; c++)
    {
      for (int row = 0; row < face->rows; row++)
      {
        uint16_t bits = face->row_fn((unsigned char)c, (uint8_t)row);
        if (bits & outside_mask)
        {
          printf(
              "FAIL %s: glyph 0x%02X has pixels outside the %d px face width (row %d = 0x%04X)\n",
              face->name, c, face->width, row, bits);
          failures++;
          break;
        }
      }
    }

    //-- Accented Latin-1 letters must fold onto their base glyph.
    for (int row = 0; row < face->rows; row++)
    {
      if (face->row_fn(0xE9, (uint8_t)row) != face->row_fn('E', (uint8_t)row))
      {
        printf("FAIL %s: 0xE9 (e-acute) does not fold onto 'E' at row %d\n", face->name, row);
        failures++;
        break;
      }
    }

    //-- Unknown bytes must render the hollow box placeholder.
    if (!glyph_has_ink(face, 0xA7))
    {
      printf("FAIL %s: unknown byte 0xA7 renders blank instead of a box\n", face->name);
      failures++;
    }
  }

  printf("\n=== pixel-height faces 10..18 px ===\n");
  check_px_faces(&failures);

  printf("\n%s\n", failures ? "FONT CHECK FAILED"
                            : "FONT CHECK OK: full ASCII 32..126 coverage on all faces");
  return failures ? 1 : 0;
}
