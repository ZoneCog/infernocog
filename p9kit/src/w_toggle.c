/* check and switch: two looks for an on/off value */
#include <u.h>
#include <libc.h>
#include <draw.h>
#include <thread.h>
#include <mouse.h>
#include <keyboard.h>
#include "kit.h"
#include "impl.h"

enum { Box = 18, Trackw = 36, Trackh = 20 };

static int
init(Kit *k, Knode *n)
{
	USED(k);
	if(kattr(n, "on") != nil)
		n->value = kattrint(n, "on", 0) != 0;
	return 0;
}

static void
checkmeasure(Kit *k, Knode *n)
{
	n->want = Pt(Box + (n->text[0] ? kspace(k, 2) + ktextwidth(k, Fbody, n->text) : 0), Box + 6);
}

static void
switchmeasure(Kit *k, Knode *n)
{
	n->want = Pt(Trackw + (n->text[0] ? kspace(k, 2) + ktextwidth(k, Fbody, n->text) : 0), Trackh + 4);
}

static void
checkdraw(Kit *k, Knode *n, Image *dst)
{
	Ktheme *t;
	Rectangle b;
	int y;

	t = k->theme;
	y = n->r.min.y + (Dy(n->r)-Box)/2;
	b = Rect(n->r.min.x, y, n->r.min.x+Box, y+Box);
	if(n->value){
		kfill(dst, b, 4, t->col[n->disabled ? Cmuted : Cprimary]);
		kicon(dst, insetrect(b, 2), "check", t->col[Conprimary]);
	}else{
		kfill(dst, b, 4, t->col[Cborder]);
		kfill(dst, insetrect(b, 1), 3, kstatecol(k, n, Cfield, Chover, Cpress));
	}
	kfocusring(k, n, dst, b, 4);
	ktext(k, dst, Rect(b.max.x + kspace(k, 2), n->r.min.y, n->r.max.x, n->r.max.y), Fbody,
		t->col[n->disabled ? Cmuted : Ctext], n->text, 'l');
}

static void
switchdraw(Kit *k, Knode *n, Image *dst)
{
	Ktheme *t;
	Rectangle tr, knob;
	int y, x;

	t = k->theme;
	y = n->r.min.y + (Dy(n->r)-Trackh)/2;
	tr = Rect(n->r.min.x, y, n->r.min.x+Trackw, y+Trackh);
	if(n->value)
		kfill(dst, tr, Trackh/2, n->disabled ? t->col[Cmuted] : kstatecol(k, n, Cprimary, Cprimaryhover, Cprimary));
	else{
		kfill(dst, tr, Trackh/2, t->col[Cborder]);
		kfill(dst, insetrect(tr, 1), Trackh/2-1, kstatecol(k, n, Cpress, Chover, Cpress));
	}
	x = n->value ? tr.max.x - Trackh + 3 : tr.min.x + 3;
	knob = Rect(x, tr.min.y+3, x+Trackh-6, tr.max.y-3);
	kfill(dst, knob, (Trackh-6)/2, t->col[n->value ? Conprimary : Cmuted]);
	kfocusring(k, n, dst, tr, Trackh/2);
	ktext(k, dst, Rect(tr.max.x + kspace(k, 2), n->r.min.y, n->r.max.x, n->r.max.y), Fbody,
		t->col[n->disabled ? Cmuted : Ctext], n->text, 'l');
}

static void
toggle(Kit *k, Knode *n)
{
	n->value = !n->value;
	kemit(k, n, Kchange);
}

static int
mouse(Kit *k, Knode *n, int what, Mouse *m)
{
	if(what == Mup && ptinrect(m->xy, n->r))
		toggle(k, n);
	return what == Mdrag;
}

static int
key(Kit *k, Knode *n, Rune r)
{
	if(r != ' ' && r != '\n')
		return 0;
	toggle(k, n);
	return 1;
}

Kclass kcheck = { "check", Kfocusable, init, checkmeasure, nil, checkdraw, mouse, key };
Kclass kswitch = { "switch", Kfocusable, init, switchmeasure, nil, switchdraw, mouse, key };
