CC = $(HOME)/rpi-buildroot-2026.08/output/host/bin/aarch64-linux-gcc
CFLAGS = -std=gnu11 -Wall -Wextra -O2 -pthread
SOURCES = main.c control.c hardware.c sensor.c menu.c

rc_vehicle: $(SOURCES) car.h
	$(CC) $(CFLAGS) $(SOURCES) -o $@ -lgpiod -lperiphery -lncurses

.PHONY: tests clean
tests: tests/test_control tests/test_sensor

tests/test_control: tests/test_control.c control.c car.h
	$(CC) $(CFLAGS) tests/test_control.c control.c -o $@

tests/test_sensor: tests/test_sensor.c sensor.c car.h
	$(CC) $(CFLAGS) tests/test_sensor.c sensor.c -o $@ -lgpiod

clean:
	rm -f rc_vehicle tests/test_control tests/test_sensor
