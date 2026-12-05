<!--
fileVersion: [2] - 05-12-2026 - 11:31
-->
# fontsChoice - pixel-height font rework: decisions and session plan

Companion document for the rework of the pixel-height text API
(`tft_ec11_draw_text_px()` / `tft_ec11_draw_text_px_bold()`), replacing the
10..18 px face family with a fully hand-authored 11..20 px family. This
file is the single decision log; the code stays the authority on what is
actually implemented.

## 1. Goal

Every pixel height the API supports must be a real, individually authored
bitmap strike: no nearest-neighbour row enlargements, no 2x doubling of a
smaller design, no TTF rendering. The result must look and read as well as
possible at every size ("as beautiful as possible on all fronts").

## 2. Decision log

| # | Decision | Status | Reason |
|---|----------|--------|--------|
| D1 | Artwork source: fully hand-authored bitmap strikes | ADOPTED | User finds FreeType-rendered glyphs uglier and less readable at these sizes; the project rule "original artwork, no third-party font data" stays intact |
| D2 | TTF rendering pipeline (option C) | REJECTED | See D1; also keeps `font_check.c` relations and provenance free of a third-party dependency |
| D3 | Hybrid (keep hand-authored 10-12, render the rest) | REJECTED | User wants the best possible result on all fronts, not the cheap route |
| D4 | Drop the 10 px face | ADOPTED | User: 10 px is not readable. Accepted as a breaking API change: `height_px == 10` will return `ESP_ERR_INVALID_ARG`; noted in the README changelog note |
| D5 | Add 19 px and 20 px faces | ADOPTED | No technical obstruction; the API range is gated by two constants (`TFT_EC11_FONT_MIN_HEIGHT_PX` / `TFT_EC11_FONT_MAX_HEIGHT_PX`) |
| D6 | Width ladder grows with height, with plateaus (recommended ladder) | ADOPTED | Typographically balanced (aspect ~0.55-0.65); strict +1 per px makes the large faces too square |
| D7 | Multi-source review in the "J" -> 9 pixel-size browser | ADOPTED | User requirement: when several candidate sources exist for a size, the browser shows every source with an option number so the user can pick which one to keep and refine |
| D8 | Documentation is updated to follow the code (projectPrompt.md Terminus section is stale) | ADOPTED | Code is always leading; the stale Terminus XLARGE/XXLARGE description in `projectPrompt.md` (approx. lines 306-323) is refreshed as part of this work |
| D9 | PSRAM streaming | NOT NEEDED | Total glyph data ~28 KB lives in flash as `static const` (.rodata); trivial on the ESP32-S3 |

## 3. Target family: heights 11..20 px

Row storage: MSB-first, 1 byte per row up to 8 columns, 2 bytes per row
from 9 columns (leftmost pixel at bit 15 of the stored value). Each face
holds 95 printable ASCII glyphs (32..126) plus the dedicated hollow-box
fallback (index 95). Advance = bitmap width + spacing: 1 spacing column
for 11..13 px, 2 spacing columns for 14..20 px. Baseline, ascent and
descent per face are set during authoring in `METRICS` with the contract
`ascent_px + descent_px == height_px`; descenders (g j p q y , ;) always
carry ink below the baseline.

| Height | Width | Advance | Bytes/face (96 entries) | Provenance |
|--------|-------|---------|-------------------------|------------|
| 11 px  | 8     | 9       | 1.056 B | KEEP the existing authored `HAND[11]` strike unchanged |
| 12 px  | 9     | 10      | 2.304 B | KEEP the existing authored `HAND[12]` strike unchanged |
| 13 px  | 10    | 11      | 2.496 B | NEW: re-drawn (the current 13 px face is only the 12 px strike + one tail row) |
| 14 px  | 10    | 12      | 2.688 B | NEW: real strike, replaces the 2x doubling of the compact design |
| 15 px  | 11    | 13      | 2.880 B | NEW: real strike, replaces the 14 px + blank-row trick |
| 16 px  | 11    | 13      | 3.072 B | NEW: real strike, replaces the nearest-neighbour enlargement |
| 17 px  | 12    | 14      | 3.264 B | NEW: real strike, replaces the nearest-neighbour enlargement |
| 18 px  | 12    | 14      | 3.456 B | NEW: real strike, replaces the nearest-neighbour enlargement |
| 19 px  | 13    | 15      | 3.648 B | NEW |
| 20 px  | 13    | 15      | 3.840 B | NEW |
| **Total** | | | **≈ 28,7 KB flash** | |

Stroke-weight policy: 1 px strokes where the cell allows (11-13 px),
2 px strokes as the dominant weight from 14 px up; 17-20 px may mix 2 px
strokes with selective 3 px emphasis (stems) once the first contact sheets
prove legible. This policy is verified visually per batch, not assumed.

## 4. Source-candidate review (the "J" -> 9 browser)

During development every size can have more than one candidate source
(for example `S1` = current table still in use, `S2` = new hand-authored
draft). The pixel-size browser (text-settings option 9) is extended:

- the size label row gains a `S:<n>/<m>` source indicator;
- a second encoder control axis (button press toggles the source within
  the current height; rotation keeps cycling heights) cycles the sources;
- sources are numbered in the order they are registered in a
  development-only candidate list in the generator and the test program;
- the user reviews and reports the preferred number per size; the losing
  candidate is then deleted from the generator and the tables before the
  next batch starts.

The candidate list is a development mechanism only: the released component
carries exactly one table per height, as today.

## 5. Session plan

Status at the session 3 wrap-up: sessions 1-3 are implemented; the on-screen
review gates for 11..18 px are passed, the 19/20 px gate is the pending step.
All S2 review candidates are deleted (`CANDIDATE_NOTES`/`CANDIDATE_METRICS`
in the generator are empty): every height again carries exactly one shipping
table, and the development source registry is inert for all heights.

### Session 1 - infrastructure + 13/14/15 px

- API range constants to 11..20; descriptor table, validation and header
  documentation updated (descriptor index changes from `height_px - 10`
  to `height_px - 11`).
- Generator rework: `HEIGHTS = 11..20`, new `METRICS`, `ROW_BYTES`,
  `TABLE_NAME`; the `HAND` dict gains 13/14/15 px grids; the
  doubling/stretch derivation code and the nearest-neighbour self-checks
  are removed once no size uses them anymore (kept temporarily while
  16-18 px still use the legacy path).
- Byte-budget check re-derived for the new family.
- `tools/font_check/font_check.c`: independent metrics copy updated.
- Test program: browser range 11..20 plus the numbered source selector.
- Author + review the 13, 14 and 15 px candidates (contact sheets and
  the on-screen browser) -> user gate: approve style or redraw.

### Session 2 - 16/17/18 px

- Author the three faces as real strikes (inheriting nothing but the
  design language), contact sheets, browser review -> user gate.
- Remove the legacy nearest-neighbour code path and the 14 px compact
  derivation from the generator once 14..18 px are all hand-authored.

### Session 3 - 19/20 px + documentation + wrap-up

- Author 19 and 20 px, review -> user gate.
- `README.md`: new range, removed 10 px (breaking change note), new
  provenance text, fileVersion bump.
- `TESTING.md`: browser description incl. the source selector, fileVersion bump.
- `projectPrompt.md`: replace the stale Terminus XLARGE/XXLARGE section
  with the current pixel-height family description.
- Final full verification: generator self-checks, `font_check`, build of
  the test program, on-screen review of all sizes.

## 6. Files expected to change

- `components/esp32_s3_piggyback/include/esp32_s3_piggyback.h` (range constants + docs)
- `components/esp32_s3_piggyback/esp32_s3_piggyback.c` (descriptor, validation)
- `components/esp32_s3_piggyback/esp32_s3_piggyback_font.c` (regenerated block)
- `tools/font_gen/generate_font_sizes.py` (family, HAND grids, checks, candidate list)
- `tools/font_check/font_check.c` (metrics copy, relation checks, budget)
- `examples/basic/testProgram/main/main.c` (browser range + source selector)
- `README.md`, `TESTING.md`, `projectPrompt.md`, `fontsChoice.md` (docs)

## 7. Standing rules for this work

- Work is done in English (code, comments, docs); Allman braces, 2-space
  indentation, `//--` comments; existing functionality is never removed
  except where this document explicitly decides so (D4).
- No commits are made by the assistant; a suggested commit message is
  provided when asked, and version numbers are bumped silently per the
  standing memory rule.
- Every generated table stays between the
  `//*-BEGIN-GENERATED-PX-TABLES-*//` / `//*-END-GENERATED-PX-TABLES-*//`
  markers; the generator output is deterministic (no external font files).
- User review gates: after session 1, 2 and 3 there is an explicit stop
  for visual approval (contact sheet + on-screen browser) before the next
  session starts.

## 8. Open items

- O1: RESOLVED at session 3 without a user decision (the trainee asked to
  continue): no systematic 3 px stem policy is introduced at 17..20 px;
  2 px stays the dominant stem weight and heavier strokes remain local to
  the authored grids as the contact-sheet reviews accept them.
- O2: final `METRICS` baselines per new face are fixed during authoring;
  the table in section 3 lists widths/advances, not yet baselines.
- O3: whether the 11 px recommended default stays 11 px (it currently
  is the API default) after the family ships.
