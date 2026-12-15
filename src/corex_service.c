#define _POSIX_C_SOURCE 200809L
#include "corex.h"

#include <errno.h>
#include <inttypes.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <time.h>

static int run_supervisor(void)
{
    name_attach_t *service = name_attach(NULL, COREX_SERVICE, 0);
    if (!service) {
        perror("registering the HANZO IPC channel");
        return 1;
    }

    CorexEngine engine;
    unsigned previous_state = COREX_READY;
    uint64_t now = corex_now();
    corex_init(&engine, now);
    uint64_t next_tick = now + COREX_TICK_MS * 1000u;

    for (;;) {
        now = corex_now();
        if (now >= next_tick) {
            corex_tick(&engine, now);
            do {
                next_tick += COREX_TICK_MS * 1000u;
            } while (next_tick <= now);
            if (previous_state != engine.status.state) {
                printf("tick=%" PRIu32 " scenario=%" PRIu32 " state=%" PRIu32
                       " zones=0x%02" PRIx32 " speed=%" PRIu32 "\n",
                       engine.status.ticks, engine.status.scenario, engine.status.state,
                       engine.status.online, engine.status.speed_tenths);
                fflush(stdout);
                previous_state = engine.status.state;
            }
        }

        union { CorexRequest request; struct _pulse pulse; } incoming;
        struct _msg_info info;
        const uint64_t timeout = (next_tick - now) * 1000u;
        if (TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_RECEIVE, NULL, &timeout, NULL) == -1) {
            perror("arming the HANZO receive timeout");
            break;
        }
        int id = MsgReceive(service->chid, &incoming, sizeof(incoming), &info);
        if (id < 0) {
            if (errno == ETIMEDOUT || errno == EINTR)
                continue;
            perror("receiving IPC");
            break;
        }
        if (id == 0) {
            if (incoming.pulse.code == _PULSE_CODE_DISCONNECT)
                ConnectDetach(incoming.pulse.scoid);
            continue;
        }
        const CorexRequest *request = &incoming.request;
        if ((size_t)info.srcmsglen != sizeof(*request) ||
            (request->version < 1u || request->version > COREX_VERSION)) {
            MsgError(id, EINVAL);
            continue;
        }
        switch (request->operation) {
        case COREX_LAB: {
            CorexStatus *s = &engine.status;
            switch (request->argument) {
            case LAB_UPGRADE: s->package = 1; s->rollback_tick = 0; break;
            case LAB_RESTORE: s->package = 0; s->rollback_tick = 0; break;
            case LAB_BAD:
                s->package = (s->package & 1u) | 2u;
                s->rollback_tick = s->ticks + 60;
                break;
            case LAB_LIGHT: case LAB_WIPER: case LAB_SEAT:
                s->actuators ^= 1u << (request->argument-LAB_LIGHT);
                break;
            case LAB_STRESS: s->stress ^= 1; s->drift = 0; break;
            case LAB_SPOOF: ++s->rejected; s->isolated = 1; break;
            case LAB_RECOVER: s->isolated = 0; break;
            default: MsgError(id, EINVAL); continue;
            }
            break;
        }
        case COREX_GET:
            break;
        case COREX_SET:
            if (request->argument >= COREX_SCENARIO_COUNT) {
                MsgError(id, EINVAL);
                continue;
            }
            corex_select(&engine, request->argument);
            break;
        case COREX_SAMPLE:
            if (request->argument >= COREX_ZONE_COUNT ||
                request->generation != engine.status.generation) {
                MsgError(id, EINVAL);
                continue;
            }
            corex_receive(&engine, request->argument, request->sample, corex_now());
            break;
        case COREX_CONFIGURE: {
            uint32_t packed = request->argument;
            const CorexDrive drive = {packed & 255u, (packed >> 8) & 255u,
                                      (packed >> 16) & 255u, packed >> 24};
            if (corex_configure(&engine, drive) != 0) {
                MsgError(id, EINVAL);
                continue;
            }
            break;
        }
        case COREX_ASSIST_CONFIG:
            if (request->argument & ~15u) {
                MsgError(id, EINVAL);
                continue;
            }
            if (request->argument & COREX_FOLLOW) corex_select(&engine, COREX_CRUISE);
            engine.status.assist_flags = request->argument;
            break;
        default:
            MsgError(id, ENOSYS);
            continue;
        }
        MsgReply(id, 0, &engine.status,
                 request->version == 1u ? offsetof(CorexStatus, drive) :
                 request->version == 2u ? offsetof(CorexStatus, package) : sizeof(engine.status));
    }
    name_detach(service, 0);
    return 1;
}

static void sleep_ms(unsigned ms)
{
    const struct timespec interval = {ms / 1000u, (long)(ms % 1000u) * 1000000L};
    nanosleep(&interval, NULL);
}

static void run_simulator(void)
{
    uint32_t generation = 0;
    uint64_t started = 0;
    for (;;) {
        CorexStatus status;
        if (corex_request(COREX_GET, 0, 0, (CorexSample){0}, &status) == 0) {
            uint64_t now = corex_now();
            if (generation != status.generation) {
                generation = status.generation;
                started = now;
            }
            for (unsigned zone = 0; zone < COREX_ZONE_COUNT; ++zone) {
                if (status.scenario == COREX_ZONE_LOSS && zone == COREX_REAR)
                    continue;
                CorexSample sample = corex_simulate(status.scenario, zone, (now - started) / 1000u);
                if (zone == COREX_FRONT && (status.assist_flags & COREX_FOLLOW))
                    sample.distance_m = (status.assist_flags & COREX_ACC) ? 32 : 27;
                CorexStatus ignored;
                if (corex_request(COREX_SAMPLE, zone, generation, sample, &ignored) != 0)
                    break;
            }
        } else {
            generation = 0;
        }
        sleep_ms(100);
    }
}

static int exercise_scenarios(void)
{
    const unsigned states[] = {COREX_TRACKING, COREX_BRAKING, COREX_ZONE_TIMEOUT,
                               COREX_THERMAL_LIMIT, COREX_TRACKING};
    const unsigned speeds[] = {660, 0, 0, 280, 660};
    int result = 0;
    for (unsigned step = 0; step < sizeof(states) / sizeof(*states); ++step) {
        unsigned scenario = step % COREX_SCENARIO_COUNT;
        CorexStatus status;
        if (corex_request(COREX_SET, scenario, 0, (CorexSample){0}, &status) != 0) {
            perror("selecting scenario");
            result = 1;
            break;
        }
        unsigned tries;
        for (tries = 0; tries < 75; ++tries) {
            sleep_ms(100);
            if (corex_request(COREX_GET, 0, 0, (CorexSample){0}, &status) == 0 &&
                status.scenario == scenario && status.state == states[step] &&
                status.speed_tenths == speeds[step] &&
                (scenario != COREX_ZONE_LOSS || (status.online & (1u << COREX_REAR)) == 0))
                break;
        }
        if (tries == 75) {
            fprintf(stderr, "Scenario %u timed out waiting for state %u at %u.%u km/h\n",
                    scenario, states[step], speeds[step] / 10u, speeds[step] % 10u);
            result = 1;
            break;
        }
        printf("PASS scenario=%u state=%" PRIu32 " zones=0x%02" PRIx32 " speed=%u.%u km/h\n",
               scenario, status.state, status.online, speeds[step] / 10u, speeds[step] % 10u);
    }
    CorexStatus ignored;
    corex_request(COREX_SET, COREX_CRUISE, 0, (CorexSample){0}, &ignored);
    return result;
}

static int wait_for_speed(unsigned speed)
{
    for (unsigned tries = 0; tries < 75; ++tries) {
        CorexStatus status;
        if (corex_request(COREX_GET, 0, 0, (CorexSample){0}, &status) == 0 &&
            status.state == COREX_TRACKING && status.speed_tenths == speed && status.target_tenths == speed)
            return 0;
        sleep_ms(100);
    }
    fprintf(stderr, "Timed out waiting for drive target %u.%u km/h\n", speed / 10u, speed % 10u);
    return 1;
}

static int exercise_drive(void)
{
    CorexStatus status;
    unsigned assist = COREX_ACC | COREX_LKA | COREX_BSM;
    if (corex_request(COREX_ASSIST_CONFIG, assist | COREX_FOLLOW, 0, (CorexSample){0}, &status) != 0 ||
        wait_for_speed(380)) return 1;
    puts("PASS adaptive cruise settles at 38.0 km/h");

    unsigned reverse = COREX_NORMAL | (COREX_REVERSE << 8) | (1u << 16) | (1u << 24);
    if (corex_request(COREX_CONFIGURE, reverse, 0, (CorexSample){0}, &status) == 0 || errno != EINVAL) {
        fputs("Reverse interlock failed\n", stderr);
        return 1;
    }
    puts("PASS reverse blocked while moving");

    unsigned sport = COREX_SPORT | (COREX_DRIVE << 8) | (2u << 16) | (1u << 24);
    if (corex_request(COREX_ASSIST_CONFIG, assist, 0, (CorexSample){0}, &status) != 0 ||
        corex_request(COREX_CONFIGURE, sport, 0, (CorexSample){0}, &status) != 0 ||
        wait_for_speed(920)) return 1;
    puts("PASS Sport drive reaches 92.0 km/h");
    return 0;
}

static int wait_for_supervisor(void)
{
    for (unsigned attempt = 0; attempt < 25; ++attempt) {
        CorexStatus status;
        if (corex_request(COREX_GET, 0, 0, (CorexSample){0}, &status) == 0)
            return 0;
        sleep_ms(100);
    }
    return 1;
}

int main(int argc, char **argv)
{
    if (argc == 2) {
        const char *const commands[] = {"signals","upgrade","bad-patch","restore","lights","wipers",
                                        "seat","stress","spoof","recover"};
        for (unsigned i=0; i<sizeof(commands)/sizeof(commands[0]); ++i) {
            if (strcmp(argv[1],commands[i])) continue;
            CorexStatus s;
            if (corex_request(i ? COREX_LAB : COREX_GET,i,0,(CorexSample){0},&s)) return 1;
            printf("{\"speed_tenths\":%u,\"charge\":%d,\"temp_c\":%d,\"state\":%u,"
                   "\"package\":%u,\"outputs\":%u,\"drift\":%u,\"isolated\":%u,\"rejected\":%u}\n",
                   s.speed_tenths,s.sample.charge,s.sample.battery_temp,s.state,
                   s.package,s.actuators,s.drift,s.isolated,s.rejected);
            return 0;
        }
    }
    if (argc == 2 && strcmp(argv[1], "supervise") == 0)
        return run_supervisor();
    if (argc == 2 && strcmp(argv[1], "simulate") == 0)
        run_simulator();
    if (argc == 2 && strcmp(argv[1], "test") == 0)
        return exercise_scenarios() || exercise_drive();
    if (argc == 2 && strcmp(argv[1], "wait") == 0)
        return wait_for_supervisor();
    fprintf(stderr, "Usage: %s supervise|simulate|test|wait\n", argv[0]);
    return 2;
}
