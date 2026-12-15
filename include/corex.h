#ifndef COREX_H
#define COREX_H

#include <stdint.h>

#define COREX_SERVICE "sdv-corex"
#define COREX_VERSION 3u
enum { COREX_LAB = 0x1100 };
enum { LAB_UPGRADE=1, LAB_BAD, LAB_RESTORE, LAB_LIGHT, LAB_WIPER, LAB_SEAT,
       LAB_STRESS, LAB_SPOOF, LAB_RECOVER };
#define COREX_TICK_MS 50u
#define COREX_STALE_MS 500u

enum { COREX_CRUISE, COREX_OBSTACLE, COREX_ZONE_LOSS, COREX_OVERHEAT, COREX_SCENARIO_COUNT };
enum { COREX_FRONT, COREX_CABIN, COREX_REAR, COREX_POWER, COREX_ZONE_COUNT };
enum { COREX_GET = 0x1000, COREX_SET, COREX_SAMPLE, COREX_CONFIGURE, COREX_ASSIST_CONFIG };
enum { COREX_READY, COREX_TRACKING, COREX_BRAKING, COREX_ZONE_TIMEOUT, COREX_THERMAL_LIMIT };
enum { COREX_ECO, COREX_NORMAL, COREX_SPORT, COREX_CUSTOM, COREX_MODE_COUNT };
enum { COREX_PARK, COREX_REVERSE, COREX_NEUTRAL, COREX_DRIVE, COREX_GEAR_COUNT };
enum { COREX_ACC = 1, COREX_LKA = 2, COREX_BSM = 4, COREX_FOLLOW = 8 };

typedef struct {
    uint32_t mode, gear, regen, steering;
} CorexDrive;

typedef struct {
    int32_t distance_m;
    int32_t battery_voltage;
    int32_t battery_temp;
    int32_t charge;
} CorexSample;

typedef struct {
    uint32_t scenario;
    uint32_t generation;
    uint32_t state;
    uint32_t online;
    uint32_t speed_tenths;
    uint32_t ticks;
    uint32_t peak_jitter_us;
    uint32_t last_jitter_us;
    CorexSample sample;
    CorexDrive drive;
    uint32_t motor_rpm;
    uint32_t target_tenths;
    uint32_t energy_tenths;
    uint32_t distance_mm;
    uint32_t moving_ticks;
    uint32_t assist_flags;
    uint32_t package, rollback_tick, rejected, isolated, actuators, stress, drift;
} CorexStatus;

typedef struct {
    uint16_t operation;
    uint16_t version;
    uint32_t argument;
    uint32_t generation;
    CorexSample sample;
} CorexRequest;

typedef struct {
    CorexStatus status;
    uint64_t last_seen[COREX_ZONE_COUNT];
    uint64_t last_tick;
} CorexEngine;

void corex_init(CorexEngine *engine, uint64_t now);
void corex_select(CorexEngine *engine, unsigned scenario);
int corex_configure(CorexEngine *engine, CorexDrive drive);
void corex_receive(CorexEngine *engine, unsigned zone, CorexSample sample, uint64_t now);
void corex_tick(CorexEngine *engine, uint64_t now);
CorexSample corex_simulate(unsigned scenario, unsigned zone, uint64_t elapsed_ms);
uint64_t corex_now(void);
int corex_request(unsigned operation, unsigned argument, uint32_t generation,
                  CorexSample sample, CorexStatus *reply);

#endif
