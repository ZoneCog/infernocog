#include <u.h>
#include <libc.h>
#include <draw.h>
#include <thread.h>
#include <mouse.h>
#include <keyboard.h>
#include "ui.h"

enum {
	Rowpad = 8,
	Scrollw = 10,
	Boxsz = 16
};

char *uikind[Nkind] = {
	"label", "button", "field", "list", "check", "panel"
};

static char *colname[Ncol] = {
	"bg", "text", "dim", "panel", "border", "button", "hover",
	"press", "accent", "accenttext", "field", "sel", "seltext"
};

/* dark unless a theme says otherwise */
static ulong defcol[Ncol] = {
	0x1E1F24, 0xE6E6E6, 0x8A8F98, 0x2A2C33, 0x3C3F48, 0x34373F, 0x40444E,
	0x4B5060, 0x5B9BF8, 0xFFFFFF, 0x16171B, 0x2F4A77, 0xFFFFFF
};

static void*
emalloc(ulong n)
{
	void *v;

	v = mallocz(n, 1);
	if(v == nil)
		sysfatal("out of memory");
	return v;
}

static void*
erealloc(void *v, ulong n)
{
	v = realloc(v, n);
	if(v == nil)
		sysfatal("out of memory");
	return v;
}

static char*
estrdup(char *s)
{
	s = strdup(s);
	if(s == nil)
		sysfatal("out of memory");
	return s;
}

static char*
attr(Widget *w, char *key)
{
	int i;

	for(i = 0; i < w->nattr; i++)
		if(strcmp(w->akey[i], key) == 0)
			return w->aval[i];
	return nil;
}

static int
isident(char *s)
{
	if(*s == 0 || (*s >= '0' && *s <= '9'))
		return 0;
	for(; *s; s++)
		if(!(*s == '_' || (*s >= '0' && *s <= '9')
		|| (*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z')))
			return 0;
	return 1;
}

static int
number(char *s, int *v)
{
	char *e;

	*v = strtol(s, &e, 10);
	return *s != 0 && *e == 0;
}

static void
additem(Widget *w, char *s)
{
	w->item = erealloc(w->item, (w->nitem+1)*sizeof(char*));
	w->item[w->nitem++] = estrdup(s);
}

static void
clearitems(Widget *w)
{
	int i;

	for(i = 0; i < w->nitem; i++)
		free(w->item[i]);
	free(w->item);
	w->item = nil;
	w->nitem = 0;
	w->sel = -1;
	w->top = 0;
}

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
		buf = erealloc(buf, tot+8192+1);
		n = read(fd, buf+tot, 8192);
		if(n <= 0)
			break;
		tot += n;
	}
	close(fd);
	buf[tot] = 0;
	return buf;
}

/* split s at each sep, adding the pieces as rows; s is scribbled on */
static void
splititems(Widget *w, char *s, int sep)
{
	char *q;

	for(; s != nil && *s; s = q){
		q = strchr(s, sep);
		if(q != nil)
			*q++ = 0;
		if(sep == '\n' && *s == 0)
			continue;
		additem(w, s);
	}
}

static int
setup(UI *ui, Widget *w)
{
	char *s, *path, *t, *f[Maxcol];
	int i, n;

	s = attr(w, "text");
	if(s != nil)
		w->text = estrdup(s);
	else if(w->kind == Wbutton || w->kind == Wcheck)
		w->text = estrdup(w->name);
	else
		w->text = estrdup("");
	s = attr(w, "on");
	w->on = s != nil && atoi(s) != 0;
	w->sel = -1;
	if(w->kind != Wlist)
		return 0;
	s = attr(w, "cols");
	if(s != nil){
		t = estrdup(s);
		n = getfields(t, f, Maxcol, 1, ",");
		for(i = 0; i < n; i++)
			w->col[i] = atoi(f[i]);
		w->ncol = n;
		free(t);
	}
	s = attr(w, "items");
	if(s == nil)
		return 0;
	if(s[0] != '@'){
		t = estrdup(s);
		splititems(w, t, '|');
		free(t);
		return 0;
	}
	if(s[1] == '/' || ui->dir == nil)
		path = estrdup(s+1);
	else
		path = smprint("%s/%s", ui->dir, s+1);
	t = readfile(path);
	if(t == nil){
		werrstr("line %d: items file %s: %r", w->line, path);
		free(path);
		return -1;
	}
	splititems(w, t, '\n');
	free(t);
	free(path);
	return 0;
}

UI*
uiparse(char *layout, char *dir)
{
	UI *ui;
	Widget *w;
	char *buf, *p, *q, *e, *tok[6+Maxattr+1];
	int i, n, k, line, v[4];

	quotefmtinstall();
	ui = emalloc(sizeof *ui);
	ui->title = estrdup("p9studio");
	ui->ww = 640;
	ui->wh = 400;
	if(dir != nil)
		ui->dir = estrdup(dir);
	memmove(ui->th.col, defcol, sizeof defcol);
	ui->th.radius = 5;
	buf = estrdup(layout);
	line = 0;
	for(p = buf; p != nil && *p; p = q){
		line++;
		q = strchr(p, '\n');
		if(q != nil)
			*q++ = 0;
		while(*p == ' ' || *p == '\t')
			p++;
		if(*p == '#')
			continue;
		n = tokenize(p, tok, nelem(tok));
		if(n == 0)
			continue;
		if(strcmp(tok[0], "window") == 0){
			if(n < 4 || !number(tok[2], &v[0]) || !number(tok[3], &v[1])){
				werrstr("line %d: want: window title width height [theme=file]", line);
				goto bad;
			}
			free(ui->title);
			ui->title = estrdup(tok[1]);
			ui->ww = v[0];
			ui->wh = v[1];
			for(i = 4; i < n; i++)
				if(strncmp(tok[i], "theme=", 6) == 0){
					free(ui->themefile);
					ui->themefile = estrdup(tok[i]+6);
				}
			continue;
		}
		for(k = 0; k < Nkind; k++)
			if(strcmp(tok[0], uikind[k]) == 0)
				break;
		if(k == Nkind){
			werrstr("line %d: unknown widget kind '%s'", line, tok[0]);
			goto bad;
		}
		if(n < 6){
			werrstr("line %d: want: %s name x y w h [key=value ...]", line, tok[0]);
			goto bad;
		}
		if(n > 6+Maxattr){
			werrstr("line %d: too many attributes", line);
			goto bad;
		}
		if(!isident(tok[1])){
			werrstr("line %d: name '%s' must be a C identifier", line, tok[1]);
			goto bad;
		}
		if(uiwidget(ui, tok[1]) != nil){
			werrstr("line %d: name '%s' used twice", line, tok[1]);
			goto bad;
		}
		for(i = 0; i < 4; i++)
			if(!number(tok[2+i], &v[i])){
				werrstr("line %d: '%s' is not a number", line, tok[2+i]);
				goto bad;
			}
		ui->w = erealloc(ui->w, (ui->nw+1)*sizeof(Widget));
		w = &ui->w[ui->nw++];
		memset(w, 0, sizeof *w);
		w->kind = k;
		w->name = estrdup(tok[1]);
		w->x = v[0];
		w->y = v[1];
		w->w = v[2];
		w->h = v[3];
		w->line = line;
		for(i = 6; i < n; i++){
			e = strchr(tok[i], '=');
			if(e == nil || e == tok[i]){
				werrstr("line %d: '%s': want key=value", line, tok[i]);
				goto bad;
			}
			*e++ = 0;
			w->akey[w->nattr] = estrdup(tok[i]);
			w->aval[w->nattr] = estrdup(e);
			w->nattr++;
		}
		if(setup(ui, w) < 0)
			goto bad;
	}
	free(buf);
	return ui;
bad:
	free(buf);
	uifree(ui);
	return nil;
}

int
uitheme(UI *ui, char *theme)
{
	char *buf, *p, *q, *s, *e, *tok[3];
	int i, n, line;
	ulong v;

	buf = estrdup(theme);
	line = 0;
	for(p = buf; p != nil && *p; p = q){
		line++;
		q = strchr(p, '\n');
		if(q != nil)
			*q++ = 0;
		while(*p == ' ' || *p == '\t')
			p++;
		if(*p == '#')
			continue;
		n = tokenize(p, tok, nelem(tok));
		if(n == 0)
			continue;
		if(n != 2){
			werrstr("theme line %d: want: key value", line);
			goto bad;
		}
		if(strcmp(tok[0], "font") == 0){
			free(ui->th.font);
			ui->th.font = estrdup(tok[1]);
			continue;
		}
		if(strcmp(tok[0], "bold") == 0){
			free(ui->th.bold);
			ui->th.bold = estrdup(tok[1]);
			continue;
		}
		if(strcmp(tok[0], "radius") == 0){
			ui->th.radius = atoi(tok[1]);
			continue;
		}
		for(i = 0; i < Ncol; i++)
			if(strcmp(tok[0], colname[i]) == 0)
				break;
		if(i == Ncol){
			werrstr("theme line %d: unknown key '%s'", line, tok[0]);
			goto bad;
		}
		s = tok[1];
		if(*s == '#')
			s++;
		v = strtoul(s, &e, 16);
		if(*e != 0 || e-s != 6){
			werrstr("theme line %d: '%s' is not a colour like #RRGGBB", line, tok[1]);
			goto bad;
		}
		ui->th.col[i] = v;
	}
	free(buf);
	return 0;
bad:
	free(buf);
	return -1;
}

UI*
uinew(char *layout, char *theme, Handler *h)
{
	UI *ui;
	Widget *w;

	ui = uiparse(layout, nil);
	if(ui == nil)
		return nil;
	if(theme != nil && uitheme(ui, theme) < 0){
		uifree(ui);
		return nil;
	}
	for(; h != nil && h->name != nil; h++){
		w = uiwidget(ui, h->name);
		if(w != nil)
			w->fn = h->fn;
	}
	return ui;
}

void
uiattach(UI *ui, Display *d)
{
	int i;

	ui->d = d;
	for(i = 0; i < Ncol; i++){
		ui->col[i] = allocimage(d, Rect(0,0,1,1), RGB24, 1, ui->th.col[i]<<8 | 0xFF);
		if(ui->col[i] == nil)
			sysfatal("allocimage: %r");
	}
	if(ui->th.font != nil)
		ui->font = openfont(d, ui->th.font);
	if(ui->font == nil)
		ui->font = d->defaultfont;
	if(ui->th.bold != nil)
		ui->bold = openfont(d, ui->th.bold);
	if(ui->bold == nil)
		ui->bold = ui->font;
}

void
uifree(UI *ui)
{
	Widget *w;
	int i;

	if(ui == nil)
		return;
	for(w = ui->w; w < ui->w+ui->nw; w++){
		for(i = 0; i < w->nattr; i++){
			free(w->akey[i]);
			free(w->aval[i]);
		}
		clearitems(w);
		free(w->name);
		free(w->text);
	}
	free(ui->w);
	if(ui->d != nil){
		for(i = 0; i < Ncol; i++)
			freeimage(ui->col[i]);
		if(ui->bold != ui->font)
			freefont(ui->bold);
		if(ui->font != ui->d->defaultfont)
			freefont(ui->font);
	}
	free(ui->th.font);
	free(ui->th.bold);
	free(ui->title);
	free(ui->themefile);
	free(ui->dir);
	free(ui);
}

/*
 * The widget's line as it would be written in a layout.
 * With inlineitems, items=@file becomes the rows themselves,
 * so the text no longer depends on the file.
 */
char*
uifmtline(Widget *w, int inlineitems)
{
	Fmt f;
	int i, j;

	fmtstrinit(&f);
	fmtprint(&f, "%s %s %d %d %d %d", uikind[w->kind], w->name, w->x, w->y, w->w, w->h);
	for(i = 0; i < w->nattr; i++){
		if(inlineitems && strcmp(w->akey[i], "items") == 0 && w->aval[i][0] == '@'){
			Fmt g;
			char *s;

			fmtstrinit(&g);
			for(j = 0; j < w->nitem; j++)
				fmtprint(&g, "%s%s", j ? "|" : "", w->item[j]);
			s = fmtstrflush(&g);
			fmtprint(&f, " items=%q", s);
			free(s);
			continue;
		}
		fmtprint(&f, " %s=%q", w->akey[i], w->aval[i]);
	}
	return fmtstrflush(&f);
}

void
uilayout(UI *ui, Rectangle r)
{
	Widget *w;
	int W, H, x0, y0, x1, y1;

	ui->r = r;
	W = Dx(r);
	H = Dy(r);
	for(w = ui->w; w < ui->w+ui->nw; w++){
		x0 = w->x >= 0 ? w->x : W + w->x;
		y0 = w->y >= 0 ? w->y : H + w->y;
		x1 = w->w > 0 ? x0 + w->w : W + w->w;
		y1 = w->h > 0 ? y0 + w->h : H + w->h;
		if(x1 < x0)
			x1 = x0;
		if(y1 < y0)
			y1 = y0;
		w->r = rectaddpt(Rect(x0, y0, x1, y1), r.min);
	}
}

/* drawing */

static void
rrect(Image *dst, Rectangle r, int rad, Image *c)
{
	if(Dx(r) <= 0 || Dy(r) <= 0)
		return;
	if(rad*2 >= Dx(r))
		rad = (Dx(r)-1)/2;
	if(rad*2 >= Dy(r))
		rad = (Dy(r)-1)/2;
	if(rad <= 0){
		draw(dst, r, c, nil, ZP);
		return;
	}
	draw(dst, Rect(r.min.x+rad, r.min.y, r.max.x-rad, r.max.y), c, nil, ZP);
	draw(dst, Rect(r.min.x, r.min.y+rad, r.max.x, r.max.y-rad), c, nil, ZP);
	fillellipse(dst, Pt(r.min.x+rad, r.min.y+rad), rad, rad, c, ZP);
	fillellipse(dst, Pt(r.max.x-1-rad, r.min.y+rad), rad, rad, c, ZP);
	fillellipse(dst, Pt(r.min.x+rad, r.max.y-1-rad), rad, rad, c, ZP);
	fillellipse(dst, Pt(r.max.x-1-rad, r.max.y-1-rad), rad, rad, c, ZP);
}

static void
box(Image *dst, Rectangle r, int rad, Image *edge, Image *fill)
{
	rrect(dst, r, rad, edge);
	rrect(dst, insetrect(r, 1), rad-1, fill);
}

/* align: 0 left, 1 centre, 2 right; text is clipped to r */
static void
text(Image *dst, Rectangle r, char *s, Font *f, Image *c, int align)
{
	Rectangle clip;
	Point p;
	int w;

	w = stringwidth(f, s);
	p.y = r.min.y + (Dy(r) - f->height)/2;
	p.x = r.min.x;
	if(align == 1)
		p.x = r.min.x + (Dx(r) - w)/2;
	else if(align == 2)
		p.x = r.max.x - w;
	clip = dst->clipr;
	if(!rectclip(&r, clip))
		return;
	replclipr(dst, 0, r);
	string(dst, p, c, ZP, f, s);
	replclipr(dst, 0, clip);
}

static void
listgeom(UI *ui, Widget *w, Rectangle *inner, int *rowh, int *vis)
{
	*inner = insetrect(w->r, 1);
	*rowh = ui->font->height + Rowpad;
	*vis = Dy(*inner) / *rowh;
	if(*vis < 1)
		*vis = 1;
}

static void
listclamp(UI *ui, Widget *w)
{
	Rectangle in;
	int rowh, vis;

	listgeom(ui, w, &in, &rowh, &vis);
	if(w->top > w->nitem - vis)
		w->top = w->nitem - vis;
	if(w->top < 0)
		w->top = 0;
}

static void
drawlist(UI *ui, Image *dst, Widget *w)
{
	Rectangle in, row, cell, clip, bar;
	Image *c;
	char *s, *e, buf[512];
	int rowh, vis, i, k, x, cw, th, ty;

	box(dst, w->r, ui->th.radius, ui->col[Cborder], ui->col[Cfield]);
	listgeom(ui, w, &in, &rowh, &vis);
	listclamp(ui, w);
	clip = dst->clipr;
	bar = in;
	if(!rectclip(&bar, clip))
		return;
	replclipr(dst, 0, bar);
	for(i = w->top; i < w->nitem && i <= w->top+vis; i++){
		row = Rect(in.min.x, in.min.y + (i-w->top)*rowh, in.max.x, in.min.y + (i-w->top+1)*rowh);
		c = ui->col[Ctext];
		if(i == w->sel){
			draw(dst, row, ui->col[Csel], nil, ZP);
			c = ui->col[Cseltext];
		}
		x = row.min.x + 8;
		s = w->item[i];
		for(k = 0; s != nil; k++){
			e = strchr(s, '\t');
			snprint(buf, sizeof buf, "%.*s", e ? (int)(e-s) : (int)strlen(s), s);
			cw = k < w->ncol ? w->col[k] : row.max.x - x;
			cell = Rect(x, row.min.y, x+cw-8, row.max.y);
			if(cell.max.x > row.max.x - 8)
				cell.max.x = row.max.x - 8;
			text(dst, cell, buf, k == 0 ? ui->bold : ui->font, c, 0);
			x += cw;
			s = e ? e+1 : nil;
		}
	}
	if(w->nitem > vis){
		bar = Rect(in.max.x-Scrollw, in.min.y, in.max.x, in.max.y);
		draw(dst, bar, ui->col[Cfield], nil, ZP);
		th = Dy(bar) * vis / w->nitem;
		if(th < 12)
			th = 12;
		ty = bar.min.y + (Dy(bar)-th) * w->top / (w->nitem - vis);
		rrect(dst, Rect(bar.min.x+2, ty+2, bar.max.x-2, ty+th-2), 3, ui->col[Cdim]);
	}
	replclipr(dst, 0, clip);
}

static void
drawwidget(UI *ui, Image *dst, Widget *w)
{
	Rectangle r, in;
	Image *c, *fill, *edge;
	Font *f;
	Point p;
	char *s;
	int a, n, rad;

	r = w->r;
	rad = ui->th.radius;
	switch(w->kind){
	case Wpanel:
		fill = ui->col[Cpanel];
		s = attr(w, "fill");
		if(s != nil && strcmp(s, "bg") == 0)
			fill = ui->col[Cbg];
		else if(s != nil && strcmp(s, "field") == 0)
			fill = ui->col[Cfield];
		draw(dst, r, fill, nil, ZP);
		s = attr(w, "border");
		if(s == nil)
			break;
		c = ui->col[Cborder];
		if(strchr(s, 't'))
			draw(dst, Rect(r.min.x, r.min.y, r.max.x, r.min.y+1), c, nil, ZP);
		if(strchr(s, 'b'))
			draw(dst, Rect(r.min.x, r.max.y-1, r.max.x, r.max.y), c, nil, ZP);
		if(strchr(s, 'l'))
			draw(dst, Rect(r.min.x, r.min.y, r.min.x+1, r.max.y), c, nil, ZP);
		if(strchr(s, 'r'))
			draw(dst, Rect(r.max.x-1, r.min.y, r.max.x, r.max.y), c, nil, ZP);
		break;
	case Wlabel:
		c = ui->col[Ctext];
		s = attr(w, "colour");
		if(s != nil && strcmp(s, "dim") == 0)
			c = ui->col[Cdim];
		else if(s != nil && strcmp(s, "accent") == 0)
			c = ui->col[Caccent];
		f = ui->font;
		s = attr(w, "font");
		if(s != nil && strcmp(s, "bold") == 0)
			f = ui->bold;
		a = 0;
		s = attr(w, "align");
		if(s != nil && strcmp(s, "center") == 0)
			a = 1;
		else if(s != nil && strcmp(s, "right") == 0)
			a = 2;
		text(dst, r, w->text, f, c, a);
		break;
	case Wbutton:
		s = attr(w, "style");
		if(s != nil && strcmp(s, "primary") == 0){
			edge = fill = ui->col[Caccent];
			c = ui->col[Caccenttext];
			f = ui->bold;
		}else{
			edge = ui->col[Cborder];
			fill = ui->col[w->down ? Cpress : w->hover ? Chover : Cbutton];
			c = ui->col[Ctext];
			f = ui->font;
		}
		box(dst, r, rad, edge, fill);
		if(w->down)
			r = rectaddpt(r, Pt(0, 1));
		text(dst, r, w->text, f, c, 1);
		break;
	case Wfield:
		box(dst, r, rad, ui->col[ui->focus == w ? Caccent : Cborder], ui->col[Cfield]);
		in = insetrect(r, 1);
		in.min.x += 7;
		in.max.x -= 7;
		if(w->text[0] == 0 && ui->focus != w){
			s = attr(w, "hint");
			if(s != nil)
				text(dst, in, s, ui->font, ui->col[Cdim], 0);
			break;
		}
		/* the cursor sits at the end; keep the end in view */
		n = stringwidth(ui->font, w->text);
		text(dst, in, w->text, ui->font, ui->col[Ctext], n+2 > Dx(in) ? 2 : 0);
		if(ui->focus == w){
			p.x = n+2 > Dx(in) ? in.max.x : in.min.x + n + 1;
			p.y = r.min.y + (Dy(r) - ui->font->height)/2;
			draw(dst, Rect(p.x, p.y, p.x+1, p.y+ui->font->height), ui->col[Ctext], nil, ZP);
		}
		break;
	case Wcheck:
		p = Pt(r.min.x, r.min.y + (Dy(r)-Boxsz)/2);
		in = Rect(p.x, p.y, p.x+Boxsz, p.y+Boxsz);
		if(w->on){
			rrect(dst, in, rad, ui->col[Caccent]);
			line(dst, addpt(p, Pt(4, 8)), addpt(p, Pt(7, 11)), Enddisc, Enddisc, 1, ui->col[Caccenttext], ZP);
			line(dst, addpt(p, Pt(7, 11)), addpt(p, Pt(12, 4)), Enddisc, Enddisc, 1, ui->col[Caccenttext], ZP);
		}else
			box(dst, in, rad, ui->col[Cborder], ui->col[Cfield]);
		r.min.x += Boxsz + 7;
		text(dst, r, w->text, ui->font, ui->col[Ctext], 0);
		break;
	case Wlist:
		drawlist(ui, dst, w);
		break;
	}
}

void
uidraw(UI *ui, Image *dst)
{
	Widget *w;

	draw(dst, ui->r, ui->col[Cbg], nil, ZP);
	for(w = ui->w; w < ui->w+ui->nw; w++)
		drawwidget(ui, dst, w);
}

/* input */

/* the topmost widget at p: later lines lie over earlier ones */
Widget*
uihit(UI *ui, Point p, int all)
{
	Widget *w;

	for(w = ui->w+ui->nw-1; w >= ui->w; w--){
		if(!all && (w->kind == Wlabel || w->kind == Wpanel))
			continue;
		if(ptinrect(p, w->r))
			return w;
	}
	return nil;
}

static void
fire(UI *ui, Widget *w)
{
	if(w->fn != nil)
		w->fn(ui, w);
}

static void
listscroll(UI *ui, Widget *w, Point p)
{
	Rectangle in;
	int rowh, vis;

	listgeom(ui, w, &in, &rowh, &vis);
	w->top = (p.y - in.min.y) * w->nitem / Dy(in) - vis/2;
	listclamp(ui, w);
}

static void
listclick(UI *ui, Widget *w, Point p)
{
	Rectangle in;
	int rowh, vis, i;

	listgeom(ui, w, &in, &rowh, &vis);
	if(w->nitem > vis && p.x >= in.max.x - Scrollw){
		ui->scrolling = 1;
		listscroll(ui, w, p);
		return;
	}
	if(p.y < in.min.y)
		return;
	i = w->top + (p.y - in.min.y)/rowh;
	if(i >= w->nitem)
		return;
	w->sel = i;
	fire(ui, w);
}

/* m.xy must be in the coordinates of the image uidraw draws on */
int
uimouse(UI *ui, Mouse m)
{
	Widget *w, *h;
	int dirty, was, hv;

	dirty = 0;
	was = ui->lastb;
	ui->lastb = m.buttons;
	h = uihit(ui, m.xy, 0);
	if(m.buttons & (8|16)){
		if(h == nil || h->kind != Wlist)
			return 0;
		h->top += (m.buttons & 8) ? -3 : 3;
		listclamp(ui, h);
		return 1;
	}
	for(w = ui->w; w < ui->w+ui->nw; w++){
		hv = w == h && w->kind == Wbutton && (ui->grab == nil || ui->grab == w);
		if(hv != w->hover){
			w->hover = hv;
			dirty = 1;
		}
	}
	if((m.buttons & 1) && !(was & 1)){
		ui->grab = h;
		if((h == nil || h->kind == Wfield) && ui->focus != h){
			ui->focus = h;
			dirty = 1;
		}
		if(h == nil)
			return dirty;
		switch(h->kind){
		case Wbutton:
			h->down = 1;
			break;
		case Wcheck:
			h->on = !h->on;
			fire(ui, h);
			break;
		case Wlist:
			listclick(ui, h, m.xy);
			break;
		}
		return 1;
	}
	if((m.buttons & 1) && ui->scrolling && ui->grab != nil){
		listscroll(ui, ui->grab, m.xy);
		return 1;
	}
	if(!(m.buttons & 1) && (was & 1)){
		w = ui->grab;
		ui->grab = nil;
		ui->scrolling = 0;
		if(w != nil && w->kind == Wbutton){
			w->down = 0;
			if(h == w)
				fire(ui, w);
			return 1;
		}
	}
	return dirty;
}

int
uikey(UI *ui, Rune r)
{
	Widget *w;
	char buf[UTFmax+1], *s, *p;

	w = ui->focus;
	if(w == nil || w->kind != Wfield)
		return 0;
	switch(r){
	case '\n':
		fire(ui, w);
		return 1;
	case Kesc:
		ui->focus = nil;
		return 1;
	case Kbs:
		p = w->text + strlen(w->text);
		if(p > w->text){
			p--;
			while(p > w->text && (*p & 0xC0) == 0x80)
				p--;
			*p = 0;
		}
		return 1;
	case 0x15:	/* ^U */
		w->text[0] = 0;
		return 1;
	}
	if(r < ' ' || r == Kdel || r == Kdown || (r >= 0xF000 && r <= 0xF8FF))
		return 0;
	buf[runetochar(buf, &r)] = 0;
	s = smprint("%s%s", w->text, buf);
	free(w->text);
	w->text = s;
	return 1;
}

/* open a window and run the interface until the window goes away */
void
uirun(UI *ui)
{
	enum { Amouse, Aresize, Akbd, Nalt };
	Mousectl *mc;
	Keyboardctl *kc;
	Mouse m;
	Rune r;
	Image *canvas;
	Alt a[Nalt+1];
	char sz[32];
	int dirty;

	snprint(sz, sizeof sz, "%dx%d", ui->ww, ui->wh);
	winsize = sz;
	if(initdraw(nil, nil, ui->title) < 0)
		sysfatal("initdraw: %r");
	mc = initmouse(nil, screen);
	kc = initkeyboard(nil);
	if(mc == nil || kc == nil)
		sysfatal("initmouse: %r");
	uiattach(ui, display);
	if(ui->init != nil)
		ui->init(ui);

	memset(a, 0, sizeof a);
	a[Amouse].c = mc->c;
	a[Amouse].v = &m;
	a[Amouse].op = CHANRCV;
	a[Aresize].c = mc->resizec;
	a[Aresize].op = CHANRCV;
	a[Akbd].c = kc->c;
	a[Akbd].v = &r;
	a[Akbd].op = CHANRCV;
	a[Nalt].op = CHANEND;

	/* draw off screen, then copy: no flicker */
	canvas = nil;
	dirty = 1;
	for(;;){
		if(dirty){
			if(canvas == nil)
				canvas = allocimage(display, Rect(0, 0, Dx(screen->r), Dy(screen->r)), screen->chan, 0, DNofill);
			if(canvas == nil)
				sysfatal("allocimage: %r");
			uilayout(ui, canvas->r);
			uidraw(ui, canvas);
			draw(screen, screen->r, canvas, nil, ZP);
			flushimage(display, 1);
			dirty = 0;
		}
		switch(alt(a)){
		case Amouse:
			m.xy = subpt(m.xy, screen->r.min);
			dirty = uimouse(ui, m);
			break;
		case Aresize:
			if(getwindow(display, Refnone) < 0)
				sysfatal("getwindow: %r");
			freeimage(canvas);
			canvas = nil;
			dirty = 1;
			break;
		case Akbd:
			dirty = uikey(ui, r);
			break;
		}
	}
}

/* for handlers */

Widget*
uiwidget(UI *ui, char *name)
{
	Widget *w;

	for(w = ui->w; w < ui->w+ui->nw; w++)
		if(strcmp(w->name, name) == 0)
			return w;
	return nil;
}

char*
uitext(UI *ui, char *name)
{
	Widget *w;

	w = uiwidget(ui, name);
	return w != nil ? w->text : "";
}

void
uisettext(UI *ui, char *name, char *fmt, ...)
{
	Widget *w;
	va_list arg;

	w = uiwidget(ui, name);
	if(w == nil)
		return;
	free(w->text);
	va_start(arg, fmt);
	w->text = vsmprint(fmt, arg);
	va_end(arg);
	if(w->text == nil)
		sysfatal("out of memory");
}

void
uisetitems(UI *ui, char *name, char **item, int n)
{
	Widget *w;
	char **old;
	int i, nold;

	w = uiwidget(ui, name);
	if(w == nil)
		return;
	/* item may point into the rows being replaced */
	old = w->item;
	nold = w->nitem;
	w->item = nil;
	w->nitem = 0;
	for(i = 0; i < n; i++)
		additem(w, item[i]);
	for(i = 0; i < nold; i++)
		free(old[i]);
	free(old);
	w->sel = -1;
	w->top = 0;
}

int
uisel(UI *ui, char *name)
{
	Widget *w;

	w = uiwidget(ui, name);
	return w != nil ? w->sel : -1;
}

int
uichecked(UI *ui, char *name)
{
	Widget *w;

	w = uiwidget(ui, name);
	return w != nil && w->on;
}
