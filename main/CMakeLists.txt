file(GLOB FONTS ${CMAKE_CURRENT_LIST_DIR}/fonts/*.c)
idf_component_register(SRCS "main.c" "net.c" "store.c" "form.c" "model.c" "update.c" "manifest.c" "ui.c" "wx.c" "icons.c" ${FONTS} INCLUDE_DIRS "."
  EMBED_TXTFILES "portal.html" "update_key.pem" "update_key_spare.pem"
  REQUIRES lvgl json esp_lcd esp_driver_i2c esp_driver_gpio nvs_flash esp_psram esp_timer app_update
           esp_wifi esp_netif esp_event esp_http_client esp_http_server esp-tls mbedtls lwip)
execute_process(COMMAND git rev-parse --short=7 HEAD WORKING_DIRECTORY ${CMAKE_CURRENT_LIST_DIR} OUTPUT_VARIABLE COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
target_compile_definitions(${COMPONENT_LIB} PRIVATE PROJECT_VERSION="${PROJECT_VER}" GIT_COMMIT="${COMMIT}")
if(DEFINED ENV{UPDATE_LOOK_NOW}) # a test build for trying an update by day, see update.c
  target_compile_definitions(${COMPONENT_LIB} PRIVATE UPDATE_LOOK_NOW)
endif()
