#include "bmi323.h"
#include "bt_i2c.h"
#include "bt_config.h"

// i2c reads return 2 dummy bytes first and spi returns 1
#define I2C_DUMMY 2
#define SPI_DUMMY 1
#define MAX_WORDS 8

HAL_StatusTypeDef bmi323_read(const bmi323_t *d, uint8_t reg, uint16_t *out, uint16_t n)
{
    uint8_t rx[2 + 2 * MAX_WORDS + 2];
    uint8_t tx[sizeof(rx)] = {0};
    HAL_StatusTypeDef st;
    uint16_t off;

    if (n == 0 || n > MAX_WORDS) return HAL_ERROR;

    if (d->bus == BMI323_I2C) {
        st = bt_i2c_read(d->i2c_addr, reg, rx, (uint16_t)(I2C_DUMMY + 2 * n));
        off = I2C_DUMMY;
    } else {
        // first byte is addr with read bit then 1 dummy
        tx[0] = (uint8_t)(0x80u | reg);
        st = bt_spi_xfer(&d->cs, tx, rx, (uint16_t)(1 + SPI_DUMMY + 2 * n));
        off = 1 + SPI_DUMMY;
    }
    if (st != HAL_OK) return st;

    for (uint16_t i = 0; i < n; i++) {
        out[i] = (uint16_t)(rx[off + 2 * i] | (rx[off + 2 * i + 1] << 8));
    }
    return HAL_OK;
}

HAL_StatusTypeDef bmi323_write(const bmi323_t *d, uint8_t reg, uint16_t val)
{
    uint8_t buf[3] = { (uint8_t)(reg & 0x7Fu), (uint8_t)(val & 0xFF), (uint8_t)(val >> 8) };
    uint8_t rx[3];

    if (d->bus == BMI323_I2C) return bt_i2c_write(d->i2c_addr, reg, &buf[1], 2);
    return bt_spi_xfer(&d->cs, buf, rx, 3);
}

HAL_StatusTypeDef bmi323_chip_id(const bmi323_t *d, uint16_t *id)
{
    return bmi323_read(d, BMI323_REG_CHIP_ID, id, 1);
}

HAL_StatusTypeDef bmi323_reset(const bmi323_t *d)
{
    uint16_t junk;

    // cs rising edge switches the part from i2c to spi mode
    if (d->bus == BMI323_SPI) (void)bmi323_chip_id(d, &junk);

    HAL_StatusTypeDef st = bmi323_write(d, BMI323_REG_CMD, BMI323_CMD_SOFT_RESET);
    if (st != HAL_OK) return st;
    // datasheet says 1.5 ms
    HAL_Delay(3);

    // reset drops it back to i2c so redo the dummy read
    if (d->bus == BMI323_SPI) (void)bmi323_chip_id(d, &junk);
    return HAL_OK;
}

HAL_StatusTypeDef bmi323_enable(const bmi323_t *d)
{
    HAL_StatusTypeDef st = bmi323_write(d, BMI323_REG_ACC_CONF, BMI323_ACC_CONF_VAL);
    if (st != HAL_OK) return st;
    st = bmi323_write(d, BMI323_REG_GYR_CONF, BMI323_GYR_CONF_VAL);
    if (st != HAL_OK) return st;
    // gyro startup is tens of ms
    HAL_Delay(80);
    return HAL_OK;
}

HAL_StatusTypeDef bmi323_sample(const bmi323_t *d, bmi323_sample_t *s)
{
    uint16_t w[7];
    // acc xyz gyr xyz temp are back to back so one burst
    HAL_StatusTypeDef st = bmi323_read(d, BMI323_REG_ACC_X, w, 7);
    if (st != HAL_OK) return st;
    s->ax = (int16_t)w[0]; s->ay = (int16_t)w[1]; s->az = (int16_t)w[2];
    s->gx = (int16_t)w[3]; s->gy = (int16_t)w[4]; s->gz = (int16_t)w[5];
    s->temp_raw = (int16_t)w[6];
    return HAL_OK;
}

int32_t bmi323_temp_c100(int16_t raw)
{
    // t = raw / 512 + 23
    return ((int32_t)raw * 100) / 512 + 2300;
}
