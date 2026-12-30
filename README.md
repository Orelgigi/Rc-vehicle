# RC Vehicle Controller – Raspberry Pi 5

An Embedded Linux project that transforms a conventional radio-controlled
vehicle into a vehicle with obstacle detection, manual driving and autonomous
straight-line driving capabilities.

The system is implemented in C and runs on a Raspberry Pi 5 using a custom
Buildroot Linux image.

It combines hardware PWM, GPIO control, ultrasonic distance measurement,
multithreading, process supervision, event logging and an interactive
terminal-based interface over SSH.

> [!IMPORTANT]
> ## Required Buildroot Patch
>
> **This project requires the following repository to build and run the
> complete vehicle system.**
>
> **[Rc-vehicle-patch](https://github.com/Orelgigi/Rc-vehicle-patch)**
>
> The patch provides the Buildroot integration, hardware configuration,
> required libraries, startup scripts, process supervision and logging
> infrastructure used by the controller.
>
> The application source code in this repository alone is insufficient
> to reproduce the complete working system.
>
> Apply the patch to the original course Buildroot distribution before
> building the Raspberry Pi image.

---

## Table of Contents

- [Project Overview](#project-overview)
- [Operating Modes](#operating-modes)
- [Hardware and Software](#hardware-and-software)
- [Project Structure](#project-structure)
- [Software Architecture](#software-architecture)
- [Module Responsibilities](#module-responsibilities)
- [Design Decisions](#design-decisions)
- [Module Interaction](#module-interaction)
- [Multithreading and Synchronization](#multithreading-and-synchronization)
- [Control Logic and Safety](#control-logic-and-safety)
- [Buildroot Integration](#buildroot-integration)
- [Makefile and Build Artifacts](#makefile-and-build-artifacts)
- [Building the System](#building-the-system)
- [Running the Vehicle](#running-the-vehicle)
- [Logging and Process Supervision](#logging-and-process-supervision)
- [Testing](#testing)

---

## Project Overview

The Raspberry Pi 5 acts as the central controller of the vehicle.

It receives commands from the original radio receiver, continuously
measures the distance to obstacles using an ultrasonic sensor and
determines which motor commands are allowed.

The controller supports manual and autonomous operation while applying
the same obstacle detection and sensor validation rules in both modes.

The operator can monitor the vehicle and change its operating mode through
an interactive terminal interface over SSH.

### Main Features

- Manual driving using the original RC transmitter.
- Autonomous forward driving.
- Front obstacle detection at 30 cm.
- Automatic forward-motion recovery when the path becomes clear.
- Sensor failure and stale-data detection.
- Conflicting remote-command detection.
- Hardware PWM control for both motors.
- Interactive ncurses terminal interface.
- Multithreaded application architecture.
- Automatic startup and process supervision using Monit.
- RAM-based event logging with automatic log rotation.
- Integration into a custom Buildroot Linux image.

---

## Operating Modes

| Mode | Description |
| --- | --- |
| **MANUAL** | The operator controls movement and steering using the original RC transmitter. Obstacle protection remains active. |
| **AUTO** | The vehicle drives straight while the path is clear. It stops when an obstacle is detected and resumes automatically when the path clears. |
| **STOP** | Both motor direction commands are cleared. The application and monitoring interface remain active. |
| **EXIT** | The controller stops both motors, releases hardware resources and triggers an orderly Raspberry Pi shutdown through the startup script. |

The application starts in **MANUAL** mode.

Motor commands remain blocked until the controller receives a valid
distance measurement and the terminal interface is ready.

---

## Hardware and Software

### Hardware Components

| Component | Responsibility |
| --- | --- |
| Raspberry Pi 5 | Main processing unit and vehicle controller |
| XS-531R | Receives commands from the original RC transmitter |
| HC-SR04 | Measures the distance to obstacles ahead |
| L298N | Controls the drive and steering motors |
| DC Drive Motor | Controls forward and reverse movement |
| DC Steering Motor | Controls left and right steering |

### Software Environment

| Component | Technology |
| --- | --- |
| Development Host | Oracle Linux VM |
| Target Platform | Raspberry Pi 5 – AArch64 |
| Operating System | Embedded Linux |
| Build System | Buildroot 2026.08 |
| Programming Language | C – GNU11 |
| Multithreading | POSIX Threads |
| GPIO | libgpiod |
| Hardware PWM | c-periphery |
| Terminal Interface | ncurses |
| Remote Access | SSH – Dropbear |
| Session Management | GNU Screen |
| Process Supervision | Monit |
| Logging | syslog and syslog-ng |

### GPIO Configuration

The GPIO assignments are defined in [car.h](car.h).

| Signal | GPIO | Direction |
| --- | --- | --- |
| RC Forward | GPIO17 | Input |
| RC Reverse | GPIO27 | Input |
| RC Left | GPIO22 | Input |
| RC Right | GPIO23 | Input |
| Drive Forward | GPIO20 | Output |
| Drive Reverse | GPIO16 | Output |
| Steering Left | GPIO26 | Output |
| Steering Right | GPIO21 | Output |
| HC-SR04 TRIG | GPIO5 | Output |
| HC-SR04 ECHO | GPIO6 | Input |
| L298N ENA | GPIO12 | Hardware PWM |
| L298N ENB | GPIO13 | Hardware PWM |

### PWM Configuration

| Parameter | Value |
| --- | --- |
| PWM Controller | PWM0 |
| Drive Channel | Channel 0 – ENA |
| Steering Channel | Channel 1 – ENB |
| Frequency | 100 Hz |
| Duty Cycle | 40% |

The Raspberry Pi hardware PWM peripheral generates both PWM signals.

During normal operation, the controller maintains the configured duty
cycle and controls movement through the L298N direction inputs.

During application shutdown, the controller attempts to set both PWM
channels to a 0% duty cycle and clears all direction outputs.

---

## Project Structure

```text
Rc-vehicle/
├── README.md
├── Makefile
├── car.h
├── main.c
├── control.c
├── hardware.c
├── sensor.c
├── menu.c
├── .gitignore
│
└── tests/
    ├── README.md
    ├── test_control.c
    ├── test_sensor.c
    └── rotate.sh
```

The repository contains five application source files, one shared header
file, a Makefile and a dedicated testing directory.

The Buildroot package, board configuration and system startup files are
maintained separately in the
[Rc-vehicle-patch repository](https://github.com/Orelgigi/Rc-vehicle-patch).

---

## Software Architecture

The application follows a modular, multithreaded architecture based on
separation of responsibilities.

The software separates hardware access, distance measurement, driving
decisions, user interaction and application management.

Each module has a specific responsibility and communicates with the
other modules through defined function interfaces and shared data
structures.

### Architecture Diagram

```mermaid
flowchart TD

    USER["Operator over SSH"]
    REMOTE["RC Receiver<br/>XS-531R"]
    ULTRA["Ultrasonic Sensor<br/>HC-SR04"]

    subgraph APP["RC Vehicle Application"]

        MENU["menu.c<br/>User Interface"]
        SENSOR["sensor.c<br/>Distance Measurement"]
        SHARED["Shared Data<br/>car.h + Mutex"]
        MAIN["main.c<br/>Main Control Loop"]
        CONTROL["control.c<br/>Decision Logic"]
        HARDWARE["hardware.c<br/>GPIO and PWM"]
        LOG["log_event - menu.c"]

    end

    MOTOR["L298N Motor Driver"]
    DRIVE["Drive Motor"]
    STEER["Steering Motor"]
    SYSLOG["syslog-ng"]
    FILE["vehicle.log"]

    USER <-->|Screen / ncurses| MENU

    ULTRA <-->|TRIG / ECHO| SENSOR
    SENSOR -->|Reading| SHARED

    MENU -->|Requested Mode| SHARED
    SHARED -->|Status and History| MENU

    SHARED -->|Mode and Reading| MAIN
    MAIN -->|Live Status and Events| SHARED

    REMOTE -->|GPIO Inputs| HARDWARE
    HARDWARE -->|Remote Commands| MAIN

    MAIN -->|Input Snapshot| CONTROL
    CONTROL -->|Driving Decision| MAIN

    MAIN -->|Motor Commands| HARDWARE
    HARDWARE -->|GPIO and PWM| MOTOR

    MOTOR --> DRIVE
    MOTOR --> STEER

    MAIN --> LOG
    LOG --> SYSLOG
    SYSLOG --> FILE
```

The main control loop is responsible for applying motor commands.

The sensor thread publishes distance measurements, while the menu thread
publishes operator requests and displays the current vehicle status.

The decision-making module evaluates the available inputs and returns
the required driving and steering commands.

---

## Module Responsibilities

### `car.h` – Shared Definitions and Interfaces

[View source](car.h)

The central header file defines the common interface used by all
application modules.

It contains:

- GPIO pin assignments.
- PWM configuration.
- Timing constants.
- Distance thresholds.
- Enumerations.
- Shared data structures.
- Function declarations.
- Monotonic time conversion functions.

The main data structures are:

| Structure | Purpose |
| --- | --- |
| `Reading` | Stores the sensor state, measured distance and measurement timestamp. |
| `Status` | Represents the current operating mode, sensor reading, drive command, steering command and decision reason. |
| `Event` | Stores a status snapshot, event type and timestamp. |
| `Shared` | Contains the shared application state, synchronization mutex and event history. |

Centralizing these definitions ensures that all modules use consistent
configuration values and data types.

---

### `main.c` – Application Management and Control Loop

[View source](main.c)

The entry point of the application.

It manages the complete application lifecycle.

Responsibilities include:

- Initializing shared application data.
- Initializing the logging mechanism.
- Opening hardware resources.
- Creating the sensor and menu threads.
- Running the main control loop.
- Reading remote commands in Manual mode.
- Calling the decision-making logic.
- Applying motor commands.
- Publishing vehicle status and events.
- Managing application shutdown.
- Joining threads and releasing resources.

#### Main Functions

| Function | Responsibility |
| --- | --- |
| `main()` | Initializes, runs and shuts down the application. |
| `drive_loop()` | Executes the continuous vehicle control loop. |
| `publish()` | Updates the live status, maintains event history and triggers logging. |

The main thread coordinates the application and has exclusive
responsibility for issuing motor commands.

---

### `control.c` – Driving Decision Logic

[View source](control.c)

This module implements the vehicle's driving and safety rules.

Its primary function is:

```c
Status decide(Mode mode,
              Reading reading,
              const int rx[4],
              int64_t now);
```

The function receives a snapshot of the current inputs and determines
the required vehicle behavior.

#### Inputs

- Current operating mode.
- Latest distance measurement.
- Remote-control commands.
- Current monotonic timestamp.

#### Outputs

- Drive direction.
- Steering direction.
- Validated sensor state.
- Decision reason.

The function handles:

- Manual driving.
- Autonomous driving.
- Obstacle detection.
- Sensor failures.
- Stale measurements.
- Conflicting remote commands.
- Stop requests.

The decision logic does not access GPIO, PWM or terminal resources.

Given the same inputs, it produces the same decision without depending
on previous motor commands.

This design allows the control logic to be tested independently using
simulated inputs.

---

### `hardware.c` – Hardware Abstraction

[View source](hardware.c)

This module manages the physical interfaces between the Raspberry Pi
and the vehicle hardware.

It uses `libgpiod` for GPIO access and `c-periphery` for hardware PWM
control.

Responsibilities include:

- Opening the GPIO chip.
- Configuring motor direction outputs.
- Configuring receiver inputs.
- Initializing both hardware PWM channels.
- Initializing the sensor GPIO resources through `sensor_open()`.
- Reading RC receiver commands.
- Applying drive and steering commands.
- Stopping the motors during shutdown.
- Releasing hardware resources.

#### Main Functions

| Function | Responsibility |
| --- | --- |
| `hardware_open()` | Initializes GPIO, PWM, receiver and sensor resources. |
| `read_remote()` | Reads the four receiver inputs. |
| `set_motors()` | Applies drive and steering direction commands. |
| `motors_off()` | Sets PWM duty cycles to zero and clears direction outputs during shutdown. |
| `hardware_close()` | Releases allocated hardware resources. |

The module also tracks the last applied motor commands to avoid
unnecessary GPIO writes when the requested directions remain unchanged.

---

### `sensor.c` – Ultrasonic Distance Measurement

[View source](sensor.c)

This module manages the HC-SR04 ultrasonic sensor.

It operates in a dedicated thread and periodically publishes a new
distance measurement.

Responsibilities include:

- Configuring the TRIG and ECHO GPIO lines.
- Generating the trigger pulse.
- Waiting for rising and falling ECHO events.
- Measuring the echo pulse duration.
- Converting pulse duration into distance.
- Detecting measurement timeouts.
- Validating the measured distance.
- Publishing measurements to the shared application state.

#### Main Functions

| Function | Responsibility |
| --- | --- |
| `sensor_open()` | Initializes the sensor GPIO lines. |
| `read_edge()` | Waits for the expected GPIO edge within the measurement deadline. |
| `measure()` | Performs a complete distance measurement. |
| `sensor_thread()` | Executes the periodic measurement loop. |

The module uses a monotonic clock and absolute scheduling to maintain
the intended sampling interval.

Both ECHO edges share a single 40 ms measurement deadline.

---

### `menu.c` – User Interface and Event Formatting

[View source](menu.c)

This module implements the interactive terminal interface using ncurses.

It operates in a dedicated thread and allows the operator to control
the vehicle through an SSH connection.

Responsibilities include:

- Displaying the operating menu.
- Handling keyboard input.
- Publishing requested operating modes.
- Displaying live vehicle status.
- Displaying the latest four events.
- Formatting event messages for syslog.

#### Main Functions

| Function | Responsibility |
| --- | --- |
| `menu_thread()` | Initializes and operates the terminal interface. |
| `draw()` | Displays the menu and live vehicle status. |
| `draw_event()` | Displays individual event records. |
| `select_mode()` | Updates the requested operating mode. |
| `log_event()` | Formats and sends controller events to syslog. |

Only the menu thread accesses ncurses.

The main control thread calls `log_event()` when an event needs to be
recorded.

---

## Design Decisions

### Why Separate the Application into Multiple Files?

The application is divided into modules according to their responsibilities.

This structure improves maintainability, testability and hardware
independence while reducing dependencies between unrelated parts of
the application.

| Design Decision | Engineering Justification |
| --- | --- |
| Separate `control.c` from `hardware.c` | Driving decisions can be tested without accessing physical hardware. |
| Separate `sensor.c` from the control loop | Waiting for ultrasonic measurements does not block the main driving loop. |
| Separate `menu.c` from the control loop | Keyboard input and terminal rendering can operate independently of vehicle control. |
| Centralize definitions in `car.h` | All modules share consistent types, thresholds, timing parameters and function interfaces. |
| Manage the lifecycle in `main.c` | Initialization, execution, error handling and shutdown follow one coordinated sequence. |
| Use a dedicated `tests/` directory | Test programs remain separate from the production executable. |
| Maintain Buildroot changes in a separate repository | Application development and operating-system integration can be maintained independently. |

### Example of Maintainability

Changing the obstacle detection threshold requires updating the
`STOP_CM` configuration in `car.h`.

Changing the driving decision policy primarily affects `control.c`.

Changing the motor control implementation primarily affects `hardware.c`.

Changing the terminal layout affects `menu.c`.

Replacing the ultrasonic measurement implementation primarily affects
`sensor.c`, provided that the existing `Reading` interface is preserved.

This separation limits the number of modules affected by each change.

---

## Module Interaction

The modules communicate through function calls and shared application
data.

### Function Dependencies

| Calling Module | Called Module | Function | Purpose |
| --- | --- | --- | --- |
| `main.c` | `hardware.c` | `hardware_open()` | Initialize hardware resources. |
| `hardware.c` | `sensor.c` | `sensor_open()` | Configure the ultrasonic sensor. |
| `main.c` | `sensor.c` | `sensor_thread()` | Execute the sensor worker thread. |
| `main.c` | `menu.c` | `menu_thread()` | Execute the terminal worker thread. |
| `main.c` | `hardware.c` | `read_remote()` | Obtain remote-control commands. |
| `main.c` | `control.c` | `decide()` | Calculate the required vehicle behavior. |
| `main.c` | `hardware.c` | `set_motors()` | Apply the calculated motor commands. |
| `main.c` | `menu.c` | `log_event()` | Record controller events. |
| `main.c` | `hardware.c` | `motors_off()` | Command both motors off during shutdown. |
| `main.c` | `hardware.c` | `hardware_close()` | Release hardware resources. |

### Runtime Example

Consider a vehicle operating in Manual mode with the operator pressing
Forward and Right while approaching an obstacle.

1. `sensor.c` measures a distance of 20 cm.
2. The sensor thread updates the shared `Reading` structure.
3. `main.c` retrieves the latest measurement and requested mode.
4. `hardware.c` reads the Forward and Right receiver inputs.
5. `main.c` passes the input snapshot to `decide()` in `control.c`.
6. `control.c` identifies an obstacle within the 30 cm threshold.
7. The decision blocks forward movement and preserves right steering.
8. `hardware.c` applies the resulting motor directions.
9. `main.c` publishes the updated status.
10. `menu.c` displays the result and formats the corresponding log event.

The resulting vehicle status is:

```text
Mode       MANUAL
Distance   20.00 cm
Sensor     OK
Drive      STOP
Steering   RIGHT
Decision   Forward blocked
```

This behavior allows the operator to steer or reverse away from an
obstacle while forward movement remains blocked.

---

## Multithreading and Synchronization

The controller runs as a single Linux process containing three POSIX
threads.

The main thread creates two additional worker threads using
`pthread_create()`.

| Thread | Source File | Responsibility | Timing |
| --- | --- | --- | --- |
| Main Control Thread | `main.c` | Evaluate inputs and apply motor commands. | 5 ms loop delay |
| Sensor Thread | `sensor.c` | Measure obstacle distance. | 100 ms sampling interval |
| Menu Thread | `menu.c` | Display status and process keyboard input. | 50 ms input timeout |

These values are configured in `car.h`.

The timing values represent the intended application behavior under
Linux scheduling. Actual execution intervals may vary with system load.

### Why Use Multiple Threads?

The three tasks have different timing requirements.

An ultrasonic measurement may wait up to 40 ms for an echo.

The terminal interface may wait for keyboard input.

Motor control requires frequent evaluation of the current vehicle state.

Executing all three tasks sequentially would introduce unnecessary
delays into the control loop.

Dedicated threads allow each task to operate independently.

### Shared Memory

The threads communicate through the `Shared` structure defined in
`car.h`.

```c
typedef struct
{
    pthread_mutex_t lock;

    Mode requested;

    bool ready;
    bool done;
    bool menu_failed;

    Reading reading;
    Status live;

    Event history[HISTORY_SIZE];

} Shared;
```

### Shared Data Flow

| Shared Field | Written By | Read By |
| --- | --- | --- |
| `requested` | Menu thread | Main thread |
| `reading` | Sensor thread | Main thread |
| `live` | Main thread | Menu thread |
| `history` | Main thread | Menu thread |
| `ready` | Menu thread | Main thread |
| `done` | Main thread | Sensor and menu threads |
| `menu_failed` | Menu thread | Main thread |

### Synchronization

A POSIX mutex protects concurrent access to shared application data.

```c
pthread_mutex_lock(&car->lock);

/* Access shared application data */

pthread_mutex_unlock(&car->lock);
```

Each thread copies or updates the required data while holding the mutex.

Hardware operations, distance measurements, terminal rendering and
syslog calls are performed outside the critical sections.

This keeps the critical sections short and reduces unnecessary blocking
between threads.

---

## Control Logic and Safety

The controller evaluates the current inputs before applying motor
commands.

### Configuration Parameters

| Parameter | Value | Purpose |
| --- | --- | --- |
| `STOP_CM` | 30 cm | Forward-motion blocking threshold |
| `MIN_CM` | 2 cm | Minimum valid measurement |
| `MAX_CM` | 400 cm | Maximum valid measurement |
| `SAMPLE_MS` | 100 ms | Sensor sampling interval |
| `TRIGGER_US` | 15 µs | Requested ultrasonic trigger pulse duration |
| `ECHO_TIMEOUT_MS` | 40 ms | Maximum echo measurement time |
| `STALE_MS` | 250 ms | Maximum accepted measurement age, exclusive |
| `CONTROL_MS` | 5 ms | Main control loop delay |
| `MENU_MS` | 50 ms | Menu input timeout |
| `REPORT_MS` | 10 seconds | Periodic status logging interval |
| `HISTORY_SIZE` | 4 | Number of events displayed in the menu |

### Decision Priority

The following table describes the main control rules.

| Condition | Drive | Steering | Decision |
| --- | --- | --- | --- |
| Stop requested | STOP | OFF | User stop |
| Invalid sensor measurement | STOP | OFF | Sensor fault |
| Measurement age ≥ 250 ms | STOP | OFF | Sensor fault |
| Conflicting Manual commands | STOP | OFF | RC conflict |
| Manual forward with obstacle ≤ 30 cm | STOP | Requested steering | Forward blocked |
| Manual reverse with valid measurement | REVERSE | Requested steering | Remote |
| Autonomous mode with clear path | FORWARD | OFF | Path clear |
| Autonomous mode with obstacle ≤ 30 cm | STOP | OFF | Forward blocked |
| No Manual commands | STOP | OFF | Idle |

### Sensor States

| State | Meaning |
| --- | --- |
| `WAITING` | No measurement is available yet. |
| `SENSOR_OK` | A valid measurement is available. |
| `NO_ECHO` | The expected echo was not received before the deadline. |
| `BAD_ECHO` | The measurement or edge sequence is invalid. |
| `STALE` | The latest measurement is too old. |
| `SENSOR_IO` | A GPIO operation failed. |

A sensor fault blocks both driving and steering.

Once a valid measurement becomes available, the controller evaluates
the current operating mode and commands again.

> [!WARNING]
> The 30 cm threshold determines when forward movement is blocked.
> The physical stopping distance depends on vehicle speed, inertia,
> sensor timing and surface conditions.
>
> The front-facing sensor cannot detect obstacles behind the vehicle
> or to its sides.

---

## Buildroot Integration

The complete project is distributed across two repositories.

| Repository | Responsibility |
| --- | --- |
| [Rc-vehicle](https://github.com/Orelgigi/Rc-vehicle) | Application source code, control logic, hardware access, user interface, Makefile and tests. |
| [Rc-vehicle-patch](https://github.com/Orelgigi/Rc-vehicle-patch) | Buildroot integration, system configuration, required packages, hardware PWM configuration, startup scripts, logging and process supervision. |

### Why Is the Patch Required?

The controller depends on specific operating-system features and
hardware configuration.

The Buildroot patch prepares the Raspberry Pi environment required by
the application.

It provides:

- The `rc-vehicle` Buildroot package.
- Integration with the Buildroot package selection system.
- Cross-compilation using the Buildroot AArch64 toolchain.
- Installation of the controller into `/usr/bin/rc_vehicle`.
- Hardware PWM configuration for GPIO12 and GPIO13.
- Required application libraries and system services.
- Automatic startup during system boot.
- Monit process supervision.
- GNU Screen terminal session management.
- RAM-based logging and automatic log rotation.
- File ownership and permission configuration.
- SSH access and network configuration.

### Buildroot Package Integration

The patch adds the following package files:

```text
package/
├── Config.in
└── rc-vehicle/
    ├── Config.in
    └── rc-vehicle.mk
```

The Buildroot package selects the application through:

```text
BR2_PACKAGE_RC_VEHICLE=y
```

The package definition specifies the application source and dependencies.

```makefile
RC_VEHICLE_VERSION = v1.0
RC_VEHICLE_SITE = https://github.com/Orelgigi/Rc-vehicle.git
RC_VEHICLE_SITE_METHOD = git
RC_VEHICLE_DEPENDENCIES = libgpiod c-periphery ncurses
```

During the build, Buildroot downloads the application source from
the [v1.0 release](https://github.com/Orelgigi/Rc-vehicle/tree/v1.0),
invokes the application Makefile using its target cross-compiler and
installs the resulting executable into the target filesystem.

The default build follows the configured Git tag.

Changes to the `main` branch are included only when the package version
or source configuration is updated accordingly.

### System Integration Files

| File | Purpose |
| --- | --- |
| `config_5.txt` | Enables the two hardware PWM channels. |
| `trn_raspberrypi5_defconfig` | Configures the Buildroot system and required packages. |
| `permissions.txt` | Defines ownership and permissions for system files. |
| `S00rc-logs` | Prepares RAM-based logging directories. |
| `S30rc-vehicle` | Manages controller startup, the Screen session, Monit supervision and Raspberry Pi shutdown following a successful application exit. |
| `monitrc` | Defines process monitoring and recovery rules. |
| `syslog-ng.conf` | Configures event routing and log rotation. |
| `wpa_supplicant.conf` | Configures wireless network access. |

For the complete Buildroot patch structure and integration details,
see the [Buildroot Patch Documentation](https://github.com/Orelgigi/Rc-vehicle-patch).

---

## Makefile and Build Artifacts

The [Makefile](Makefile) builds the application and its test programs
using an AArch64 cross-compiler.

### Compiler

The default compiler is:

```makefile
CC = $(HOME)/rpi-buildroot-2026.08/output/host/bin/aarch64-linux-gcc
```

During a Buildroot package build, Buildroot overrides `CC` with its
configured target compiler.

### Compilation Flags

```makefile
CFLAGS = -std=gnu11 -Wall -Wextra -O2 -pthread
```

| Flag | Purpose |
| --- | --- |
| `-std=gnu11` | Use GNU C11 language features. |
| `-Wall` | Enable common compiler warnings. |
| `-Wextra` | Enable additional compiler warnings. |
| `-O2` | Enable compiler optimizations. |
| `-pthread` | Enable POSIX thread support. |

### Linked Libraries

| Library | Purpose |
| --- | --- |
| `-lgpiod` | GPIO input, output and edge-event handling. |
| `-lperiphery` | Hardware PWM configuration and control. |
| `-lncurses` | Interactive terminal interface. |

### Application Build Targets

Run the following commands from the `Rc-vehicle/` directory on the
**Oracle Linux VM / Host**, after preparing the Buildroot toolchain
and required target libraries.

| Command | Output | Description |
| --- | --- | --- |
| `make` | `rc_vehicle` | Builds the main application. |
| `make rc_vehicle` | `rc_vehicle` | Explicitly builds the main application target. |
| `make tests` | `tests/test_control` and `tests/test_sensor` | Builds both test executables. |
| `make tests/test_control` | `tests/test_control` | Builds the decision-logic test. |
| `make tests/test_sensor` | `tests/test_sensor` | Builds the ultrasonic sensor test. |
| `make clean` | Removes generated executables | Cleans the application build outputs. |

### Main Application Build

```text
main.c
control.c
hardware.c
sensor.c
menu.c
car.h
    │
    ▼
AArch64 Cross-Compiler
    │
    ▼
rc_vehicle
```

The Makefile compiles and links all five application source files
in a single compiler invocation.

The resulting executable is:

```text
rc_vehicle
```

### Test Build

```text
tests/test_control.c + control.c + car.h
                    │
                    ▼
           tests/test_control


tests/test_sensor.c + sensor.c + car.h
                    │
                    ▼
           tests/test_sensor
```

The `rotate.sh` test is a shell script and requires no compilation.

The `make tests` target builds the test programs without executing them.

### Generated Application Files

After running `make` and `make tests`, the generated executables are:

```text
Rc-vehicle/
├── rc_vehicle
└── tests/
    ├── test_control
    └── test_sensor
```

The executables are cross-compiled for the Raspberry Pi 5 target.

### Buildroot Build Artifacts

Running `make` inside the patched Buildroot directory builds the
complete embedded Linux system.

| Artifact | Purpose |
| --- | --- |
| `output/host/` | Cross-compilation toolchain and host development tools. |
| `output/build/` | Package source and build directories. |
| `output/target/` | Target filesystem staging tree. |
| `output/target/usr/bin/rc_vehicle` | Installed vehicle controller executable. |
| `output/images/` | Generated system images and boot files. |
| `output/images/sdcard.img` | Complete bootable image for the Raspberry Pi 5 microSD card. |

The application Makefile produces executable files.

The Buildroot Makefile integrates the application, Linux kernel,
root filesystem, libraries and system configuration into a complete
bootable image.

---

## Building the System

### Prerequisites

- Oracle Linux development VM.
- Original course Buildroot 2026.08 distribution.
- Git and the required Buildroot development tools.
- Internet access for source downloads.
- Raspberry Pi 5.
- microSD card.

### Step 1 – Obtain the Required Files

Download the original Buildroot distribution provided at the beginning
of the Embedded Linux course.

- [Original Course Buildroot 2026.08 Distribution](https://drive.google.com/file/d/1mkgeWH0U-tEYwauwqbapVBqChGY1iXyW/view?usp=sharing)
- [Required RC Vehicle Patch](https://github.com/Orelgigi/Rc-vehicle-patch)

Place the original archive and the patch file in the same working
directory.

```text
working-directory/
├── rpi-buildroot-2026.08.tar.gz
└── rc-vehicle.patch
```

### Step 2 – Extract Buildroot and Apply the Patch

**Oracle Linux VM / Host**

```bash
tar -xzf rpi-buildroot-2026.08.tar.gz
cd rpi-buildroot-2026.08
```

Check that the patch applies successfully.

```bash
git apply --check ../rc-vehicle.patch
```

Apply the patch.

```bash
git apply ../rc-vehicle.patch
```

Use a fresh copy of the original course Buildroot distribution.

### Step 3 – Load the Project Configuration

**Oracle Linux VM / Host**

```bash
make trn_raspberrypi5_defconfig
```

Review the local network configuration and access credentials before
building or deploying the image.

### Step 4 – Build the Complete System

**Oracle Linux VM / Host**

```bash
make
```

Buildroot downloads the configured controller version, cross-compiles
the application and installs it into the target filesystem.

### Step 5 – Verify the Build Artifacts

**Oracle Linux VM / Host**

After a successful build, verify the application and image files.

```bash
ls -lh output/target/usr/bin/rc_vehicle
ls -lh output/images/sdcard.img
```

The complete bootable image is located at:

```text
output/images/sdcard.img
```

Write the generated image to the intended microSD card using the
course imaging procedure.

Verify the selected storage device before writing the image, since
the operation erases its existing contents.

Insert the microSD card into the powered-off Raspberry Pi 5 and boot
the system.

---

## Running the Vehicle

> [!WARNING]
> Disconnect motor power during the initial system checks.
> Release all remote-control buttons before starting the controller.
> The application starts automatically in Manual mode.

### Automatic Startup

The Buildroot image includes the required startup scripts.

```text
Raspberry Pi Boot
        │
        ▼
   BusyBox Init
        │
        ▼
   S00rc-logs
        │
        ▼
    syslog-ng
        │
        ▼
  S30rc-vehicle
        │
        ▼
       Monit
        │
        ▼
   GNU Screen
        │
        ▼
 /usr/bin/rc_vehicle
```

### Connect Using SSH

**Oracle Linux VM / Host**

Replace `PI_IP` with the current IP address of the Raspberry Pi.

```bash
ssh root@PI_IP
```

### Open the Vehicle Control Interface

**Raspberry Pi 5 / Target**

```bash
screen -r vehicle
```

The terminal must support at least 60 columns and 20 rows.

### Terminal Interface

```text
┌──────────────────────────────────────────────────────────┐
│                    RC VEHICLE CONTROL                    │
├─────────────────────────────┬────────────────────────────┤
│       MAIN MENU             │     LIVE STATUS            │
│                             │ Mode       MANUAL          │
│  > Manual Mode              │ Distance   20.00 cm        │
│    Autonomous Mode          │ Sensor     OK              │
│    Stop Vehicle             │ Drive      STOP            │
│    Exit                     │ Steering   RIGHT           │
│                             │ Decision   Forward blocked │
├─────────────────────────────┴────────────────────────────┤
│                        EVENT LOG                         │
│                                                          │
│                                                          │
│                                                          │
│                                                          │
├──────────────────────────────────────────────────────────┤
│                    Up/Down Navigate                      │
│                      Enter Select                        │
└──────────────────────────────────────────────────────────┘
```

### Keyboard Controls

| Key | Action |
| --- | --- |
| ↑ | Navigate upward |
| ↓ | Navigate downward |
| Enter | Apply the selected operating mode |
| Ctrl+A, then D | Detach from the Screen session |

Moving the highlighted menu option does not change the active mode
until Enter is pressed.

### Disconnecting from the Vehicle

Select **Stop Vehicle** and verify that the live status displays
`STOP` before detaching.

Press `Ctrl+A`, release both keys and then press `d`.

The controller continues running in the background.

Closing the SSH connection does not automatically stop the vehicle.

### Reconnecting

**Raspberry Pi 5 / Target**

```bash
screen -r vehicle
```

### Controlled Shutdown

1. Select **Stop Vehicle**.
2. Verify that the vehicle has stopped.
3. Disconnect motor power.
4. Select **Exit**.
5. Wait for the Raspberry Pi to complete its shutdown before
   disconnecting its power supply.

The controller commands both motors off, terminates the worker
threads and releases hardware resources.

Following a successful application exit, the startup script
requests Monit termination and initiates an orderly Raspberry Pi
shutdown using `/sbin/poweroff`.

All SSH connections are closed during system shutdown.

Application failures do not trigger system shutdown, allowing
Monit to perform automatic recovery.

### Starting Again After Shutdown

Power on the Raspberry Pi 5 with motor power disconnected
and all remote-control buttons released.

The controller starts automatically in Manual mode during boot.

Reconnect through SSH and attach to the vehicle Screen session.



## Logging and Process Supervision

### Event Logging

The application uses the Linux syslog interface to record vehicle
events.

The logging infrastructure is configured by the Buildroot patch.

```text
rc_vehicle
    │
    ▼
syslog (LOG_LOCAL0)
    │
    ▼
syslog-ng
    │
    ▼
/run/rc-logs/files/vehicle.log
```

### Event Types

| Event | Description |
| --- | --- |
| `START` | Application startup. |
| `CHANGE` | A change in operating mode, sensor state, movement, steering or decision reason. |
| `STATUS` | Periodic status report every 10 seconds. |
| `EXIT` | Application shutdown. |

### Example Log Entry

```text
CHANGE mode=MANUAL sensor=OK cm=20.00 drive=STOP steering=RIGHT ENA=0 ENB=40 reason=Forward blocked
```

The log entry describes a vehicle that detected an obstacle at 20 cm
while the operator requested forward movement and right steering.

Forward movement was blocked and right steering remained active.

The logged ENA and ENB values represent the effective motion commands.
The hardware PWM channels remain configured at 40% duty during normal
operation.

### Viewing Live Logs

Open a second SSH connection.

**Raspberry Pi 5 / Target**

```bash
tail -n 20 -F /run/rc-logs/files/vehicle.log
```

### Log Storage and Rotation

| Parameter | Configuration |
| --- | --- |
| Storage Type | RAM – tmpfs |
| Allocated Filesystem Size | 1 MiB |
| Rotation Threshold | 256 KiB |
| Archived Files | 2 |
| Active Log Files | 1 |

```text
/run/rc-logs/files/
├── vehicle.log
├── vehicle.log.1
└── vehicle.log.2
```

RAM-based logging reduces writes to the microSD card and limits
the storage used by vehicle events.

The logs are lost when the system shuts down or reboots.

To save the available logs before selecting **Exit**, run the
following command from an empty directory on the development host.

**Oracle Linux VM / Host**

```bash
scp -O 'root@PI_IP:/run/rc-logs/files/vehicle.log*' .
```

### Process Supervision Using Monit

Monit monitors the controller process and its thread count.

| Monitoring Rule | Action |
| --- | --- |
| Monitoring interval | Every second |
| Missing controller for three consecutive checks | Start the controller |
| Fewer than three threads for two consecutive checks | Restart the controller |
| Successful intentional exit | Stop Monit and initiate Raspberry Pi shutdown |

Monit provides process recovery independently of the application.

The supervision rules monitor process existence and thread count.
They do not verify that every thread is making progress.

---

## Testing

The [tests directory](tests/) contains dedicated test programs and
scripts for validating the controller.

| File | Purpose |
| --- | --- |
| [test_control.c](tests/test_control.c) | Validates the driving decision logic using simulated inputs. |
| [test_sensor.c](tests/test_sensor.c) | Validates ultrasonic sensor sampling intervals and observed echo timeouts. |
| [rotate.sh](tests/rotate.sh) | Validates RAM-based logging and log rotation. |
| [README.md](tests/README.md) | Documents test requirements, coverage and execution details. |

### Build the Test Programs

**Oracle Linux VM / Host**

From the application repository directory:

```bash
make tests
```

Generated executables:

```text
tests/test_control
tests/test_sensor
```

### Transfer the Tests

**Oracle Linux VM / Host**

```bash
scp -O tests/test_control tests/test_sensor tests/rotate.sh root@PI_IP:/tmp/
```

### Control Logic Test

**Raspberry Pi 5 / Target**

```bash
/tmp/test_control
```

The control test executes 87 checks covering:

- Manual driving combinations.
- Autonomous driving.
- Obstacle detection.
- Sensor errors.
- Recovery behavior.
- Stop and exit decisions.
- Measurement freshness.
- Conflicting remote commands.

The test calls the production `decide()` function directly.

No motor or receiver GPIO access is required.

### Sensor Timing Test

Run this test in a maintenance environment with the vehicle
controller and Monit supervision disabled, ensuring that the
sensor GPIO lines are available.

Selecting **Exit** during normal supervised operation initiates
Raspberry Pi shutdown.

**Raspberry Pi 5 / Target**

```bash
/tmp/test_sensor
```

The sensor test collects 20 samples and checks the following parameters.

| Parameter | Expected Value |
| --- | --- |
| Sampling Interval | 100 ms |
| Timing Tolerance | ±5 ms |
| Echo Timeout | 40 ms |
| Timeout Observation Window | 40–45 ms |

The timeout test requires at least one observed `NO_ECHO` measurement.

If no timeout occurs, the test reports `T11 NOT TESTED`.

### Log Rotation Test

> [!WARNING]
> This test intentionally generates enough log messages to rotate
> existing vehicle logs. Save any required logs before running it.

**Raspberry Pi 5 / Target**

```bash
sh /tmp/rotate.sh
```

The test generates 1,800 numbered log messages and verifies:

- The dedicated 1 MiB tmpfs filesystem.
- Log message routing.
- Automatic log rotation.
- Retention of two archived files.
- Retention of the latest message.
- Removal of the oldest message.

### System-Level Validation

Complete vehicle validation also requires physical testing.

| Test | Expected Behavior |
| --- | --- |
| Manual forward driving | Vehicle moves forward when the path is clear. |
| Manual reverse driving | Vehicle moves backward with a valid sensor reading. |
| Steering | Vehicle responds to left and right commands. |
| Obstacle detection | Forward movement is blocked at 30 cm or less. |
| Sensor failure | Drive and steering commands are cleared. |
| Autonomous mode | Vehicle drives straight while the path is clear. |
| Autonomous recovery | Forward driving resumes when the obstacle clears. |
| Stop mode | Vehicle remains stationary until another driving mode is selected. |
| Exit | The controller stops both motors, releases hardware resources and initiates an orderly Raspberry Pi shutdown without automatic relaunch. |
| Process recovery | Monit relaunches the controller following a detected process failure while supervision is enabled. |

Software-level checks and physical vehicle validation are both required
to evaluate the complete system.

For additional information, see the
[Testing Documentation](tests/README.md).

---

## Related Repository

### [RC Vehicle – Buildroot Patch](https://github.com/Orelgigi/Rc-vehicle-patch)

The Buildroot patch is an essential part of this project.

It defines the operating-system environment required to build, deploy
and run the vehicle controller on the Raspberry Pi 5.

Both repositories together form the complete Embedded Linux project.