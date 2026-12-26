# Downloads and checks the community firmware, like firmware.ps1. Read by install.sh and full-update.sh.
# Pinned, so that nothing else ever gets installed.
fw_name=baby_9.0.2_r17164
fw_sha256=465c81c258d8fb9058d8f6581887c7ab3eb666a506a1957bbe49bcc6837555dd
fw_url=https://sourceforge.net/projects/lmsclients/files/squeezeos/baby_9.0.2_r17164.zip/download

fail() { echo "ERROR: $*" >&2; exit 1; }
need() { for p; do command -v "$p" >/dev/null 2>&1 || fail "$p is missing, please install it"; done; }

# Name of the one file in the ZIP $1 whose name without folders matches $2
entry() {
	e=$(unzip -Z1 "$1" | grep -E "(^|/)$2\$") || fail "The firmware lacks $2"
	[ "$(printf '%s\n' "$e" | wc -l)" -eq 1 ] || fail "The firmware contains $2 more than once"
	printf '%s\n' "$e"
}

# get_firmware FOLDER HARDWARE REVISION: leaves image.bin, kernel, root and version in FOLDER
get_firmware() {
	need unzip sha256sum md5sum
	mkdir -p "$here/toolchain/firmware"
	zip=$here/toolchain/firmware/$fw_name.zip
	if [ ! -f "$zip" ]; then
		need curl
		echo 'Downloading the community firmware from SourceForge (16 MB, may take a few minutes) ...'
		curl -fL --retry 5 -C - -o "$zip.part" "$fw_url" || fail 'Download failed. Just start again, it continues where it stopped'
		mv "$zip.part" "$zip"
	fi
	[ "$(sha256sum < "$zip" | cut -c1-64)" = $fw_sha256 ] || fail "Wrong checksum of $zip. Delete the file and try again"

	e=$(entry "$zip" '[^/]*\.bin') || exit 1
	unzip -p "$zip" "$e" > "$1/image.bin" || fail 'The firmware cannot be unpacked'
	# The updater in the radio does the same check again
	e=$(entry "$1/image.bin" 'board\.version') || exit 1
	ok= hw=$(printf %s "$2" | tr A-Z a-z)
	for b in $(unzip -p "$1/image.bin" "$e" | tr A-Z a-z | grep -oE '[a-z0-9_]+:[0-9]+'); do
		case "$hw" in *"${b%:*}"*) [ "${b#*:}" -eq "$3" ] && ok=1 ;; esac
	done
	[ -n "$ok" ] || fail "The firmware is not for this radio ($2, revision $3)"
	e=$(entry "$1/image.bin" 'upgrade\.md5') || exit 1
	sums=$(unzip -p "$1/image.bin" "$e")
	for x in 'kernel z?Image[^/]*' 'root root\.cramfs' 'version jive\.version'; do
		f=${x%% *}
		e=$(entry "$1/image.bin" "${x#* }") || exit 1
		unzip -p "$1/image.bin" "$e" > "$1/$f" || fail 'The firmware cannot be unpacked'
		[ $f = version ] && continue
		m=$(md5sum < "$1/$f" | cut -c1-32)
		printf '%s\n' "$sums" | grep -qiE "^$m +\*?$(basename "$e" | sed 's/\./\\./g')[[:space:]]*\$" || fail "$(basename "$e") in the firmware is damaged"
	done
}
