# Top-level CMakeLists for openextraflame firmware
cmake_minimum_required(VERSION 3.16)

# La carte visee : -DBOARD=isno-super (ESP32-S3), external ou blacklabel (ESP32).
# Le brochage en est engendre dans board_pins.h (voir main/CMakeLists.txt).
set(BOARD "isno-super" CACHE STRING "carte visee : boards/<BOARD>.json")

# Le PROFIL de fonctionnalites suit la carte. Seule la carte d'origine Extraflame
# (blacklabel) porte le pont cloud, la matricola et la partition secret1 ; toute
# autre carte (ESP32 d'appoint, Super) est du profil « external ». C'est une
# regle locale au firmware, pas une propriete de la carte : elle ne vit donc pas
# dans boards/<carte>.json (isno-super.json est une copie de la declaration du
# launcher, tenue identique par tools/check_board_reference.py).
if(BOARD STREQUAL "blacklabel")
    add_compile_definitions(TARGET_BLACKLABEL=1)
else()
    add_compile_definitions(TARGET_EXTERNAL=1)
endif()
message(STATUS "openextraflame : carte ${BOARD}")

# Firmware version stamped into esp_app_get_description()->version, shown in
# the Web UI header and the OTA tab. Bump on each release.
set(PROJECT_VER "v0.1.0-rc10")

# Les cartes Click du mikroBUS : composant d'OpenIsnoClick (sous-module), a qui on dit nos entites et la carte.
if(NOT EXISTS "${CMAKE_CURRENT_LIST_DIR}/../click/openisnoclick/CMakeLists.txt")
    message(FATAL_ERROR "sous-module click/ absent : git submodule update --init")
endif()
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../click/openisnoclick")

# Le Bluetooth n'entre que dans l'image d'une carte qui declare une mise en reseau Bluetooth : ailleurs il
# prendrait la place et la memoire vive pour rien.
file(READ "${CMAKE_CURRENT_LIST_DIR}/../boards/${BOARD}.json" OXF_BOARD_JSON)
string(JSON OXF_ONBOARDING ERROR_VARIABLE OXF_ONBOARDING_NONE GET "${OXF_BOARD_JSON}" onboarding transport)
set(SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_LIST_DIR}/sdkconfig.defaults")
if(OXF_ONBOARDING STREQUAL "bluetooth")
    list(APPEND SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_LIST_DIR}/sdkconfig.ble")
endif()

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
get_filename_component(OIC_BOARD_ABS "${CMAKE_CURRENT_LIST_DIR}/../boards/${BOARD}.json" ABSOLUTE)
idf_build_set_property(OIC_ENTITIES "${CMAKE_CURRENT_LIST_DIR}/../entities.yaml")
idf_build_set_property(OIC_BOARD "${OIC_BOARD_ABS}")
project(openextraflame)
