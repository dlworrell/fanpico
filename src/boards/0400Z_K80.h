/* boards/0400Z_K80.h - CUBIX four-K80 controller on a Waveshare RP2350-Zero (C14)

   Build with: -DPICO_BOARD=waveshare_rp2350_zero -DFANPICO_BOARD=0400Z_K80

   4 fans, no motherboard fan inputs, one tach pin per fan (no multiplexer).
   Uses only the RP2350-Zero's edge header: GP0-GP15 and GP26-GP29.
   GP17-GP25 are underside pads and are not used. GP16 drives the
   on-board WS2812 RGB LED.

   Pin map (header pins):
     GP0  Fan1 PWM  (PWM0A)      GP8   LCD DC
     GP1  Fan2 PWM  (PWM0B)      GP9   LCD CS
     GP2  Fan3 PWM  (PWM1A)      GP10  Fan3 tach
     GP3  Fan4 PWM  (PWM1B)      GP11  Fan4 tach
     GP4  Fan1 tach              GP12  1-Wire bus 1, card K80-1 (slots 1-2)
     GP5  Fan2 tach              GP13  1-Wire bus 2, card K80-2 (slots 3-4)
     GP6  LCD SCK   (SPI0)       GP14  1-Wire bus 3, card K80-3 (slots 5-6)
     GP7  LCD MOSI  (SPI0)       GP15  1-Wire bus 4, card K80-4 (slots 7-8)
     GP26 reserved: heartbeat output to the independent cutoff
     GP27 eFuse fault ladder (ADC1, C13)
     GP28 Wi-Fi module UART0 TX (C18)
     GP29 Wi-Fi module UART0 RX (C18)
     GP16 on-board WS2812 (not driven yet)

   The LCD must use SPI0: libs/bb_spi_lcd-lib hard-codes spi0, and on the
   header SPI0 SCK/MOSI exist only on GP2/GP3 or GP6/GP7.

   Reserved pins are left unconfigured, so they stay inputs with the
   RP2350's default pull-down. A heartbeat input on the cutoff therefore
   sees a steady low ("no permission") until firmware drives GP26.

   C18 changes from C14: GP28/GP29 now carry the Wi-Fi module link; the
   heartbeat moves from GP28 to GP26; the dedicated 12 V monitor on GP26
   is dropped. Loss of the 12 V supply is still seen, by the input eFuse
   PG flag on the fault ladder (C17) and by every tach reading zero.
*/


#define FANPICO_MODEL     "0400Z_K80"

#define FAN_COUNT     4   /* Number of Fan outputs on the board */
#define MBFAN_COUNT   0   /* Number of (Motherboard) Fan inputs on the board */
#define SENSOR_COUNT  3   /* Number of sensor inputs on the board */

#define LED_PIN -1        /* GP16 is a WS2812 RGB LED, which needs a PIO driver */


/* Pins for Fan Signals */

#define TACHO_READ_MULTIPLEX 0

/* pins for multiplexed read */
#define FAN_TACHO_READ_PIN    -1
#define FAN_TACHO_READ_S0_PIN -1
#define FAN_TACHO_READ_S1_PIN -1
#define FAN_TACHO_READ_S2_PIN -1
/* pins for direct read */
#define FAN1_TACHO_READ_PIN 4
#define FAN2_TACHO_READ_PIN 5
#define FAN3_TACHO_READ_PIN 10
#define FAN4_TACHO_READ_PIN 11
#define FAN5_TACHO_READ_PIN -1
#define FAN6_TACHO_READ_PIN -1
#define FAN7_TACHO_READ_PIN -1
#define FAN8_TACHO_READ_PIN -1

/* Consecutive pairs must share a PWM slice (see setup_pwm_outputs()) */
#define FAN1_PWM_GEN_PIN 0  /* PWM0A */
#define FAN2_PWM_GEN_PIN 1  /* PWM0B */
#define FAN3_PWM_GEN_PIN 2  /* PWM1A */
#define FAN4_PWM_GEN_PIN 3  /* PWM1B */
#define FAN5_PWM_GEN_PIN -1
#define FAN6_PWM_GEN_PIN -1
#define FAN7_PWM_GEN_PIN -1
#define FAN8_PWM_GEN_PIN -1


/* Pins for Motherboard Fan Connector Signals (none on this board) */

#define MBFAN1_TACHO_GEN_PIN -1
#define MBFAN2_TACHO_GEN_PIN -1
#define MBFAN3_TACHO_GEN_PIN -1
#define MBFAN4_TACHO_GEN_PIN -1

#define MBFAN1_PWM_READ_PIN -1
#define MBFAN2_PWM_READ_PIN -1
#define MBFAN3_PWM_READ_PIN -1
#define MBFAN4_PWM_READ_PIN -1


/* Pins for temperature sensors: no thermistor inputs on this board.
 * All three report the RP2350's internal sensor; 1 and 2 are named unused. */

#define SENSOR1_READ_PIN  -1
#define SENSOR2_READ_PIN  -1

#define SENSOR1_READ_ADC  ADC_TEMPERATURE_CHANNEL_NUM
#define SENSOR2_READ_ADC  ADC_TEMPERATURE_CHANNEL_NUM
#define SENSOR3_READ_ADC  ADC_TEMPERATURE_CHANNEL_NUM  /* Internal Temperature sensor */


/* Interface Pins */

/* I2C: not fitted (no OLED, no I2C sensors) */
#define I2C_HW    0
#define SDA_PIN   -1
#define SCL_PIN   -1

/* Serial: not fitted; the USB port is the console */
#define TX_PIN    -1
#define RX_PIN    -1

/* SPI LCD on SPI0, dedicated pins */
#define SPI_SHARED     0 /* 0 = dedicated pins, 1 = shared with serial/i2c */
#define SCK_PIN        6
#define MOSI_PIN       7
#define MISO_PIN      -1
#define CS_PIN         9

#define DC_PIN         8
#define LCD_RESET_PIN -1
#define LCD_LIGHT_PIN -1

#define ONEWIRE_SUPPORT 1
#define ONEWIRE_SHARED  0
/* C16: one bus per card (Em's C01). The C15 interim solder jumpers that
 * join buses 2-4 to GP12 must be OPEN with this firmware; if they are
 * closed, the buses report JOINED and are not read. */
#define ONEWIRE_BUS_COUNT 4
#define ONEWIRE_PIN     12
#define ONEWIRE_PIN2    13
#define ONEWIRE_PIN3    14
#define ONEWIRE_PIN4    15

/* CUBIX K80: a bound 1-Wire probe that is missing, or has not been read for
 * longer than its vsensor timeout, reports the vsensor default_temp. */
#define ONEWIRE_STALE_USES_DEFAULT 1
#define CUBIX_K80_PROFILE 1

/* CUBIX K80 (C13): eFuse fault ladder on GPIO27 / ADC1. Same circuit and
 * values as 0804D_K80; see fault_ladder_decode.h. On the RP2350-Zero the
 * ADC reference is the board's 3.3 V rail, so take the ladder pull-up from
 * the header's 3V3 pin. */
#define FAULT_LADDER_SUPPORT          1
#define FAULT_LADDER_PIN              27
#define FAULT_LADDER_ADC              1
#define FAULT_LADDER_R_PULLUP         2000.0f
#define FAULT_LADDER_R_BASE           20000.0f
#define FAULT_LADDER_R_BRANCH         2490.0f
#define FAULT_LADDER_R_INPUT          4990.0f
/* Rev B: Q3 adds this branch while the optocoupler sees no 12 V from the
 * Cubix. SYS:CUBIX? reports it. */
#define FAULT_LADDER_R_SENSE          10000.0f
#define FAULT_LADDER_WINDOW_FRACTION  0.40f
#define FAULT_LADDER_SAMPLES          16
#define FAULT_LADDER_DEBOUNCE         3     /* consecutive identical readings */
#define FAULT_LADDER_INTERVAL_MS      100

/* LCD only. OLED_DISPLAY and TTL_SERIAL are deliberately left undefined:
 * display_oled.c and the serial setup test them with #ifdef / #if. */
#define LCD_DISPLAY 1

/* CUBIX K80 (C18): PPP link to an external Wi-Fi module on UART0.
 * Enabled by NETLINK_PPP=1, which CMakeLists.txt sets for this board.
 * GP28/GP29 are UART0 TX/RX (function 2). 460800 baud leaves an 8 KB RX
 * ring about 180 ms of slack if the core0 loop stalls. The module must use
 * the same rate. */
#define NETLINK_UART      0
#define NETLINK_TX_PIN    28
#define NETLINK_RX_PIN    29
#define NETLINK_BAUD      460800
#define HEARTBEAT_PIN_RESERVED 26
