idf_component_register(SRCS "main.c" REQUIRES esp32_s3_piggyback joltwallet__littlefs)

# Provision the 'fonts' LittleFS partition with the DejaVu Sans Mono Bold
# asset at flash time. The image is built straight from the component asset
# directory so the example never keeps a second copy of the font.
littlefs_create_partition_image(fonts
                                ${CMAKE_CURRENT_SOURCE_DIR}/../../../components/esp32_s3_piggyback/assets
                                FLASH_IN_PROJECT)
