#!/bin/sh
# T15. This intentionally rotates away previous vehicle logs.
set -eu
cd /run/rc-logs/files
grep -q ' /run/rc-logs tmpfs ' /proc/mounts || exit 1
test "$(df -k . | awk 'END {print $2}')" = 1024
tag="T15-$$-$(date +%s)"
send() {
    logger -p local0.info -t rc_vehicle "$tag $1"
}

send FIRST
sleep 1
grep -q "$tag FIRST" vehicle.log || { echo "Check syslog-ng routing"; exit 1; }

padding=$(printf '%0500d' 0)
i=1
while [ "$i" -le 1800 ]; do
    send "$i $padding"
    i=$((i + 1))
done
send LAST
sleep 2

ls -l vehicle.log*
df -k .
set -- vehicle.log*
test "$#" -eq 3
test -s vehicle.log.1
test -s vehicle.log.2
for log in vehicle.log.1 vehicle.log.2; do
    size=$(wc -c < "$log")
    test "$size" -ge 262144 && test "$size" -lt 264192 || exit 1
done
grep -q "$tag LAST" vehicle.log
if grep -q "$tag FIRST" vehicle.log*; then
    echo "FAIL: oldest entry still present"
    exit 1
fi
echo "PASS: three logs, newest entry retained and oldest removed"
