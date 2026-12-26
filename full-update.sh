#!/bin/sh
# Makes one update file with Ondo and the community firmware (Linux; on Windows "Make Full Update.cmd").
# Downloads the firmware from its official source and checks it. The result is signed like every other update.
#   sh full-update.sh
here=$(cd "$(dirname "$0")" && pwd) || exit 1
. "$here/firmware.sh"
need sha256sum mktemp
v=$(tr -d ' \r\n' < "$here/VERSION")
# Signed header and Ondo, that is the beginning of the file. The firmware follows.
head=$here/build/full-update.head
[ -f "$head" ] || fail 'build/full-update.head is missing. Please unpack the ZIP again'
want=$(tr -d ' \r\n' < "$head.sha256" | tr A-F a-f)
out=$here/ondo-$v-with-firmware.update
tmp=$(mktemp -d) || exit 1
trap 'rm -rf "$tmp"; rm -f "$out.part"' EXIT
trap 'exit 1' HUP INT TERM

get_firmware "$tmp" 'Baby Board' 4
echo 'Putting the update together ...'
cat "$head" "$tmp/kernel" "$tmp/root" > "$out.part" || fail 'The file could not be written'
[ "$(sha256sum < "$out.part" | cut -c1-64)" = "$want" ] || fail 'The finished file is not right. Please unpack the ZIP again and start once more'
mv "$out.part" "$out" || exit 1
echo "Done: $out"
echo 'Now open the web page of the radio, choose System and then this file.'
echo 'Please do not pass the file on: the firmware contains files by Logitech.'
