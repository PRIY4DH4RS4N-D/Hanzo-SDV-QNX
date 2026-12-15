#define _POSIX_C_SOURCE 200809L
#include "corex.h"

#include <errno.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <time.h>

uint64_t corex_now(void)
{
    struct timespec time;
    clock_gettime(CLOCK_MONOTONIC, &time);
    return (uint64_t)time.tv_sec * 1000000u + (uint64_t)time.tv_nsec / 1000u;
}

int corex_request(unsigned operation, unsigned argument, uint32_t generation,
                  CorexSample sample, CorexStatus *reply)
{
    static int connection = -1;
    if (connection < 0)
        connection = name_open(COREX_SERVICE, 0);
    if (connection < 0)
        return -1;

    const CorexRequest request = {(uint16_t)operation, COREX_VERSION, argument, generation, sample};
    const uint64_t timeout = 120000000u;
    if (TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY,
                     NULL, &timeout, NULL) != -1 &&
        MsgSend(connection, &request, sizeof(request), reply, sizeof(*reply)) == 0)
        return 0;

    int error = errno;
    name_close(connection);
    connection = -1;
    errno = error;
    return -1;
}
