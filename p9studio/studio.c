/*
 * studio: live preview, direct-manipulation editor and C generator
 * for ui layouts.
 *
 *	studio file.ui		open the layout; it reloads whenever the file changes
 *	studio -g file.ui	write file.c and file_handlers.c
 *	studio -s out.bit file.ui	draw once into an image file and exit
 */
#include <u.h>
#include <libc.h>
#include <bio.h>
#include <draw.h>
#include <thread.h>
#include <mouse.h>
#include <keyboard.h>
#include "ui.h"

enum {
	Strip = 24,	/* status line under the layout */
	Grid = 4,
	Handle = 8,
	Tick = 300	/* ms between looks at the files */
};

enum { Idle, Move, Resize };

int mainstacksize = 256*1024;

static char *file;	/* the layout */
static char *dir;	/* its directory */
static char *base;	/* its path less .ui */
static UI *ui;
static Widget *sel;
static int editing = 1;
static char status[256];
static int iserr;
static Image *canvas;
static Image *red;
static ulong mtlayout, mttheme;

static char*
readfile(char *path)
{
	int fd, n, tot;
	char *buf;

	fd = open(path, OREAD);
	if(fd < 0)
		return nil;
	buf = nil;
	tot = 0;
	for(;;){
		buf = realloc(buf, tot+8192+1);
		if(buf == nil)
			sysfatal("out of memory");
		n = read(fd, buf+tot, 8192);
		if(n <= 0)
			break;
		tot += n;
	}
	close(fd);
	buf[tot] = 0;
	return buf;
}

static ulong
mtime(char *path)
{
	Dir *d;
	ulong t;

	d = dirstat(path);
	if(d == nil)
		return 0;
	t = d->mtime ^ (ulong)d->length<<8;	/* mtime alone has one second's grain */
	free(d);
	return t;
}

static char*
themepath(UI *u)
{
	if(u == nil || u->themefile == nil)
		return nil;
	if(u->themefile[0] == '/')
		return strdup(u->themefile);
	return smprint("%s/%s", dir, u->themefile);
}

static UI*
load(void)
{
	UI *n;
	char *t, *p;

	t = readfile(file);
	if(t == nil)
		return nil;
	n = uiparse(t, dir);
	free(t);
	if(n == nil)
		return nil;
	p = themepath(n);
	if(p != nil){
		t = readfile(p);
		if(t == nil){
			werrstr("theme %s: %r", n->themefile);
			free(p);
			uifree(n);
			return nil;
		}
		free(p);
		if(uitheme(n, t) < 0){
			free(t);
			uifree(n);
			return nil;
		}
		free(t);
	}
	return n;
}

/* in the studio every handler just says that it ran */
static void
fired(UI *u, Widget *w)
{
	USED(u);
	iserr = 0;
	switch(w->kind){
	case Wfield:
		snprint(status, sizeof status, "on_%s  text=%q", w->name, w->text);
		break;
	case Wlist:
		snprint(status, sizeof status, "on_%s  row %d", w->name, w->sel);
		break;
	case Wcheck:
		snprint(status, sizeof status, "on_%s  %s", w->name, w->on ? "on" : "off");
		break;
	default:
		snprint(status, sizeof status, "on_%s", w->name);
	}
}

static void
adopt(UI *n)
{
	Widget *w;
	char *name, *p;

	name = sel != nil ? strdup(sel->name) : nil;
	if(n != ui)
		uifree(ui);
	ui = n;
	for(w = ui->w; w < ui->w+ui->nw; w++)
		w->fn = fired;
	sel = name != nil ? uiwidget(ui, name) : nil;
	free(name);
	mtlayout = mtime(file);
	p = themepath(ui);
	mttheme = p != nil ? mtime(p) : 0;
	free(p);
}

/* a bad edit must not take the preview down: keep the last good layout */
static void
reload(void)
{
	UI *n;

	n = load();
	if(n == nil){
		rerrstr(status, sizeof status);
		iserr = 1;
		mtlayout = mtime(file);
		return;
	}
	uiattach(n, display);
	adopt(n);
	status[0] = 0;
	iserr = 0;
}

static int
changed(void)
{
	char *p;
	int c;

	c = mtime(file) != mtlayout;
	p = themepath(ui);
	if(p != nil && mtime(p) != mttheme){
		mttheme = mtime(p);
		c = 1;
	}
	free(p);
	return c;
}

/* replace one line of the layout file, leaving the rest as the user wrote it */
static int
rewriteline(int line, char *new)
{
	char *t, *p, *e;
	int fd, i;

	t = readfile(file);
	if(t == nil)
		return -1;
	p = t;
	for(i = 1; i < line; i++){
		p = strchr(p, '\n');
		if(p == nil){
			free(t);
			werrstr("%s is shorter than it was", file);
			return -1;
		}
		p++;
	}
	e = strchr(p, '\n');
	if(e == nil)
		e = p + strlen(p);
	fd = create(file, OWRITE|OTRUNC, 0666);
	if(fd < 0){
		free(t);
		return -1;
	}
	if(write(fd, t, p-t) != p-t || fprint(fd, "%s", new) < 0
	|| write(fd, e, strlen(e)) != strlen(e)){
		close(fd);
		free(t);
		return -1;
	}
	close(fd);
	free(t);
	return 0;
}

static void
save(Widget *w)
{
	char *s;

	s = uifmtline(w, 0);
	if(rewriteline(w->line, s) < 0){
		rerrstr(status, sizeof status);
		iserr = 1;
	}else
		mtlayout = mtime(file);	/* our own write is not news */
	free(s);
}

/* generating C */

static void
cstring(Biobuf *b, char *s)
{
	Bprint(b, "\t\"");
	for(; *s; s++){
		switch(*s){
		case '\n':
			Bprint(b, "\\n\"\n");
			if(s[1] != 0)
				Bprint(b, "\t\"");
			else
				return;
			break;
		case '\t':
			Bprint(b, "\\t");
			break;
		case '"':
		case '\\':
			Bprint(b, "\\%c", *s);
			break;
		default:
			Bputc(b, *s);
		}
	}
	Bprint(b, "\"\n");
}

static int
hashandler(Widget *w)
{
	return w->kind == Wbutton || w->kind == Wfield || w->kind == Wlist || w->kind == Wcheck;
}

static char includes[] =
	"#include <u.h>\n"
	"#include <libc.h>\n"
	"#include <draw.h>\n"
	"#include <thread.h>\n"
	"#include <mouse.h>\n"
	"#include <keyboard.h>\n"
	"#include \"ui.h\"\n";

/*
 * file.c is rewritten every time and holds no code of the user's.
 * file_handlers.c is the user's: it is created once, and after that
 * only gains an empty function for each widget that has none.
 */
static int
generate(void)
{
	UI *u;
	Widget *w;
	Biobuf *b;
	char *cpath, *hpath, *p, *t, *line, *have, *want, *name;
	int fd, n;

	u = load();
	if(u == nil)
		return -1;
	cpath = smprint("%s.c", base);
	hpath = smprint("%s_handlers.c", base);

	b = Bopen(cpath, OWRITE);
	if(b == nil){
		uifree(u);
		return -1;
	}
	name = strrchr(file, '/');
	name = name != nil ? name+1 : file;
	Bprint(b, "/* generated by p9studio from %s: edit that, not this */\n", name);
	Bprint(b, "%s\n", includes);
	Bprint(b, "void appinit(UI*);\n");
	for(w = u->w; w < u->w+u->nw; w++)
		if(hashandler(w))
			Bprint(b, "void on_%s(UI*, Widget*);\n", w->name);
	Bprint(b, "\nstatic char layout[] =\n");
	line = smprint("window %q %d %d\n", u->title, u->ww, u->wh);
	cstring(b, line);
	free(line);
	for(w = u->w; w < u->w+u->nw; w++){
		t = uifmtline(w, 1);
		line = smprint("%s\n", t);
		cstring(b, line);
		free(line);
		free(t);
	}
	Bprint(b, ";\n\nstatic char theme[] =\n");
	t = nil;
	p = themepath(u);
	if(p != nil)
		t = readfile(p);
	free(p);
	if(t != nil && t[0] != 0 && t[strlen(t)-1] == '\n')
		cstring(b, t);
	else if(t != nil && t[0] != 0){
		line = smprint("%s\n", t);
		cstring(b, line);
		free(line);
	}else
		Bprint(b, "\t\"\"\n");
	free(t);
	Bprint(b, ";\n\nstatic Handler handlers[] = {\n");
	for(w = u->w; w < u->w+u->nw; w++)
		if(hashandler(w))
			Bprint(b, "\t{ \"%s\", on_%s },\n", w->name, w->name);
	Bprint(b, "\t{ nil, nil }\n};\n\n");
	Bprint(b,
		"void\n"
		"threadmain(int argc, char **argv)\n"
		"{\n"
		"\tUI *ui;\n"
		"\n"
		"\tUSED(argc);\n"
		"\tUSED(argv);\n"
		"\tui = uinew(layout, theme, handlers);\n"
		"\tif(ui == nil)\n"
		"\t\tsysfatal(\"layout: %%r\");\n"
		"\tui->init = appinit;\n"
		"\tuirun(ui);\n"
		"}\n");
	if(Bterm(b) < 0){
		uifree(u);
		return -1;
	}

	have = readfile(hpath);
	if(have == nil){
		fd = create(hpath, OWRITE, 0666);
		if(fd >= 0)
			fprint(fd, "/* handlers for %s: yours to edit; p9studio only ever adds to this file */\n%s",
				name, includes);
	}else{
		fd = open(hpath, OWRITE);
		if(fd >= 0)
			seek(fd, 0, 2);
	}
	if(fd < 0){
		uifree(u);
		return -1;
	}
	n = 0;
	if(have == nil || strstr(have, "appinit(") == nil){
		fprint(fd, "\n/* runs once, after the window opens */\nvoid\nappinit(UI *ui)\n{\n\tUSED(ui);\n}\n");
		n++;
	}
	for(w = u->w; w < u->w+u->nw; w++){
		if(!hashandler(w))
			continue;
		want = smprint("on_%s(", w->name);
		if(have == nil || strstr(have, want) == nil){
			fprint(fd, "\nvoid\non_%s(UI *ui, Widget *w)\n{\n\tUSED(ui);\n\tUSED(w);\n}\n", w->name);
			n++;
		}
		free(want);
	}
	close(fd);
	free(have);
	snprint(status, sizeof status, "wrote %s; %d new handler%s in %s", cpath, n, n == 1 ? "" : "s", hpath);
	iserr = 0;
	free(cpath);
	free(hpath);
	uifree(u);
	return 0;
}

/* the window */

static void
paint(void)
{
	Rectangle r, sr;
	Image *fg;
	char buf[512];

	if(canvas == nil){
		canvas = allocimage(display, Rect(0, 0, Dx(screen->r), Dy(screen->r)), screen->chan, 0, DNofill);
		if(canvas == nil)
			sysfatal("allocimage: %r");
	}
	r = canvas->r;
	r.max.y -= Strip;
	uilayout(ui, r);
	replclipr(canvas, 0, r);
	uidraw(ui, canvas);
	if(editing && sel != nil){
		border(canvas, insetrect(sel->r, -2), 2, ui->col[Caccent], ZP);
		draw(canvas, Rpt(subpt(sel->r.max, Pt(Handle-2, Handle-2)), addpt(sel->r.max, Pt(2, 2))),
			ui->col[Caccent], nil, ZP);
	}
	replclipr(canvas, 0, canvas->r);

	sr = Rect(r.min.x, r.max.y, r.max.x, canvas->r.max.y);
	if(iserr){
		draw(canvas, sr, red, nil, ZP);
		fg = display->white;
	}else{
		draw(canvas, sr, ui->col[Cpanel], nil, ZP);
		draw(canvas, Rect(sr.min.x, sr.min.y, sr.max.x, sr.min.y+1), ui->col[Cborder], nil, ZP);
		fg = ui->col[Cdim];
	}
	if(status[0] != 0)
		snprint(buf, sizeof buf, "%s", status);
	else if(!editing)
		snprint(buf, sizeof buf, "trying it out: handlers report here");
	else if(sel != nil)
		snprint(buf, sizeof buf, "%s %s  %d %d %d %d", uikind[sel->kind], sel->name,
			sel->x, sel->y, sel->w, sel->h);
	else
		snprint(buf, sizeof buf, "edit: drag to move, drag a corner to resize, arrows nudge");
	string(canvas, Pt(sr.min.x+8, sr.min.y + (Strip - ui->font->height)/2 + 1), fg, ZP, ui->font, buf);
	if(!iserr && status[0] == 0){
		char *hint = "button 3: menu";
		string(canvas, Pt(sr.max.x - 8 - stringwidth(ui->font, hint),
			sr.min.y + (Strip - ui->font->height)/2 + 1), fg, ZP, ui->font, hint);
	}

	draw(screen, screen->r, canvas, nil, ZP);
	flushimage(display, 1);
}

static int
snap(int d)
{
	return d / Grid * Grid;
}

/* move and resize keep a coordinate on the side of zero it was written on */
static int
editmouse(Mouse m)
{
	static int was, mode;
	static Point p0;
	static int ox, oy, ow, oh;
	int dx, dy, v, dirty;

	dirty = 0;
	if((m.buttons & 1) && !(was & 1)){
		sel = uihit(ui, m.xy, 1);
		mode = Idle;
		status[0] = 0;
		iserr = 0;
		if(sel != nil){
			p0 = m.xy;
			ox = sel->x;
			oy = sel->y;
			ow = sel->w;
			oh = sel->h;
			mode = Move;
			if(m.xy.x >= sel->r.max.x - Handle && m.xy.y >= sel->r.max.y - Handle)
				mode = Resize;
		}
		dirty = 1;
	}else if(sel != nil && mode != Idle){
		/*
		 * devdraw folds quick motion into the release,
		 * so the release carries a position of its own.
		 */
		dx = snap(m.xy.x - p0.x);
		dy = snap(m.xy.y - p0.y);
		if(mode == Move){
			v = ox + dx;
			sel->x = ox >= 0 ? (v < 0 ? 0 : v) : (v >= 0 ? -1 : v);
			v = oy + dy;
			sel->y = oy >= 0 ? (v < 0 ? 0 : v) : (v >= 0 ? -1 : v);
		}else{
			v = ow + dx;
			sel->w = ow > 0 ? (v < Grid ? Grid : v) : (v > 0 ? 0 : v);
			v = oh + dy;
			sel->h = oh > 0 ? (v < Grid ? Grid : v) : (v > 0 ? 0 : v);
		}
		if(!(m.buttons & 1)){
			if(sel->x != ox || sel->y != oy || sel->w != ow || sel->h != oh)
				save(sel);
			mode = Idle;
		}
		dirty = 1;
	}
	was = m.buttons;
	return dirty;
}

static int
editkey(Rune r)
{
	if(r == Kesc){
		sel = nil;
		return 1;
	}
	if(sel == nil)
		return 0;
	switch(r){
	case Kleft:
		if(sel->x != 0)
			sel->x--;
		break;
	case Kright:
		if(sel->x != -1)
			sel->x++;
		break;
	case Kup:
		if(sel->y != 0)
			sel->y--;
		break;
	case Kdown:
		if(sel->y != -1)
			sel->y++;
		break;
	default:
		return 0;
	}
	status[0] = 0;
	save(sel);
	return 1;
}

static int
writecanvas(char *path)
{
	int fd;

	fd = create(path, OWRITE, 0666);
	if(fd < 0)
		return -1;
	if(writeimage(fd, canvas, 0) < 0){
		close(fd);
		return -1;
	}
	close(fd);
	return 0;
}

/* a picture of the layout alone, without the studio's own marks */
static void
picture(void)
{
	char *bit, *png, *topng;
	int e, fd[3];
	Widget *s;

	e = editing;
	s = sel;
	editing = 0;
	sel = nil;
	status[0] = 0;
	replclipr(canvas, 0, canvas->r);
	uilayout(ui, Rect(0, 0, Dx(canvas->r), Dy(canvas->r)-Strip));
	uidraw(ui, canvas);
	replclipr(canvas, 0, ui->r);
	bit = smprint("%s.bit", base);
	png = smprint("%s.png", base);
	topng = unsharp("#9/bin/topng");
	if(writecanvas(bit) < 0){
		rerrstr(status, sizeof status);
		iserr = 1;
	}else{
		fd[0] = open("/dev/null", OREAD);
		fd[1] = dup(2, -1);
		fd[2] = dup(2, -1);
		threadspawnl(fd, "/bin/sh", "sh", "-c", "\"$0\" <\"$1\" >\"$2\" && rm -f \"$1\"",
			topng, bit, png, nil);
		snprint(status, sizeof status, "wrote %s", png);
		iserr = 0;
	}
	replclipr(canvas, 0, canvas->r);
	free(bit);
	free(png);
	editing = e;
	sel = s;
}

static void
timerproc(void *v)
{
	Channel *c;

	c = v;
	for(;;){
		sleep(Tick);
		sendul(c, 0);
	}
}

static void
usage(void)
{
	fprint(2, "usage: studio [-g] [-s out.bit] file.ui\n");
	threadexitsall("usage");
}

void
threadmain(int argc, char **argv)
{
	enum { Amouse, Aresize, Akbd, Atick, Nalt };
	enum { Mmode, Mgen, Mpic, Mquit };
	static char *item[] = { "Try it", "Generate C", "Save picture", "Quit", nil };
	static Menu menu = { item };
	Mousectl *mc;
	Keyboardctl *kc;
	Channel *tick;
	Mouse m;
	Rune r;
	Alt a[Nalt+1];
	char *snapfile, *p, sz[32];
	int gflag, dirty;

	gflag = 0;
	snapfile = nil;
	memset(&m, 0, sizeof m);
	ARGBEGIN{
	case 'g':
		gflag = 1;
		break;
	case 's':
		snapfile = EARGF(usage());
		break;
	default:
		usage();
	}ARGEND
	if(argc != 1)
		usage();
	quotefmtinstall();
	file = argv[0];
	dir = strdup(file);
	p = strrchr(dir, '/');
	if(p != nil)
		*p = 0;
	else{
		free(dir);
		dir = strdup(".");
	}
	base = strdup(file);
	p = strrchr(base, '.');
	if(p != nil && strcmp(p, ".ui") == 0)
		*p = 0;

	if(gflag){
		if(generate() < 0)
			sysfatal("%s: %r", file);
		print("%s\n", status);
		threadexitsall(nil);
	}

	ui = load();
	if(ui == nil)
		sysfatal("%s: %r", file);
	snprint(sz, sizeof sz, "%dx%d", ui->ww, ui->wh + (snapfile ? 0 : Strip));
	winsize = sz;
	p = smprint("p9studio: %s", file);
	if(initdraw(nil, nil, p) < 0)
		sysfatal("initdraw: %r");
	free(p);
	uiattach(ui, display);
	if(snapfile != nil){
		canvas = allocimage(display, Rect(0, 0, ui->ww, ui->wh), screen->chan, 0, DNofill);
		if(canvas == nil)
			sysfatal("allocimage: %r");
		uilayout(ui, canvas->r);
		uidraw(ui, canvas);
		if(writecanvas(snapfile) < 0)
			sysfatal("%s: %r", snapfile);
		threadexitsall(nil);
	}
	red = allocimage(display, Rect(0,0,1,1), RGB24, 1, 0xB3261EFF);
	mc = initmouse(nil, screen);
	kc = initkeyboard(nil);
	if(red == nil || mc == nil || kc == nil)
		sysfatal("init: %r");
	p = nil;
	adopt(ui);

	/* sleeping here would stall every thread, so the clock gets a proc */
	tick = chancreate(sizeof(ulong), 0);
	proccreate(timerproc, tick, 32*1024);

	memset(a, 0, sizeof a);
	a[Amouse].c = mc->c;
	a[Amouse].v = &m;
	a[Amouse].op = CHANRCV;
	a[Aresize].c = mc->resizec;
	a[Aresize].op = CHANRCV;
	a[Akbd].c = kc->c;
	a[Akbd].v = &r;
	a[Akbd].op = CHANRCV;
	a[Atick].c = tick;
	a[Atick].op = CHANRCV;
	a[Nalt].op = CHANEND;

	dirty = 1;
	for(;;){
		if(dirty){
			paint();
			dirty = 0;
		}
		switch(alt(a)){
		case Amouse:
			if(m.buttons & 4){
				item[Mmode] = editing ? "Try it" : "Edit";
				switch(menuhit(3, mc, &menu, nil)){
				case Mmode:
					editing = !editing;
					status[0] = 0;
					iserr = 0;
					break;
				case Mgen:
					if(generate() < 0){
						rerrstr(status, sizeof status);
						iserr = 1;
					}
					break;
				case Mpic:
					picture();
					break;
				case Mquit:
					threadexitsall(nil);
				}
				dirty = 1;
				break;
			}
			m.xy = subpt(m.xy, screen->r.min);
			dirty = editing ? editmouse(m) : uimouse(ui, m);
			break;
		case Aresize:
			if(getwindow(display, Refnone) < 0)
				sysfatal("getwindow: %r");
			freeimage(canvas);
			canvas = nil;
			dirty = 1;
			break;
		case Akbd:
			dirty = editing ? editkey(r) : uikey(ui, r);
			break;
		case Atick:
			if(!(m.buttons & 1) && changed()){
				reload();
				dirty = 1;
			}
			break;
		}
	}
}
