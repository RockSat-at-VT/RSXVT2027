#include "bt_i2c.h"
#include "bt_config.h"
#include <string.h>

// handle lives in cubemx core main.c
extern I2C_HandleTypeDef hi2c1;

bt_i2c_stats_t bt_i2c_stats;

void bt_i2c_stats_reset(void)
{
    memset(&bt_i2c_stats, 0, sizeof(bt_i2c_stats));
}

HAL_StatusTypeDef bt_i2c_init(void)
{
    hi2c1.Instance = I2C1;
    hi2c1.Init.Timing = BT_I2C_TIMING;
    hi2c1.Init.OwnAddress1 = 0;
    hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
    hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
    hi2c1.Init.OwnAddress2 = 0;
    hi2c1.Init.OwnAddress2Masks = I2C_OA2_NOMASK;
    hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;

    if (HAL_I2C_Init(&hi2c1) != HAL_OK) return HAL_ERROR;
    if (HAL_I2CEx_ConfigAnalogFilter(&hi2c1, I2C_ANALOGFILTER_ENABLE) != HAL_OK) return HAL_ERROR;
    if (HAL_I2CEx_ConfigDigitalFilter(&hi2c1, 0) != HAL_OK) return HAL_ERROR;
    return HAL_OK;
}

static void pins_as_gpio(void)
{
    GPIO_InitTypeDef g = {0};
    __HAL_RCC_GPIOB_CLK_ENABLE();

    // open drain so we never fight a device
    g.Mode = GPIO_MODE_OUTPUT_OD;
    g.Pull = GPIO_NOPULL;
    g.Speed = GPIO_SPEED_FREQ_LOW;
    g.Pin = BT_I2C_SCL_PIN;
    HAL_GPIO_WritePin(BT_I2C_SCL_PORT, BT_I2C_SCL_PIN, GPIO_PIN_SET);
    HAL_GPIO_Init(BT_I2C_SCL_PORT, &g);
    g.Pin = BT_I2C_SDA_PIN;
    HAL_GPIO_WritePin(BT_I2C_SDA_PORT, BT_I2C_SDA_PIN, GPIO_PIN_SET);
    HAL_GPIO_Init(BT_I2C_SDA_PORT, &g);
}

static int scl_read(void) { return HAL_GPIO_ReadPin(BT_I2C_SCL_PORT, BT_I2C_SCL_PIN) == GPIO_PIN_SET; }
static int sda_read(void) { return HAL_GPIO_ReadPin(BT_I2C_SDA_PORT, BT_I2C_SDA_PIN) == GPIO_PIN_SET; }

// about 5 us at 32 mhz
static void half_bit(void)
{
    for (volatile int i = 0; i < 40; i++) { }
}

int bt_i2c_lines_idle(int *scl, int *sda)
{
    HAL_I2C_DeInit(&hi2c1);
    pins_as_gpio();
    HAL_Delay(1);
    *scl = scl_read();
    *sda = sda_read();
    bt_i2c_init();
    return *scl && *sda;
}

int bt_i2c_recover(void)
{
    bt_i2c_stats.recoveries++;
    HAL_I2C_DeInit(&hi2c1);
    pins_as_gpio();

    // clock out whatever byte a slave is stuck in
    for (int i = 0; i < 9 && !sda_read(); i++) {
        HAL_GPIO_WritePin(BT_I2C_SCL_PORT, BT_I2C_SCL_PIN, GPIO_PIN_RESET);
        half_bit();
        HAL_GPIO_WritePin(BT_I2C_SCL_PORT, BT_I2C_SCL_PIN, GPIO_PIN_SET);
        // wait for clock stretching
        for (int t = 0; t < 1000 && !scl_read(); t++) half_bit();
        half_bit();
    }

    // manual stop sda low to high while scl high
    HAL_GPIO_WritePin(BT_I2C_SDA_PORT, BT_I2C_SDA_PIN, GPIO_PIN_RESET);
    half_bit();
    HAL_GPIO_WritePin(BT_I2C_SCL_PORT, BT_I2C_SCL_PIN, GPIO_PIN_SET);
    half_bit();
    HAL_GPIO_WritePin(BT_I2C_SDA_PORT, BT_I2C_SDA_PIN, GPIO_PIN_SET);
    half_bit();

    int ok = scl_read() && sda_read();

    // msp init puts the pins back on af4
    bt_i2c_init();
    return ok;
}

static void count_err(uint32_t err)
{
    if (err & HAL_I2C_ERROR_AF) bt_i2c_stats.nack++;
    else if (err & HAL_I2C_ERROR_TIMEOUT) bt_i2c_stats.timeout++;
    else if (err & HAL_I2C_ERROR_BERR) bt_i2c_stats.bus_err++;
    else if (err & HAL_I2C_ERROR_ARLO) bt_i2c_stats.arlo++;
    else bt_i2c_stats.other++;
}

const char *bt_i2c_err_str(uint32_t err)
{
    if (err & HAL_I2C_ERROR_AF) return "nack";
    if (err & HAL_I2C_ERROR_TIMEOUT) return "timeout";
    if (err & HAL_I2C_ERROR_BERR) return "bus error";
    if (err & HAL_I2C_ERROR_ARLO) return "arb lost";
    if (err & HAL_I2C_ERROR_OVR) return "overrun";
    if (err == HAL_I2C_ERROR_NONE) return "none";
    return "other";
}

// nack means wrong addr or missing part so recovery wont help
static int needs_recovery(uint32_t err, HAL_StatusTypeDef st)
{
    if (st == HAL_BUSY) return 1;
    if (err & (HAL_I2C_ERROR_TIMEOUT | HAL_I2C_ERROR_BERR | HAL_I2C_ERROR_ARLO)) return 1;
    return 0;
}

int bt_i2c_scan(uint8_t *found, int max)
{
    int n = 0;
    for (uint8_t a = 0x08; a <= 0x77; a++) {
        if (HAL_I2C_IsDeviceReady(&hi2c1, (uint16_t)(a << 1), 2, BT_I2C_TIMEOUT_MS) == HAL_OK) {
            if (n < max) found[n] = a;
            n++;
        } else if (needs_recovery(HAL_I2C_GetError(&hi2c1), HAL_OK)) {
            bt_i2c_recover();
        }
    }
    return n;
}

HAL_StatusTypeDef bt_i2c_read(uint8_t addr, uint8_t reg, uint8_t *buf, uint16_t len)
{
    HAL_StatusTypeDef st = HAL_ERROR;
    for (uint32_t i = 0; i < BT_I2C_RETRIES; i++) {
        st = HAL_I2C_Mem_Read(&hi2c1, (uint16_t)(addr << 1), reg, I2C_MEMADD_SIZE_8BIT,
                              buf, len, BT_I2C_TIMEOUT_MS);
        if (st == HAL_OK) { bt_i2c_stats.ok++; return HAL_OK; }
        uint32_t err = HAL_I2C_GetError(&hi2c1);
        count_err(err);
        if (needs_recovery(err, st)) bt_i2c_recover();
        else if (err & HAL_I2C_ERROR_AF) break;
    }
    return st;
}

HAL_StatusTypeDef bt_i2c_write(uint8_t addr, uint8_t reg, const uint8_t *buf, uint16_t len)
{
    HAL_StatusTypeDef st = HAL_ERROR;
    for (uint32_t i = 0; i < BT_I2C_RETRIES; i++) {
        st = HAL_I2C_Mem_Write(&hi2c1, (uint16_t)(addr << 1), reg, I2C_MEMADD_SIZE_8BIT,
                               (uint8_t *)buf, len, BT_I2C_TIMEOUT_MS);
        if (st == HAL_OK) { bt_i2c_stats.ok++; return HAL_OK; }
        uint32_t err = HAL_I2C_GetError(&hi2c1);
        count_err(err);
        if (needs_recovery(err, st)) bt_i2c_recover();
        else if (err & HAL_I2C_ERROR_AF) break;
    }
    return st;
}
