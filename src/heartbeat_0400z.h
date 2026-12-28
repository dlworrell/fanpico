#ifndef HEARTBEAT_0400Z_H
#define HEARTBEAT_0400Z_H

#include <stdbool.h>
#include <stdint.h>

#ifndef HEARTBEAT_PIN_RESERVED
#define HEARTBEAT_PIN_RESERVED 26
#endif

/* 10 Hz square wave (50 ms half-period) matches PCBWay rev B bench test step 15
 * (0 to 3.3 V square wave, 10 Hz on TP10 -> TPS3823A-33DBVR watchdog). */
#define K80_HEARTBEAT_HALF_PERIOD_MS 50u

void k80_heartbeat_init(void);
void k80_heartbeat_poll(bool system_healthy);
bool k80_heartbeat_is_running(void);

#endif /* HEARTBEAT_0400Z_H */
