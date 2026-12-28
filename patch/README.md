# RC Vehicle | Setup and Operation on Raspberry Pi 5

The `rc-vehicle.patch` file was created against the **original Buildroot 2026.08 archive supplied with the course**,
`rpi-buildroot-2026.08.tar.gz`.
https://drive.google.com/file/d/1mkgeWH0U-tEYwauwqbapVBqChGY1iXyW/view?usp=drive_link

During the build, Buildroot downloads the application source code from [GitHub](https://github.com/Orelgigi/Rc-vehicle) and installs the executable at `/usr/bin/rc_vehicle`.

## 1. Apply the patch and build the image (VM / Host)

On the Oracle Linux VM, place the original archive and `rc-vehicle.patch` in a new directory. Open Bash in that directory and run the following commands as a regular user.

```bash
(
  set -e
  tar -xzf rpi-buildroot-2026.08.tar.gz
  cd rpi-buildroot-2026.08

  patch --dry-run -p1 < ../rc-vehicle.patch
  patch -p1 < ../rc-vehicle.patch

  initdir=board/raspberrypi/logtel-overlay/etc/init.d
  chmod 755 "$initdir/S00rc-logs" "$initdir/S30rc-vehicle"

  make trn_raspberrypi5_defconfig
  make
)
```

The `S30rc-vehicle` script automatically sets the permissions on `/etc/monitrc` before starting Monit.

After the build completes, flash `rpi-buildroot-2026.08/output/images/sdcard.img` to the SD card.

## 2. Start and check the vehicle controller (Pi / Target)

**Before the first boot, disconnect the motor power supply and release all buttons on the remote control.** The application starts automatically in Manual Mode.

After boot, log in to the Pi as root via SSH or the serial console. Use a terminal at least 60 columns wide and 20 rows high to open the menu.

```sh
screen -r vehicle
```

Use the arrow keys to navigate and press **Enter** to confirm your selection. Choose **Stop Vehicle** to stop the vehicle or **Exit** to close the application. Detaching from Screen leaves the application running, so select **Stop Vehicle** before pressing **Ctrl+A** followed by **d**.

To follow the event log, run the following command in a second terminal on the Pi.

```sh
tail -f /run/rc-logs/files/vehicle.log
```

