// Test table for mod_types_gen.h (cmake/ut_generated.cmake puts it into common/gen/mod_types.in.h).
// One string section and one 32-bit mask section on ENABLE_HW.
inline constexpr Property kNetworkProps[] = {
    {"ssid", "Wi-Fi SSID", "wifi_ssid", Type::String, "", false, true, 1, 32, 0},
    {"password", "Wi-Fi password", "wifi_password", Type::String, "", true, false, 0, 0, 0},
};

inline constexpr Property kHardwareProps[] = {
    {"display", "Display", nullptr, Type::Bool, "false", false, false, 0, 0, 0},
    {"platform", "Sensor platform", nullptr, Type::Bool, "true", false, false, 0, 0, 2},
};

inline constexpr Section sections[] = {
    {"network", "Network", false, nullptr, 0, kNetworkProps, 2},
    {"hardware", "Hardware", true, "enable_hardw", 32, kHardwareProps, 2},
};
