#include "../car.h"
#include <stdio.h>

/* Link the actual decision function. No hardware is opened. */
static int failures, checks;
static const int64_t now = 1000 * NS_PER_MS;

static void check(const char *test, Status s, Drive drive, Steering steering, Reason reason, SensorState sensor)
{
    checks++;
    if (s.drive != drive || s.steering != steering || s.reason != reason || s.reading.state != sensor) {
        fprintf(stderr, "FAIL %s (#%d): drive=%d steering=%d reason=%d sensor=%d\n", test, checks, s.drive, s.steering, s.reason, s.reading.state);
        failures++;
    }
}

int main(void)
{
    Reading clear = { SENSOR_OK, 31, now };
    int forward_right[4] = {1, 0, 0, 1};
    int reverse_left[4] = {0, 1, 1, 0};
    int released[4] = {0};
    int opposed[4] = {1, 1, 0, 1};

    /* T01: all 16 combinations of the four receiver lines. */
    const struct {
        int buttons[4];
        Drive drive;
        Steering steering;
        Reason reason;
    } cases[] = {
        {{0,0,0,0}, HALT,    OFF,   IDLE},
        {{1,0,0,0}, FORWARD, OFF,   RADIO},
        {{0,1,0,0}, REVERSE, OFF,   RADIO},
        {{0,0,1,0}, HALT,    LEFT,  RADIO},
        {{0,0,0,1}, HALT,    RIGHT, RADIO},
        {{1,0,1,0}, FORWARD, LEFT,  RADIO},
        {{1,0,0,1}, FORWARD, RIGHT, RADIO},
        {{0,1,1,0}, REVERSE, LEFT,  RADIO},
        {{0,1,0,1}, REVERSE, RIGHT, RADIO},
        {{1,1,0,0}, HALT,    OFF,   CONFLICT},
        {{1,1,1,0}, HALT,    OFF,   CONFLICT},
        {{1,1,0,1}, HALT,    OFF,   CONFLICT},
        {{0,0,1,1}, HALT,    OFF,   CONFLICT},
        {{1,0,1,1}, HALT,    OFF,   CONFLICT},
        {{0,1,1,1}, HALT,    OFF,   CONFLICT},
        {{1,1,1,1}, HALT,    OFF,   CONFLICT}
    };
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        const int *buttons = cases[i].buttons;
        check("T01", decide(MANUAL, clear, buttons, now), cases[i].drive, cases[i].steering, cases[i].reason, SENSOR_OK);
        check("T02", decide(AUTO, clear, buttons, now), FORWARD, OFF, STRAIGHT, SENSOR_OK);
        check("T07", decide(STOP, clear, buttons, now), HALT, OFF, STOPPED, SENSOR_OK);
        check("T08", decide(EXIT_MODE, clear, buttons, now), HALT, OFF, SHUTDOWN, SENSOR_OK);
    }

    for (int cm = (STOP_CM - 1); cm <= STOP_CM; ++cm) {
        Reading near = { SENSOR_OK, cm, now };
        check("T03", decide(MANUAL, near, forward_right, now), HALT, RIGHT, OBSTACLE, SENSOR_OK);
        check("T03", decide(MANUAL, near, reverse_left, now), REVERSE, LEFT, RADIO, SENSOR_OK);
        check("T03", decide(AUTO, near, reverse_left, now), HALT, OFF, OBSTACLE, SENSOR_OK);
    }

    SensorState errors[] = {WAITING, NO_ECHO, BAD_ECHO, SENSOR_IO};
    for (unsigned i = 0; i < sizeof errors / sizeof errors[0]; ++i) {
        Reading bad = { errors[i], 100, now };
        check("T04", decide(MANUAL, bad, reverse_left, now), HALT, OFF, FAULT, errors[i]);
        check("T04", decide(AUTO, bad, released, now), HALT, OFF, FAULT, errors[i]);
    }
    Reading too_close = { SENSOR_OK, MIN_CM - 0.01, now };
    Reading too_far = { SENSOR_OK, MAX_CM + 0.01, now };
    check("T04", decide(MANUAL, too_close, reverse_left, now), HALT, OFF, FAULT, BAD_ECHO);
    check("T04", decide(AUTO, too_far, released, now), HALT, OFF, FAULT, BAD_ECHO);

    check("T05", decide(MANUAL, clear, released, now), HALT, OFF, IDLE, SENSOR_OK);
    check("T05", decide(MANUAL, clear, opposed, now), HALT, OFF, CONFLICT, SENSOR_OK);
    check("T05", decide(MANUAL, clear, forward_right, now), FORWARD, RIGHT, RADIO, SENSOR_OK);
    check("T05", decide(AUTO, clear, reverse_left, now), FORWARD, OFF, STRAIGHT, SENSOR_OK);

    int64_t limit = now + STALE_MS * NS_PER_MS;
    check("T12", decide(MANUAL, clear, forward_right, limit - 1), FORWARD, RIGHT, RADIO, SENSOR_OK);
    check("T12", decide(MANUAL, clear, forward_right, limit), HALT, OFF, FAULT, STALE);
    check("T12", decide(AUTO, clear, released, limit + 1), HALT, OFF, FAULT, STALE);

    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
