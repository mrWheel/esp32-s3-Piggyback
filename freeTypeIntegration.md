# Integrate FreeType into ESP32-S3 Piggyback

## Objective

Use the ESP Component Registry package `espressif/freetype` to render standard monospaced TrueType fonts at runtime on the existing ST7789 display. Support only Regular and Bold through separate font faces. Exercise both in the hardware example. Support every integer cell height from 12 to 22 physical TFT pixels, with 14 px as the example default. Design the API to allow a wider validated range later.

The reference is Piggyback component version 1.6.3, ESP-IDF 6.0.2 or newer. Confirm the working tree and read its repository instructions before editing. Follow the project’s Allman style and keep comments and documentation in English.

## Remove the existing font engine

The existing component initializes the ST7789 via `esp_lcd`, owns the panel transfer state, and stages RGB565 pixels in a DMA-capable buffer of 320 × 16 × 2 bytes. The current `tft_ec11_draw_text_px()` path resolves a native bitmap strike for 12-22 px and uses fixed advances, explicit ascent and descent, and opaque background painting. Its bold variant extends lit pixels one column to the right.

FreeType is the sole font engine and a required dependency for text support. Delete `components/esp32_s3_piggyback/esp32_s3_piggyback_font.c`, the legacy font generator and generated previews under `tools/font_gen/`, and the old bitmap-specific checker under `tools/font_check/`. Inspect the current branch for any other copies or consumers. Delete every legacy bitmap table, strike lookup, row accessor, synthetic-bold routine and bitmap-only rendering branch. Remove all references from CMake, build scripts, examples and documentation. Remove old font assets and notices only where their corresponding assets are fully removed and no remaining distribution requires the notices. Reuse shared panel transfer, clipping and RGB565 drawing code. A bitmap produced at runtime by FreeType is part of the new renderer.

### Backward-compatible public API

Inventory the public header before the migration. Preserve every existing public text signature, public structure layout, enum value and alias, valid size and scale, and documented argument and overwrite behavior. Keep the existing API callable in its existing initialization order, including metrics queries documented to work before display initialization. Route the native enum, pixel-height, scaled-text and fixed-slot entry points through the same FreeType backend. Map each legacy enum and scale to its established cell height and advance using a small metrics-only compatibility mapping. Keep legacy top-left coordinates, background extent, fixed-slot truncation and clipping. Map legacy bold flags to the actual Bold face. New glyph shapes can differ. If a legacy slot has tight bounds, validate the rasterizer mapping against that cell before release. Test representative scales including boundary values without allocating a whole line proportional to the scale.

Declare the verified `espressif/freetype` dependency in the Piggyback manifest and pin the version verified with ESP-IDF 6.0.2. The reference Registry version is 2.15.0. Use the existing project's lockfile policy.

## 2. Support flash-embedded and LittleFS font sources

Use DejaVu Sans Mono as the reference font. Obtain only Regular and Bold from one pinned release. Document their provenance and preserve the applicable license notices. A font subsetting step is optional. Verify the retained glyphs and hinting and follow the font license for modified assets.

| Source | Open with | Resource and operational effects |
| --- | --- | --- |
| Flash-embedded TTF | `FT_New_Memory_Face()` over the linker-provided byte range | Counts toward the app image and each populated app/OTA slot. Pass the original flash-mapped bytes directly and retain them for the face lifetime. No RAM copy of the complete TTF is needed. The font ships with that firmware image. |
| LittleFS TTF | `FT_New_Face()` on an absolute, mounted VFS path | Moves the font assets to a data partition outside the application image. The open face reads the file as needed. FreeType allocations, filesystem state and optional caches still use RAM. Reads and seeks can add latency. The font files require a provisioning and update strategy. |

**Deployment choice.** Provide an embedded Regular and Bold pair by default so existing callers need no filesystem setup. Demonstrate a LittleFS deployment that opens both files. Allow the application to omit the embedded pair in a LittleFS-only build to realize the app-slot savings. Use the LittleFS mode in an application when its app/OTA slot is tight or when several applications or firmware versions should share a separately managed font set. A usable existing LittleFS partition is sufficient if space and ownership permit. LittleFS uses the same physical flash device and requires space for its filesystem overhead. Moving already flash-mapped assets to LittleFS does not inherently save RAM or improve stability.

### LittleFS ownership and provisioning

- The application mounts and unmounts LittleFS. The Piggyback driver accepts paths to already mounted files and has no hard dependency on `joltwallet/littlefs` for opening VFS paths. Keep a filesystem mounted until all faces using it have been closed. Never format a partition as part of font initialization or error recovery.
- Reuse the application's existing partition when appropriate. For a dedicated partition, size it using the actual selected assets and filesystem overhead. Review the partition map before changing any deployed layout. Use the ESP-IDF-compatible LittleFS component version verified by the application.
- For a dedicated example partition, use the LittleFS build helper `littlefs_create_partition_image(fonts <asset-directory>)`, with `fonts` matching the partition label. Add `FLASH_IN_PROJECT` only when intentionally provisioning that complete dedicated example image as part of flashing. A partition-image flash replaces the contents of that partition. For an existing shared filesystem, install individual files through the application's normal asset provisioning path.
- Keep production assets read-only from the font backend's perspective. Deploy compatible font assets before activating firmware that requires them. Firmware-only OTA does not provision this filesystem image. If assets are independently updated, use versioned paths, validate the complete new set before selecting it, keep files used by open faces intact, and keep the previous compatible set for rollback. Serialize switching against drawing.
- For a missing, corrupt or incompatible file, use the matching embedded FreeType face if configured and select it before measuring text. In a LittleFS-only build, return a documented font error without crashing or disabling graphics, the encoder or buttons. Never silently substitute Regular for a requested Bold face.

## 3. Implement lifecycle, style selection and layout

1. Initialize one FreeType library instance per font context. Open each configured face once or lazily when first requested. Provide an explicit close path. Release faces before the library. Document ownership of memory input and require it to remain available until its face is closed.
2. Design a private context and expose a small API for initialization, size/style metrics, measurement, drawing and shutdown. A caller supplies the mapping from style to font path or embedded byte range. Keep FreeType types private. Return ESP-IDF errors, translating and logging FreeType failures with enough context to identify the failed asset.
3. Treat the public size as **exact cell height in TFT pixels**. `FT_Set_Pixel_Sizes(face, 0, N)` selects a nominal pixels-per-em size. It does not guarantee a glyph canvas of N rows. For each requested height and style, choose a hinted scale and common baseline using rendered ink extents for the declared character repertoire. Account for signed bearings, ascenders, accents, descenders and the fallback. Record the chosen nominal scale and verified metrics. Reuse those results during drawing. If a valid readable mapping cannot be achieved, report it and revisit the font choice or hinting before claiming support for that size.
4. Choose one pixel advance per size across the loaded styles if switching styles within aligned tables. Check the font's fixed-width flag and validate actual advances and ink bounds. Allow shared horizontal padding where glyph bearings require it. Use the same cell dimensions in measure and draw. Preserve the top-left origin, clipping and opaque background conventions of the new API. Legacy callers keep their existing metrics.
5. Declare the supported repertoire. Include printable ASCII, and add common Dutch accented Latin letters and actual UI symbols such as the degree sign and euro sign where needed. Decode valid UTF-8 to Unicode code points and map unsupported or malformed input to a documented fallback. Keep measurement and drawing consistent. Guard invalid values, very long strings and coordinate overflow before any transfer.
6. Use the real Regular and Bold faces for both new and compatibility entry points. Let FreeType rasterize at the selected scale. The former bitmap engine's pixel patterns are outside the compatibility contract.

## 4. Render through the existing SPI transfer path

- Start with hinted monochrome rendering using `FT_LOAD_TARGET_MONO` and `FT_RENDER_MODE_MONO`, or equivalent load and render flags. Interpret the bitmap's pixel mode, pitch, bit order and signed bearings. The glyph slot belongs to FreeType and is reused on the next glyph load. Copy the bitmap and metadata if they must survive that call.
- Begin with the existing foreground-run renderer or compose an opaque clipped text rectangle into the existing transfer buffer in bounded chunks. Benchmark the current route first. If per-run SPI transactions dominate, batch text rows using the same DMA buffer and transfer-completion mechanism. Preserve byte swapping, clipping, rotation and error propagation. Do not write to the buffer while its previous transfer is in flight.
- Grayscale is optional. If added, blend glyph coverage with the configured opaque RGB565 background in the transfer buffer. Reading existing pixels from the panel and allocating a full framebuffer are unnecessary for opaque text.
- Serialize access to mutable face size, glyph slot, cache and shared panel transfer state. Use the existing display task if it owns rendering, or a documented locking scheme. File access and rendering belong in normal task context. Ensure stop and deinit coordinate with queued draws.

## 5. Bound resource use and test on ESP32-S3

Begin without a glyph cache. If measurements justify caching, cache decoded glyphs and metrics by face identity, size, render mode and glyph index. Limit the total bytes, including entry metadata. Allocate that cache explicitly in PSRAM when configured and available. Fall back to uncached rendering on cache allocation failure. Keep the existing DMA-capable buffer under the current driver policy and verify its available heap separately. LittleFS file-backed loading does not automatically move FreeType's working allocations into PSRAM.

Measure the pre-migration baseline, FreeType with embedded Regular and Bold, and FreeType with the same pair on LittleFS. Report:

- App binary size and component deltas from `idf.py size` and `idf.py size-components`, font asset bytes, data-partition usage and OTA-slot headroom.
- Internal, DMA-capable and PSRAM heap before activation, after opening faces, during first draw and after repeated draws. Include heap low-water marks, largest relevant free block, rendering-task stack usage, and a deinit/reinit check. Record the existing lazy allocation of the 10 KiB transfer buffer separately.
- First-draw and repeated-draw timings on the target ST7789 for 7, 11, 14 and 18 px, plus a representative frequently refreshed meter page. Compare embedded versus LittleFS with identical font files and cache settings.
- A visual sweep at every supported height. Check `0O 1Il 5S gjpqy ,.;_ é ë ° €`, stroke width, full descenders, even columns, edge clipping, rotation and overwrite of shorter values. Verify that measured widths match the drawn cells and that metrics remain stable across style switches.
- Recovery with unavailable PSRAM, an unmounted filesystem, missing or truncated files, allocation failure and repeated initialization. Verify embedded-face recovery where configured and verify that primitives and inputs still work in LittleFS-only mode. Replace the old bitmap checker with tests exercising FreeType and the legacy public contracts. Audit the final tree, build inputs and linked symbols for old font artifacts, then build the existing examples and run the hardware display tests.

Deliver the FreeType-only backend, source-loading examples, license notices, test results and a short README explaining how to enable FreeType and provision the LittleFS files. Separate measured target results from estimates and identify any checks that still require the physical board.

## References

- [Espressif FreeType package](https://components.espressif.com/components/espressif/freetype)
- [FreeType sizing and scaling](https://freetype.org/freetype2/docs/reference/ft2-sizing_and_scaling.html)
- [FreeType face creation and lifetime](https://freetype.org/freetype2/docs/reference/ft2-face_creation.html)
- [LittleFS ESP-IDF component and image build workflow](https://components.espressif.com/components/joltwallet/littlefs)
- [DejaVu Fonts upstream](https://github.com/dejavu-fonts/dejavu-fonts)
