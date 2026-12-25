#ifndef BT_I2C_H
#define BT_I2C_H

#include <stdint.h>
#include "main.h"

typedef struct {
    uint32_t ok;
    uint32_t nack;
    uint32_t timeout;
    uint32_t bus_err;
    uint32_t arlo;
    uint32_t other;
    uint32_t recoveries;
} bt_i2c_stats_t;

extern bt_i2c_stats_t bt_i2c_stats;

HAL_StatusTypeDef bt_i2c_init(void);
void bt_i2c_stats_reset(void);

// returns 1 if scl and sda both read high with i2c off
int bt_i2c_lines_idle(int *scl, int *sda);

// toggles scl up to 9 times then sends a stop then reinits
int bt_i2c_recover(void);

// fills found[] with 7 bit addrs and returns count
int bt_i2c_scan(uint8_t *found, int max);

// reg reads and writes with retry and auto recovery
HAL_StatusTypeDef bt_i2c_read(uint8_t addr, uint8_t reg, uint8_t *buf, uint16_t len);
HAL_StatusTypeDef bt_i2c_write(uint8_t addr, uint8_t reg, const uint8_t *buf, uint16_t len);

const char *bt_i2c_err_str(uint32_t err);

#endif
