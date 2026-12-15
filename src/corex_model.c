#include "corex.h"

void corex_init(CorexEngine *engine, uint64_t now)
{
    *engine = (CorexEngine){0};
    engine->last_tick = now;
    engine->status.state = COREX_READY;
    engine->status.sample.distance_m = -1;
    engine->status.generation = 1;
    engine->status.drive = (CorexDrive){COREX_NORMAL, COREX_DRIVE, 1, 1};
    engine->status.assist_flags = COREX_ACC | COREX_LKA | COREX_BSM;
}

int corex_configure(CorexEngine *engine, CorexDrive drive)
{
    if (drive.mode >= COREX_MODE_COUNT || drive.gear >= COREX_GEAR_COUNT ||
        drive.regen > 3 || drive.steering > 2)
        return -1;
    if (engine->status.speed_tenths > 10 && drive.gear != engine->status.drive.gear &&
        (drive.gear == COREX_REVERSE ||
         (drive.gear == COREX_DRIVE && engine->status.drive.gear == COREX_REVERSE)))
        return -1;
    engine->status.drive = drive;
    return 0;
}

void corex_select(CorexEngine *engine, unsigned scenario)
{
    if (engine->status.scenario == scenario && !(engine->status.assist_flags & COREX_FOLLOW))
        return;
    engine->status.assist_flags &= ~COREX_FOLLOW;
    engine->status.scenario = scenario;
    ++engine->status.generation;
}

void corex_receive(CorexEngine *engine, unsigned zone, CorexSample sample, uint64_t now)
{
    engine->last_seen[zone] = now;
    if (zone == COREX_FRONT)
        engine->status.sample.distance_m = sample.distance_m;
    if (zone == COREX_POWER) {
        engine->status.sample.battery_voltage = sample.battery_voltage;
        engine->status.sample.battery_temp = sample.battery_temp;
        engine->status.sample.charge = sample.charge;
    }
}

void corex_tick(CorexEngine *engine, uint64_t now)
{
    CorexStatus *status = &engine->status;
    const uint64_t period = COREX_TICK_MS * 1000u;
    uint64_t elapsed = now - engine->last_tick;
    uint64_t jitter = elapsed > period ? elapsed - period : period - elapsed;
    status->last_jitter_us = jitter > UINT32_MAX ? UINT32_MAX : (uint32_t)jitter;
    if (status->last_jitter_us > status->peak_jitter_us)
        status->peak_jitter_us = status->last_jitter_us;
    engine->last_tick = now;
    ++status->ticks;

    status->online = 0;
    for (unsigned zone = 0; zone < COREX_ZONE_COUNT; ++zone) {
        if (engine->last_seen[zone] && now - engine->last_seen[zone] < COREX_STALE_MS * 1000u)
            status->online |= 1u << zone;
    }

    static const unsigned limits[] = {520, 660, 920, 740};
    static const unsigned acceleration[] = {6, 9, 14, 10};
    unsigned target = limits[status->drive.mode];
    if (status->rollback_tick && (int32_t)(status->ticks-status->rollback_tick)>=0) {
        status->package &= 1u;
        status->rollback_tick = 0;
        status->package |= 4u;
    }
    if (status->stress && status->ticks % 10 == 0 && status->drift < 20) ++status->drift;
    if (status->package & 1u) target += 80;
    if (status->drift >= 12 && target > 400) target = 400;
    if (status->drive.gear != COREX_DRIVE)
        target = status->drive.gear == COREX_REVERSE ? 65 : 0;
    if ((status->assist_flags & (COREX_FOLLOW | COREX_ACC)) == (COREX_FOLLOW | COREX_ACC) &&
        status->sample.distance_m >= 0 && status->sample.distance_m <= 38 && target > 380)
        target = 380;
    unsigned deceleration = 7 + status->drive.regen;
    status->state = COREX_TRACKING;
    if (status->online != (1u << COREX_ZONE_COUNT) - 1u) {
        status->state = COREX_ZONE_TIMEOUT;
        target = 0;
        deceleration = 20;
    } else if (status->sample.distance_m >= 0 && status->sample.distance_m <= 24) {
        status->state = COREX_BRAKING;
        target = 0;
        deceleration = 30;
    } else if (status->sample.battery_temp >= 60) {
        status->state = COREX_THERMAL_LIMIT;
        if (target > 280) target = 280;
        deceleration = 10;
    }

    if (status->speed_tenths < target) {
        unsigned remaining = target - status->speed_tenths;
        unsigned step = acceleration[status->drive.mode];
        status->speed_tenths += remaining < step ? remaining : step;
    } else {
        unsigned remaining = status->speed_tenths - target;
        status->speed_tenths -= remaining < deceleration ? remaining : deceleration;
    }
    status->target_tenths = target;
    status->motor_rpm = status->speed_tenths * 6u;
    status->energy_tenths = status->speed_tenths ? 119u + status->speed_tenths / 12u + status->drive.mode * 14u : 0;
    if (status->speed_tenths) {
        status->distance_mm += (status->speed_tenths * COREX_TICK_MS + 18u) / 36u;
        ++status->moving_ticks;
    }
}

CorexSample corex_simulate(unsigned scenario, unsigned zone, uint64_t elapsed_ms)
{
    CorexSample sample = {.distance_m = -1};
    if (zone == COREX_FRONT && scenario == COREX_OBSTACLE) {
        unsigned approach = elapsed_ms > 1600 ? 42 : (unsigned)(elapsed_ms * 42 / 1600);
        sample.distance_m = 54 - (int)approach;
    }
    if (zone == COREX_POWER) {
        sample.battery_voltage = scenario == COREX_OVERHEAT ? 361 : 384;
        sample.battery_temp = scenario == COREX_OVERHEAT ? 68 : 34;
        sample.charge = 78;
    }
    return sample;
}
