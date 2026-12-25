#ifndef BT_SPI_H
#define BT_SPI_H

#include <stdint.h>
#include "main.h"

typedef struct {
    GPIO_TypeDef *port;
    uint16_t pin;
} bt_cs_t;

typedef struct {
    uint32_t ok;
    uint32_t timeout;
    uint32_t err;
    uint32_t mismatch;
} bt_spi_stats_t;

extern bt_spi_stats_t bt_spi_stats;

// mode 0 to 3 and a SPI_BAUDRATEPRESCALER_x value
HAL_StatusTypeDef bt_spi_init(uint32_t prescaler, uint8_t mode);
void bt_spi_stats_reset(void);

// actual sck in hz for a prescaler
uint32_t bt_spi_sck_hz(uint32_t prescaler);

// sets every cs pin high
void bt_spi_cs_init(void);

// full duplex with cs low for the whole transfer
HAL_StatusTypeDef bt_spi_xfer(const bt_cs_t *cs, const uint8_t *tx, uint8_t *rx, uint16_t len);

// needs a jumper from mosi pc1 to miso pc2 and no device driving miso
// returns number of bad bytes
uint32_t bt_spi_loopback(uint32_t prescaler, uint32_t rounds);

#endif
