implement Cog;

#
# cog - talk to a mounted cogfs (or a Plan 9 cogsrv)
#
#	cog [-m mtpt] file [request]
#	cog [-m mtpt] -f script
#
# The first form writes the request, if any, to the file and prints
# the reply.  The second does so for each line of a script and
# prints a transcript.
#

include "sys.m";
	sys: Sys;

include "draw.m";

include "arg.m";

Cog: module
{
	init:	fn(nil: ref Draw->Context, args: list of string);
};

mtpt := "/n/cog";
stdout: ref Sys->FD;

init(nil: ref Draw->Context, args: list of string)
{
	sys = load Sys Sys->PATH;
	stdout = sys->fildes(1);
	arg := load Arg Arg->PATH;
	if(arg == nil)
		fail(sys->sprint("cannot load %s: %r", Arg->PATH));

	file: string;
	arg->init(args);
	arg->setusage("cog [-m mtpt] file [request]\n       cog [-m mtpt] -f script");
	while((o := arg->opt()) != 0)
		case o {
		'm' =>
			mtpt = arg->earg();
		'f' =>
			file = arg->earg();
		* =>
			arg->usage();
		}
	args = arg->argv();
	if(file != nil){
		if(args != nil)
			arg->usage();
		script(file);
		return;
	}
	if(len args < 1 || len args > 2)
		arg->usage();
	req: string;
	if(len args == 2)
		req = hd tl args;
	if(request(hd args, req) < 0)
		fail(sys->sprint("%s: %r", hd args));
}

fail(e: string)
{
	sys->fprint(sys->fildes(2), "cog: %s\n", e);
	raise "fail:error";
}

# returns -1 with the error string set if the request was refused
request(file, req: string): int
{
	mode := Sys->OREAD;
	if(req != nil)
		mode = Sys->ORDWR;
	fd := sys->open(mtpt + "/" + file, mode);
	if(fd == nil)
		return -1;
	if(req != nil){
		b := array of byte req;
		if(sys->write(fd, b, len b) < 0)
			return -1;
	}
	buf := array[8192] of byte;
	off := big 0;
	while((n := sys->pread(fd, buf, len buf, off)) > 0){
		if(sys->write(stdout, buf, n) != n)
			fail(sys->sprint("write: %r"));
		off += big n;
	}
	return n;
}

isblank(c: int): int
{
	return c == ' ' || c == '\t';
}

script(name: string)
{
	fd := sys->open(name, Sys->OREAD);
	if(fd == nil)
		fail(sys->sprint("open %s: %r", name));
	src := array[0] of byte;
	buf := array[8192] of byte;
	while((n := sys->read(fd, buf, len buf)) > 0){
		a := array[len src + n] of byte;
		a[0:] = src;
		a[len src:] = buf[0:n];
		src = a;
	}
	fd = nil;
	(nil, lines) := sys->tokenize(string src, "\n");
	for(; lines != nil; lines = tl lines){
		line := hd lines;
		if(len line > 0 && line[len line-1] == '\r')
			line = line[0:len line-1];
		for(i := 0; i < len line && isblank(line[i]); i++)
			;
		line = line[i:];
		if(line == nil || line[0] == '#')
			continue;
		sys->print("> %s\n", line);
		for(i = 0; i < len line && !isblank(line[i]); i++)
			;
		file := line[0:i];
		for(; i < len line && isblank(line[i]); i++)
			;
		if(request(file, line[i:]) < 0)
			sys->print("error: %r\n");
	}
}
