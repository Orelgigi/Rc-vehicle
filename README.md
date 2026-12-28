# RC Vehicle Controller for Raspberry Pi 5

An Embedded Linux project that adds obstacle detection and autonomous driving to a radio-controlled car. Use the original remote to drive and steer, or switch to automatic straight-line driving from a live terminal menu over SSH.

[Start the vehicle](#start-the-vehicle) · [Controls](#controls) · [Live logs](#live-logs) · [First drive](#first-drive) · [Buildroot setup](#buildroot-setup)

## The controller in action

Imagine holding **forward and right** as the car approaches a wall. At 20 cm, the controller blocks forward motion and keeps the steering turned right. The **Decision** field explains why.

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
└─────────────────────────────┴────────────────────────────┘
```

The front sensor blocks forward motion at **30 cm or less**. In Manual Mode, you can still reverse and steer away. If the sensor loses its reading, the controller stops both drive and steering until it receives a valid reading again.

## Start the vehicle

> [!IMPORTANT]
> Disconnect motor power for the first check and release all remote buttons before every start. The controller starts in **Manual Mode** before you connect. Keep the motor power switch within reach.

Boot the Pi with the project's [Buildroot image](#buildroot-setup). Monit launches `/usr/bin/rc_vehicle` in a GNU Screen session named `vehicle`. Allow a few seconds for it to start. Use a terminal at least 60 columns wide and 20 rows high.

**Terminal 1 · VM / Host** — Replace `PI_IP` throughout with the Pi's address. If you need to find it, run `ip addr` on the Pi's serial console.

```bash
ssh root@PI_IP
```

**Pi / Target** — Open the running control panel. If you are already logged in on the serial console, start here.

```sh
screen -r vehicle
```

## Controls

Use **↑** and **↓** to highlight an option and **Enter** to apply it. **Live Status → Mode** shows the active mode. Moving the highlight alone leaves the current mode active.

| Menu option | What it does |
| --- | --- |
| **Manual Mode** | Drive and steer with the radio remote. Opposing commands stop both motors. |
| **Autonomous Mode** | Drive straight while the path ahead is clear. Stop at 30 cm or closer and resume automatically when the obstacle clears. The remote is inactive in this mode. |
| **Stop Vehicle** | Stop both motors and keep the control panel open. Select a driving mode to move again. |
| **Exit** | Shut down the controller and close the menu. |

### Disconnect, reconnect or exit

- **Pause and leave the menu running.** Select **Stop Vehicle**, verify `Mode STOP`, then press **Ctrl+A**, release both keys and press **d**. Closing SSH alone leaves the vehicle in its current mode, including automatic driving.
- **Reconnect.** Log in again and run `screen -r vehicle` on the Pi. If Screen reports `Attached`, have the connected operator stop the vehicle and detach first.
- **End the session.** Select **Stop Vehicle**, switch off motor power and select **Exit**. A clean exit closes Screen and prevents an automatic restart. The menu ignores **Ctrl+C**.

**Start again after Exit · Pi / Target** — The next boot starts the controller automatically. To start again without rebooting, use the following commands as root **only after a clean Exit**, with motor power disconnected and the remote released. They re-enable the launcher and create a new Screen session.

```sh
/etc/init.d/S30rc-vehicle start
screen -r vehicle
```

## Live logs

The on-screen **Event Log** shows the four latest events. Keep the menu open in terminal 1 and use a second terminal to watch the full log.

**Terminal 2 · VM / Host** — Connect to the same Pi and follow the latest 20 lines and new events. Press **Ctrl+C** in this terminal to stop following the log. The controller keeps running.

```bash
ssh -t root@PI_IP 'tail -n 20 -F /run/rc-logs/files/vehicle.log'
```

**Pi / Target** — If you already have a shell on the Pi, use `tail -n 20 -F /run/rc-logs/files/vehicle.log` directly. For a one-time snapshot, omit `-F`.

The controller records `START` at launch, `CHANGE` when the state changes, `STATUS` every 10 seconds and `EXIT` during shutdown. The turn shown above would produce a message like this.

```text
CHANGE mode=MANUAL sensor=OK cm=20.00 drive=STOP steering=RIGHT ENA=0 ENB=40 reason=Forward blocked
```

The sensor is working. The obstacle explains `drive=STOP` while `steering=RIGHT` remains active. The logged `ENA` and `ENB` values describe motion commands. The PWM outputs stay configured at 100 Hz and 40% duty during operation, even when **Stop Vehicle** clears the direction pins.

**Save logs before rebooting.** The files live in RAM. At 256 KiB, syslog-ng rotates `vehicle.log` and keeps two older files, `vehicle.log.1` and `vehicle.log.2`. To copy all available logs, run this from an empty directory on the **VM / Host**.

```bash
scp -O 'root@PI_IP:/run/rc-logs/files/vehicle.log*' .
```

## First drive

With motor power disconnected, keep the sensor and receiver powered. Place a flat object 50 cm ahead and wait for `Sensor OK`. Compare **Live Status** with the log as you run these checks.

| Test | Expected result |
| --- | --- |
| In Manual Mode, hold forward and right at 50 cm | `FORWARD` and `RIGHT`, with `Remote` |
| Move the object to 20 cm while holding both buttons | `STOP` and `RIGHT`, with `Forward blocked` |
| Release both buttons and press reverse at 20 cm | `REVERSE` and `OFF`, with `Remote` |
| Release the buttons. Select Autonomous Mode and move the object from 20 cm back to 50 cm | `Forward blocked` changes to `Path clear`. Forward drive resumes automatically. |
| Select Stop Vehicle | `STOP` and `OFF`, with `User stop` |

If `RC conflict` appears, release opposing remote buttons. For `Sensor fault`, release the remote and select **Stop Vehicle** before checking the sensor. A missing echo, a distance outside 2–400 cm or a sample at least 250 ms old blocks both axes. Held commands can resume when the reading recovers.

Before restoring motor power, secure the car with the wheels raised and confirm `Mode STOP`. Check each direction briefly in Manual Mode. The front sensor cannot detect obstacles behind the car or to its sides. Allow room for the car to coast.

## How it works

An XS-531R radio receiver supplies the driver commands. An HC-SR04 measures the distance ahead about every 100 ms. The Raspberry Pi 5 uses three C threads for control, sensing and the ncurses menu. Only the control thread commands the L298N motor driver.

BusyBox starts the logging service and Monit at boot. Monit checks for a missing controller or fewer than three threads and can restart the application in **Manual Mode**. A deliberate **Exit** disables relaunch for that session.

## Buildroot setup

<details>
<summary>Build the project image on the Oracle Linux VM</summary>

Use a fresh copy of the course's Raspberry Pi 5 Buildroot distribution. The separate `rc-vehicle.patch` is based on that distribution. Place it and the project source directory `Rc-vehicle/` beside the extracted Buildroot directory. The source directory should contain `main.c` and `Makefile`.

**VM / Host** — From the Buildroot root directory, run these steps once as a regular user. The last command builds the application from the adjacent project directory.

```bash
patch -p1 < ../rc-vehicle.patch
chmod 755 board/raspberrypi/logtel-overlay/etc/init.d/S00rc-logs
chmod 755 board/raspberrypi/logtel-overlay/etc/init.d/S30rc-vehicle
make trn_raspberrypi5_defconfig
make RC_VEHICLE_OVERRIDE_SRCDIR="$PWD/../Rc-vehicle"
```

Write `output/images/sdcard.img` to the intended microSD card using the lab imaging procedure. Verify the selected device first, as writing the image erases its contents. Insert the card with the Pi powered off and follow [Start the vehicle](#start-the-vehicle).

</details>
