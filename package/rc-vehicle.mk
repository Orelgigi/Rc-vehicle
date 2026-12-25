RC_VEHICLE_VERSION = v1.0
RC_VEHICLE_SITE = https://github.com/Orelgigi/Rc-vehicle.git
RC_VEHICLE_SITE_METHOD = git
RC_VEHICLE_DEPENDENCIES = libgpiod c-periphery ncurses

define RC_VEHICLE_BUILD_CMDS
	$(TARGET_MAKE_ENV) $(MAKE) -C $(@D) CC="$(TARGET_CC)" rc_vehicle
endef

define RC_VEHICLE_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/rc_vehicle $(TARGET_DIR)/usr/bin/rc_vehicle
endef

$(eval $(generic-package))