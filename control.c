#include "car.h"

/* No GPIO, timers or saved commands. Decide from this snapshot only. */
Status decide(Mode mode, Reading reading, const int rx[4], int64_t now)
{
    if (reading.state == SENSOR_OK) {
        if (!(reading.cm >= MIN_CM && reading.cm <= MAX_CM) || reading.at > now)
            reading.state = BAD_ECHO;
        else if (now - reading.at >= STALE_MS * NS_PER_MS)
            reading.state = STALE;
    }

    Status s = { .mode = mode, .reading = reading, .drive = HALT, .steering = OFF };
    if (mode == STOP || mode == EXIT_MODE) {
        s.reason = mode == STOP ? STOPPED : SHUTDOWN;
        return s;
    }
    if (reading.state != SENSOR_OK) {
        s.reason = FAULT;
        return s;
    }

    if (mode == AUTO) {
        s.drive = FORWARD;
        s.reason = STRAIGHT;
    } else {
        bool forward = rx[0], back = rx[1], left = rx[2], right = rx[3];
        if ((forward && back) || (left && right)) {
            s.reason = CONFLICT;
            return s;
        }
        if (forward) s.drive = FORWARD;
        if (back)    s.drive = REVERSE;
        if (left)    s.steering = LEFT;
        if (right)   s.steering = RIGHT;
        s.reason = (s.drive == HALT && s.steering == OFF) ? IDLE : RADIO;
    }

    if (s.drive == FORWARD && reading.cm <= STOP_CM) {
        s.drive = HALT;
        s.reason = OBSTACLE;
    }
    return s;
}
