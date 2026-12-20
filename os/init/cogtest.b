implement Init;

#
# cogtest - init for the pccog test kernel (os/pc/pccog).  Prints its
# results on the console, which the test reads from the serial line:
#	- the kernel OpenCog device #O: stats, and an atom made in this
#	  process's AtomSpace
#	- the Limbo cogfs mounted on /n/cog, and cog -f on the shared
#	  conformance script, compared with conform.out
#	- on QEMU's user network, cogfsd on the host (tcp!10.0.2.2!5647)
#	  mounted on /n/cogfsd over Styx (9P2000): list it, write an atom,
#	  read it back
#
# Copyright (C) 2026 by OpenCog Foundation
# SPDX-License-Identifier: AGPL-3.0-or-later
#

include "sys.m";
	sys: Sys;
include "draw.m";

Init: module
{
	init:	fn(nil: ref Draw->Context, nil: list of string);
};

Cmd: module
{
	init:	fn(ctxt: ref Draw->Context, argv: list of string);
};

COGFSD: con "tcp!10.0.2.2!5647";

say(s: string)
{
	sys->print("cogtest: %s\n", s);
}

init(nil: ref Draw->Context, nil: list of string)
{
	sys = load Sys Sys->PATH;
	say("init");
	sys->bind("#c", "/dev", Sys->MAFTER);
	sys->bind("#p", "/prog", Sys->MREPL);
	sys->bind("#e", "/env", Sys->MREPL|Sys->MCREATE);

	device();
	conformance();
	network();
	say("done");
}

# the whole of a file, or nil
readall(name: string): string
{
	fd := sys->open(name, Sys->OREAD);
	if(fd == nil)
		return nil;
	s := "";
	buf := array[8192] of byte;
	while((n := sys->read(fd, buf, len buf)) > 0)
		s += string buf[0:n];
	return s;
}

writefile(name, s: string): int
{
	fd := sys->open(name, Sys->OWRITE);
	if(fd == nil)
		return -1;
	b := array of byte s;
	return sys->write(fd, b, len b);
}

line(s, prefix: string): string
{
	(nil, l) := sys->tokenize(s, "\n");
	for(; l != nil; l = tl l){
		t := hd l;
		while(len t > 0 && (t[0] == ' ' || t[0] == '\t'))
			t = t[1:];
		if(len t >= len prefix && t[0:len prefix] == prefix)
			return t;
	}
	return nil;
}

device()
{
	s := readall("#O/stats");
	if(s == nil){
		say(sys->sprint("#O/stats: %r"));
		return;
	}
	(nil, l) := sys->tokenize(s, "\n");
	if(l != nil)
		say("opencog device: " + hd l);
	if(writefile("#O/atomspace", "create kernelatom") < 0){
		say(sys->sprint("#O/atomspace write: %r"));
		return;
	}
	say("opencog atomspace " + line(readall("#O/atomspace"), "Atoms:"));
}

# run cog -f script with its output on fd, then close it
runcog(wfd: int, ready: chan of int)
{
	sys->pctl(Sys->NEWFD, wfd :: nil);
	sys->dup(wfd, 1);
	sys->dup(wfd, 2);
	ready <-= 0;
	cog := load Cmd "/dis/cog.dis";
	if(cog == nil){
		sys->print("load cog: %r\n");
		return;
	}
	cog->init(nil, "cog" :: "-f" :: "/tests/opencog/conform.cog" :: nil);
}

conformance()
{
	cogfs := load Cmd "/dis/cogfs.dis";
	if(cogfs == nil){
		say(sys->sprint("load cogfs: %r"));
		return;
	}
	cogfs->init(nil, "cogfs" :: nil);
	s := readall("/n/cog/stats");
	if(s == nil){
		say(sys->sprint("cogfs not mounted on /n/cog: %r"));
		return;
	}
	say("cogfs mounted on /n/cog");

	p := array[2] of ref Sys->FD;
	if(sys->pipe(p) < 0){
		say(sys->sprint("pipe: %r"));
		return;
	}
	ready := chan of int;
	spawn runcog(p[1].fd, ready);
	<-ready;
	p[1] = nil;
	got := "";
	buf := array[8192] of byte;
	while((n := sys->read(p[0], buf, len buf)) > 0)
		got += string buf[0:n];
	want := readall("/tests/opencog/conform.out");
	if(got == want)
		say(sys->sprint("opencog conformance ok (%d bytes)", len got));
	else{
		(nil, gl) := sys->tokenize(got, "\n");
		(nil, wl) := sys->tokenize(want, "\n");
		for(i := 1; gl != nil && wl != nil && hd gl == hd wl; i++){
			gl = tl gl;
			wl = tl wl;
		}
		g := "(end)";
		w := "(end)";
		if(gl != nil)
			g = hd gl;
		if(wl != nil)
			w = hd wl;
		say(sys->sprint("opencog conformance FAILED at line %d: got %q want %q", i, g, w));
	}
}

network()
{
	if(sys->bind("#I", "/net", Sys->MAFTER) < 0 || sys->bind("#l", "/net", Sys->MAFTER) < 0){
		say(sys->sprint("network devices: %r"));
		return;
	}
	ifc := sys->open("/net/ipifc/clone", Sys->ORDWR);
	if(ifc == nil){
		say(sys->sprint("ipifc/clone: %r"));
		return;
	}
	for(cmds := "bind ether /net/ether0" :: "add 10.0.2.15 255.255.255.0" :: nil; cmds != nil; cmds = tl cmds){
		b := array of byte hd cmds;
		if(sys->write(ifc, b, len b) < 0){
			say(sys->sprint("ipifc %s: %r", hd cmds));
			return;
		}
	}
	if(writefile("/net/iproute", "add 0 0 10.0.2.2") < 0){
		say(sys->sprint("iproute: %r"));
		return;
	}
	say("network 10.0.2.15");

	(ok, c) := sys->dial(COGFSD, nil);
	if(ok < 0){
		say(sys->sprint("dial %s: %r", COGFSD));
		return;
	}
	if(sys->mount(c.dfd, nil, "/n/cogfsd", Sys->MREPL, "") < 0){
		say(sys->sprint("mount cogfsd: %r"));
		return;
	}
	names := "";
	fd := sys->open("/n/cogfsd", Sys->OREAD);
	if(fd != nil){
		for(;;){
			(n, d) := sys->dirread(fd);
			if(n <= 0)
				break;
			for(i := 0; i < n; i++)
				names += " " + d[i].name;
		}
	}
	say("cogfsd files" + names);
	if(writefile("/n/cogfsd/atoms", "(Concept \"frominferno\")\n") < 0){
		say(sys->sprint("cogfsd atoms write: %r"));
		return;
	}
	a := readall("/n/cogfsd/atoms");
	(nil, al) := sys->tokenize(a, "\n");
	for(; al != nil; al = tl al)
		say("cogfsd atoms " + hd al);
}
