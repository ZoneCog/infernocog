implement Cogfs;

#
# cogfs - serve an AtomSpace as files
#
#	ctl	write: clear
#	atoms	read: the space as text; write: atoms to add
#	query	write a pattern, read its solutions
#	pln	write: forward [n], revise atom; read what changed
#	ecan	write: stimulate atom n, spread, rent, focus [n]; read the focus
#	stats	counts
#
# A request and its reply use one open file: write the request,
# then read from offset 0.
#

include "sys.m";
	sys: Sys;

include "draw.m";

include "arg.m";

include "styx.m";
	styx: Styx;
	Tmsg, Rmsg: import styx;

include "styxservers.m";
	styxservers: Styxservers;
	Styxserver, Navigator: import styxservers;
	nametree: Nametree;
	Tree: import nametree;

include "opencog.m";
	opencog: Opencog;
	Space, Conv: import opencog;

Cogfs: module
{
	init:	fn(nil: ref Draw->Context, args: list of string);
};

Qroot: con 0;		# file f has path f+1

space: ref Space;
convs: list of (int, ref Conv);	# by fid

init(nil: ref Draw->Context, args: list of string)
{
	sys = load Sys Sys->PATH;
	arg := load Arg Arg->PATH;
	if(arg == nil)
		fail(sys->sprint("cannot load %s: %r", Arg->PATH));
	styx = load Styx Styx->PATH;
	if(styx == nil)
		fail(sys->sprint("cannot load %s: %r", Styx->PATH));
	styxservers = load Styxservers Styxservers->PATH;
	if(styxservers == nil)
		fail(sys->sprint("cannot load %s: %r", Styxservers->PATH));
	nametree = load Nametree Nametree->PATH;
	if(nametree == nil)
		fail(sys->sprint("cannot load %s: %r", Nametree->PATH));
	opencog = load Opencog Opencog->PATH;
	if(opencog == nil)
		fail(sys->sprint("cannot load %s: %r", Opencog->PATH));

	stdio := 0;
	mtpt := "/n/cog";
	arg->init(args);
	arg->setusage("cogfs [-s] [mountpoint]");
	while((o := arg->opt()) != 0)
		case o {
		's' =>
			stdio = 1;	# serve Styx on standard input
		* =>
			arg->usage();
		}
	args = arg->argv();
	if(len args > 1)
		arg->usage();
	if(args != nil)
		mtpt = hd args;
	arg = nil;

	styx->init();
	styxservers->init(styx);
	nametree->init();
	opencog->init();
	space = Space.new();

	user := readfile("/dev/user");
	if(user == nil)
		user = "inferno";
	(tree, treeop) := nametree->start();
	tree.create(big Qroot, dir(".", Sys->DMDIR|8r555, Qroot, user));
	for(f := 0; f < Opencog->Nfile; f++){
		perm := 8r666;
		if(f == Opencog->Fstats)
			perm = 8r444;
		tree.create(big Qroot, dir(opencog->filename(f), perm, f+1, user));
	}

	if(stdio){
		(tchan, srv) := Styxserver.new(sys->fildes(0), Navigator.new(treeop), big Qroot);
		serve(tchan, srv, tree);
		return;
	}
	fds := array[2] of ref Sys->FD;
	if(sys->pipe(fds) < 0)
		fail(sys->sprint("pipe: %r"));
	(tchan, srv) := Styxserver.new(fds[0], Navigator.new(treeop), big Qroot);
	fds[0] = nil;
	spawn serve(tchan, srv, tree);
	if(sys->mount(fds[1], nil, mtpt, Sys->MREPL|Sys->MCREATE, nil) < 0)
		fail(sys->sprint("mount %s: %r", mtpt));
}

fail(e: string)
{
	sys->fprint(sys->fildes(2), "cogfs: %s\n", e);
	raise "fail:error";
}

readfile(name: string): string
{
	fd := sys->open(name, Sys->OREAD);
	if(fd == nil)
		return nil;
	buf := array[128] of byte;
	n := sys->read(fd, buf, len buf);
	if(n <= 0)
		return nil;
	return string buf[0:n];
}

dir(name: string, perm: int, path: int, user: string): Sys->Dir
{
	d := sys->zerodir;
	d.name = name;
	d.uid = user;
	d.gid = user;
	d.qid.path = big path;
	if(perm & Sys->DMDIR)
		d.qid.qtype = Sys->QTDIR;
	else
		d.qid.qtype = Sys->QTFILE;
	d.mode = perm;
	return d;
}

getconv(fid: int): ref Conv
{
	for(l := convs; l != nil; l = tl l){
		(f, c) := hd l;
		if(f == fid)
			return c;
	}
	return nil;
}

delconv(fid: int)
{
	nl: list of (int, ref Conv);
	for(l := convs; l != nil; l = tl l){
		(f, nil) := hd l;
		if(f != fid)
			nl = hd l :: nl;
	}
	convs = nl;
}

serve(tchan: chan of ref Tmsg, srv: ref Styxserver, tree: ref Tree)
{
	while((gm := <-tchan) != nil){
		pick m := gm {
		Readerror =>
			break;
		Open =>
			c := srv.open(m);
			if(c != nil && (c.qtype & Sys->QTDIR) == 0){
				delconv(m.fid);
				convs = (m.fid, Conv.new(space, int c.path - 1)) :: convs;
			}
		Read =>
			(c, err) := srv.canread(m);
			if(c == nil){
				srv.reply(ref Rmsg.Error(m.tag, err));
				break;
			}
			if(c.qtype & Sys->QTDIR){
				srv.read(m);
				break;
			}
			cv := getconv(m.fid);
			if(cv == nil){
				srv.reply(ref Rmsg.Error(m.tag, Styxservers->Enotopen));
				break;
			}
			srv.reply(styxservers->readbytes(m, cv.read()));
		Write =>
			(c, err) := srv.canwrite(m);
			cv: ref Conv;
			if(c != nil){
				cv = getconv(m.fid);
				if(cv == nil)
					err = Styxservers->Enotopen;
			}
			if(cv != nil)
				err = cv.write(m.data);
			if(err != nil)
				srv.reply(ref Rmsg.Error(m.tag, err));
			else
				srv.reply(ref Rmsg.Write(m.tag, len m.data));
		Clunk =>
			delconv(m.fid);
			srv.clunk(m);
		* =>
			srv.default(gm);
		}
	}
	tree.quit();
}
