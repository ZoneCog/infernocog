# Sourced by tools/kit and tests/run.  Finds plan9port: $PLAN9 if it is set and
# valid, else /usr/local/plan9, else a plan9port folder beside this tree or in $HOME.
if [ -z "${PLAN9:-}" ] || [ ! -x "$PLAN9/bin/9c" ]; then
	PLAN9=
	for d in /usr/local/plan9 "$KIT/../plan9port" "$HOME/plan9port" "$HOME/plan9"; do
		if [ -x "$d/bin/9c" ] && [ -x "$d/bin/mk" ]; then PLAN9=$(cd "$d" && pwd); break; fi
	done
fi
if [ -z "$PLAN9" ]; then
	echo "kit: plan9port was not found. Build it (./INSTALL in its folder) and set PLAN9 to that folder," >&2
	echo "     or put it at /usr/local/plan9 or in a plan9port folder beside $KIT." >&2
	exit 1
fi
export PLAN9
export PATH="$PATH:$PLAN9/bin"
export DISPLAY=${DISPLAY:-:0}
