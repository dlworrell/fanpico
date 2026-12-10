/* boards/0804D_K80.h - CUBIX four-K80 profile derived from boards/0804D.h */


#define FANPICO_MODEL     "0804D_K80"

#define FAN_COUNT     8   /* Number of Fan outputs on the board */
#define MBFAN_COUNT   4   /* Number of (Motherboard) Fan inputs on the board */
#define SENSOR_COUNT  3   /* Number of sensor inputs on the board */

#define LED_PIN 25


/* Pins for Fan Signals */

#define TACHO_READ_MULTIPLEX 1

/* pins for multiplexed read */
#define FAN_TACHO_READ_PIN    26
#define FAN_TACHO_READ_S0_PIN 22
#define FAN_TACHO_READ_S1_PIN 21
#define FAN_TACHO_READ_S2_PIN 20
/* pins for direct read / multiplexer ports (if multiplexer in use) */
#define FAN1_TACHO_READ_PIN 7
#define FAN2_TACHO_READ_PIN 5
#define FAN3_TACHO_READ_PIN 3
#define FAN4_TACHO_READ_PIN 0
#define FAN5_TACHO_READ_PIN 1
#define FAN6_TACHO_READ_PIN 2
#define FAN7_TACHO_READ_PIN 6
#define FAN8_TACHO_READ_PIN 4

#define FAN1_PWM_GEN_PIN 4  /* PWM2A */
#define FAN2_PWM_GEN_PIN 5  /* PWM2B */
#define FAN3_PWM_GEN_PIN 6  /* PWM3A */
#define FAN4_PWM_GEN_PIN 7  /* PWM3B */
#define FAN5_PWM_GEN_PIN 8  /* PWM4A */
#define FAN6_PWM_GEN_PIN 9  /* PWM4B */
#define FAN7_PWM_GEN_PIN 10 /* PWM5A */
#define FAN8_PWM_GEN_PIN 11 /* PWM5B */


/* Pins for Motherboar Fan Connector Signals */

#define MBFAN1_TACHO_GEN_PIN 12
#define MBFAN2_TACHO_GEN_PIN 14
#define MBFAN3_TACHO_GEN_PIN 16
#define MBFAN4_TACHO_GEN_PIN 18

#define MBFAN1_PWM_READ_PIN 13 /* PWM6B */
#define MBFAN2_PWM_READ_PIN 15 /* PWM7B */
#define MBFAN3_PWM_READ_PIN 17 /* PWM0B */
#define MBFAN4_PWM_READ_PIN 19 /* PWM1B */


/* Pins for temperature sensors */

#define SENSOR1_READ_PIN  -1  /* CUBIX K80: GPIO27 is the eFuse fault ladder (see FAULT_LADDER_PIN) */
#define SENSOR2_READ_PIN  -1  /* CUBIX K80: GPIO28 is the dedicated 1-Wire bus (see ONEWIRE_PIN) */

#define SENSOR1_READ_ADC  ADC_TEMPERATURE_CHANNEL_NUM  /* CUBIX K80: unused; reads the chip sensor, never GPIO27 */
#define SENSOR2_READ_ADC  ADC_TEMPERATURE_CHANNEL_NUM  /* CUBIX K80: unused; never sample GPIO28 (1-Wire) */
#define SENSOR3_READ_ADC  ADC_TEMPERATURE_CHANNEL_NUM  /* Internal Temperature sensor */


/* Interface Pins */

/* I2C */
#define I2C_HW    2  /* 1=i2c0, 2=i2c1, 0=bitbang... */
#define SDA_PIN   2
#define SCL_PIN   3

/* Serial */
#define TX_PIN    0
#define RX_PIN    1

/* SPI */
#define SPI_SHARED     1 /* 0 = dedicated pins, 1 = shared with serial/i2c */
#define SCK_PIN        2
#define MOSI_PIN       3
#define MISO_PIN      -1
#define CS_PIN         1

#define DC_PIN         0
#define LCD_RESET_PIN -1
#define LCD_LIGHT_PIN -1

#define ONEWIRE_SUPPORT 1
#define ONEWIRE_SHARED  0 /* CUBIX K80: dedicated pin, so the SPI LCD (GP0-3) and probes run together */
#define ONEWIRE_PIN     28

/* CUBIX K80: a bound 1-Wire probe that is missing, or has not been read for
 * longer than its vsensor timeout, reports the vsensor default_temp. */
#define ONEWIRE_STALE_USES_DEFAULT 1
#define CUBIX_K80_PROFILE 1

/* CUBIX K80 (C13): eFuse fault ladder on GPIO27 / ADC1.
 * The four fan-branch eFuse FLT outputs are wired-OR through R_BRANCH and
 * the 12 V input eFuse FLT goes through R_INPUT. See fault_ladder_decode.h.
 * Values are 1% resistors; the pull-up must come from the same 3.3 V rail
 * that feeds ADC_VREF. Without the ladder fitted this profile reports a
 * WIRING fault, by design. */
#define FAULT_LADDER_SUPPORT          1
#define FAULT_LADDER_PIN              27
#define FAULT_LADDER_ADC              1
#define FAULT_LADDER_R_PULLUP         2000.0f
#define FAULT_LADDER_R_BASE           20000.0f
#define FAULT_LADDER_R_BRANCH         2490.0f
#define FAULT_LADDER_R_INPUT          4990.0f
#define FAULT_LADDER_WINDOW_FRACTION  0.40f
#define FAULT_LADDER_SAMPLES          16
#define FAULT_LADDER_DEBOUNCE         3     /* consecutive identical readings */
#define FAULT_LADDER_INTERVAL_MS      100

#define OLED_DISPLAY 1
#define LCD_DISPLAY 1

#define TTL_SERIAL   1
#define TTL_SERIAL_UART uart0
#define TTL_SERIAL_SPEED 115200
