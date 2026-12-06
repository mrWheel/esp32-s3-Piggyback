fileVersion: [9] - 06-12-26 - 11:48

# Interactive testProgram

Flash this project and use the serial monitor at 115200 baud. Commands are numbers and are
executed only after Enter. This makes pasted input and terminal line endings safe and
predictable. The main menu groups every test into one of five submenus, and **9 always returns
to the main menu** from any submenu:

```text
1  position tests (corner blocks and rotation)
2  colour tests (stripes, reference, background, inversion, refresh)
3  text tests (startup default: all characters at every pixel size,
   the rotary encoder steps the sizes while the menu stays active)
4  SD card tests
5  other tests (events check, backlight, clear, dimensions, self-test)
```

The serial output is the authoritative map to use when reporting physical observations.
The colour submenu inversion options intentionally toggle raw panel inversion so incorrect
panel behavior can be diagnosed; the expected production setting is inversion on.

## Position submenu (1)

Options 1-4 each draw one exact corner block (A top-left, B top-right, C bottom-left,
D bottom-right), option 5 draws all four and option 6 steps the display rotation (report the
wrong edge/corner at every orientation). Option 9 returns to the main menu.

## Colour submenu (2)

Options 1 and 2 use the eight numbered/color-named stripe positions (`V1..V8` left to right,
`H1..H8` top to bottom), option 3 draws the colour reference with its expected order, option 4
cycles the background colour plus clear, options 5/6 toggle inversion, option 7 does the
explicit full-screen framebuffer refresh and option 8 the partial-update test (the surrounding
checkerboard must remain unchanged). Option 9 returns to the main menu.

## Text submenu (3) - startup default

After boot the program starts directly in the text tests with the all-characters page shown:
the size label is drawn top-left with the 16 px cell and every printable ASCII character
(32..126) is shown below it at the current pixel height (starting at the default 18 px of the
pixel-height API; exposed sizes 16, 17, 18, 19, 20, 22, 24, 26 and 30 px, requests 12..30 px
snap up to the next exposed size), flowed over as many lines as fit below the title. Because
each cell fills its whole cell height, the page adds its own 2 px
line spacing below the title and between the rows.

**The menu stays constantly active while the font sizes loop.** Turning the rotary encoder
steps to the next/previous exposed height (after 30 px it wraps back to 16 px and vice versa),
and the same stepping is available from the keyboard, so the sizes can be reviewed from the
console and from the knob alike. **Neither the aux button nor the encoder button can ever leave this
default menu:** the encoder button only steps through the registered drawing sources when one
height has several (development candidate review) and does nothing otherwise; the aux button is
ignored here. Typing `9` is the only way back to the main menu.

```text
1  pixel height next + show all characters (16..30 px)
2  pixel height previous + show all characters
3  show all characters at the current pixel height
4  pixel-height API tests (samples, blocks, replace, clipping)
5  legacy text settings and custom text (scale 1-3)
6  text overwrite / no-wrap test
7  right-edge clipping test
8  font size 2 sample
9  return to main menu
```

Submenu 4 runs the pixel-height API tests at the selected height (default 18 px, cycling
through the exposed heights 16 -> 17 -> ... -> 30 -> 16): full ASCII sample regular and bold,
comparison lines with exact-cell reference blocks, long-label replacement via the metrics API
plus `tft_ec11_fill_rect()`, and
the edge-clipping checks; `9` returns to the text menu. Submenu 5 holds the legacy text
settings; its option `0` is the standard overview screen: one line per scale step (scale 1, 2
and 3 with cells 8/16/24 px tall and advances 6/12/18 px), each drawn with FreeType-rendered
DejaVu Sans Mono ink fitted into its own scaled cell, and option `6` draws the typed text at
the selected x/y position using the legacy scale-based path; `9` returns to the text menu.

The same coverage can be proven without hardware by compiling and running
`tools/font_check/font_check.c` on the host (see [TESTING.md](../../../TESTING.md)).

## SD card submenu (4)

Main-menu option 4 opens a numbered submenu (1-5, Enter to execute; 9 returns):

```text
SD_DTCT  GPIO 7
SD_CS    GPIO 13
SD_SCLK  GPIO 14
SD_MISO  GPIO 18
SD_MOSI  GPIO 21
```

The submenu header reports whether a card is currently detected on `SD_DTCT`
(`SD card detected` / `No SD card detected`), independent of whether it has been initialized yet.

1. Initialize SD card - mounts a FAT filesystem at `/sdcard`.
2. Format SD card - formats the mounted card (destroys existing data).
3. Write test file - prompts for a line of text and writes `/sdcard/testfile.txt`, overwriting it.
4. Append test file - prompts for a line of text and appends it to `/sdcard/testfile.txt`.
5. Read test file - prints the contents of `/sdcard/testfile.txt`.
9. Return to main menu.

This SD card handling lives only in this test program; it is not part of the reusable
`esp32_s3_piggyback` component, which deliberately excludes SD card support (see `projectPrompt.md`).

## Other submenu (5)

1. Events check - live monitor for the encoder (turns and button) and the aux button; it prints
   one line per event until Enter is pressed on the console:

   ```text
   ENCODER Pressed / ENCODER Released Short (120 ms)      (also Medium/Long, with duration)
   AUX Pressed / AUX Released Medium (480 ms)
   Encoder turn right 3 steps / Encoder turn left 2 steps
   ```

   Report the event type, the signed step count and the measured press duration.
2. Backlight off for 5 seconds and on again.
3. Clear the screen.
4. Dimensions and current text style.
5. Combined self-test (corners, colour reference, overwrite, partial update).
9. Return to main menu.
