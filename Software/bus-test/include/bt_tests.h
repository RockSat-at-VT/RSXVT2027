#ifndef BT_TESTS_H
#define BT_TESTS_H

// each test prints its own log and returns 1 on pass

int bt_test_i2c_lines(void);
int bt_test_i2c_scan(void);
int bt_test_i2c_ids(void);
int bt_test_bmi323_i2c(void);
int bt_test_i2c_soak(void);
int bt_test_i2c_fault_drill(void);

int bt_test_spi_loopback(void);
int bt_test_bmi323_spi(void);
int bt_test_spi_soak(void);
int bt_test_spi_sweep(void);
int bt_test_pin_probe(void);

// suites that need no jumper or human
int bt_run_i2c_suite(void);
int bt_run_spi_suite(void);

#endif
