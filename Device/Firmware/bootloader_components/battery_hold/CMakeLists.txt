get_filename_component(ROOT "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
idf_component_register(SRCS "hooks.c" PRIV_INCLUDE_DIRS "${ROOT}" PRIV_REQUIRES hal soc esp_hal_gpio)
