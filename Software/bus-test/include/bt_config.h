#ifndef BT_CONFIG_H
#define BT_CONFIG_H

// bus test config for nucleo-h533re
// pins match the cubemx msp in Electrical/config/NUCLEO-H533RE/bus-test
//
// i2c1  scl pb6  sda pb7
// spi2  sck pb2  mosi pc1  miso pc2
// cs    pc7  (spare cs pc8 pc9)

#include "main.h"

// i2c timing reg from cubemx
// 0x00707CBB is about 100 khz with pclk1 at 32 mhz
#define BT_I2C_TIMING          0x00707CBBu
#define BT_I2C_TIMEOUT_MS      10u
#define BT_I2C_RETRIES         3u

// spi kernel clock is pll1q about 42.7 mhz
// prescaler 32 gives about 1.3 mhz which is safe on jumper wires
#define BT_SPI_PRESCALER       SPI_BAUDRATEPRESCALER_32
#define BT_SPI_TIMEOUT_MS      10u

// i2c pins used for bus recovery
#define BT_I2C_SCL_PORT        GPIOB
#define BT_I2C_SCL_PIN         GPIO_PIN_6
#define BT_I2C_SDA_PORT        GPIOB
#define BT_I2C_SDA_PIN         GPIO_PIN_7

// spi chip selects
#define BT_CS_BMI323_PORT      GPIOC
#define BT_CS_BMI323_PIN       GPIO_PIN_7
#define BT_CS_SPARE1_PORT      GPIOC
#define BT_CS_SPARE1_PIN       GPIO_PIN_8
#define BT_CS_SPARE2_PORT      GPIOC
#define BT_CS_SPARE2_PIN       GPIO_PIN_9

// bmi323 i2c addr 0x68 if sdo low 0x69 if sdo high
#define BT_BMI323_I2C_ADDR     0x68u

// soak test length
#define BT_SOAK_COUNT          2000u

// generic id check table for i2c parts
// add a row per device once the inventory is confirmed
typedef struct {
    const char *name;
    uint8_t addr;        // 7 bit
    uint8_t id_reg;
    uint8_t dummy;       // dummy bytes before data (bmi323 i2c uses 2)
    uint8_t id_mask;
    uint8_t id_value;
} bt_i2c_dev_t;

#define BT_I2C_DEVICES { \
    { "bmi323", BT_BMI323_I2C_ADDR, 0x00, 2, 0xFF, 0x43 }, \
    /* { "part", 0x00, 0x00, 0, 0xFF, 0x00 }, */ \
}

#endif
