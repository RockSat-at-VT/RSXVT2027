#include "bt_tests.h"
#include "bt_config.h"
#include "bt_i2c.h"
#include "bt_spi.h"
#include "bmi323.h"
#include <stdio.h>
#include <stdlib.h>

extern I2C_HandleTypeDef hi2c1;

#define RESULT(name, ok) printf("[%s] %s\r\n", (ok) ? "PASS" : "FAIL", name)

static const bmi323_t imu_i2c = { BMI323_I2C, BT_BMI323_I2C_ADDR, { NULL, 0 } };
static const bmi323_t imu_spi = { BMI323_SPI, 0, { BT_CS_BMI323_PORT, BT_CS_BMI323_PIN } };

// cycle counter for per transaction timing
static void dwt_start(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

static void print_i2c_stats(void)
{
    bt_i2c_stats_t *s = &bt_i2c_stats;
    printf("  ok %lu nack %lu timeout %lu berr %lu arlo %lu other %lu recover %lu\r\n",
           (unsigned long)s->ok, (unsigned long)s->nack, (unsigned long)s->timeout,
           (unsigned long)s->bus_err, (unsigned long)s->arlo, (unsigned long)s->other,
           (unsigned long)s->recoveries);
}

static void print_spi_stats(void)
{
    bt_spi_stats_t *s = &bt_spi_stats;
    printf("  ok %lu timeout %lu err %lu mismatch %lu\r\n",
           (unsigned long)s->ok, (unsigned long)s->timeout,
           (unsigned long)s->err, (unsigned long)s->mismatch);
}

// ---------- i2c ----------

int bt_test_i2c_lines(void)
{
    int scl, sda;
    int ok = bt_i2c_lines_idle(&scl, &sda);
    printf("i2c idle levels scl %d sda %d\r\n", scl, sda);
    if (!ok) {
        printf("  low line means no pullups or a part holding the bus\r\n");
        printf("  nucleo has no i2c pullups so the breakout needs them\r\n");
        if (!sda && scl) {
            printf("  trying recovery\r\n");
            ok = bt_i2c_recover();
        }
    }
    RESULT("i2c lines idle high", ok);
    return ok;
}

int bt_test_i2c_scan(void)
{
    uint8_t found[16];
    int n = bt_i2c_scan(found, 16);
    printf("i2c scan found %d device(s)\r\n", n);
    for (int i = 0; i < n && i < 16; i++) printf("  0x%02X\r\n", found[i]);
    RESULT("i2c scan", n > 0);
    return n > 0;
}

int bt_test_i2c_ids(void)
{
    static const bt_i2c_dev_t devs[] = BT_I2C_DEVICES;
    int all = 1;
    for (unsigned i = 0; i < sizeof(devs) / sizeof(devs[0]); i++) {
        const bt_i2c_dev_t *d = &devs[i];
        uint8_t buf[4] = {0};
        HAL_StatusTypeDef st = bt_i2c_read(d->addr, d->id_reg, buf, (uint16_t)(d->dummy + 1));
        uint8_t id = buf[d->dummy];
        int ok = (st == HAL_OK) && ((id & d->id_mask) == d->id_value);
        printf("  %-10s @0x%02X reg 0x%02X got 0x%02X want 0x%02X %s\r\n",
               d->name, d->addr, d->id_reg, id, d->id_value,
               st == HAL_OK ? "" : "(no response)");
        all &= ok;
    }
    RESULT("i2c id table", all);
    return all;
}

static int bmi323_full(const bmi323_t *d, const char *tag)
{
    uint16_t id = 0, err = 0, acc = 0, gyr = 0;
    bmi323_sample_t s;
    int ok = 1;

    if (bmi323_reset(d) != HAL_OK) { printf("  %s reset write failed\r\n", tag); ok = 0; goto done; }

    if (bmi323_chip_id(d, &id) != HAL_OK) { printf("  %s id read failed\r\n", tag); ok = 0; goto done; }
    printf("  chip id 0x%04X\r\n", id);
    if ((id & 0xFF) != BMI323_CHIP_ID) { printf("  wrong id want 0x%02X\r\n", BMI323_CHIP_ID); ok = 0; goto done; }

    bmi323_read(d, BMI323_REG_ERR, &err, 1);
    printf("  err reg 0x%04X\r\n", err);
    if (err & 0x0001) { printf("  fatal error bit set\r\n"); ok = 0; }

    if (bmi323_enable(d) != HAL_OK) { printf("  config write failed\r\n"); ok = 0; goto done; }

    // read back proves writes actually land
    bmi323_read(d, BMI323_REG_ACC_CONF, &acc, 1);
    bmi323_read(d, BMI323_REG_GYR_CONF, &gyr, 1);
    printf("  acc_conf 0x%04X gyr_conf 0x%04X\r\n", acc, gyr);
    if (acc != BMI323_ACC_CONF_VAL || gyr != BMI323_GYR_CONF_VAL) { printf("  readback mismatch\r\n"); ok = 0; }
    bmi323_read(d, BMI323_REG_ERR, &err, 1);
    if (err) printf("  err reg after config 0x%04X check conf values\r\n", err);

    if (bmi323_sample(d, &s) != HAL_OK) { printf("  sample read failed\r\n"); ok = 0; goto done; }

    // board flat and still so expect about 1 g total
    int32_t mg_x = s.ax * 1000 / BMI323_LSB_PER_G;
    int32_t mg_y = s.ay * 1000 / BMI323_LSB_PER_G;
    int32_t mg_z = s.az * 1000 / BMI323_LSB_PER_G;
    int32_t mag2 = mg_x * mg_x + mg_y * mg_y + mg_z * mg_z;
    int32_t t = bmi323_temp_c100(s.temp_raw);

    printf("  acc mg  %ld %ld %ld\r\n", (long)mg_x, (long)mg_y, (long)mg_z);
    printf("  gyr dps %ld %ld %ld\r\n",
           (long)(s.gx * 10 / BMI323_LSB_PER_DPS_X10),
           (long)(s.gy * 10 / BMI323_LSB_PER_DPS_X10),
           (long)(s.gz * 10 / BMI323_LSB_PER_DPS_X10));
    printf("  temp %ld.%02ld c\r\n", (long)(t / 100), (long)labs(t % 100));

    // 0x8000 means data not ready or sensor off
    if (s.ax == (int16_t)0x8000) { printf("  acc data invalid\r\n"); ok = 0; }
    if (mag2 < 750 * 750 || mag2 > 1250 * 1250) { printf("  |a| not near 1 g is the board still\r\n"); ok = 0; }
    if (t < 0 || t > 6000) { printf("  temp looks wrong\r\n"); ok = 0; }

    // still board should read under about 10 dps
    int32_t gmax = 10 * BMI323_LSB_PER_DPS_X10 / 10;
    if (abs(s.gx) > gmax || abs(s.gy) > gmax || abs(s.gz) > gmax) { printf("  gyro not near zero is the board still\r\n"); ok = 0; }

done:
    return ok;
}

int bt_test_bmi323_i2c(void)
{
    printf("bmi323 over i2c addr 0x%02X\r\n", BT_BMI323_I2C_ADDR);
    int ok = bmi323_full(&imu_i2c, "i2c");
    RESULT("bmi323 i2c", ok);
    return ok;
}

int bt_test_i2c_soak(void)
{
    uint32_t bad = 0, worst = 0;
    uint16_t id;

    printf("i2c soak %u chip id reads\r\n", BT_SOAK_COUNT);
    bt_i2c_stats_reset();
    dwt_start();
    uint32_t t0 = HAL_GetTick();
    for (uint32_t i = 0; i < BT_SOAK_COUNT; i++) {
        uint32_t c0 = DWT->CYCCNT;
        if (bmi323_chip_id(&imu_i2c, &id) != HAL_OK || (id & 0xFF) != BMI323_CHIP_ID) bad++;
        uint32_t c = DWT->CYCCNT - c0;
        if (c > worst) worst = c;
    }
    uint32_t ms = HAL_GetTick() - t0;
    printf("  %lu bad in %lu ms worst %lu us\r\n", (unsigned long)bad, (unsigned long)ms,
           (unsigned long)(worst / (SystemCoreClock / 1000000u)));
    print_i2c_stats();
    RESULT("i2c soak", bad == 0);
    return bad == 0;
}

int bt_test_i2c_fault_drill(void)
{
    uint16_t id;
    uint32_t bad = 0, recov_before;

    printf("i2c fault drill 20 s\r\n");
    printf("  briefly short sda or scl to gnd or pull the sensor wire\r\n");
    printf("  pass means reads come back on their own after you let go\r\n");
    bt_i2c_stats_reset();
    recov_before = bt_i2c_stats.recoveries;

    uint32_t t0 = HAL_GetTick(), last = t0;
    int ok_at_end = 0;
    while (HAL_GetTick() - t0 < 20000u) {
        HAL_StatusTypeDef st = bmi323_chip_id(&imu_i2c, &id);
        int ok = (st == HAL_OK) && ((id & 0xFF) == BMI323_CHIP_ID);
        if (!ok) bad++;
        ok_at_end = ok;
        if (HAL_GetTick() - last >= 1000u) {
            last = HAL_GetTick();
            printf("  t %2lus bad %lu recover %lu last %s\r\n",
                   (unsigned long)((last - t0) / 1000), (unsigned long)bad,
                   (unsigned long)(bt_i2c_stats.recoveries - recov_before),
                   ok ? "ok" : bt_i2c_err_str(HAL_I2C_GetError(&hi2c1)));
        }
        HAL_Delay(5);
    }
    print_i2c_stats();
    printf("  faults seen %lu\r\n", (unsigned long)bad);
    RESULT("i2c fault drill recovered", ok_at_end);
    return ok_at_end;
}

// ---------- spi ----------

static const uint32_t prescalers[] = {
    SPI_BAUDRATEPRESCALER_256, SPI_BAUDRATEPRESCALER_128, SPI_BAUDRATEPRESCALER_64,
    SPI_BAUDRATEPRESCALER_32, SPI_BAUDRATEPRESCALER_16, SPI_BAUDRATEPRESCALER_8,
    SPI_BAUDRATEPRESCALER_4,
};
#define N_PRESC (sizeof(prescalers) / sizeof(prescalers[0]))

int bt_test_spi_loopback(void)
{
    int all = 1;
    printf("spi loopback needs jumper pc1 mosi to pc2 miso\r\n");
    bt_spi_stats_reset();
    for (unsigned i = 0; i < N_PRESC; i++) {
        uint32_t bad = bt_spi_loopback(prescalers[i], 30);
        printf("  sck %7lu hz bad bytes %lu\r\n",
               (unsigned long)bt_spi_sck_hz(prescalers[i]), (unsigned long)bad);
        all &= (bad == 0);
    }
    print_spi_stats();
    bt_spi_init(BT_SPI_PRESCALER, 0);
    RESULT("spi loopback", all);
    return all;
}

int bt_test_bmi323_spi(void)
{
    printf("bmi323 over spi cs pc7 sck %lu hz\r\n", (unsigned long)bt_spi_sck_hz(BT_SPI_PRESCALER));
    bt_spi_init(BT_SPI_PRESCALER, 0);
    int ok = bmi323_full(&imu_spi, "spi");
    if (!ok) printf("  if id reads 0x0000 or 0xFFFF check miso wiring and that sdo isnt tied for i2c\r\n");
    RESULT("bmi323 spi", ok);
    return ok;
}

static uint32_t spi_soak_at(uint32_t presc, uint32_t n)
{
    uint16_t id;
    uint32_t bad = 0;
    bt_spi_init(presc, 0);
    for (uint32_t i = 0; i < n; i++) {
        if (bmi323_chip_id(&imu_spi, &id) != HAL_OK || (id & 0xFF) != BMI323_CHIP_ID) bad++;
    }
    return bad;
}

int bt_test_spi_soak(void)
{
    printf("spi soak %u chip id reads\r\n", BT_SOAK_COUNT);
    bt_spi_stats_reset();
    uint32_t t0 = HAL_GetTick();
    uint32_t bad = spi_soak_at(BT_SPI_PRESCALER, BT_SOAK_COUNT);
    printf("  %lu bad in %lu ms\r\n", (unsigned long)bad, (unsigned long)(HAL_GetTick() - t0));
    print_spi_stats();
    RESULT("spi soak", bad == 0);
    return bad == 0;
}

int bt_test_spi_sweep(void)
{
    uint32_t best = 0;
    printf("spi speed sweep on bmi323 max rated 10 mhz\r\n");
    for (unsigned i = 0; i < N_PRESC; i++) {
        uint32_t hz = bt_spi_sck_hz(prescalers[i]);
        if (hz > 10000000u) { printf("  sck %8lu hz skipped over rating\r\n", (unsigned long)hz); continue; }
        uint32_t bad = spi_soak_at(prescalers[i], 500);
        printf("  sck %8lu hz bad %lu/500\r\n", (unsigned long)hz, (unsigned long)bad);
        if (bad == 0) best = hz;
    }
    printf("  fastest clean %lu hz use about half that for flight margin\r\n", (unsigned long)best);
    bt_spi_init(BT_SPI_PRESCALER, 0);
    RESULT("spi sweep", best > 0);
    return best > 0;
}


// ---------- pin probe ----------

// drives each candidate pin high then low and watches pc2
// tells you what cn7 pin 36 is really wired to
typedef struct { const char *name; GPIO_TypeDef *port; uint16_t pin; } probe_pin_t;

int bt_test_pin_probe(void)
{
    extern SPI_HandleTypeDef hspi2;
    static const probe_pin_t cands[] = {
        { "pc1 (cn7-36 if sb set for pc1)", GPIOC, GPIO_PIN_1 },
        { "pb7 (cn7-36 if sb set for pb7)", GPIOB, GPIO_PIN_7 },
        { "pc0 (cn7-38)",                   GPIOC, GPIO_PIN_0 },
        { "pb6 (cn7-38 alt)",               GPIOB, GPIO_PIN_6 },
        { "pc3 (cn7-37)",                   GPIOC, GPIO_PIN_3 },
    };
    GPIO_InitTypeDef g = {0};
    int found = 0;

    printf("pin probe watching pc2 (cn7-35)\r\n");
    HAL_SPI_DeInit(&hspi2);
    HAL_I2C_DeInit(&hi2c1);
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();

    for (unsigned i = 0; i < sizeof(cands) / sizeof(cands[0]); i++) {
        const probe_pin_t *c = &cands[i];
        int seen[2][2];

        // pc2 as input with each pull so a floating pin cant fool us
        for (int pull = 0; pull < 2; pull++) {
            g.Pin = GPIO_PIN_2; g.Mode = GPIO_MODE_INPUT;
            g.Pull = pull ? GPIO_PULLUP : GPIO_PULLDOWN; g.Speed = GPIO_SPEED_FREQ_LOW;
            HAL_GPIO_Init(GPIOC, &g);

            g.Pin = c->pin; g.Mode = GPIO_MODE_OUTPUT_PP; g.Pull = GPIO_NOPULL;
            for (int lvl = 0; lvl < 2; lvl++) {
                HAL_GPIO_WritePin(c->port, c->pin, lvl ? GPIO_PIN_SET : GPIO_PIN_RESET);
                HAL_GPIO_Init(c->port, &g);
                HAL_Delay(2);
                seen[pull][lvl] = HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_2) == GPIO_PIN_SET;
            }
            // back to input so the next candidate isnt fought
            g.Mode = GPIO_MODE_INPUT;
            HAL_GPIO_Init(c->port, &g);
        }
        int follows = !seen[0][0] && seen[0][1] && !seen[1][0] && seen[1][1];
        printf("  %-32s pc2 low/high pd %d%d pu %d%d %s\r\n", c->name,
               seen[0][0], seen[0][1], seen[1][0], seen[1][1],
               follows ? "<-- connected" : "");
        if (follows) found++;
    }

    // put the real peripherals back
    bt_i2c_init();
    bt_spi_init(BT_SPI_PRESCALER, 0);

    if (!found) printf("  nothing reaches pc2 check the jumper seats on cn7-35\r\n");
    RESULT("pin probe found a link", found > 0);
    return found > 0;
}

// ---------- suites ----------

// bmi323 picks its bus at power up so i2c and spi are separate suites
// cs high at boot means i2c and the first cs low edge flips it to spi

int bt_run_i2c_suite(void)
{
    int pass = 0, total = 0;
    printf("\r\n==== i2c suite ====\r\n");
    total++; pass += bt_test_i2c_lines();
    total++; pass += bt_test_i2c_scan();
    total++; pass += bt_test_i2c_ids();
    int imu_ok = bt_test_bmi323_i2c();
    total++; pass += imu_ok;
    // soak is pointless and slow with no sensor
    if (imu_ok) { total++; pass += bt_test_i2c_soak(); }
    else printf("[SKIP] i2c soak no bmi323\r\n");
    printf("\r\nSUMMARY i2c %d/%d passed\r\n", pass, total);
    return pass == total;
}

int bt_run_spi_suite(void)
{
    int pass = 0, total = 0;
    printf("\r\n==== spi suite ====\r\n");
    int imu_ok = bt_test_bmi323_spi();
    total++; pass += imu_ok;
    if (imu_ok) {
        total++; pass += bt_test_spi_soak();
        total++; pass += bt_test_spi_sweep();
    } else {
        printf("[SKIP] spi soak and sweep no bmi323\r\n");
    }
    printf("\r\nSUMMARY spi %d/%d passed\r\n", pass, total);
    return pass == total;
}
