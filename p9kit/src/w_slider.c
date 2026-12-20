/* slider: value 0 to 100 */
#include <u.h>
#include <libc.h>
#include <draw.h>
#include <thread.h>
#include <mouse.h>
#include <keyboard.h>
#include "kit.h"
#include "impl.h"

enum { Knob = 16, Track = 4 };

static int
init(Kit *k, Knode *n)
{
	USED(k);
	if(n->value < 0 || n->value > 100){
		kseterror("line %d: a slider's value must be 0 to 100", n->line);
		return -1;
	}
	return 0;
}

static void
measure(Kit *k, Knode *n)
{
	USED(k);
	n->want = Pt(140, Knob + 8);
}

static void
drawslider(Kit *k, Knode *n, Image *dst)
{
	Ktheme *t;
	Rectangle tr, kr;
	int y, x, span;

	t = k->theme;
	y = n->r.min.y + Dy(n->r)/2;
	span = Dx(n->r) - Knob;
	if(span < 1)
		return;
	x = n->r.min.x + Knob/2 + span*n->value/100;
	tr = Rect(n->r.min.x + Knob/2 - Track/2, y - Track/2, n->r.max.x - Knob/2 + Track/2, y + Track/2);
	kfill(dst, tr, Track/2, t->col[Cborder]);
	kfill(dst, Rect(tr.min.x, tr.min.y, x, tr.max.y), Track/2, t->col[n->disabled ? Cmuted : Cprimary]);
	kr = Rect(x - Knob/2, y - Knob/2, x + Knob/2, y + Knob/2);
	kfill(dst, kr, Knob/2, n->disabled ? t->col[Cmuted] : kstatecol(k, n, Cprimary, Cprimaryhover, Cprimaryhover));
	kfill(dst, insetrect(kr, 5), 3, t->col[Conprimary]);
	kfocusring(k, n, dst, kr, Knob/2);
}

static int
set(Kit *k, Knode *n, int v)
{
	if(v < 0)
		v = 0;
	if(v > 100)
		v = 100;
	if(v == n->value)
		return 0;
	n->value = v;
	kemit(k, n, Kchange);
	return 1;
}

static int
mouse(Kit *k, Knode *n, int what, Mouse *m)
{
	int span;

	if(what != Mdown && what != Mdrag)
		return 0;
	span = Dx(n->r) - Knob;
	if(span < 1)
		return 0;
	return set(k, n, ((m->xy.x - n->r.min.x - Knob/2)*100 + span/2)/span);
}

static int
key(Kit *k, Knode *n, Rune r)
{
	if(r == Kleft || r == Kdown)
		return set(k, n, n->value - 5);
	if(r == Kright || r == Kup)
		return set(k, n, n->value + 5);
	if(r == Khome)
		return set(k, n, 0);
	if(r == Kend)
		return set(k, n, 100);
	return 0;
}

Kclass kslider = { "slider", Kfocusable|Kfillx, init, measure, nil, drawslider, mouse, key };
