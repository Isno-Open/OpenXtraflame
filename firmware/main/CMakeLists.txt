# board_pins.h est ENGENDRE a la configuration depuis boards/${BOARD}.json, dans
# le dossier de construction : rien d'engendre n'est commis. boards/ et tools/
# vivent a la racine du depot. ESP-IDF lit ce fichier une premiere fois en
# « expansion precoce » dans un autre processus CMake : on n'engendre qu'a la
# vraie configuration.
# Le Python d'ESP-IDF (PYTHON, pose par idf.py) : « python3 » n'existe pas
# sous Windows. Repli sur python3 hors idf.py. Un seul choix, pour tous les
# outils lances a la configuration (gen_board.py, gzip_web.py).
if(PYTHON)
    set(TOOLS_PY "${PYTHON}")
else()
    set(TOOLS_PY python3)
endif()

set(BOARD_JSON "${CMAKE_CURRENT_LIST_DIR}/../../boards/${BOARD}.json")
set(BOARD_HDR_DIR "${CMAKE_BINARY_DIR}/board")
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    if(NOT EXISTS "${BOARD_JSON}")
        message(FATAL_ERROR "carte inconnue : ${BOARD_JSON} n'existe pas (-DBOARD=isno-super | external | blacklabel)")
    endif()
    file(MAKE_DIRECTORY "${BOARD_HDR_DIR}")
    execute_process(COMMAND "${TOOLS_PY}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/gen_board.py" "${BOARD_JSON}" "${BOARD_HDR_DIR}/board_pins.h"
                    RESULT_VARIABLE r)
    if(NOT r EQUAL 0)
        message(FATAL_ERROR "gen_board.py a refuse ${BOARD_JSON}")
    endif()
    # gen_board.py compare aussi une copie a son original fige (boards/reference/) : tout
    # ce qu'il lit refait la configuration quand il change.
    # Le meme chemin, ecrit pareil, que celui donne a OpenIsnoClick (../CMakeLists.txt) : ninja refuse deux ecritures.
    get_filename_component(BOARD_JSON "${BOARD_JSON}" ABSOLUTE)
    file(GLOB BOARD_REFS "${CMAKE_CURRENT_LIST_DIR}/../../boards/reference/*.json")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${BOARD_JSON}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/gen_board.py"
                 "${CMAKE_CURRENT_LIST_DIR}/../../tools/check_board_reference.py" ${BOARD_REFS})
endif()

# La table des types de poele (stove_types.h, stove_table.h) est ENGENDREE a la configuration depuis
# stoves/<id>.json par tools/gen_stoves.py, dans le dossier de construction comme board_pins.h : le firmware ne lit
# pas de JSON, et rien d'engendre n'est commis. La validation par le schema se fait en CI (gen_stoves.py --check) :
# le Python d'ESP-IDF n'a pas jsonschema.
set(STOVES_DIR "${CMAKE_CURRENT_LIST_DIR}/../../stoves")
set(STOVES_HDR_DIR "${CMAKE_BINARY_DIR}/stoves")
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    execute_process(COMMAND "${TOOLS_PY}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/gen_stoves.py" --c "${STOVES_HDR_DIR}"
                    RESULT_VARIABLE r)
    if(NOT r EQUAL 0)
        message(FATAL_ERROR "gen_stoves.py a refuse les types de stoves/")
    endif()
    file(GLOB STOVE_FILES "${STOVES_DIR}/*.json")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${STOVE_FILES} "${STOVES_DIR}"
                 "${CMAKE_CURRENT_LIST_DIR}/../../tools/gen_stoves.py")
endif()

# L'interface web est embarquee COMPRESSEE (gzip), envoyee telle quelle (Content-Encoding: gzip, voir send_asset
# dans web_ui.c). index.html, app.js et style.css sont CONSTRUITS depuis ui/ (Vue + Vite) par tools/build_ui.sh,
# dans ui/dist ; les .gz sont engendres a la configuration dans le dossier de construction, comme board_pins.h.
# Rien d'engendre n'est commis.
set(UI_DIST "${CMAKE_CURRENT_LIST_DIR}/../../ui/dist")
set(WEB_SRCS "${UI_DIST}/index.html" "${UI_DIST}/style.css" "${UI_DIST}/app.js")
set(WEB_GZ_DIR "${CMAKE_BINARY_DIR}/web")
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    foreach(f ${WEB_SRCS})
        if(NOT EXISTS "${f}")
            message(FATAL_ERROR "Interface web absente : ${f}\n"
                                "Construis-la d'abord, depuis la racine du depot : tools/build_ui.sh "
                                "(npm s'il est installe, sinon Docker). Voir docs/BUILDING.md.")
        endif()
    endforeach()
    execute_process(COMMAND "${TOOLS_PY}" "${CMAKE_CURRENT_LIST_DIR}/../../tools/gzip_web.py" "${WEB_GZ_DIR}" ${WEB_SRCS}
                    RESULT_VARIABLE r)
    if(NOT r EQUAL 0)
        message(FATAL_ERROR "gzip_web.py n'a pas pu compresser l'interface web")
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${WEB_SRCS} "${CMAKE_CURRENT_LIST_DIR}/../../tools/gzip_web.py")
endif()

idf_component_register(
    SRCS
        "main.c"
        "launcher_update.c"
        "config_nvs.c"
        "wifi_bridge.c"
        "mdns_name.c"
        "card_code.c"
        "mqtt_bridge.c"
        "cloud_bridge.c"
        "cloud_rest.c"
        "micronova.c"
        "stove_command.c"
        "stove_map.c"
        "bus_scan.c"
        "read_only.c"
        "duct.c"
        "ha_text.c"
        "collect.c"
        "collect_run.c"
        "web_ui.c"
        "leds.c"
        "status_led.c"
        "ota.c"
        "log_ring.c"
        "alarm_history.c"
        "alarm_log.c"
        "pellet_forecast.c"
        "params_diff.c"
        "click.c"
        "entities.c"
    INCLUDE_DIRS
        "."
        "${BOARD_HDR_DIR}"
        "${STOVES_HDR_DIR}"
    EMBED_FILES
        "${WEB_GZ_DIR}/index.html.gz"
        "${WEB_GZ_DIR}/style.css.gz"
        "${WEB_GZ_DIR}/app.js.gz"
    EMBED_TXTFILES
        "certs/extraflame_ca.pem"
    REQUIRES
        nvs_flash
        esp_wifi
        esp_netif
        esp_event
        mqtt
        esp_http_server
        esp_http_client
        esp_https_ota
        app_update
        mbedtls
        esp-tls
        espressif__mdns
        driver
        esp_driver_uart
        esp_driver_gpio
        esp_driver_ledc
        esp_driver_rmt
        esp_timer
        espressif__cjson
        openisnoclick        # carte Click du mikroBUS (sous-module click/)
        espressif__network_provisioning
        bt
)

# La mise en reseau Bluetooth, seulement dans une image qui a le Bluetooth (sdkconfig.ble).
if(CONFIG_BT_ENABLED)
    target_sources(${COMPONENT_LIB} PRIVATE "ble_prov.c")
endif()
