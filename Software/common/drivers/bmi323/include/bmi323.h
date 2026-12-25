#ifndef BMI323_H
#define BMI323_H

// minimal bmi323 driver for bring up
// regs are 16 bit little endian
// values cross checked with boschsensortec/BMI323_SensorAPI

#include <stdint.h>
#include "main.h"
#include "bt_spi.h"

#define BMI323_REG_CHIP_ID     0x00
#define BMI323_REG_ERR         0x01
#define BMI323_REG_STATUS      0x02
#define BMI323_REG_ACC_X       0x03
#define BMI323_REG_GYR_X       0x06
#define BMI323_REG_TEMP        0x09
#define BMI323_REG_ACC_CONF    0x20
#define BMI323_REG_GYR_CONF    0x21
#define BMI323_REG_CMD         0x7E

#define BMI323_CHIP_ID         0x43
#define BMI323_CMD_SOFT_RESET  0xDEAF

// normal mode 100 hz 8 g
#define BMI323_ACC_CONF_VAL    0x4028
// normal mode 100 hz 2000 dps
#define BMI323_GYR_CONF_VAL    0x4048

#define BMI323_LSB_PER_G       4096   // at 8 g
#define BMI323_LSB_PER_DPS_X10 164    // 16.4 lsb per dps at 2000 dps

typedef enum { BMI323_I2C, BMI323_SPI } bmi323_bus_t;

typedef struct {
    bmi323_bus_t bus;
    uint8_t i2c_addr;
    bt_cs_t cs;
} bmi323_t;

typedef struct {
    int16_t ax, ay, az;
    int16_t gx, gy, gz;
    int16_t temp_raw;
} bmi323_sample_t;

HAL_StatusTypeDef bmi323_read(const bmi323_t *d, uint8_t reg, uint16_t *out, uint16_t n);
HAL_StatusTypeDef bmi323_write(const bmi323_t *d, uint8_t reg, uint16_t val);

// dummy read for spi then soft reset then id check
HAL_StatusTypeDef bmi323_reset(const bmi323_t *d);
HAL_StatusTypeDef bmi323_chip_id(const bmi323_t *d, uint16_t *id);
HAL_StatusTypeDef bmi323_enable(const bmi323_t *d);
HAL_StatusTypeDef bmi323_sample(const bmi323_t *d, bmi323_sample_t *s);

// temp in hundredths of a degree c
int32_t bmi323_temp_c100(int16_t raw);

#endif
