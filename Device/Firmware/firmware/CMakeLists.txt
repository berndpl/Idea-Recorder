# All of our code is one component; the folders and their direction are described in docs/ARCHITECTURE.md.
get_filename_component(ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
file(GLOB_RECURSE OURS ${ROOT}/core/*.cpp ${ROOT}/services/*.cpp ${ROOT}/app/*.cpp)
file(GLOB BOARD ${ROOT}/boards/waveshare_154/logic/*.cpp ${ROOT}/boards/waveshare_154/idf/*.cpp)
file(GLOB_RECURSE FOREIGN ${ROOT}/third_party/*.c)
list(APPEND OURS ${BOARD} ${ROOT}/firmware/main.cpp)

if(CONFIG_RECORDER_DEVELOPMENT)
  list(APPEND OURS ${ROOT}/firmware/variant_dev.cpp ${ROOT}/boards/waveshare_154/dev_console.cpp)
else()
  list(APPEND OURS ${ROOT}/firmware/variant_release.cpp)
endif()
include(${ROOT}/firmware/mp3_encoder.cmake)       # sets MP3_SOURCES and MP3_TEXT, or stops the build
list(APPEND FOREIGN ${MP3_SOURCES})

idf_component_register(SRCS ${OURS} ${FOREIGN} INCLUDE_DIRS "${ROOT}" ${MP3_INCLUDES}
  PRIV_REQUIRES bt esp-tls esp_adc esp_app_format esp_driver_gpio esp_driver_i2c esp_driver_i2s esp_driver_sdmmc
    esp_driver_spi esp_driver_usb_serial_jtag esp_event esp_hw_support esp_netif esp_psram esp_timer esp_wifi
    heap lwip mbedtls nvs_flash sdmmc spi_flash)

file(STRINGS ${ROOT}/version.txt VERSION LIMIT_COUNT 1)
target_compile_definitions(${COMPONENT_LIB} PRIVATE "RECORDER_VERSION=\"${VERSION}\"" "RECORDER_MP3_ENCODER=\"${MP3_TEXT}\"")
if(CONFIG_RECORDER_DEVELOPMENT)
  target_compile_definitions(${COMPONENT_LIB} PRIVATE RECORDER_DEVELOPMENT)
endif()
target_compile_features(${COMPONENT_LIB} PRIVATE cxx_std_20)
# A task of ours has 2 to 16 KB of stack: one function may not take 2 KB of it. A picture on the stack stopped the first
# real board (2026-12-24); the simulator has larger stacks and cannot show that.
set_source_files_properties(${OURS} PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Wshadow;-Werror;-Wframe-larger-than=2000")
