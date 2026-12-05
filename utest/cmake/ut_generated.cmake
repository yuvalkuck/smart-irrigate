# Headers the firmware generates at configure time (the root CMakeLists.txt and components/hwifi), generated
# here into the build directory. One INTERFACE library per header, so a test sees only the generated headers
# it links (the copies in components/common/include are not committed and may be missing or stale).
#   ut_gen_initiate   default_initiate.h   first-boot defaults (flash, hwifi webserver)
#   ut_gen_gpio       gpio_declaraion.h    board constants (hmodbus, sensor_wind)
#   ut_gen_modtypes   mod_types_gen.h      GET /api/status table (hwifi webserver)
set(UT_GEN_DIR ${CMAKE_BINARY_DIR}/ut_gen)

# default_initiate.h: empty first-boot defaults, a fixed version string
foreach(var INITIATE_WIFI_SSID INITIATE_WIFI_PASSWORD INITIATE_DEVICE_UNIQUE INITIATE_BROKER_URL
        INITIATE_MQTT_CLIENT_USERNAME INITIATE_MQTT_CLIENT_PASSWORD INITIATE_NTP_SERVER
        INITIATE_DEFAULT_LOCALE_TIME_ZONE)
    set(${var} "")
endforeach()
set(CMAKE_PROJECT_VERSION "0.0.0.0")
configure_file(${UT_COMPONENTS}/common/gen/default_initiate.in.h ${UT_GEN_DIR}/initiate/default_initiate.h)
add_library(ut_gen_initiate INTERFACE)
target_include_directories(ut_gen_initiate INTERFACE ${UT_GEN_DIR}/initiate)

# gpio_declaraion.h: the board constants of the firmware board
include(${UT_ROOT}/hardware/boards/firebeetle2_c6.cmake)
configure_file(${UT_COMPONENTS}/common/gen/gpio_declaraion.in.h ${UT_GEN_DIR}/gpio/gpio_declaraion.h @ONLY)
add_library(ut_gen_gpio INTERFACE)
target_include_directories(ut_gen_gpio INTERFACE ${UT_GEN_DIR}/gpio)

# mod_types_gen.h: the real template with a small test table (cmake/mod_types_tables.inc)
# instead of the table gen_mod_types.py builds from protocol/schema/mod_types.yaml
set(FORMAT_VER 1)
file(READ ${CMAKE_CURRENT_LIST_DIR}/mod_types_tables.inc TABLES)
configure_file(${UT_COMPONENTS}/common/gen/mod_types.in.h ${UT_GEN_DIR}/modtypes/mod_types_gen.h @ONLY)
add_library(ut_gen_modtypes INTERFACE)
target_include_directories(ut_gen_modtypes INTERFACE ${UT_GEN_DIR}/modtypes)
