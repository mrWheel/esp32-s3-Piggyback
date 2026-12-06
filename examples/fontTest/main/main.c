//-- FreeType font source demo for the ESP32-S3 Piggyback board.
//--
//-- This example walks through every font source path of the text engine:
//--   1. the shipping default: the DejaVu Sans Mono pair embedded in the
//--      firmware (linked binary data, opened with FT_New_Memory_Face);
//--   2. LittleFS: the same assets served from a VFS filesystem mounted at
//--      /fonts (provisioned into the 'fonts' partition at flash time);
//--   3. a missing file: the engine keeps the previous source and reports
//--      the failure, falling back to the embedded face of the same style.
//--
//-- Ownership rules demonstrated here (see freeTypeIntegration.md):
//--   * the application owns mounting and unmounting the filesystem;
//--   * format_if_mount_failed is false: the demo never formats the
//--     partition, a failed mount is reported and the embedded face stays;
//--   * the filesystem is unmounted only after the text engine has released
//--     its faces (font_deinit), because an open FT_New_Face keeps the file
//--     handle borrowed.

#include <stdio.h>
#include <string.h>

#include "esp_err.h"
#include "esp_log.h"
#include "esp_littlefs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp32_s3_piggyback.h"

static const char* TAG = "font_test";

#define FONT_MOUNT_POINT "/fonts"
#define FONT_PARTITION "fonts"
#define FONT_REGULAR_PATH FONT_MOUNT_POINT "/DejaVuSansMono.ttf"
#define FONT_BOLD_PATH FONT_MOUNT_POINT "/DejaVuSansMono-Bold.ttf"
#define FONT_MISSING_PATH FONT_MOUNT_POINT "/does-not-exist.ttf"

//-- The demo default cell height (the component default of 18 px).
#define DEMO_HEIGHT_PX TFT_EC11_FONT_DEFAULT_HEIGHT_PX

static void draw_sample(const char* caption)
{
  tft_ec11_font_metrics_t metrics;
  if (tft_ec11_get_font_metrics_px(DEMO_HEIGHT_PX, &metrics) != ESP_OK)
  {
    ESP_LOGE(TAG, "metrics failed for %d px: the active font source is unusable", DEMO_HEIGHT_PX);
    return;
  }
  ESP_LOGI(TAG, "%s: %d px advance %u px cell %u px (ascent %u descent %u)", caption,
           DEMO_HEIGHT_PX, (unsigned)metrics.advance_px, (unsigned)metrics.cell_height_px,
           (unsigned)metrics.ascent_px, (unsigned)metrics.descent_px);

  tft_ec11_clear();
  //-- The caption asks for the smallest requestable height; the engine snaps
  //-- it up to the smallest exposed size (16 px, rows 4..19). The first
  //-- sample line starts at y = 4 + 12 + 4 = 20, directly below the caption.
  ESP_ERROR_CHECK(tft_ec11_draw_text_style_px(4, 4, caption, TFT_EC11_FONT_MIN_HEIGHT_PX,
                                              TFT_EC11_FONT_STYLE_BOLD, TFT_EC11_BLACK,
                                              TFT_EC11_WHITE));
  int y = 4 + TFT_EC11_FONT_MIN_HEIGHT_PX + 4;
  ESP_ERROR_CHECK(tft_ec11_draw_text_px(4, y, "0O 1Il 5S gjpqy ,.;_ 0123456789", DEMO_HEIGHT_PX,
                                        TFT_EC11_BLACK, TFT_EC11_WHITE));
  y += DEMO_HEIGHT_PX + 4;
  ESP_ERROR_CHECK(tft_ec11_draw_text_style_px(4, y, "0O 1Il 5S gjpqy ,.;_ 0123456789",
                                              DEMO_HEIGHT_PX, TFT_EC11_FONT_STYLE_BOLD,
                                              TFT_EC11_BLACK, TFT_EC11_WHITE));
  y += DEMO_HEIGHT_PX + 4;
  ESP_ERROR_CHECK(tft_ec11_draw_text_px(4, y, "een twee drie vier é ë ° €", DEMO_HEIGHT_PX,
                                        TFT_EC11_BLACK, TFT_EC11_WHITE));
}

static esp_err_t set_file_source(tft_ec11_font_style_t style, const char* path)
{
  tft_ec11_font_source_t source;
  memset(&source, 0, sizeof(source));
  source.vfs_path = path;
  return tft_ec11_font_set_source(style, &source);
}

void app_main(void)
{
  ESP_ERROR_CHECK(tft_ec11_init());

  //-- Phase 1: shipping default (embedded linked-in assets).
  draw_sample("embedded default");
  vTaskDelay(pdMS_TO_TICKS(2500));

  //-- Phase 2: mount the provisioned LittleFS. The demo never formats.
  esp_vfs_littlefs_conf_t conf;
  memset(&conf, 0, sizeof(conf));
  conf.base_path = FONT_MOUNT_POINT;
  conf.partition_label = FONT_PARTITION;
  conf.read_only = true;
  conf.format_if_mount_failed = false;
  esp_err_t err = esp_vfs_littlefs_register(&conf);
  if (err != ESP_OK)
  {
    ESP_LOGE(TAG,
             "mounting '" FONT_PARTITION "' at " FONT_MOUNT_POINT " failed: %s "
             "(provision the partition and retry; the embedded face stays active)",
             esp_err_to_name(err));
  }
  else
  {
    err = set_file_source(TFT_EC11_FONT_STYLE_REGULAR, FONT_REGULAR_PATH);
    if (err == ESP_OK)
    {
      err = set_file_source(TFT_EC11_FONT_STYLE_BOLD, FONT_BOLD_PATH);
    }
    if (err == ESP_OK)
    {
      draw_sample("littlefs assets");
      vTaskDelay(pdMS_TO_TICKS(2500));
    }
    else
    {
      ESP_LOGE(TAG, "selecting the LittleFS font assets failed: %s", esp_err_to_name(err));
    }

    //-- Phase 3: a missing file must not break the text engine. The failed
    //-- reconfiguration is rejected; the previous (LittleFS) sources stay
    //-- active. With embedded fonts enabled the engine may answer the next
    //-- open with the embedded face of the same style, never with the other
    //-- style (a requested Bold is never served by Regular).
    esp_err_t bad = set_file_source(TFT_EC11_FONT_STYLE_BOLD, FONT_MISSING_PATH);
    if (bad == ESP_ERR_NOT_FOUND)
    {
      ESP_LOGI(TAG, "missing file rejected, previous source retained (embedded disabled)");
    }
    else
    {
      //-- With embedded fonts enabled the engine accepts the path and lets
      //-- the embedded face of the same style answer the open (warning in
      //-- the log): a missing asset never disables the text engine.
      ESP_LOGI(TAG, "missing file accepted with embedded fallback (%s)", esp_err_to_name(bad));
    }
    draw_sample("missing file -> previous source");
    vTaskDelay(pdMS_TO_TICKS(2500));

    //-- Back to the shipping default for the remainder of the session.
    ESP_ERROR_CHECK(tft_ec11_font_set_source(TFT_EC11_FONT_STYLE_REGULAR, NULL));
    ESP_ERROR_CHECK(tft_ec11_font_set_source(TFT_EC11_FONT_STYLE_BOLD, NULL));
    draw_sample("embedded again");

    //-- Release the faces before unmounting: an open FT_New_Face keeps the
    //-- file borrowed, and the application owns the mount/unmount lifetime.
    tft_ec11_font_deinit();
    ESP_ERROR_CHECK(esp_vfs_littlefs_unregister(FONT_PARTITION));
  }

  ESP_LOGI(TAG, "font source demo complete (embedded default is active again)");
}
