#include "car.h"
#include <gpiod.h>
#include <periphery/pwm.h>
#include <stdio.h>

static struct gpiod_chip *chip;
static struct gpiod_line_bulk receiver, directions;
static bool directions_ready;
static pwm_t *pwm[2];
static Drive current_drive = HALT;
static Steering current_steering = OFF;

static int open_channel(unsigned channel)
{
    pwm_t *p = pwm_new();
    if (!p)
        return -1;
    if (pwm_open(p, PWM_CHIP, channel) < 0) {
        fprintf(stderr, "PWM%u: %s\n", channel, pwm_errmsg(p));
        pwm_free(p);
        return -1;
    }

    pwm[channel] = p;
    if (pwm_set_frequency(p, PWM_HZ) < 0 ||
        pwm_set_duty_cycle(p, 0.0) < 0 ||
        pwm_set_polarity(p, PWM_POLARITY_NORMAL) < 0 ||
        pwm_enable(p) < 0) {
        fprintf(stderr, "PWM%u: %s\n", channel, pwm_errmsg(p));
        return -1;
    }
    return 0;
}

int hardware_open(void)
{
    unsigned rx[] = RX_PINS;
    unsigned dir[] = DIR_PINS;
    int low[4] = {0};

    chip = gpiod_chip_open(GPIO_CHIP);
    if (!chip || gpiod_chip_get_lines(chip, dir, 4, &directions) < 0 ||
        gpiod_line_request_bulk_output(&directions, APP_NAME, low) < 0) {
        perror("Direction GPIO");
        return -1;
    }
    directions_ready = true;
    if (open_channel(ENA) < 0 || open_channel(ENB) < 0)
        return -1;

    if (gpiod_chip_get_lines(chip, rx, 4, &receiver) < 0 ||
        gpiod_line_request_bulk_input(&receiver, APP_NAME) < 0 ||
        sensor_open(chip) < 0) {
        perror("Receiver or HC-SR04");
        return -1;
    }
    const double duty = DUTY_PERCENT / 100.0;

    if (pwm_set_duty_cycle(pwm[ENA], duty) < 0 ||
        pwm_set_duty_cycle(pwm[ENB], duty) < 0)
        return -1;

    return 0;
}

int read_remote(int rx[4])
{
    return gpiod_line_get_value_bulk(&receiver, rx);
}

int set_motors(Drive drive, Steering steering)
{
    if (drive == current_drive &&
        steering == current_steering)
        return 0;

    /* Restore driving PWM before moving */
    if (current_drive == HALT && drive != HALT)
    {
        if (pwm_set_duty_cycle(pwm[ENA], DUTY_PERCENT / 100.0) < 0)
            return -1;
    }
    int pins[] = {
        drive == FORWARD,
        drive == REVERSE,
        steering == LEFT,
        steering == RIGHT
    };

    if (gpiod_line_set_value_bulk(&directions, pins) < 0)
        return -1;

    /* Full dynamic braking */
    if (drive == HALT && current_drive != HALT)
    {
        if (pwm_set_duty_cycle(pwm[ENA], 1.0) < 0)
            return -1;
    }

    current_drive = drive;
    current_steering = steering;
    return 0;
}

int motors_off(void)
{
    int result = 0;
    for (unsigned i = 0; i < 2; ++i) {
        if (!pwm[i])
            continue;
        /* Leave the exported channel driving LOW. A disabled pin may float. */
        if (pwm_set_duty_cycle(pwm[i], 0.0) < 0) {
            pwm_disable(pwm[i]);
            result = -1;
        }
    }
    int low[4] = {0};
    if (directions_ready && gpiod_line_set_value_bulk(&directions, low) < 0)
        result = -1;
    return result;
}

void hardware_close(void)
{
    pwm_free(pwm[ENA]);
    pwm_free(pwm[ENB]);
    if (chip)
        gpiod_chip_close(chip);
}
