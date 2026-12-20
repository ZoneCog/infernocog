#!/bin/bash
#
# Build the native Inferno kernel os/pc/pccog and boot it in QEMU, with
# the console on the serial line.  Its init, os/init/cogtest.b, checks:
#   - the kernel OpenCog device #O answers (stats, an atom made)
#   - the Limbo cogfs, mounted on /n/cog, gives conform.out byte for byte
#     for cog -f conform.cog
#   - over QEMU's user network (RTL8139, 10.0.2.15) it mounts cogfsd,
#     running on the host, with Styx, writes an atom and reads it back
#
# The network check needs $COGFSD, a cogfsd binary (by default
# ../cogfsd/build/cogfsd beside this repository); without one it is
# skipped.  Everything is built in $WORK/fernos; nothing else changes.
#
# usage: tests/native-qemu/build-and-boot.sh
#
# Copyright (C) 2026 by OpenCog Foundation
# SPDX-License-Identifier: AGPL-3.0-or-later

set -u
REPO=${REPO:-$(cd "$(dirname "$0")/../.." && pwd)}
WORK=${WORK:-$HOME/p9build}
WAIT=${WAIT:-40}		# seconds to let the system run
COGFSD=${COGFSD:-$REPO/../cogfsd/build/cogfsd}
CPORT=5647			# fixed in os/init/cogtest.b
F=$WORK/fernos
LOG=$WORK/logs/fernos
SED=/usr/bin/sed
step() { echo "== $*"; }
die() { echo "native-qemu: $*" >&2; exit 1; }
[ -x "$COGFSD" ] && NET=1 || NET=0
mkdir -p $LOG

tree() {
	step "tree in $F"
	rm -rf $F; mkdir -p $F
	(cd $REPO && cp -r mkconfig mkfiles makemk.sh include module lib9 libbio libmath \
		libinterp libkern libkeyring libsec libmp utils limbo os Inferno Linux $F/)
	mkdir -p $F/appl/cmd $F/appl/lib $F/tests $F/dis/lib
	cp -r $REPO/tests/opencog $F/tests/
	cp $REPO/appl/cmd/cogfs.b $REPO/appl/cmd/cog.b $F/appl/cmd/
	for l in arg styx styxservers nametree opencog; do cp $REPO/appl/lib/$l.b $F/appl/lib/; done
	rm -rf $F/Linux/386/bin $F/Linux/386/lib $F/Inferno/386/bin $F/Inferno/386/lib
	find $F -type f ! -name '*.dis' ! -name '*.a' -exec grep -Il . {} + | xargs $SED -i 's/\r$//'
	$SED -i -e "s#^ROOT=.*#ROOT=$F#" -e "s#^SYSHOST=.*#SYSHOST=Linux#" -e "s#^OBJTYPE=.*#OBJTYPE=386#" $F/mkconfig
	# libmach's fsub clashes with glibc's newer fsub()
	$SED -i 's/\bfsub\b/machfsub/g' $F/utils/libmach/*.c
	mkdir -p $F/Linux/386/bin $F/Linux/386/lib $F/Inferno/386/bin $F/Inferno/386/lib
}

hosttools() {
	step "host tools and limbo"
	(cd $F && sh makemk.sh > $LOG/makemk.log 2>&1) || die "makemk failed: see $LOG/makemk.log"
	# makemk built 64-bit libraries to make mk; the rest is 32-bit
	rm -f $F/Linux/386/lib/*.a
	find $F -name '*.o' -delete
	export PATH=$F/Linux/386/bin:$PATH
	for d in lib9 libbio libmath libsec libmp utils/iyacc utils/cc utils/8a utils/8c utils/8l \
			utils/libmach utils/iar utils/data2s utils/ksize utils/ndate limbo; do
		(cd $F/$d && mk install > $LOG/host.$(basename $d).log 2>&1) ||
			die "building $d failed: see $LOG/host.$(basename $d).log"
	done
}

dis() {
	step "Limbo programs"
	export PATH=$F/Linux/386/bin:$PATH
	(cd $F && set -e
	limbo -I$F/module -gw -o dis/cogfs.dis appl/cmd/cogfs.b
	limbo -I$F/module -gw -o dis/cog.dis appl/cmd/cog.b
	for l in arg styx styxservers nametree opencog; do
		limbo -I$F/module -gw -o dis/lib/$l.dis appl/lib/$l.b
	done
	cd os/init && limbo -I$F/module -gw cogtest.b) > $LOG/dis.log 2>&1 ||
		{ cat $LOG/dis.log; die "limbo failed"; }
}

kernel() {
	step "kernel ipccog"
	export PATH=$F/Linux/386/bin:$PATH
	(cd $F/os/pc && mk CONF=pccog > $LOG/kernel.log 2>&1) ||
		{ tail -20 $LOG/kernel.log; die "kernel failed: see $LOG/kernel.log"; }
	# Plan 9 a.out to a multiboot image: data on the page after the text,
	# where the kernel's addresses put it
	python3 - $F/os/pc/ipccog $WORK/ipccog.mb <<'PY'
import struct, sys
b = open(sys.argv[1], 'rb').read()
magic, text, data = struct.unpack('>3I', b[:12])
etext = 0x80100020 + text
pad = ((etext + 4095) & ~4095) - etext
open(sys.argv[2], 'wb').write(b[:32] + b[32:32+text] + b'\0' * pad + b[32+text:32+text+data])
PY
	ls -l $WORK/ipccog.mb
}

boot() {
	step "boot in QEMU"
	printf 'console=0 b115200\nether0=type=rtl8139\n\0' > $WORK/fernos.ini
	rm -f $LOG/serial.txt
	if [ $NET = 1 ]; then
		"$COGFSD" -l 127.0.0.1:$CPORT > $LOG/cogfsd.log 2>&1 &
		cpid=$!
		sleep 1
	fi
	timeout $WAIT qemu-system-i386 -kernel $WORK/ipccog.mb -m 256 -display none \
		-device loader,file=$WORK/fernos.ini,addr=0x1240,force-raw=on \
		-nic user,model=rtl8139 \
		-serial file:$LOG/serial.txt -monitor none > $LOG/qemu.log 2>&1
	if [ $NET = 1 ]; then
		hostatoms=$($HOME/plan9port/bin/9p -a "tcp!127.0.0.1!$CPORT" read atoms 2>>$LOG/cogfsd.log)
		kill $cpid; wait $cpid 2>/dev/null
	fi
	tr -d '\r' < $LOG/serial.txt | grep -v '^\.\.\.$'
	fail=0
	want=('Inferno with OpenCog AGI kernel extensions' 'cogtest: opencog device: OpenCog' \
		'cogtest: opencog atomspace Atoms: 1/' 'cogtest: opencog conformance ok' 'cogtest: done')
	[ $NET = 1 ] && want+=('cogtest: cogfsd files ctl atoms .* clone' \
		'cogtest: cogfsd atoms \(Concept "frominferno"\)')
	for w in "${want[@]}"; do
		tr -d '\r' < $LOG/serial.txt | grep -Eq "$w" || { echo "native-qemu: missing: $w"; fail=1; }
	done
	if [ $NET = 1 ]; then
		echo "host reads: $hostatoms"
		echo "$hostatoms" | grep -q 'Concept "frominferno"' || { echo "native-qemu: the host does not see Inferno's atom"; fail=1; }
	else
		echo "native-qemu: no cogfsd at $COGFSD: network check skipped"
	fi
	[ $fail = 0 ] || die "checks failed: see $LOG/serial.txt"
	echo "native-qemu: ok"
}

if [ -x $F/Linux/386/bin/limbo ] && [ "${REBUILD:-}" = "" ]; then
	# tools are built: refresh the sources that change
	cp $REPO/os/init/cogtest.b $F/os/init/; cp $REPO/os/pc/pccog $F/os/pc/
	cp $REPO/appl/cmd/cogfs.b $REPO/appl/cmd/cog.b $F/appl/cmd/
	for l in arg styx styxservers nametree opencog; do cp $REPO/appl/lib/$l.b $F/appl/lib/; done
	cp $REPO/module/*.m $F/module/; cp -r $REPO/tests/opencog $F/tests/
	cp $REPO/os/port/*.[ch] $F/os/port/
	find $F/os $F/appl $F/module $F/tests -type f ! -name '*.dis' -exec grep -Il . {} + | xargs $SED -i 's/\r$//'
else
	tree
	hosttools
fi
# directories the kernel's root lists must exist in the tree
mkdir -p $F/n/cog $F/n/cogfsd $F/chan $F/dev $F/env $F/fd $F/net $F/prog $F/dis/lib
dis
kernel
boot
