// components/ads1115: through the public API against a simulated ADS1115 behind the I2C mocks.
#include "ut_mocks.h"
#include "ads1115.h"

namespace {

// register model of the ADS1115: pointer register, config and conversion registers
struct Ads1115Sim {
    uint16_t config = 0x8583;     // power-on default, OS bit set (idle)
    int16_t conversion = 0;
    int busyReads = 2;            // config reads that answer "busy" after a conversion start
    int busyLeft = 0;
    bool neverReady = false;
    uint16_t lastStartConfig = 0;
    int starts = 0;
};
Ads1115Sim sim;
i2c_master_dev_handle_t const kDev = reinterpret_cast<i2c_master_dev_handle_t>(0x1115);
i2c_master_bus_handle_t const kBus = reinterpret_cast<i2c_master_bus_handle_t>(0xB05);

esp_err_t addDevice(i2c_master_bus_handle_t, const i2c_device_config_t*, i2c_master_dev_handle_t* out) {
    *out = kDev;
    return ESP_OK;
}

esp_err_t transmit(i2c_master_dev_handle_t, const uint8_t* data, size_t size, int) {
    if (size == 3 && data[0] == 0x01) {
        sim.lastStartConfig = static_cast<uint16_t>(data[1] << 8 | data[2]);
        sim.config = sim.lastStartConfig & 0x7FFF; // OS reads 0 while converting
        sim.busyLeft = sim.busyReads;
        ++sim.starts;
    }
    return ESP_OK;
}

esp_err_t transmitReceive(i2c_master_dev_handle_t, const uint8_t* w, size_t, uint8_t* r, size_t rs, int) {
    uint16_t value = 0;
    if (w[0] == 0x01) {
        if (!sim.neverReady && sim.busyLeft-- <= 0) sim.config |= 0x8000;
        value = sim.config;
    } else if (w[0] == 0x00) {
        value = static_cast<uint16_t>(sim.conversion);
    }
    if (rs >= 2) {
        r[0] = static_cast<uint8_t>(value >> 8);
        r[1] = static_cast<uint8_t>(value & 0xFF);
    }
    return ESP_OK;
}

class Ads1115Test : public UtTest {
protected:
    void SetUp() override {
        UtTest::SetUp();
        sim = Ads1115Sim{};
        i2c_master_bus_add_device_fake.custom_fake = addDevice;
        i2c_master_transmit_fake.custom_fake = transmit;
        i2c_master_transmit_receive_fake.custom_fake = transmitReceive;
    }
    Ads1115 adc;
};

} // namespace

using Ads1115Smoke = Ads1115Test;
using Ads1115Deep = Ads1115Test;

TEST_F(Ads1115Smoke, InitProbesAndAddsDevice) {
    EXPECT_EQ(adc.init(kBus), ESP_OK);
    EXPECT_EQ(i2c_master_probe_fake.arg0_val, kBus);
    EXPECT_EQ(i2c_master_probe_fake.arg1_val, Ads1115::AddressGnd);
    ASSERT_EQ(i2c_master_bus_add_device_fake.call_count, 1u);
}

TEST_F(Ads1115Smoke, ReadsMilliVolts) {
    ASSERT_EQ(adc.init(kBus), ESP_OK);
    sim.conversion = 16384; // half of +2.048 V full scale
    float mv = 0;
    EXPECT_EQ(adc.readMilliVolts(Ads1115::Channel::Ain2, mv), ESP_OK);
    EXPECT_FLOAT_EQ(mv, 1024.0f);
}

TEST_F(Ads1115Deep, InitUsesGivenAddressAnd400kHz) {
    static i2c_device_config_t seen;
    i2c_master_bus_add_device_fake.custom_fake = [](i2c_master_bus_handle_t, const i2c_device_config_t* c,
                                                    i2c_master_dev_handle_t* out) -> esp_err_t {
        seen = *c; // the config is a stack object of init()
        *out = kDev;
        return ESP_OK;
    };
    ASSERT_EQ(adc.init(kBus, 0x49), ESP_OK);
    EXPECT_EQ(i2c_master_probe_fake.arg1_val, 0x49);
    EXPECT_EQ(seen.device_address, 0x49);
    EXPECT_EQ(seen.dev_addr_length, I2C_ADDR_BIT_LEN_7);
    EXPECT_EQ(seen.scl_speed_hz, 400000u);
}

TEST_F(Ads1115Deep, InitNoDevice) {
    i2c_master_probe_fake.return_val = ESP_ERR_NOT_FOUND;
    EXPECT_EQ(adc.init(kBus), ESP_ERR_NOT_FOUND);
    EXPECT_EQ(i2c_master_bus_add_device_fake.call_count, 0u);
    EXPECT_TRUE(ut::logged("no device at 0x48", 'E'));
}

TEST_F(Ads1115Deep, InitAddDeviceFailureLeavesNoDevice) {
    i2c_master_bus_add_device_fake.custom_fake = nullptr;
    i2c_master_bus_add_device_fake.return_val = ESP_ERR_NO_MEM;
    EXPECT_EQ(adc.init(kBus), ESP_ERR_NO_MEM);
    float mv;
    EXPECT_EQ(adc.readMilliVolts(Ads1115::Channel::Ain0, mv), ESP_ERR_INVALID_STATE);
}

TEST_F(Ads1115Deep, ReadWithoutInitIsInvalidState) {
    float mv;
    EXPECT_EQ(adc.readMilliVolts(Ads1115::Channel::Ain0, mv), ESP_ERR_INVALID_STATE);
    EXPECT_EQ(i2c_master_transmit_fake.call_count, 0u);
}

TEST_F(Ads1115Deep, StartConfigFields) {
    ASSERT_EQ(adc.init(kBus), ESP_OK);
    float mv;
    ASSERT_EQ(adc.readMilliVolts(Ads1115::Channel::Ain3, mv), ESP_OK);
    // OS=1, MUX=111 (AIN3/GND), PGA=010 (2.048 V), MODE=1, DR=100 (128 SPS), COMP_QUE=11
    EXPECT_EQ(sim.lastStartConfig, (1u << 15) | (7u << 12) | (2u << 9) | (1u << 8) | (4u << 5) | 3u);
}

TEST_F(Ads1115Deep, ChannelMuxValues) {
    ASSERT_EQ(adc.init(kBus), ESP_OK);
    float mv;
    const Ads1115::Channel channels[] = {Ads1115::Channel::Ain0, Ads1115::Channel::Ain1, Ads1115::Channel::Ain2,
                                         Ads1115::Channel::Ain3};
    for (unsigned i = 0; i < 4; ++i) {
        ASSERT_EQ(adc.readMilliVolts(channels[i], mv), ESP_OK);
        EXPECT_EQ((sim.lastStartConfig >> 12) & 0x7, 4u + i);
    }
}

TEST_F(Ads1115Deep, NegativeReading) {
    ASSERT_EQ(adc.init(kBus), ESP_OK);
    sim.conversion = -32768;
    float mv = 0;
    ASSERT_EQ(adc.readMilliVolts(Ads1115::Channel::Ain0, mv), ESP_OK);
    EXPECT_FLOAT_EQ(mv, -2048.0f);
}

TEST_F(Ads1115Deep, WaitsUntilConversionDone) {
    ASSERT_EQ(adc.init(kBus), ESP_OK);
    sim.busyReads = 3;
    float mv;
    ASSERT_EQ(adc.readMilliVolts(Ads1115::Channel::Ain0, mv), ESP_OK);
    EXPECT_EQ(vTaskDelay_fake.call_count, 4u); // 3 busy reads, then ready
}

TEST_F(Ads1115Deep, ConversionTimeout) {
    ASSERT_EQ(adc.init(kBus), ESP_OK);
    sim.neverReady = true;
    float mv = 123;
    EXPECT_EQ(adc.readMilliVolts(Ads1115::Channel::Ain0, mv), ESP_ERR_TIMEOUT);
    EXPECT_FLOAT_EQ(mv, 123);
    // 50 ms at CONFIG_FREERTOS_HZ 100 is 5 ticks of 1 tick each
    EXPECT_EQ(vTaskDelay_fake.call_count, 5u);
}

TEST_F(Ads1115Deep, StartTransmitError) {
    ASSERT_EQ(adc.init(kBus), ESP_OK);
    i2c_master_transmit_fake.custom_fake = nullptr;
    i2c_master_transmit_fake.return_val = ESP_ERR_TIMEOUT;
    float mv;
    EXPECT_EQ(adc.readMilliVolts(Ads1115::Channel::Ain0, mv), ESP_ERR_TIMEOUT);
    EXPECT_EQ(i2c_master_transmit_receive_fake.call_count, 0u);
}

TEST_F(Ads1115Deep, StatusReadError) {
    ASSERT_EQ(adc.init(kBus), ESP_OK);
    i2c_master_transmit_receive_fake.custom_fake = nullptr;
    i2c_master_transmit_receive_fake.return_val = ESP_FAIL;
    float mv;
    EXPECT_EQ(adc.readMilliVolts(Ads1115::Channel::Ain0, mv), ESP_FAIL);
    EXPECT_EQ(i2c_master_transmit_receive_fake.call_count, 1u);
}

TEST_F(Ads1115Deep, ConversionReadError) {
    ASSERT_EQ(adc.init(kBus), ESP_OK);
    sim.busyReads = 0;
    i2c_master_transmit_receive_fake.custom_fake = [](i2c_master_dev_handle_t d, const uint8_t* w, size_t ws,
                                                      uint8_t* r, size_t rs, int t) -> esp_err_t {
        if (w[0] == 0x00) return ESP_ERR_INVALID_CRC;
        return transmitReceive(d, w, ws, r, rs, t);
    };
    float mv;
    EXPECT_EQ(adc.readMilliVolts(Ads1115::Channel::Ain0, mv), ESP_ERR_INVALID_CRC);
}
