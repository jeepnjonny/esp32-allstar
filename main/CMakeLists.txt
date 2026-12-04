idf_component_register(
    SRCS main.c board.c config.c audio.c dsp.c dtmf.c dtmf_cmd.c ctcss.c cw.c
         ulaw.c jitter.c repeater.c safety.c commands.c links.c node_lookup.c
         iax2_proto.c iax2.c cmd_table.c asl_http.c wifi.c eth.c ota.c ota_ver.c web.c logbuf.c sa818.c authlimit.c
    INCLUDE_DIRS "."
    EMBED_TXTFILES "../web/index.html"
    REQUIRES esp_driver_i2s esp_driver_gpio esp_driver_rmt esp_driver_uart esp_adc esp_wifi esp_netif
             esp_event esp_http_server esp_http_client esp-tls nvs_flash json mbedtls
             app_update esp_https_ota esp_eth esp_driver_spi esp_timer esp_app_format lwip
)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)
