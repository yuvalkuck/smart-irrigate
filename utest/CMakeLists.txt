cmake_minimum_required(VERSION 3.20)
project(unittests LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(googletest GIT_REPOSITORY https://github.com/google/googletest.git GIT_TAG v1.15.2)
# fff is header-only: SOURCE_SUBDIR points at nothing so its own CMakeLists (and bundled old gtest) is not added
FetchContent_Declare(fff GIT_REPOSITORY https://github.com/meekrosoft/fff.git GIT_TAG v1.1 SOURCE_SUBDIR none)
# fmt: the version of managed_components/espressif__fmt (FMT_VERSION 110001), used by hwifi/ap_webserver.cpp
FetchContent_Declare(fmt GIT_REPOSITORY https://github.com/fmtlib/fmt.git GIT_TAG 11.0.1)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest fff fmt)
# fff's repo root also holds an old gtest/ copy, so expose only fff.h
file(COPY ${fff_SOURCE_DIR}/fff.h DESTINATION ${CMAKE_BINARY_DIR}/fff_include)

enable_testing()
include(GoogleTest)

set(UT_ROOT ${CMAKE_CURRENT_LIST_DIR}/..)
cmake_path(NORMAL_PATH UT_ROOT)
set(UT_COMPONENTS ${UT_ROOT}/components)
set(UT_MAIN ${UT_ROOT}/main)
set(UT_MOCKS ${CMAKE_CURRENT_LIST_DIR}/mocks)
set(UT_TESTS ${CMAKE_CURRENT_LIST_DIR}/tests)

include(${CMAKE_CURRENT_LIST_DIR}/cmake/ut_helpers.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/cmake/ut_generated.cmake)

# ---------------------------------------------------------------------------------------------
# Mocks. stubs/ is first in the include path so its ESP-IDF headers shadow the real ones.
# ---------------------------------------------------------------------------------------------
# ESP-IDF API (FreeRTOS, esp_event, nvs, drivers, wifi, http server, board manager) and the headers shared by
# every component (components/common/include: logger.h, common_event.h).
add_library(ut_mocks STATIC stubs/ut_mocks.cpp)
target_include_directories(ut_mocks PUBLIC
        ${CMAKE_CURRENT_LIST_DIR}/stubs
        ${CMAKE_BINARY_DIR}/fff_include
        ${UT_COMPONENTS}/common/include)
# call order checks of app_main/init_flash need more than the default 50 entries (same value in every TU)
target_compile_definitions(ut_mocks PUBLIC FFF_CALL_HISTORY_LEN=1024u)
target_link_libraries(ut_mocks PUBLIC GTest::gtest)

# One library per third-party library: only the tests that link it see its headers and fakes.
add_library(ut_mqtt_mocks STATIC ${UT_MOCKS}/mqtt/mqtt_mocks.cpp)                   # espressif/mqtt
target_include_directories(ut_mqtt_mocks PUBLIC ${UT_MOCKS}/mqtt)
target_link_libraries(ut_mqtt_mocks PUBLIC ut_mocks)

add_library(ut_modbus_mocks STATIC ${UT_MOCKS}/modbus/modbus_mocks.cpp)             # espressif/esp-modbus
target_include_directories(ut_modbus_mocks PUBLIC ${UT_MOCKS}/modbus)
target_link_libraries(ut_modbus_mocks PUBLIC ut_mocks)

add_library(ut_onewire_mocks STATIC ${UT_MOCKS}/onewire/onewire_mocks.cpp)          # espressif/onewire_bus
target_include_directories(ut_onewire_mocks PUBLIC ${UT_MOCKS}/onewire)
target_link_libraries(ut_onewire_mocks PUBLIC ut_mocks)

add_library(ut_ds18b20_mocks STATIC ${UT_MOCKS}/ds18b20/ds18b20_mocks.cpp)          # espressif/ds18b20
target_include_directories(ut_ds18b20_mocks PUBLIC ${UT_MOCKS}/ds18b20)
target_link_libraries(ut_ds18b20_mocks PUBLIC ut_onewire_mocks)

add_library(ut_sht4x_mocks STATIC ${UT_MOCKS}/sht4x/sht4x_mocks.cpp)                # k0i05/esp_sht4x
target_include_directories(ut_sht4x_mocks PUBLIC ${UT_MOCKS}/sht4x)
target_link_libraries(ut_sht4x_mocks PUBLIC ut_mocks)

add_library(ut_bmp5_mocks STATIC ${UT_MOCKS}/bmp5/bmp5_mocks.cpp)                   # components/bmp5api (external)
target_include_directories(ut_bmp5_mocks PUBLIC ${UT_MOCKS}/bmp5 ${UT_COMPONENTS}/bmp5api/1.5.0)
target_link_libraries(ut_bmp5_mocks PUBLIC ut_mocks)

# components/protocol/include/protocol.h cannot be built on the host: header stub of what main/ calls
add_library(ut_protocol_mocks INTERFACE)
target_include_directories(ut_protocol_mocks INTERFACE ${UT_MOCKS}/protocol)

# ---------------------------------------------------------------------------------------------
# Unit tests. Test suites are named <Module>Smoke or <Module>Deep, so
#   ctest -R Smoke      runs the smoke tests only
#   ctest -R Deep       runs the in-depth tests only
# ut_add_module_test() builds the firmware sources of a module into <name>_src and links the test
# executable <name> against it (see cmake/ut_helpers.cmake). A module exports its own headers
# (INCLUDE_DIRECTORIES); a test gets the headers of other modules by linking their *_src.
# A test that #includes the module .cpp (file-scope state, anonymous namespace) lists the include
# directories it needs itself (TEST_INCLUDE_DIRECTORIES).
# ---------------------------------------------------------------------------------------------

# ---- components/ ----------------------------------------------------------------------------
ut_add_module_test(ut_flash
        BASE_DIRECTORY      ${UT_COMPONENTS}/flash
        SOURCES             flash.cpp init_flash.cpp
        INCLUDE_DIRECTORIES include
        LINK_LIBRARIES      ut_gen_initiate
        TEST_SOURCES        ${UT_TESTS}/test_flash.cpp)

ut_add_module_test(ut_ads1115
        BASE_DIRECTORY      ${UT_COMPONENTS}/ads1115
        SOURCES             ads1115.cpp
        INCLUDE_DIRECTORIES include
        TEST_SOURCES        ${UT_TESTS}/test_ads1115.cpp)

ut_add_module_test(ut_hmodbus
        BASE_DIRECTORY           ${UT_COMPONENTS}/hmodbus
        TEST_INCLUDE_DIRECTORIES . include
        LINK_LIBRARIES           ut_modbus_mocks ut_gen_gpio
        TEST_SOURCES             ${UT_TESTS}/test_hmodbus.cpp)

ut_add_module_test(ut_hmqtt
        BASE_DIRECTORY           ${UT_COMPONENTS}/hmqtt
        TEST_INCLUDE_DIRECTORIES . include
        LINK_LIBRARIES           ut_flash_src ut_mqtt_mocks
        TEST_SOURCES             ${UT_TESTS}/test_hmqtt.cpp)

ut_add_module_test(ut_hsntp
        BASE_DIRECTORY      ${UT_COMPONENTS}/hsntp
        SOURCES             hsntp.cpp
        INCLUDE_DIRECTORIES include
        TEST_SOURCES        ${UT_TESTS}/test_hsntp.cpp)

ut_add_module_test(ut_hwifi_sta
        BASE_DIRECTORY           ${UT_COMPONENTS}/hwifi
        TEST_INCLUDE_DIRECTORIES . include
        LINK_LIBRARIES           ut_flash_src
        TEST_SOURCES             ${UT_TESTS}/test_hwifi_sta.cpp)

ut_add_module_test(ut_hwifi_softap
        BASE_DIRECTORY           ${UT_COMPONENTS}/hwifi
        TEST_INCLUDE_DIRECTORIES . include
        TEST_SOURCES             ${UT_TESTS}/test_hwifi_softap.cpp)

ut_add_module_test(ut_hwifi_webserver
        BASE_DIRECTORY           ${UT_COMPONENTS}/hwifi
        TEST_INCLUDE_DIRECTORIES . include
        LINK_LIBRARIES           ut_flash_src ut_gen_initiate ut_gen_modtypes fmt::fmt
        TEST_SOURCES             ${UT_TESTS}/test_hwifi_webserver.cpp)

# ---- components/telemetry: one test per sensor (each .cpp has its own file-scope driver state) ----
# sensor_concept.h (every sensor header) includes onewire_bus.h, so every sensor test links ut_onewire_mocks.
set(UT_TELEMETRY_BASE ${UT_COMPONENTS}/telemetry)

ut_add_module_test(ut_sensor_sht4x
        BASE_DIRECTORY           ${UT_TELEMETRY_BASE}
        TEST_INCLUDE_DIRECTORIES src inc
        LINK_LIBRARIES           ut_sht4x_mocks ut_onewire_mocks
        TEST_SOURCES             ${UT_TESTS}/test_sensor_sht4x.cpp)

ut_add_module_test(ut_sensor_bmp5xx
        BASE_DIRECTORY           ${UT_TELEMETRY_BASE}
        TEST_INCLUDE_DIRECTORIES src inc
        LINK_LIBRARIES           ut_bmp5_mocks ut_onewire_mocks
        TEST_SOURCES             ${UT_TESTS}/test_sensor_bmp5xx.cpp)

ut_add_module_test(ut_sensor_ds18b20
        BASE_DIRECTORY           ${UT_TELEMETRY_BASE}
        TEST_INCLUDE_DIRECTORIES src inc
        LINK_LIBRARIES           ut_ds18b20_mocks ut_onewire_mocks
        TEST_SOURCES             ${UT_TESTS}/test_sensor_ds18b20.cpp)

ut_add_module_test(ut_sensor_xdb401
        BASE_DIRECTORY           ${UT_TELEMETRY_BASE}
        TEST_INCLUDE_DIRECTORIES src inc
        LINK_LIBRARIES           ut_onewire_mocks
        TEST_SOURCES             ${UT_TESTS}/test_sensor_xdb401.cpp)

ut_add_module_test(ut_sensor_wind
        BASE_DIRECTORY           ${UT_TELEMETRY_BASE}
        TEST_INCLUDE_DIRECTORIES src inc
        LINK_LIBRARIES           ut_onewire_mocks ut_gen_gpio
        TEST_SOURCES             ${UT_TESTS}/test_sensor_wind.cpp)

ut_add_module_test(ut_sensor_board_temp
        BASE_DIRECTORY           ${UT_TELEMETRY_BASE}
        TEST_INCLUDE_DIRECTORIES src inc
        LINK_LIBRARIES           ut_ads1115_src ut_onewire_mocks
        TEST_SOURCES             ${UT_TESTS}/test_sensor_board_temp.cpp)

# sensor_platform.h needs platform_modbus.h (protocol, header only) and hmodbus.h (the Modbus read, faked in the test)
ut_add_module_test(ut_sensor_platform
        BASE_DIRECTORY           ${UT_TELEMETRY_BASE}
        TEST_INCLUDE_DIRECTORIES src inc ${UT_COMPONENTS}/protocol/include ${UT_COMPONENTS}/hmodbus/include
        LINK_LIBRARIES           ut_flash_src ut_onewire_mocks
        TEST_SOURCES             ${UT_TESTS}/test_sensor_platform.cpp)

# the sensor classes are test doubles in this test, so it needs their headers only
ut_add_module_test(ut_telemetry
        BASE_DIRECTORY           ${UT_TELEMETRY_BASE}
        TEST_INCLUDE_DIRECTORIES . include inc ${UT_COMPONENTS}/protocol/include
        LINK_LIBRARIES           ut_ads1115_src ut_onewire_mocks
        TEST_SOURCES             ${UT_TESTS}/test_telemetry.cpp)

# ---- main/ ----------------------------------------------------------------------------------
ut_add_module_test(ut_main_event_handler
        BASE_DIRECTORY           ${UT_MAIN}
        TEST_INCLUDE_DIRECTORIES . ${UT_COMPONENTS}/hmqtt/include
        LINK_LIBRARIES           ut_flash_src ut_protocol_mocks
        TEST_SOURCES             ${UT_TESTS}/test_main_event_handler.cpp)

ut_add_module_test(ut_main_entrypoint
        BASE_DIRECTORY           ${UT_MAIN}
        TEST_INCLUDE_DIRECTORIES . ${UT_COMPONENTS}/hwifi/include ${UT_COMPONENTS}/hmqtt/include
                                 ${UT_COMPONENTS}/hsntp/include ${UT_COMPONENTS}/hmodbus/include
                                 ${UT_COMPONENTS}/telemetry/include
        LINK_LIBRARIES           ut_flash_src ut_protocol_mocks ut_onewire_mocks
        TEST_SOURCES             ${UT_TESTS}/test_main_entrypoint.cpp)

# ---- platform/sensor (STM32C011): stub only, not implemented yet. Its HAL stubs go in stubs/stm32/. ----
# ut_add_module_test(ut_platform_sensor
#         BASE_DIRECTORY           ${UT_ROOT}/platform/sensor
#         SOURCES                  Core/Src/<module>.c
#         INCLUDE_DIRECTORIES      Core/Inc
#         TEST_INCLUDE_DIRECTORIES ${CMAKE_CURRENT_LIST_DIR}/stubs/stm32
#         TEST_SOURCES             ${UT_TESTS}/test_platform_sensor.cpp)

# One target that builds every unit test executable above: cmake --build build/UnitTest --target unittests
get_property(UT_TEST_TARGETS GLOBAL PROPERTY UT_TEST_TARGETS)
add_custom_target(${PROJECT_NAME} DEPENDS ${UT_TEST_TARGETS})
