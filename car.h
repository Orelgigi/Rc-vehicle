#ifndef CAR_H
#define CAR_H

#include <stdbool.h>
#include <stdint.h>
#include <pthread.h>
#include <time.h>

#define APP_NAME "rc_vehicle"
#define GPIO_CHIP "/dev/gpiochip0"
#define PWM_CHIP 0

/* Rev E: offsets on RP1, in forward / back / left / right order. */
#define RX_PINS {17, 27, 22, 23}  // GPIO17, GPIO27, GPIO22, GPIO23
#define DIR_PINS {20, 16, 26, 21} // GPIO20, GPIO16, GPIO26, GPIO21
#define TRIG_GPIO 5               // GPIO5
#define ECHO_GPIO 6               // GPIO6

#define ENA 0 /* PWM0 channel 0, GPIO12, pin 32 */
#define ENB 1 /* PWM0 channel 1, GPIO13, pin 33 */
#define PWM_HZ 100
#define DUTY_PERCENT 40

#define TRIGGER_US 15
#define SAMPLE_MS 100
#define ECHO_TIMEOUT_MS 40
#define STALE_MS 250
#define MIN_CM 2
#define MAX_CM 400
#define STOP_CM 30
#define CONTROL_MS 5
#define MENU_MS 50
#define REPORT_MS 10000
#define NS_PER_MS 1000000LL
#define HISTORY_SIZE 4

typedef enum
{
    MANUAL,
    AUTO,
    STOP,
    EXIT_MODE
} Mode;
typedef enum
{
    WAITING,
    SENSOR_OK,
    NO_ECHO,
    BAD_ECHO,
    STALE,
    SENSOR_IO
} SensorState;
typedef enum
{
    HALT,
    FORWARD,
    REVERSE
} Drive;
typedef enum
{
    OFF,
    LEFT,
    RIGHT
} Steering;
typedef enum
{
    IDLE,
    RADIO,
    STRAIGHT,
    OBSTACLE,
    FAULT,
    CONFLICT,
    STOPPED,
    SHUTDOWN,
    HARDWARE_ERROR
} Reason;

typedef struct
{
    SensorState state;
    double cm;
    int64_t at; /* monotonic time of TRIG, nanoseconds */
} Reading;

typedef struct
{
    Mode mode;
    Reading reading;
    Drive drive;
    Steering steering;
    Reason reason;
} Status;

typedef struct
{
    Status status;
    const char *kind;
    time_t when;
} Event;

typedef struct
{
    pthread_mutex_t lock;
    Mode requested; /* menu -> drive */
    bool ready, done, menu_failed;
    Reading reading; /* sensor -> drive */
    Status live;     /* drive -> menu */
    Event history[HISTORY_SIZE]; /* Oldest to newest, for display only. */
} Shared;

static inline int64_t to_ns(struct timespec t)
{
    return t.tv_sec * 1000000000LL + t.tv_nsec;
}

static inline struct timespec from_ns(int64_t ns)
{
    return (struct timespec){ns / 1000000000LL, ns % 1000000000LL};
}

static inline int64_t now_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return to_ns(t);
}

struct gpiod_chip;
int sensor_open(struct gpiod_chip *chip);
void *sensor_thread(void *arg);
void *menu_thread(void *arg);
void log_event(Status s, const char *kind);
Status decide(Mode mode, Reading reading, const int rx[4], int64_t now);
int hardware_open(void);
int read_remote(int rx[4]);
int set_motors(Drive drive, Steering steering);
int motors_off(void);
void hardware_close(void);

#endif
