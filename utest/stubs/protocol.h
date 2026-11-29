// Host stub of components/protocol/include/protocol.h: only what main/ calls.
// The real header needs the ESP-IDF partition types (ConfigurationContainer) that TESTER removes.
#pragma once
#include <stdint.h>

bool setConfiguration(const char* buff, uint16_t length);
