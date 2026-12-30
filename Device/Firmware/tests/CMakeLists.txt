# Host build: tests and simulator. Needs no device library.
cmake_minimum_required(VERSION 3.22)
project(recorder_host CXX C)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()
set(SANITIZE "address,undefined" CACHE STRING "Sanitizers, or empty")
get_filename_component(ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
if(SANITIZE)
  add_compile_options(-fsanitize=${SANITIZE} -fno-sanitize-recover=all -fno-omit-frame-pointer)
  add_link_options(-fsanitize=${SANITIZE})
endif()

# Other people's code: the same sanitizers, but not our warning level.
file(GLOB_RECURSE OUTSIDE CONFIGURE_DEPENDS ${ROOT}/third_party/*.c)
add_library(outside STATIC ${OUTSIDE})
target_compile_options(outside PRIVATE -w -fexceptions)  # a simulated power cut leaves FatFs by an exception

if(APPLE)
  add_link_options(-Wl,-no_warn_duplicate_libraries)   # the parts name each other, so CMake lists some twice
endif()
file(GLOB_RECURSE SHARED CONFIGURE_DEPENDS ${ROOT}/core/*.cpp ${ROOT}/services/*.cpp
     ${ROOT}/boards/waveshare_154/logic/*.cpp)
file(GLOB_RECURSE TESTS CONFIGURE_DEPENDS ${ROOT}/tests/*.cpp)
list(FILTER TESTS EXCLUDE REGEX "/tests/(budget|busy|soak|contract|fuzz|online|faults|support|device|fixtures|glue)/")  # programs with their own main, see the end
add_library(shared STATIC ${SHARED})
target_include_directories(shared PUBLIC ${ROOT})
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${ROOT}/version.txt)
file(STRINGS ${ROOT}/version.txt VERSION LIMIT_COUNT 1)
target_compile_definitions(shared PUBLIC "RECORDER_VERSION=\"${VERSION}\"")
# Without -Wsign-conversion: indexes and byte arithmetic would need hundreds of casts that hide more than they show.
target_compile_options(shared PUBLIC -Wall -Wextra -Wshadow -Wconversion -Wno-sign-conversion -Werror)
target_link_libraries(shared PUBLIC outside)
add_executable(tests ${TESTS})
target_link_libraries(tests PRIVATE shared)

# The layer that calls ESP-IDF, against a stand-in (tests/glue/fake_idf.h). Every header it includes becomes one line here.
file(GLOB GLUE CONFIGURE_DEPENDS ${ROOT}/tests/glue/*_test.cpp)
foreach(PART audio bluetooth bus buttons cable card clock panel power)
  list(APPEND GLUE ${ROOT}/boards/waveshare_154/idf/${PART}.cpp)
endforeach()
foreach(HEADER driver/gpio driver/i2c_master driver/i2s_std driver/rtc_io driver/sdmmc_host driver/spi_master driver/usb_serial_jtag driver/usb_serial_jtag_vfs
        esp_adc/adc_cali_scheme esp_adc/adc_oneshot esp_attr esp_flash esp_memory_utils esp_private/startup_internal esp_psram esp_sleep
        esp_system esp_timer freertos/FreeRTOS freertos/semphr freertos/task hal/gpio_ll hal/rtc_io_ll host/ble_hs host/ble_store
        host/util/util nimble/nimble_port nimble/nimble_port_freertos nvs sd_protocol_defs sdmmc_cmd services/gap/ble_svc_gap
        services/gatt/ble_svc_gatt soc/gpio_sig_map)
  file(CONFIGURE OUTPUT ${CMAKE_BINARY_DIR}/fake_idf/${HEADER}.h CONTENT "#include \"tests/glue/fake_idf.h\"\n")
endforeach()
add_executable(glue_tests ${GLUE} ${ROOT}/tests/main.cpp)
target_include_directories(glue_tests BEFORE PRIVATE ${CMAKE_BINARY_DIR}/fake_idf)
set_source_files_properties(${GLUE} PROPERTIES COMPILE_OPTIONS "-Wno-conversion;-Wno-shorten-64-to-32;-Wno-shadow;-Wno-missing-field-initializers;-Wno-missing-braces;-Wno-c99-designator;-Wno-unused-lambda-capture")   # the warnings of the firmware build count here
target_link_libraries(glue_tests PRIVATE shared)

# The links to the Ideas app: a simulated radio, the server the contract clients talk to, and long random input.
file(GLOB SIM CONFIGURE_DEPENDS ${ROOT}/boards/sim/*.cpp)
add_library(sim_links STATIC ${SIM})
target_link_libraries(sim_links PUBLIC shared)
target_link_libraries(tests PRIVATE sim_links)
add_executable(contract_server ${ROOT}/tests/contract/server_main.cpp)
target_link_libraries(contract_server PRIVATE sim_links)
add_executable(fuzz ${ROOT}/tests/fuzz/fuzz_main.cpp)
target_link_libraries(fuzz PRIVATE sim_links)
# Writes all sounds as WAV files: build-host/sounds <folder>
add_executable(sounds ${ROOT}/tools/sounds_main.cpp)
target_link_libraries(sounds PRIVATE shared)

# Runs the online services against the stand-in servers of tests/online/run.py.
add_executable(online_driver ${ROOT}/tests/online/driver.cpp)
target_link_libraries(online_driver PRIVATE shared)

# The application itself, the same files as in the device's image, with diagnostics.
file(GLOB APP CONFIGURE_DEPENDS ${ROOT}/app/*.cpp)
add_library(app STATIC ${APP})
target_compile_definitions(app PUBLIC RECORDER_DEVELOPMENT)
target_link_libraries(app PUBLIC shared)

# The note library on a simulated card, checked by a file system reader of its own.
add_library(card_checks STATIC ${ROOT}/tests/support/card_check.cpp ${ROOT}/tests/support/cuts.cpp)
target_link_libraries(card_checks PUBLIC sim_links)
target_link_libraries(tests PRIVATE card_checks)
# Power cuts at every sector write: build-host/faults --out faults.json
file(GLOB FAULTS CONFIGURE_DEPENDS ${ROOT}/tests/faults/*.cpp)
add_executable(faults ${FAULTS})
target_link_libraries(faults PRIVATE card_checks)

# The whole device on the simulated board.
add_library(device_kit STATIC ${ROOT}/tests/device/kit.cpp ${ROOT}/tools/sim/script.cpp)
target_link_libraries(device_kit PUBLIC app sim_links card_checks)
file(GLOB DEVICE_TESTS CONFIGURE_DEPENDS ${ROOT}/tests/device/*_test.cpp ${ROOT}/boards/stub/*.cpp)
add_executable(device_tests ${DEVICE_TESTS} ${ROOT}/tests/main.cpp)
target_link_libraries(device_tests PRIVATE device_kit)
add_executable(budget ${ROOT}/tests/budget/main.cpp)
target_link_libraries(budget PRIVATE device_kit)
add_executable(many ${ROOT}/tests/budget/many.cpp)
target_link_libraries(many PRIVATE device_kit)
add_executable(busy ${ROOT}/tests/busy/main.cpp)
target_link_libraries(busy PRIVATE device_kit)
add_executable(soak ${ROOT}/tests/soak/main.cpp)
target_link_libraries(soak PRIVATE device_kit)
add_executable(captures ${ROOT}/tools/sim/captures.cpp)
target_link_libraries(captures PRIVATE device_kit)
if(APPLE)
  enable_language(OBJCXX)
  add_executable(recorder_sim ${ROOT}/tools/sim/main.cpp ${ROOT}/tools/sim/window.mm)
  # Off for this file only: AppKit's own macros and types (CGFloat, NSInteger) trip the first two, and the third is about
  # drawing calls that still work and whose successors need a newer macOS.
  set_source_files_properties(${ROOT}/tools/sim/window.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc;-Wno-shadow;-Wno-conversion;-Wno-deprecated-declarations")
  target_link_libraries(recorder_sim PRIVATE device_kit "-framework AppKit")
endif()
