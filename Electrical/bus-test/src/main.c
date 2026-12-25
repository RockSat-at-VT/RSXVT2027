// bus test firmware for nucleo-h533re
// serial menu on the st-link vcp at 115200 8n1
// b1 reruns the boot suite
// green led solid means last suite passed and blinking means something failed

#include "main.h"
#include "bt_config.h"
#include "bt_i2c.h"
#include "bt_spi.h"
#include "bt_tests.h"
#include <stdio.h>

// set to 1 to run the spi suite at boot instead of i2c
#ifndef BT_BOOT_SPI
#define BT_BOOT_SPI 0
#endif

// cubemx generated
void SystemClock_Config(void);
extern UART_HandleTypeDef hcom_uart[];

static void console_init(void)
{
    COM_InitTypeDef c = {0};
    c.BaudRate = 115200;
    c.WordLength = COM_WORDLENGTH_8B;
    c.StopBits = COM_STOPBITS_1;
    c.Parity = COM_PARITY_NONE;
    c.HwFlowCtl = COM_HWCONTROL_NONE;
    if (BSP_COM_Init(COM1, &c) != BSP_ERROR_NONE) Error_Handler();
    // no buffering so lines show up right away
    setvbuf(stdout, NULL, _IONBF, 0);
}

// returns -1 if nothing typed
static int getch(void)
{
    uint8_t ch;
    if (HAL_UART_Receive(&hcom_uart[COM1], &ch, 1, 0) == HAL_OK) return ch;
    // clear overrun so rx doesnt lock up
    __HAL_UART_CLEAR_OREFLAG(&hcom_uart[COM1]);
    return -1;
}

static void menu(void)
{
    printf("\r\n---- rsx bus test ----\r\n");
    printf(" a  i2c suite\r\n");
    printf(" b  spi suite\r\n");
    printf(" 1  i2c line check\r\n");
    printf(" 2  i2c scan\r\n");
    printf(" 3  i2c id table\r\n");
    printf(" 4  bmi323 i2c\r\n");
    printf(" 5  i2c soak\r\n");
    printf(" 6  i2c fault drill\r\n");
    printf(" 7  spi loopback (jumper pc1 to pc2)\r\n");
    printf(" 8  bmi323 spi\r\n");
    printf(" 9  spi soak\r\n");
    printf(" 0  spi speed sweep\r\n");
    printf(" r  i2c bus recovery now\r\n");
    printf(" p  pin probe (what is cn7-36 wired to)\r\n");
    printf(" ?  menu\r\n> ");
}

// drives the led
static int last_ok = 1;

static void run(int ch)
{
    printf("%c\r\n", ch);
    switch (ch) {
    case 'a': last_ok = bt_run_i2c_suite(); break;
    case 'b': last_ok = bt_run_spi_suite(); break;
    case '1': last_ok = bt_test_i2c_lines(); break;
    case '2': last_ok = bt_test_i2c_scan(); break;
    case '3': last_ok = bt_test_i2c_ids(); break;
    case '4': last_ok = bt_test_bmi323_i2c(); break;
    case '5': last_ok = bt_test_i2c_soak(); break;
    case '6': last_ok = bt_test_i2c_fault_drill(); break;
    case '7': last_ok = bt_test_spi_loopback(); break;
    case '8': last_ok = bt_test_bmi323_spi(); break;
    case '9': last_ok = bt_test_spi_soak(); break;
    case '0': last_ok = bt_test_spi_sweep(); break;
    case 'p': last_ok = bt_test_pin_probe(); break;
    case 'r': last_ok = bt_i2c_recover(); printf("recovery %s\r\n", last_ok ? "lines high" : "bus still stuck"); break;
    default: menu(); return;
    }
    printf("> ");
}

int main(void)
{
    HAL_Init();
    SystemClock_Config();

    BSP_LED_Init(LED_GREEN);
    BSP_PB_Init(BUTTON_USER, BUTTON_MODE_GPIO);
    console_init();

    // cs high first so the bmi323 boots in i2c mode
    bt_spi_cs_init();
    if (bt_i2c_init() != HAL_OK) printf("i2c init failed\r\n");
    if (bt_spi_init(BT_SPI_PRESCALER, 0) != HAL_OK) printf("spi init failed\r\n");

    printf("\r\nrsx bus test  sysclk %lu hz\r\n", (unsigned long)SystemCoreClock);
    HAL_Delay(50);

    last_ok = BT_BOOT_SPI ? bt_run_spi_suite() : bt_run_i2c_suite();
    menu();

    uint32_t last_blink = HAL_GetTick();
    int btn_prev = 0;

    while (1) {
        int ch = getch();
        if (ch >= 0) run(ch);

        int btn = BSP_PB_GetState(BUTTON_USER) == GPIO_PIN_SET;
        if (btn && !btn_prev) {
            HAL_Delay(30);
            last_ok = BT_BOOT_SPI ? bt_run_spi_suite() : bt_run_i2c_suite();
            printf("> ");
        }
        btn_prev = btn;

        if (HAL_GetTick() - last_blink >= 100u) {
            last_blink = HAL_GetTick();
            if (last_ok) BSP_LED_On(LED_GREEN); else BSP_LED_Toggle(LED_GREEN);
        }
    }
}
