idf_component_register(
    SRCS main.c board.c config.c audio.c dsp.c dtmf.c dtmf_cmd.c ctcss.c cw.c
         ulaw.c jitter.c repeater.c safety.c commands.c links.c node_lookup.c
         iax2_proto.c iax2.c cmd_table.c asl_http.c wifi.c eth.c ota.c ota_ver.c portlink.c web.c logbuf.c authlimit.c mdns_lite.c
         control.c dash_core.c dash_stats.c dtmf_auth.c serial_bridge.c cat.c cat_proto.c radio_profiles.c totp.c voice.c voice_phrase.c sched.c sched_core.c http_date.c setup_mode.c
    INCLUDE_DIRS "."
    REQUIRES esp_driver_i2s esp_driver_gpio esp_driver_rmt esp_driver_uart esp_adc esp_wifi esp_netif
             esp_event esp_http_server esp_http_client esp-tls nvs_flash json mbedtls
             app_update esp_https_ota spiffs esp_eth esp_driver_spi esp_timer esp_app_format lwip
)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)
# voice.c paces the first-boot SPIFFS format so the task watchdog doesn't fire
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=spiffs_api_erase")

# The web page is embedded gzip-compressed (66 KB -> ~24 KB): less flash,
# and the browser downloads a third as much. mtime=0 keeps builds repeatable.
# web/dist/index.html is built from web/src by `npm run build` (in web/) and
# committed, so a firmware build needs no Node.js. CI checks it is current.
# web/dist/help.html (the user guide, built from docs/user-guide.md) is embedded the same
# way and served at /help after login.
set(WEB_GZ_FILES "")
foreach(page index help)
    set(WEB_SRC "${CMAKE_CURRENT_SOURCE_DIR}/../web/dist/${page}.html")
    set(WEB_GZ "${CMAKE_CURRENT_BINARY_DIR}/${page}.html.gz")
    add_custom_command(OUTPUT ${WEB_GZ}
        COMMAND ${PYTHON} -c "import gzip,sys;open(sys.argv[2],'wb').write(gzip.compress(open(sys.argv[1],'rb').read(),9,mtime=0))" ${WEB_SRC} ${WEB_GZ}
        DEPENDS ${WEB_SRC} VERBATIM)
    list(APPEND WEB_GZ_FILES ${WEB_GZ})
    target_add_binary_data(${COMPONENT_LIB} ${WEB_GZ} BINARY)
endforeach()
add_custom_target(web_gz DEPENDS ${WEB_GZ_FILES})
add_dependencies(${COMPONENT_LIB} web_gz)
