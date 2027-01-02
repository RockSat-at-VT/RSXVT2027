#include "bt_spi.h"
#include "bt_config.h"
#include <string.h>
#include <stdio.h>

// handle lives in cubemx core main.c
extern SPI_HandleTypeDef hspi2;

bt_spi_stats_t bt_spi_stats;

void bt_spi_stats_reset(void)
{
    memset(&bt_spi_stats, 0, sizeof(bt_spi_stats));
}

HAL_StatusTypeDef bt_spi_init(uint32_t prescaler, uint8_t mode)
{
    if (hspi2.Instance != NULL) HAL_SPI_DeInit(&hspi2);

    hspi2.Instance = SPI2;
    hspi2.Init.Mode = SPI_MODE_MASTER;
    hspi2.Init.Direction = SPI_DIRECTION_2LINES;
    // cubemx has 4 bit set which is wrong for every real part
    hspi2.Init.DataSize = SPI_DATASIZE_8BIT;
    hspi2.Init.CLKPolarity = (mode & 2u) ? SPI_POLARITY_HIGH : SPI_POLARITY_LOW;
    hspi2.Init.CLKPhase = (mode & 1u) ? SPI_PHASE_2EDGE : SPI_PHASE_1EDGE;
    hspi2.Init.NSS = SPI_NSS_SOFT;
    hspi2.Init.BaudRatePrescaler = prescaler;
    hspi2.Init.FirstBit = SPI_FIRSTBIT_MSB;
    hspi2.Init.TIMode = SPI_TIMODE_DISABLE;
    hspi2.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
    hspi2.Init.CRCPolynomial = 0x7;
    hspi2.Init.NSSPMode = SPI_NSS_PULSE_DISABLE;
    hspi2.Init.NSSPolarity = SPI_NSS_POLARITY_LOW;
    hspi2.Init.FifoThreshold = SPI_FIFO_THRESHOLD_01DATA;
    hspi2.Init.MasterSSIdleness = SPI_MASTER_SS_IDLENESS_00CYCLE;
    hspi2.Init.MasterInterDataIdleness = SPI_MASTER_INTERDATA_IDLENESS_00CYCLE;
    hspi2.Init.MasterReceiverAutoSusp = SPI_MASTER_RX_AUTOSUSP_DISABLE;
    // keep sck driven between transfers so it doesnt float
    hspi2.Init.MasterKeepIOState = SPI_MASTER_KEEP_IO_STATE_ENABLE;
    hspi2.Init.IOSwap = SPI_IO_SWAP_DISABLE;
    hspi2.Init.ReadyMasterManagement = SPI_RDY_MASTER_MANAGEMENT_INTERNALLY;
    hspi2.Init.ReadyPolarity = SPI_RDY_POLARITY_HIGH;
    return HAL_SPI_Init(&hspi2);
}

uint32_t bt_spi_sck_hz(uint32_t prescaler)
{
    uint32_t k = HAL_RCCEx_GetPeriphCLKFreq(RCC_PERIPHCLK_SPI2);
    uint32_t div = 2u << (prescaler >> SPI_CFG1_MBR_Pos);
    return k / div;
}

void bt_spi_cs_init(void)
{
    GPIO_InitTypeDef g = {0};
    __HAL_RCC_GPIOC_CLK_ENABLE();
    g.Pin = BT_CS_BMI323_PIN | BT_CS_SPARE1_PIN | BT_CS_SPARE2_PIN;
    g.Mode = GPIO_MODE_OUTPUT_PP;
    g.Pull = GPIO_NOPULL;
    g.Speed = GPIO_SPEED_FREQ_LOW;
    // high before switching to output so no glitch
    HAL_GPIO_WritePin(GPIOC, g.Pin, GPIO_PIN_SET);
    HAL_GPIO_Init(GPIOC, &g);
}

HAL_StatusTypeDef bt_spi_xfer(const bt_cs_t *cs, const uint8_t *tx, uint8_t *rx, uint16_t len)
{
    if (cs) HAL_GPIO_WritePin(cs->port, cs->pin, GPIO_PIN_RESET);
    HAL_StatusTypeDef st = HAL_SPI_TransmitReceive(&hspi2, (uint8_t *)tx, rx, len, BT_SPI_TIMEOUT_MS);
    if (cs) HAL_GPIO_WritePin(cs->port, cs->pin, GPIO_PIN_SET);

    if (st == HAL_OK) {
        bt_spi_stats.ok++;
    } else {
        if (st == HAL_TIMEOUT) bt_spi_stats.timeout++;
        else bt_spi_stats.err++;
        // spi has no bus to unstick so just reset the peripheral
        HAL_SPI_Abort(&hspi2);
    }
    return st;
}

uint32_t bt_spi_loopback(uint32_t prescaler, uint32_t rounds)
{
    static uint8_t tx[64], rx[64];
    uint32_t bad = 0;

    if (bt_spi_init(prescaler, 0) != HAL_OK) return rounds * sizeof(tx);

    for (uint32_t r = 0; r < rounds; r++) {
        // walking ones then counter then alternating bits
        for (uint32_t i = 0; i < sizeof(tx); i++) {
            switch (r % 3) {
            case 0: tx[i] = (uint8_t)(1u << (i & 7)); break;
            case 1: tx[i] = (uint8_t)(i + r); break;
            default: tx[i] = (i & 1) ? 0xAA : 0x55; break;
            }
        }
        memset(rx, 0, sizeof(rx));
        if (bt_spi_xfer(NULL, tx, rx, sizeof(tx)) != HAL_OK) {
            bad += sizeof(tx);
            continue;
        }
        int round_bad = 0;
        for (uint32_t i = 0; i < sizeof(tx); i++) {
            if (rx[i] != tx[i]) { bad++; round_bad++; bt_spi_stats.mismatch++; }
        }
        // show the first bad round so you can tell wiring from timing
        if (round_bad && bad == (uint32_t)round_bad) {
            printf("    tx");
            for (int i = 0; i < 8; i++) printf(" %02X", tx[i]);
            printf("\r\n    rx");
            for (int i = 0; i < 8; i++) printf(" %02X", rx[i]);
            printf("\r\n");
        }
    }
    return bad;
}
