# RC Vehicle Controller for Raspberry Pi 5

This C application runs on a Raspberry Pi 5 and uses an HC-SR04 sensor to detect obstacles ahead. The driver can use the original radio remote or select autonomous driving. A single terminal screen over SSH combines the mode selector, live telemetry and event log.

[Operating modes](#operating-modes) · [Hardware](#hardware) · [Build and run](#build-and-run) · [Test plan](tests/README.md)

> **Before the first run**, disconnect the 9 V motor supply and [verify both PWM outputs](tests/README.md#motor-outputs). A held command can take effect as soon as the sensor recovers. Keep a physical motor power switch within reach.

## Operating modes

The controller starts in **Manual Mode**. Use **↑** and **↓** to highlight a menu item and **Enter** to select it. **Live Status** shows the active mode even when the cursor moves to another item.

| Menu item | Behavior |
| --- | --- |
| Manual Mode | Drive and steer together using the remote. Opposing inputs on either axis stop both motors until the conflict clears. |
| Autonomous Mode | Ignore the remote. Drive straight above 30 cm, stop at or below 30 cm and resume when the path clears. |
| Stop Vehicle | Hold both motors at 0% duty until the operator selects a driving mode. |
| Exit | Set both duty cycles to zero, stop the worker threads and return to the shell. |

### How distance affects a turn

With **forward and right** held in manual mode, the controller makes three distinct decisions.

| Front sensor | Drive (ENA) | Steering (ENB) | Decision on screen |
| --- | --- | --- | --- |
| 31 cm | Forward, 40% | Right, 40% | Remote |
| 30 cm | Stopped, 0% | Right, 40% | Forward blocked |
| Missing, invalid or stale reading | Stopped, 0% | Off, 0% | Sensor fault |

A valid reading at or below 30 cm blocks only forward motion. Reverse and steering remain available. The sensor faces forward, so it cannot detect obstacles behind the vehicle or to its sides. The vehicle can coast after drive power drops. Measure the [stopping distance](tests/README.md#stopping-distance) before a driving demonstration.

## Software architecture

The application runs three POSIX threads. A mutex protects the latest reading, requested mode, live status and four most recent events. Only the main thread writes to the motors.

| Thread | Responsibility | Source |
| --- | --- | --- |
| Control | Read the current inputs, decide which motion is allowed and update the L298N driver. | [main.c](main.c), [control.c](control.c), [hardware.c](hardware.c) |
| Sensor | Trigger the HC-SR04, time both echo edges and publish each reading, including failures. | [sensor.c](sensor.c) |
| Menu | Handle keyboard input and refresh the ncurses display over SSH. | [menu.c](menu.c) |

[car.h](car.h) defines the pin assignments, thresholds and timing. The sensor targets a 100 ms sampling interval and allows 40 ms total for both echo edges. The controller accepts distances from 2 to 400 cm and rejects readings aged 250 ms or more. It compares the unrounded distance against the 30 cm threshold.

The main loop sleeps for 5 ms between decisions. It reads the receiver and sets direction through `libgpiod`. The controller configures two PWM channels through `c-periphery`, and the RP1 hardware generates the 100 Hz signals. Before reversing either motor, the controller sets its duty cycle to zero.

## Hardware

The GPIO numbers below are RP1 line offsets. The header column gives physical pin numbers on the Raspberry Pi 5.

| Signal | GPIO | Header pin | Interface |
| --- | --- | --- | --- |
| XS-531R forward, reverse, left, right | 17, 27, 22, 23 | 11, 13, 15, 16 | Four active-high inputs through voltage dividers |
| HC-SR04 TRIG, ECHO | 5, 6 | 29, 31 | Trigger output and level-shifted echo input |
| Drive forward, reverse | 20, 16 | 38, 36 | L298N IN2, IN1 |
| Steering left, right | 21, 26 | 40, 37 | L298N IN3, IN4 |
| Drive enable (ENA) | 12 | 32 | PWM0 channel 0 |
| Steering enable (ENB) | 13 | 33 | PWM0 channel 1 |

Use a common ground and [3.3 V GPIO logic levels](https://www.raspberrypi.com/documentation/computers/raspberry-pi.html). The forward and reverse labels in the Rev E schematic (p. 1) are opposite to the mapping in [car.h](car.h) shown above. Verify wheel direction with the wheels raised before driving.

## Build and run

Use the Oracle Linux VM to cross-compile for AArch64. Run the application on the Raspberry Pi 5. For a new Buildroot image, complete [Image setup](#image-setup) first.

### Pi / Target — Check the board

```sh
uname -m
gpiodetect
ls -l /sys/class/pwm/pwmchip*/device/of_node
ip addr show
```

Match `pinctrl-rp1` and the PWM0 node `pwm@98000` to `GPIO_CHIP` and `PWM_CHIP` in [car.h](car.h). The defaults are `/dev/gpiochip0` and `0`. If the device numbers differ, update the header before compiling. The PWM channel numbers stay at 0 and 1.

### VM / Host — Build and deploy

Run these commands from the directory containing the [Makefile](Makefile). It uses the toolchain in `~/rpi-buildroot-2026.08/output/host/bin` by default.

```bash
make
file rc_vehicle
readelf -d rc_vehicle | grep NEEDED
```

Confirm that the binary targets AArch64 and that the Pi image includes the listed libraries. Use the Pi's current IP address when prompted.

```bash
read -r -p "Pi IP: " BOARD_IP
scp -O rc_vehicle "root@$BOARD_IP:/tmp/"
ssh "root@$BOARD_IP"
```

### Pi / Target — Start the controller

Use a terminal with at least 60 columns and 20 rows. Release the remote buttons before starting.

```sh
chmod +x /tmp/rc_vehicle
/tmp/rc_vehicle
```

The menu stays on screen and accepts only **↑**, **↓** and **Enter**. In [ncurses raw mode](https://invisible-island.net/ncurses/man/curs_inopts.3x.html), the menu receives Ctrl+C and Ctrl+Z as keystrokes and ignores them. Select **Stop Vehicle** to pause or **Exit** to shut down.

External termination or an SSH disconnect can bypass motor cleanup. Use the physical power switch for an emergency stop.

### Pi / Target — Inspect events

The **Event Log** shows the four latest events. The controller sends `START`, `CHANGE`, `STATUS` and `EXIT` events to syslog. It reports status every 10 seconds, even when the vehicle is idle.

```sh
tail -n 12 /run/rc-logs/files/vehicle.log
```

The [syslog-ng configuration](overlay/etc/syslog-ng.conf) rotates the log at 256 KiB and retains two previous files. The [startup script](overlay/etc/init.d/S00rc-logs) mounts a 1 MiB RAM filesystem. Copy any logs you need before rebooting.

## Image setup

### VM / Host — Prepare Buildroot

The reference image uses Buildroot 2026.08 with BusyBox init, SSH, `libgpiod` 1.x and its tools, `c-periphery`, `ncurses` and `syslog-ng`. Enable the GPIO character device v1 API, RP1 PWM, sysfs and tmpfs in the kernel. Include the Raspberry Pi firmware overlays.

Set the following line in `board/raspberrypi5/config_5.txt` to route PWM0 to GPIO12 and GPIO13.

```ini
dtoverlay=pwm-2chan,pin=12,func=4,pin2=13,func2=4
```

Use `board/raspberrypi5/logtel-overlay` as the root filesystem overlay. From the application source directory, install the logging files below. Merge any custom logging rules before replacing the configuration.

```bash
BR="$HOME/rpi-buildroot-2026.08"
dest="$BR/board/raspberrypi5/logtel-overlay/etc"
install -m 0644 overlay/etc/syslog-ng.conf "$dest/syslog-ng.conf"
install -m 0755 overlay/etc/init.d/S00rc-logs "$dest/init.d/S00rc-logs"
make -C "$BR"
grep 'pwm-2chan' "$BR/output/images/rpi-firmware/config.txt"
ls -l "$BR"/output/target/etc/init.d/*log*
ls -lh "$BR/output/images/sdcard.img"
```

Verify the PWM overlay in the generated `config.txt`. If a firmware configuration change is missing, run `make -C "$BR" rpi-firmware-reinstall` followed by `make -C "$BR"`. Check that `S00rc-logs` runs before `S01syslog-ng` and that only syslog-ng handles `/dev/log`. Boot the Pi from the updated image and [check the board](#build-and-run).

For installations that integrate the [Buildroot package](package/rc-vehicle.mk), the recipe builds the `v1.0` Git tag and installs `/usr/bin/rc_vehicle`. The deployment above runs a temporary build from `/tmp`. Run only one instance at a time.
