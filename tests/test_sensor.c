#include "../car.h"
#include <gpiod.h>
#include <stdio.h>

#define TEST_SAMPLES 20
#define TIMING_TOLERANCE_MS 5
#define STARTUP_MARGIN_MS 1000

/* Observe the production sensor thread. No motor or receiver requests. */
int main(void)
{
    int t10_failures = 0, t11_failures = 0, timeouts = 0;
    struct gpiod_chip *chip = gpiod_chip_open(GPIO_CHIP);
    if (!chip || sensor_open(chip) < 0) {
        perror("HC-SR04");
        if (chip)
            gpiod_chip_close(chip);
        return 1;
    }
    Shared car = { .lock = PTHREAD_MUTEX_INITIALIZER };
    pthread_t sensor;
    if (pthread_create(&sensor, NULL, sensor_thread, &car) != 0) {
        pthread_mutex_destroy(&car.lock);
        gpiod_chip_close(chip);
        return 1;
    }

    const char *names[] = { "WAITING", "OK", "TIMEOUT", "INVALID", "STALE", "I/O ERROR" };
    int64_t previous = 0;
    int64_t end = now_ns() + (TEST_SAMPLES * SAMPLE_MS + STARTUP_MARGIN_MS) * NS_PER_MS;
    int count = 0;
    while (count < TEST_SAMPLES && now_ns() < end) {
        pthread_mutex_lock(&car.lock);
        Reading r = car.reading;
        pthread_mutex_unlock(&car.lock);

        if (r.at != previous) {
            double step = previous ? (double)(r.at - previous) / NS_PER_MS : 0;
            double elapsed = (double)(now_ns() - r.at) / NS_PER_MS;

            if (previous && (step < SAMPLE_MS - TIMING_TOLERANCE_MS || step > SAMPLE_MS + TIMING_TOLERANCE_MS)) {
                printf("FAIL T10: interval %.2f ms\n", step);
                t10_failures++;
            }
            if (r.state == SENSOR_IO) {
                printf("FAIL T10: sensor I/O error\n");
                t10_failures++;
            }
            if (r.state == NO_ECHO) {
                timeouts++;
                if (elapsed < ECHO_TIMEOUT_MS || elapsed > ECHO_TIMEOUT_MS + TIMING_TOLERANCE_MS) {
                    printf("FAIL T11: timeout %.2f ms\n", elapsed);
                    t11_failures++;
                }
            }

            printf("%02d interval=%6.2f ms seen=%5.2f ms  %-9s", ++count, step, elapsed, names[r.state]);
            if (r.state == SENSOR_OK)
                printf(" %6.2f cm", r.cm);
            putchar('\n');
            previous = r.at;
        }
        struct timespec pause = from_ns(NS_PER_MS);
        nanosleep(&pause, NULL);
    }
    pthread_mutex_lock(&car.lock);
    car.done = true;
    pthread_mutex_unlock(&car.lock);
    pthread_join(sensor, NULL);
    pthread_mutex_destroy(&car.lock);
    gpiod_chip_close(chip);

    bool t10_ok = count == TEST_SAMPLES && t10_failures == 0;
    bool t11_ok = timeouts > 0 && t11_failures == 0;
    printf("T10 %s: %d/%d samples\n", t10_ok ? "PASS" : "FAIL", count, TEST_SAMPLES);
    if (timeouts)
        printf("T11 %s: %d timeouts, %d failures\n", t11_ok ? "PASS" : "FAIL", timeouts, t11_failures);
    else
        printf("T11 NOT TESTED: no NO_ECHO sample\n");
    return t10_ok && t11_ok ? 0 : 1;
}
