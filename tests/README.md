# RC Vehicle tests

The RC Vehicle PDR lists 15 required tests and two optional tests. This README covers the 15 required tests. Full acceptance also requires measurements on the Raspberry Pi 5 and the vehicle.

## Build on the Oracle Linux VM (Host)

Build from the directory containing the controller [Makefile](../Makefile) and `tests/`. The Makefile uses the Buildroot AArch64 toolchain.

```sh
make tests
scp -O tests/test_control tests/test_sensor tests/rotate.sh "root@$BOARD_IP:/tmp/"
```

This builds `tests/test_control` and `tests/test_sensor`. The shell script `rotate.sh` needs no compilation.

## What each file checks

- [test_control.c](test_control.c) links the controller's [decide()](../control.c). It compares drive, steering, decision reason and sensor state in 87 checks using simulated inputs and timestamps. It never accesses the receiver, motors or PWM pins.
- [test_sensor.c](test_sensor.c) checks T10 and T11 in one run of the HC-SR04 [sensor thread](../sensor.c). The test binary holds TRIG low once to provoke a timeout, then collects `TEST_SAMPLES` regular readings. The summary shows a separate PASS or FAIL for each test and the number of valid distances. Both timing checks must pass for exit code 0.
- [rotate.sh](rotate.sh) sends 1,800 numbered messages between two markers through `logger` and [syslog-ng](../overlay/etc/syslog-ng.conf). It checks retention independently of the controller. **Rotation deliberately removes older vehicle logs.**

## Test status

- ✅ **Implemented** means a test in this folder automatically checks at least one expected result for that ID. Some checks cover the control decision only.
- ❌ **No automated check** means the files either provide observations for manual review.

The symbols describe test coverage. They do not indicate whether a feature exists in the controller or whether the vehicle passed the test.

## Functional requirements

PDR slides 3 and 14 define the requirements and tests. All check counts below refer to `test_control.c`.

| Test | Implemented | Requirement | Automated checks | Remaining system check |
| --- | --- | --- | --- | --- |
| T01 | ✅ | FR-01 · Manual driving | 16 checks cover every button combination, including turns while driving, released buttons and conflicts. | The receiver and motors respond to the physical buttons in the correct directions. |
| T02 | ✅ | FR-02 · Autonomous driving | All 16 combinations at 31 cm produce forward drive with steering off. | The vehicle drives straight in Auto regardless of remote input. |
| T03 | ✅ | FR-03 · Front obstacle | 6 checks at 29 and 30 cm block forward drive even during a turn. Manual still allows steering and reverse. Auto stops both axes. | The response time from detection to drive cutoff and the distance traveled before stopping require measurement. |
| T04 | ✅ | FR-04 · Sensor fault | 10 checks expect both axes to stop at startup, on missing or invalid echoes, on I/O errors and at 1.99 or 400.01 cm. T12 covers stale data. | ENA and ENB stay low until a valid reading arrives. |
| T05 | ✅ | FR-05 · Recovery | 4 checks repeat inputs from T01 and T02 at 31 cm. Released or conflicting buttons stop both axes. Forward-right works in Manual. Auto drives straight. | When the distance changes from 30 to 31 cm, motion resumes only if a fresh reading and the current command allow it. |
| T06 | ❌ | FR-06 · Mode selection | None. | Manual, Auto, Stop and Exit each take effect through the SSH menu. |
| T07 | ✅ | FR-07 · Stop | All 16 input combinations in Stop produce `HALT` and `OFF`. | Both PWM channels stay at 0% duty until a driving mode is selected. |
| T08 | ✅ | FR-08 · Exit | 16 checks call `decide(EXIT_MODE, …)`. The [actual exit path](../main.c) bypasses that call and invokes `motors_off()`. | ENA and ENB go low before normal exit and remain low afterward. |
| T09 | ❌ | FR-09 · Event log | None. T15 generates its own messages. | The controller logs faults, mode and motion changes, and the resulting decisions. |

## Timing and storage

PDR slides 4 and 15 give the original targets. T10 and T11 follow the timing settings in [car.h](../car.h). The test defines its own `TIMING_TOLERANCE_MS` to allow for scheduling and polling delays.

| Test | Implemented | Requirement | Evidence from the test files | Acceptance criterion |
| --- | --- | --- | --- | --- |
| T10 | ✅ | NFR-01 · Sampling | All regular samples must arrive without I/O errors. The intervals between their start times must fall within `SAMPLE_MS ± TIMING_TOLERANCE_MS`. The forced timeout is excluded. | The PDR specifies 100 ms between TRIG rising edges. Physical pulse timing and distance accuracy require separate measurements. |
| T11 | ✅ | NFR-02 · Echo timeout | Only the test binary suppresses the first TRIG pulse. The sensor thread must report `NO_ECHO` between `ECHO_TIMEOUT_MS` and `ECHO_TIMEOUT_MS + TIMING_TOLERANCE_MS`, including polling delay. | The PDR specifies one 40 ms deadline for both edges. This checks a missing rising edge. A rising edge followed by a missing falling edge still requires a separate check. |
| T12 | ✅ | NFR-03 · Data freshness | 3 checks in `test_control.c` accept a reading 1 ns below 250 ms and reject it at 250 ms and 1 ns above. | Stale data stops both axes. The test verifies the decision only. |
| T13 | ❌ | NFR-04 · Responsiveness | No test combines sensing, menu input, logging and motor control. | Sampling continues during typing and logging. Stop sets both PWM channels to 0% duty. |
| T14 | ❌ | NFR-05 · Reporting | No test checks the controller's reporting interval. | A `STATUS` record appears every 10 seconds even when nothing changes. |
| T15 | ✅ | NFR-06 · Log retention | `rotate.sh` checks a 1 MiB `tmpfs`, exactly three files and two archives of 262,144–264,191 bytes each. It finds `FIRST` before rotation, then checks that `FIRST` is gone and `LAST` is in the active file. | Rotation at 256 KiB keeps one active log and two archives in RAM, discarding the oldest log. |

T15 checks the final files and markers. It prints disk usage without checking the amount used, and its final search treats a read error the same as an absent `FIRST` marker.
