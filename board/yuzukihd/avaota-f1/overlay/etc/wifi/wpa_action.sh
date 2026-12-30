#!/bin/sh
#
# wpa_cli action script for the Avaota F1 (wlan0)
#
# Started by /etc/init.d/S40wifi as:
#   wpa_cli -B -i wlan0 -a /etc/wifi/wpa_action.sh
#
# Runs a DHCP client when wpa_supplicant connects and cleans it up on
# disconnect.

IFACE="$1"
EVENT="$2"

case "$EVENT" in
	CONNECTED)
		killall udhcpc 2>/dev/null
		udhcpc -i "$IFACE" -b -t 5 -T 3 -x hostname:"$(hostname)" >/dev/null 2>&1 &
		;;
	DISCONNECTED)
		killall udhcpc 2>/dev/null
		ip addr flush dev "$IFACE" 2>/dev/null
		;;
esac

exit 0
