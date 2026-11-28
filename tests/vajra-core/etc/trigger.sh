#!/bin/sh
# Lets init run for a while, reports zombies, then requests a reboot from PID 1.
sleep 6
z=0
for f in /proc/[0-9]*/stat; do
	[ "$(cut -d' ' -f3 "$f" 2>/dev/null)" = Z ] && z=$((z + 1))
done
echo "zombies=$z"
kill -TERM 1
sleep 1000
