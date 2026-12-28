#include "car.h"
#include <stdio.h>
#include <string.h>
#include <syslog.h>

/* Keep a short display history and send every event to syslog after unlocking. */
static void publish(Shared *car, Status s, const char *kind)
{
    pthread_mutex_lock(&car->lock);
    Status old = car->live;
    car->live = s;
    if (!kind && (old.mode != s.mode || old.reading.state != s.reading.state ||
                  old.drive != s.drive || old.steering != s.steering ||
                  old.reason != s.reason))
        kind = "CHANGE";

    if (kind)
    {
        memmove(car->history, car->history + 1, (HISTORY_SIZE - 1) * sizeof car->history[0]);
        car->history[HISTORY_SIZE - 1] = (Event){s, kind, time(NULL)};
    }
    if (s.mode == EXIT_MODE)
        car->done = true;
    pthread_mutex_unlock(&car->lock);

    if (kind)
        log_event(s, kind);
}

static int drive_loop(Shared *car)
{
    int64_t report = now_ns() + REPORT_MS * NS_PER_MS;
    const struct timespec delay = from_ns(CONTROL_MS * NS_PER_MS);
    for (;;)
    {
        pthread_mutex_lock(&car->lock);
        Mode mode = car->requested;
        Reading reading = car->reading;
        bool ready = car->ready;
        bool failed = car->menu_failed;
        pthread_mutex_unlock(&car->lock);

        if (failed)
            return -1;
        if (mode == EXIT_MODE)
            return 0;
        if (ready)
        {
            int rx[4] = {0};
            if (mode == MANUAL && read_remote(rx) < 0)
                return -1;
            int64_t now = now_ns();
            Status s = decide(mode, reading, rx, now);
            if (set_motors(s.drive, s.steering) < 0)
                return -1;

            publish(car, s, NULL);
            if (now >= report)
            {
                publish(car, s, "STATUS");
                report += REPORT_MS * NS_PER_MS;
            }
        }
        nanosleep(&delay, NULL);
    }
}

int main(void)
{
    Shared car = {.lock = PTHREAD_MUTEX_INITIALIZER, .requested = MANUAL};
    pthread_t sensor, menu;
    openlog(APP_NAME, LOG_PID, LOG_LOCAL0);
    publish(&car, (Status){.mode = MANUAL, .reason = FAULT}, "START");

    bool opened = hardware_open() == 0;
    bool sensing = opened && pthread_create(&sensor, NULL, sensor_thread, &car) == 0;
    bool display = sensing && pthread_create(&menu, NULL, menu_thread, &car) == 0;
    int result = display ? drive_loop(&car) : -1;

    /* Do not wait for the other threads before commanding both motors off. */
    if (motors_off() < 0)
        result = -1;
    Status last = {.mode = EXIT_MODE, .reading = car.live.reading, .reason = result ? HARDWARE_ERROR : SHUTDOWN};
    publish(&car, last, "EXIT");
    if (sensing)
        pthread_join(sensor, NULL);
    if (display)
        pthread_join(menu, NULL);
    hardware_close();

    if (result)
    {
        const char *error = "Controller error. Verify motor power, GPIO, PWM and terminal.";
        fprintf(stderr, "%s\n", error);
        syslog(LOG_ERR, "%s", error);
    }
    closelog();
    pthread_mutex_destroy(&car.lock);
    return result ? 1 : 0;
}
