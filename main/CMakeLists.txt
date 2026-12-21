idf_component_register(
SRCS
    "adc.c"
    "i2c_bitaxe.c"
    "main.c"
    "beeb_ble.c"
    "beeb_crypto.c"
    "log_buffer.c"
    "nvs_config.c"
    "display.c"
    "beeb_logos.c"
    "screen.c"
    "input.c"
    "system.c"
    "work_queue.c"
    "lv_font_portfolio-6x8.c"
    "logo.c"
    "./bap/bap.c"
    "./bap/bap_protocol.c"
    "./bap/bap_uart.c"
    "./bap/bap_handlers.c"
    "./bap/bap_subscription.c"
    "device_config.c"
    "task_monitor.c"
    "./http_server/http_server.c"
    "./http_server/websocket.c"
    "./http_server/websocket_log.c"
    "./http_server/websocket_api.c"
    "./http_server/cjson_utils.c"
    "./http_server/system_api_json.c"
    "./http_server/theme_api.c"
    "./http_server/asic_settings.c"
    "./self_test/self_test.c"
    "./tasks/stratum_v1_task.c"
    "./tasks/stratum_v2_task.c"
    "./tasks/protocol_coordinator.c"
    "./tasks/create_jobs_task.c"
    "./tasks/asic_result_task.c"
    "./tasks/power_management_task.c"
    "./tasks/statistics_task.c"
    "./tasks/scoreboard.c"
    "./tasks/hashrate_monitor_task.c"
    "./tasks/fan_controller_task.c"
    "./thermal/EMC2101.c"
    "./thermal/EMC2103.c"
    "./thermal/EMC2302.c"
    "./thermal/TMP1075.c"
    "./thermal/thermal.c"
    "./thermal/PID.c"
    "./power/TPS546.c"
    "./power/DS4432U.c"
    "./power/INA260.c"
    "./power/power.c"
    "./power/vcore.c"
    "./power/beeb_guard.c"
    "./power/asic_reset.c"
    "./power/asic_init.c"

INCLUDE_DIRS
    "."
    "tasks"
    "http_server"
    "self_test"
    "bap"
    "../components/asic/include"
    "../components/connect/include"
    "../components/dns_server/include"
    "../components/stratum/include"
    "thermal"
    "power"

PRIV_REQUIRES
    "app_update"
    "bt"
    "mbedtls"
    "driver"
    "esp_adc"
    "esp_app_format"
    "esp_event"
    "esp_http_server"
    "esp_netif"
    "esp_psram"
    "esp_timer"
    "esp_wifi"
    "json"
    "nvs_flash"
    "spiffs"
    "vfs"
    "esp_driver_i2c"
    "tcp_transport"
    "stratum_v2"
    "esp_mm"

)

idf_build_set_property(COMPILE_OPTIONS "-DLV_CONF_INCLUDE_SIMPLE=1" APPEND)
idf_build_set_property(COMPILE_OPTIONS "-DLV_CONF_PATH=\"${CMAKE_SOURCE_DIR}/main/lv_conf.h\"" APPEND)

# The miner's web pages, each packed into one file with its pictures and built into the firmware.
set(SITE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/http_server/site")
file(GLOB SITE_PICTURES CONFIGURE_DEPENDS "${SITE_DIR}/*.png")
foreach(page "beebsite=${SITE_DIR}/index.html" "beebsetup=${CMAKE_CURRENT_SOURCE_DIR}/http_server/beebsetup.html")
    string(REPLACE "=" ";" page "${page}")
    list(GET page 0 name)
    list(GET page 1 source)
    set(packed "${CMAKE_CURRENT_BINARY_DIR}/${name}.html.gz")
    add_custom_command(OUTPUT "${packed}"
        COMMAND ${PYTHON} "${SITE_DIR}/build.py" "${source}" "${packed}"
        DEPENDS "${source}" "${SITE_DIR}/build.py" ${SITE_PICTURES}
        VERBATIM)
    target_add_binary_data(${COMPONENT_LIB} "${packed}" BINARY)
endforeach()

if(DEFINED ENV{BEEB_BLE_TEST})
    target_compile_definitions(${COMPONENT_LIB} PRIVATE BEEB_BLE_TEST)
endif()
