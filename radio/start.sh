#!/bin/sh
# Haelt snapradio am Laufen. Stuerzt es dreimal hintereinander frueh ab, kommt nach einem Update die
# vorige Fassung zurueck, sonst die alte Oberflaeche.
# Beenden: kill, wie es "/etc/init.d/squeezeplay stop" tut.
UI=${UI:-/etc/init.d/squeezeplay}
RUHE=${RUHE:-120}
export PATH=/usr/sbin:/usr/bin:/sbin:/bin ALSA_CONFIG_PATH=/usr/share/alsa/alsa.conf
F=/tmp/snapradio.$$
kind= merker=

ende() {
	trap '' TERM INT HUP
	[ -n "$merker" ] && kill $merker 2>/dev/null
	if [ -n "$kind" ]; then
		kill $kind 2>/dev/null
		i=0
		while kill -0 $kind 2>/dev/null && [ $i -lt 5 ]; do sleep 1; i=$((i + 1)); done
		kill -9 $kind 2>/dev/null
	fi
	rm -f $F
}
# Rueckweg nach einem Update, das sich nicht bewaehrt hat
zurueck() {
	[ -e $B/frisch ] && [ -s $B/snapradio.alt ] || return 1
	mv $B/snapradio.alt $B/snapradio && rm -f $B/frisch && sync
	logger -t snapradio "update rolled back, the previous version is running again"
}
trap 'ende; exit 0' TERM INT HUP

mkfifo $F || exit 1
frueh=0
while [ $frueh -lt 3 ] || zurueck; do
	[ $frueh -ge 3 ] && frueh=0
	summe=$(md5sum < $B/snapradio)
	logger -t snapradio < $F &
	$B/snapradio > $F 2>&1 &
	kind=$!
	# Laeuft es lange genug, gilt der Start als gelungen; nicht mehr, wenn inzwischen ein Update daliegt
	(sleep $RUHE; kill -0 $kind 2>/dev/null && [ "$(md5sum < $B/snapradio)" = "$summe" ] && rm -f $B/versuche $B/frisch && sync) &
	merker=$!
	wait $kind
	code=$?
	kind=
	if kill $merker 2>/dev/null; then frueh=$((frueh + 1)); else frueh=0; fi
	[ $code = 42 ] && frueh=0		# hat gerade ein Update eingespielt
	merker=
	logger -t snapradio "ended, early exits: $frueh"
	sleep 2
done
ende
logger -t snapradio "keeps crashing, starting the old user interface"
rm -f $P
trap - TERM INT HUP		# sonst erbt die alte Oberflaeche das Ignorieren und laesst sich nicht beenden
exec $UI start
