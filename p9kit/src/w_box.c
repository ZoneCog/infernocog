/* boxes: row, col, stack, card */
#include <u.h>
#include <libc.h>
#include <draw.h>
#include <thread.h>
#include <mouse.h>
#include <keyboard.h>
#include "kit.h"
#include "impl.h"

enum { Row, Col };

static int
padx(Kit *k, Knode *n, int def)
{
	return n->padx >= 0 ? n->padx : kspace(k, def);
}

static int
pady(Kit *k, Knode *n, int def)
{
	return n->pady >= 0 ? n->pady : kspace(k, def);
}

static int
gap(Kit *k, Knode *n)
{
	return n->gap >= 0 ? n->gap : kspace(k, 2);
}

static void
flowmeasure(Kit *k, Knode *n, int dir, int defpad)
{
	Knode *c;
	int along, across, cnt, a, b;

	along = across = cnt = 0;
	for(c=n->child; c!=nil; c=c->next){
		if(c->hidden)
			continue;
		a = dir == Row ? c->want.x : c->want.y;
		b = dir == Row ? c->want.y : c->want.x;
		along += a;
		if(b > across)
			across = b;
		cnt++;
	}
	if(cnt > 1)
		along += gap(k, n)*(cnt-1);
	if(dir == Row)
		n->want = Pt(along + 2*padx(k, n, defpad), across + 2*pady(k, n, defpad));
	else
		n->want = Pt(across + 2*padx(k, n, defpad), along + 2*pady(k, n, defpad));
}

static void
flowarrange(Kit *k, Knode *n, int dir, int defpad)
{
	Rectangle in;
	Knode *c;
	char *align;
	int avail, used, extra, grow, cnt, pos, size, full, want, off, stretch, g;

	in = Rect(n->r.min.x + padx(k, n, defpad), n->r.min.y + pady(k, n, defpad),
		n->r.max.x - padx(k, n, defpad), n->r.max.y - pady(k, n, defpad));
	g = gap(k, n);
	used = grow = cnt = 0;
	for(c=n->child; c!=nil; c=c->next){
		if(c->hidden)
			continue;
		used += dir == Row ? c->want.x : c->want.y;
		grow += c->grow;
		cnt++;
	}
	if(cnt > 1)
		used += g*(cnt-1);
	avail = dir == Row ? Dx(in) : Dy(in);
	full = dir == Row ? Dy(in) : Dx(in);
	extra = avail - used;
	align = kattr(n, "align");
	pos = dir == Row ? in.min.x : in.min.y;
	for(c=n->child; c!=nil; c=c->next){
		if(c->hidden)
			continue;
		size = dir == Row ? c->want.x : c->want.y;
		if(grow > 0 && c->grow > 0)
			size += extra*c->grow/grow;
		if(size < 0)
			size = 0;
		want = dir == Row ? c->want.y : c->want.x;
		stretch = c->class->flags & (dir == Row ? Kfilly : Kfillx);
		if((dir == Row ? c->fixh : c->fixw) > 0)
			stretch = 0;
		if(align != nil && strcmp(align, "stretch") == 0)
			stretch = 1;
		off = 0;
		if(stretch || want > full)
			want = full;
		else if(align != nil && strcmp(align, "end") == 0)
			off = full - want;
		else if(align != nil ? strcmp(align, "center") == 0 : dir == Row)
			off = (full - want)/2;
		if(dir == Row)
			c->r = Rect(pos, in.min.y+off, pos+size, in.min.y+off+want);
		else
			c->r = Rect(in.min.x+off, pos, in.min.x+off+want, pos+size);
		if(c->class->arrange != nil)
			c->class->arrange(k, c);
		pos += size + g;
	}
}

/* bg=<colour token> and border=top|bottom|left|right|all, for any box */
void
kboxdraw(Kit *k, Knode *n, Image *dst)
{
	Rectangle r;
	Image *b;
	char *v;
	int i;

	r = n->r;
	i = kcolorindex(kattr(n, "bg"));
	if(i >= 0)
		draw(dst, r, k->theme->col[i], nil, ZP);
	v = kattr(n, "border");
	if(v == nil)
		return;
	b = k->theme->col[Cborder];
	if(strcmp(v, "bottom") == 0 || strcmp(v, "all") == 0)
		draw(dst, Rect(r.min.x, r.max.y-1, r.max.x, r.max.y), b, nil, ZP);
	if(strcmp(v, "top") == 0 || strcmp(v, "all") == 0)
		draw(dst, Rect(r.min.x, r.min.y, r.max.x, r.min.y+1), b, nil, ZP);
	if(strcmp(v, "right") == 0 || strcmp(v, "all") == 0)
		draw(dst, Rect(r.max.x-1, r.min.y, r.max.x, r.max.y), b, nil, ZP);
	if(strcmp(v, "left") == 0 || strcmp(v, "all") == 0)
		draw(dst, Rect(r.min.x, r.min.y, r.min.x+1, r.max.y), b, nil, ZP);
}

static int
boxinit(Kit *k, Knode *n)
{
	char *v;

	USED(k);
	v = kattr(n, "bg");
	if(v != nil && kcolorindex(v) < 0){
		kseterror("line %d: bg=%s is not a colour token", n->line, v);
		return -1;
	}
	return 0;
}

static void rowmeasure(Kit *k, Knode *n) { flowmeasure(k, n, Row, 0); }
static void rowarrange(Kit *k, Knode *n) { flowarrange(k, n, Row, 0); }
static void colmeasure(Kit *k, Knode *n) { flowmeasure(k, n, Col, 0); }
static void colarrange(Kit *k, Knode *n) { flowarrange(k, n, Col, 0); }
static void cardmeasure(Kit *k, Knode *n) { flowmeasure(k, n, Col, 4); }
static void cardarrange(Kit *k, Knode *n) { flowarrange(k, n, Col, 4); }

static void
stackmeasure(Kit *k, Knode *n)
{
	Knode *c;

	n->want = ZP;
	for(c=n->child; c!=nil; c=c->next){
		if(c->hidden)
			continue;
		if(c->want.x > n->want.x)
			n->want.x = c->want.x;
		if(c->want.y > n->want.y)
			n->want.y = c->want.y;
	}
	n->want.x += 2*padx(k, n, 0);
	n->want.y += 2*pady(k, n, 0);
}

static void
stackarrange(Kit *k, Knode *n)
{
	Knode *c;

	for(c=n->child; c!=nil; c=c->next){
		if(c->hidden)
			continue;
		c->r = Rect(n->r.min.x + padx(k, n, 0), n->r.min.y + pady(k, n, 0),
			n->r.max.x - padx(k, n, 0), n->r.max.y - pady(k, n, 0));
		if(c->class->arrange != nil)
			c->class->arrange(k, c);
	}
}

/* a raised surface: elevation=0..3 sets how far it floats above the page */
static void
carddraw(Kit *k, Knode *n, Image *dst)
{
	int e, rad;

	rad = k->theme->radius + 2;
	e = kattrint(n, "elevation", 1);
	if(e > 0)
		kshadow(dst, n->r, rad, 3 + 3*e, 1 + e, 50 + 20*e);
	kfill(dst, n->r, rad, k->theme->col[Cborder]);
	kfill(dst, insetrect(n->r, 1), rad-1, k->theme->col[Csurface]);
}

Kclass krow = { "row", Kbox|Kfillx|Kfilly, boxinit, rowmeasure, rowarrange, kboxdraw, nil, nil };
Kclass kcol = { "col", Kbox|Kfillx|Kfilly, boxinit, colmeasure, colarrange, kboxdraw, nil, nil };
Kclass kstack = { "stack", Kbox|Kpick|Kfillx|Kfilly, boxinit, stackmeasure, stackarrange, kboxdraw, nil, nil };
Kclass kcard = { "card", Kbox|Kfillx, nil, cardmeasure, cardarrange, carddraw, nil, nil };
