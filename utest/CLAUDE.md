# utest/

Host-native unit tests (GoogleTest + fff fake functions) for `main/` and `components/`. They are not part of
the firmware build and never use the ESP-IDF toolchain: the code under test is compiled with the host
compiler against stub headers.

```bash
cmake --preset UnitTest                      # = cmake -S . -B build/UnitTest -G Ninja -DBUILD_UTEST=ON
cmake --build --preset UnitTest              # target "unittests" builds every test executable
ctest --test-dir build/UnitTest/utest        # add -R Smoke or -R Deep to select a suite kind
```

The root `CMakeLists.txt` adds only this directory when `BUILD_UTEST=ON` and returns before ESP-IDF is
loaded. In CLion use a CMake profile with the default (host) toolchain, not the `ESP-IDF` one.

## Layout

- `CMakeLists.txt`: one `ut_add_module_test()` per module and one `ut_add_mock_library()` per mock library.
- `cmake/ut_helpers.cmake`: defines both functions and documents their arguments.
- `cmake/ut_generated.cmake`: generates the headers the firmware generates at configure time, into the build
  directory: `default_initiate.h`, `gpio_declaraion.h`, `mod_types_gen.h` (test table `cmake/mod_types_tables.inc`).
  Each is an INTERFACE library (`ut_gen_*`), linked only by the tests that need it.
- `stubs/`: host versions of the ESP-IDF headers (FreeRTOS, esp_event, nvs, drivers, wifi, http server, board
  manager) and `ut_mocks.h/.cpp`: their fff fakes, the NVS / board manager / event post simulations, the mock
  clock (`ut::ticks`), `ut::LoopExit`, `ut::callPos()` and the fixture `UtTest` (calls `ut::resetAll()`).
  `ESP_ERROR_CHECK` and `configASSERT` throw (`ut::EspErrorCheck`, `ut::AssertFailed`) instead of aborting.
- `mocks/<lib>/`: one mock library per third-party library (mqtt, modbus, onewire, ds18b20, sht4x, bmp5;
  protocol is a header stub). Header stub, `<lib>_mocks.h/.cpp` and `ut::reset<Lib>Mocks()`. A test links the
  library, includes `<lib>_mocks.h` and calls the reset in its fixture. Do not put a vendor header in `stubs/`.
  Declare a mock library with `ut_add_mock_library(ut_<lib>_mocks)`; it links `ut_mocks` unless
  `LINK_LIBRARIES` is given.
- `tests/test_<module>.cpp`: suites are named `<Module>Smoke` and `<Module>Deep`.
- `stubs/stm32/`: empty placeholder for the HAL stubs of `platform/sensor` (STM32C011). Its target in
  `CMakeLists.txt` is commented out, not implemented yet.

## Rules for new tests

- Encapsulate: a module exports only its own headers (`INCLUDE_DIRECTORIES`); a test gets another module's
  headers by linking its `*_src` library or with `TEST_INCLUDE_DIRECTORIES`. Do not add include directories to
  `ut_mocks`; it only carries the stubs, fff and `components/common/include`.
- Code with file-scope state or an anonymous namespace: the test `#include`s the module `.cpp` (no `SOURCES`).
- To leave a `[[noreturn]]` loop, set `ut::delayCallsBeforeExit` and catch `ut::LoopExit`.
- Excluded: `components/protocol` and `components/common` (declarations), `components/bmp5api` (external
  library, only its header is used), `components/gen_bmgr_codes` (generated), `*.in.h` (CMake templates),
  `platform/isetup` (Android, JUnit 4 under `app/src/test`).
