set(M ${CMAKE_CURRENT_LIST_DIR}/../../../main)
idf_component_register(SRCS "live.c" ${M}/update.c ${M}/manifest.c ${M}/store.c INCLUDE_DIRS ${M}
  EMBED_TXTFILES ${M}/update_key.pem ${M}/update_key_spare.pem
  REQUIRES nvs_flash esp_timer esp_netif esp_event esp_http_client esp-tls mbedtls lwip esp_eth app_update)
target_compile_definitions(${COMPONENT_LIB} PRIVATE PROJECT_VERSION="${PROJECT_VER}" UPDATE_LOOK_NOW)
if(DEFINED ENV{LIVE_DNS}) # for running behind a proxy
  target_compile_definitions(${COMPONENT_LIB} PRIVATE LIVE_DNS="$ENV{LIVE_DNS}")
endif()
