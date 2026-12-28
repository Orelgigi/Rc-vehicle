#include "car.h"
#include <errno.h>
#include <gpiod.h>

static struct gpiod_line *trigger;
static struct gpiod_line *echo;

int sensor_open(struct gpiod_chip *chip)
{
    trigger = gpiod_chip_get_line(chip, TRIG_GPIO);
    echo = gpiod_chip_get_line(chip, ECHO_GPIO);
    if (!trigger || !echo)
        return -1;
    if (gpiod_line_request_output(trigger, APP_NAME, 0) < 0)
        return -1;
    return gpiod_line_request_both_edges_events(echo, APP_NAME);
}

/* Both edges share one deadline. Ignore events from previous pulses. */
static SensorState read_edge(int expected, int64_t start, int64_t *stamp)
{
    const int64_t deadline = start + ECHO_TIMEOUT_MS * NS_PER_MS;
    for (;;) {
        int64_t remaining = deadline - now_ns();
        if (remaining <= 0)
            return NO_ECHO;

        struct timespec wait = { .tv_nsec = remaining };
        int ready = gpiod_line_event_wait(echo, &wait);
        if (ready == 0)
            return NO_ECHO;
        if (ready < 0) {
            if (errno == EINTR)
                continue;
            return SENSOR_IO;
        }

        struct gpiod_line_event edge;
        if (gpiod_line_event_read(echo, &edge) < 0)
            return SENSOR_IO;
        *stamp = to_ns(edge.ts);
        if (*stamp < start)
            continue;
        if (*stamp >= deadline || now_ns() >= deadline)
            return NO_ECHO;
        if (edge.event_type != expected)
            return BAD_ECHO;
        return SENSOR_OK;
    }
}

static Reading measure(void)
{
    Reading r = { .state = SENSOR_IO, .at = now_ns() };
    if (gpiod_line_set_value(trigger, 1) < 0)
        return r;
    struct timespec pulse = { .tv_nsec = TRIGGER_US * 1000 };
    int slept = nanosleep(&pulse, NULL);
    if (gpiod_line_set_value(trigger, 0) < 0 || slept < 0)
        return r;

    int64_t rise, fall;
    r.state = read_edge(GPIOD_LINE_EVENT_RISING_EDGE, r.at, &rise);
    if (r.state == SENSOR_OK)
        r.state = read_edge(GPIOD_LINE_EVENT_FALLING_EDGE, r.at, &fall);
    if (r.state == SENSOR_OK) {
        r.cm = (fall - rise) / 58000.0;  /* HC-SR04: 58 us per cm */
        if (r.cm < MIN_CM || r.cm > MAX_CM)
            r.state = BAD_ECHO;
    }
    return r;
}

void *sensor_thread(void *arg)
{
    Shared *car = arg;
    int64_t next = now_ns();
    for (;;) {
        Reading r = measure();
        pthread_mutex_lock(&car->lock);
        car->reading = r;
        bool done = car->done;
        pthread_mutex_unlock(&car->lock);
        if (done)
            return NULL;

        /* Absolute schedule: measuring time is part of the 100 ms. */
        next += SAMPLE_MS * NS_PER_MS;
        if (next <= r.at + 60 * NS_PER_MS || next <= now_ns())
            next = now_ns() + SAMPLE_MS * NS_PER_MS;
        struct timespec wake = from_ns(next);
        while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &wake, NULL) == EINTR)
            continue;
    }
}
