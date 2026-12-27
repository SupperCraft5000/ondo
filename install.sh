#!/bin/sh
# Installs Ondo on a Squeezebox Radio from Linux (on Windows: "Install Ondo.cmd"). Does the same as install.ps1.
# Finds the radio on the home network by itself. Needs no LMS. SSH has to be switched on at the radio.
#   sh install.sh [-f] [-r] [ADDRESS]
#   -f        overwrite Ondo if it is installed already. Settings are kept. With -r: do not ask first.
#   -r        remove Ondo. The old user interface comes back, the settings of Ondo stay on the radio.
#   ADDRESS   address of the radio, in case the search does not find it
here=$(cd "$(dirname "$0")" && pwd) || exit 1
. "$here/firmware.sh"
usage() { echo 'Usage: sh install.sh [-f] [-r] [ADDRESS]' >&2; exit 2; }
force='' remove='' radio='' mac=''
for a; do
	case "$a" in
		-f) force=1 ;;
		-r) remove=1 ;;
		-*|*[!A-Za-z0-9.-]*|'') usage ;;
		*) [ -z "$radio" ] || usage; radio=$a ;;
	esac
done
need ssh ssh-keygen curl tar md5sum mktemp awk
[ -n "$remove" ] || [ -f "$here/build/snapradio" ] || fail 'build/snapradio is missing. Please unpack the ZIP again'
tmp=$(mktemp -d) || exit 1
trap 'rm -rf "$tmp"' EXIT
trap 'exit 1' HUP INT TERM

# --- Find the radio ---
# All addresses of the home network, at most a /20. Networks of containers and virtual machines are left out.
addresses() {
	ip -o -4 addr show scope global | awk '$2 !~ /^(docker|br-|veth|virbr|tun|tap|wg)/ {
		split($4, c, "/"); split(c[1], b, "."); n = 2 ^ (32 - (c[2] < 20 ? 20 : c[2]))
		me = b[1] * 16777216 + b[2] * 65536 + b[3] * 256 + b[4]; s = me - me % n
		for (i = 1; i < n - 1; i++) { x = s + i; printf "%d.%d.%d.%d\n", x / 16777216 % 256, x / 65536 % 256, x / 256 % 256, x % 256 }
	}'
}
# "address MAC" of every radio. The pings only make Linux learn the hardware addresses; 00:04:20 is Logitech/Slim Devices.
radios() {
	command -v ip >/dev/null 2>&1 && command -v ping >/dev/null 2>&1 || return
	n=0
	for a in $(addresses); do
		ping -c 1 -W 1 "$a" >/dev/null 2>&1 &
		n=$((n + 1))
		[ $((n % 256)) -eq 0 ] && wait
	done
	wait
	ip -4 neigh show | awk 'tolower($0) ~ /lladdr 00:04:20/ && !/FAILED|INCOMPLETE/ {
		for (i = 1; i < NF; i++) if ($i == "lladdr" && !s[$1]++) print $1, tolower($(i + 1)) }'
}
# Only whether an SSH service answers; the sign-in comes later
has_ssh() { ssh -v -o BatchMode=yes -o ConnectTimeout=10 -o StrictHostKeyChecking=yes "root@$1" true 2>&1 </dev/null | grep -q 'remote software version\|Remote protocol version'; }
has_ondo() { case "$(curl -s -m 3 -o /dev/null -w '%{http_code}' "http://$1/api/stand")" in 200|401) return 0 ;; esac; return 1; }
show_page() { [ -n "$DISPLAY$WAYLAND_DISPLAY" ] && command -v xdg-open >/dev/null 2>&1 && xdg-open "http://$1/" >/dev/null 2>&1 & }
# Waits $1 seconds until Ondo answers. The radio may have another address after the restart.
wait_ondo() {
	end=$(($(date +%s) + $1)) k=0
	while [ "$(date +%s)" -lt $end ]; do
		sleep 5
		if has_ondo "$radio"; then found=$radio; return 0; fi
		k=$((k + 1))
		if [ -n "$mac" ] && [ $((k % 5)) -eq 0 ]; then
			a=$(radios | awk -v m="$mac" '$2 == m { print $1; exit }')
			if [ -n "$a" ] && has_ondo "$a"; then found=$a; return 0; fi
		fi
	done
	return 1
}

while [ -z "$radio" ]; do
	echo 'Searching for the radio on your network ...'
	radios > "$tmp/all"
	: > "$tmp/ready"
	while read -r a m; do has_ssh "$a" </dev/null && echo "$a $m" >> "$tmp/ready"; done < "$tmp/all"
	n=$(wc -l < "$tmp/ready")
	if [ "$n" -gt 0 ]; then
		i=1
		if [ "$n" -gt 1 ]; then
			echo 'Several radios found:'
			k=0
			while read -r a m; do
				k=$((k + 1)); o=
				has_ondo "$a" </dev/null && o='  (already has Ondo)'
				echo "  $k  $a  $m$o"
			done < "$tmp/ready"
			i=
			until [ -n "$i" ]; do
				printf 'Which one? Enter the number: '
				read -r i || exit 1
				case "$i" in ''|*[!0-9]*|??????*) i= ;; *) [ "$i" -ge 1 ] && [ "$i" -le "$n" ] || i= ;; esac
			done
		fi
		radio=$(sed -n "${i}p" "$tmp/ready" | cut -d' ' -f1)
		mac=$(sed -n "${i}p" "$tmp/ready" | cut -d' ' -f2)
		break
	fi
	if [ -s "$tmp/all" ]; then echo "Radio found ($(cut -d' ' -f1 "$tmp/all" | tr '\n' ' ')), but SSH is still off."
	else echo 'No radio found. Is it switched on and on the same network?'; fi
	echo 'On the radio: Settings > Advanced > Remote Login > switch on SSH.'
	printf 'Then press Enter, or type the address of the radio: '
	read -r radio || exit 1
	case "$radio" in *[!A-Za-z0-9.-]*|-*) radio= ;; esac
done
if [ -z "$force$remove" ] && has_ondo "$radio"; then
	echo "$radio already runs Ondo. Updates go through its web page: http://$radio/"
	echo 'For Ondo and the firmware in one file: sh full-update.sh'
	show_page "$radio"
	exit 0
fi

# --- Sign in. After this, SSH no longer asks for the password ---
# The SSH service of the Logitech firmware only knows old algorithms and RSA keys. Allowed only here.
key=$HOME/.ssh/squeezebox_radio
mkdir -p "$HOME/.ssh" && chmod 700 "$HOME/.ssh"
[ -f "$key" ] || ssh-keygen -q -t ed25519 -N '' -C squeezebox-radio -f "$key" || fail 'The key could not be created'
[ -f "${key}_rsa" ] || ssh-keygen -q -t rsa -N '' -C squeezebox-radio -f "${key}_rsa" || fail 'The key could not be created'
radio_sh() {
	ssh -o ConnectTimeout=10 -i "$key" -i "${key}_rsa" -o StrictHostKeyChecking=accept-new \
		-o HostKeyAlgorithms=+ssh-rsa -o PubkeyAcceptedAlgorithms=+ssh-rsa \
		-o KexAlgorithms=+diffie-hellman-group14-sha1,diffie-hellman-group1-sha1 -o Ciphers=+aes128-cbc,3des-cbc -o MACs=+hmac-sha1 \
		"$@"
}
ask='echo V=$(head -n 1 /etc/squeezeos.version); grep -E "Hardware|Revision" /proc/cpuinfo; grep -E "MemFree|Buffers|^Cached" /proc/meminfo; [ -e /etc/init.d/rcS.local ] && ! grep -q snapradio /etc/init.d/rcS.local && echo FOREIGN; [ -e /etc/init.d/rcS.local ] || [ -e /etc/snapradio ] || echo NONE; echo DONE'
state=$(radio_sh -o BatchMode=yes "root@$radio" "$ask" 2>/dev/null </dev/null)
case "$state" in *DONE*) ;; *)
	echo 'Please enter the password of the radio. The radio shows it under Remote Login. Nothing appears while you type.'
	add=
	for f in "$key.pub" "${key}_rsa.pub"; do
		p=$(cat "$f")
		add="$add grep -qF '$p' ~/.ssh/authorized_keys || echo '$p' >> ~/.ssh/authorized_keys;"
	done
	state=$(radio_sh "root@$radio" "umask 077; mkdir -p ~/.ssh; touch ~/.ssh/authorized_keys;$add $ask" </dev/null) ;;
esac
field() { printf '%s\n' "$state" | sed -n "s/^$1//p" | head -n 1; }
version=$(field 'V=')
major=${version%%.*}
case "$major" in ''|*[!0-9]*) fail 'Sign-in failed. Is the password right, and is SSH switched on at the radio?' ;; esac
hardware=$(field 'Hardware[^:]*: *')
revision=$(field 'Revision[^:]*: *0*' | sed 's/[^0-9].*//')
echo "Radio $radio, firmware $version"
case "$hardware" in *Baby*) ;; *) fail 'This is not a Squeezebox Radio' ;; esac
[ "$major" -lt 10 ] || fail 'UE Smart Radio firmware: convert it first, see https://lyrion.org/getting-started/migrate-from-uesr/'
case "$state" in *FOREIGN*) fail '/etc/init.d/rcS.local already exists and is not by Ondo' ;; esac

# --- Remove: the boot hook goes first, without it the radio starts the old user interface ---
if [ -n "$remove" ]; then
	if printf '%s\n' "$state" | grep -q '^NONE'; then echo 'Ondo is not installed on this radio.'; exit 0; fi
	if [ -z "$force" ]; then
		printf 'Remove Ondo from %s and restart the radio? (y/n) ' "$radio"
		read -r yes || exit 1
		case "$yes" in [yY]|[yY][eE][sS]|[jJ]|[jJ][aA]) ;; *) echo 'Nothing was changed.'; exit 0 ;; esac
	fi
	# Only delete the Wi-Fi firmware if it is by Ondo: the changed load script tells. Without the files it loads the old one.
	answer=$(radio_sh "root@$radio" 'h=/etc/init.d/rcS.local; w=/lib/atheros
rm -f $h $h.neu && { ! grep -q "Ondo: firmware" $w/loadAR6000l.sh 2>/dev/null || rm -f $w/athwlan.bin.z77 $w/data.patch.z77.bin; } &&
rm -rf /etc/snapradio && sync && echo REMOVED' </dev/null)
	case "$answer" in *REMOVED*) ;; *) fail 'Ondo could not be removed completely. Please try again' ;; esac
	radio_sh "root@$radio" '(sleep 1; /sbin/reboot) >/dev/null 2>&1 </dev/null &' </dev/null
	echo 'Ondo is removed. The radio restarts now and shows the old user interface.'
	echo 'The settings of Ondo stay on the radio, in case you install it again.'
	exit 0
fi

# --- Everything in one archive into the radio's memory, check it there, then install ---
pack=$tmp/pack
mkdir "$pack" || exit 1
cp "$here/build/snapradio" "$here/radio/start.sh" "$here/radio/rcS.local" "$pack" || exit 1
with=
if [ "$major" -lt 9 ]; then
	with=1
	mkdir "$tmp/fw"
	get_firmware "$tmp/fw" "$hardware" "${revision:-0}"
	mv "$tmp/fw/version" "$pack/system.version"
	mv "$tmp/fw/image.bin" "$pack/$fw_name.bin"
	free=$(printf '%s\n' "$state" | awk '/^(MemFree|Buffers|Cached):/ { s += $2 } END { print s + 0 }')
	[ "$free" -gt $(($(wc -c < "$pack/$fw_name.bin") / 1024 + 5120)) ] || fail 'Not enough free memory. Switch the radio off and on, then start again'
fi
(cd "$pack" && for f in *; do echo "$(md5sum < "$f" | cut -c1-32)  $f"; done > ../sums && mv ../sums summen) || exit 1
tar --format=ustar -cf "$tmp/pack.tar" -C "$pack" . || fail 'Archive not built'

echo "Sending Ondo${with:+ and the firmware, this takes about a minute} ..."
if [ -n "$with" ]; then last='mkdir -p /media && ln -s $t /media/ondo'; else last='cd / && rm -rf $t'; fi
# rcS.local comes last: without it the radio starts as before
put='t=/tmp/ondo-inst; z=/etc/snapradio; h=/etc/init.d/rcS.local
sum() { md5sum < "$1" | cut -c1-32; }
rm -rf $t; rm -f /media/ondo
mkdir -p $t && cd $t && tar xf - && (while read s n; do [ "x$(sum $n)" = "x$s" ] || exit 1; done < summen) || { cd /; rm -rf $t; echo BROKEN; exit 1; }
[ -s system.version ] || cat /etc/squeezeos.version > system.version
mkdir -p $z && for n in snapradio start.sh system.version; do cp $n $z/$n.neu || exit 1; done
cp rcS.local $h.neu && chmod 755 $z/snapradio.neu $z/start.sh.neu $h.neu && sync && [ "x$(sum $z/snapradio.neu)" = "x$(sum snapradio)" ] &&
cd $z && rm -f versuche frisch system.neu snapradio.alt && mv snapradio.neu snapradio && mv start.sh.neu start.sh &&
mv system.version.neu system.version && mv $h.neu $h && sync && cd $t && rm -f snapradio start.sh rcS.local summen system.version &&
'"$last"' && echo FINISHED'
answer=$(radio_sh "root@$radio" "$put" < "$tmp/pack.tar")
case "$answer" in *FINISHED*) ;; *) fail 'The installation failed. The radio still starts as before. Please try again' ;; esac

found=
if [ -n "$with" ]; then
	cat <<'T'

One more step on the radio (keep the power supply connected):

    Settings > Advanced > Software Update, then confirm 9.0.2

The radio updates itself, restarts and then shows Ondo. This window waits for it.
If the radio was switched off in the meantime, simply start from the beginning.
T
	wait_ondo 1200
else
	echo 'The radio restarts now ...'
	radio_sh "root@$radio" 'rm -f /media/ondo; sync; (sleep 1; /sbin/reboot) >/dev/null 2>&1 </dev/null &' </dev/null
	sleep 10
	wait_ondo 240
fi
if [ -n "$found" ]; then
	echo "Done. Ondo is running, its settings are at http://$found/"
	show_page "$found"
else
	echo 'Ondo has not answered yet. If the radio shows Ondo, its address is in the menu under Network.'
fi
