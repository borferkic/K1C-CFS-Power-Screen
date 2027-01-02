#!/bin/sh
# update.sh runs this file of the new package, also the update.sh of older versions.
# It updates the boot service, which only installer.sh copied.
[ -f /etc/init.d/S99powerscreen ] && cp /usr/data/powerscreen/k1_mods/S99powerscreen /etc/init.d/S99powerscreen
exit 0
