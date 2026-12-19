/* tabs: items=a|b|c; for=<id of a stack> switches that stack's page */
#include <u.h>
#include <libc.h>
#include <draw.h>
#include <thread.h>
#include <mouse.h>
#include <keyboard.h>
#include "kit.h"
#include "impl.h"

static int
init(Kit *k, Knode *n)
{
	char *v;

	v = kattr(n, "items");
	if(v == nil){
		kseterror("line %d: tabs need items=a|b|c", n->line);
		return -1;
	}
	if(kloaditems(k, n, v, '|') < 0)
		return -1;
	if(n->value < 0 || n->value >= n->nitem){
		kseterror("line %d: value must name one of the %d tabs, counting from 0", n->line, n->nitem);
		return -1;
	}
	return 0;
}

static int
tabw(Kit *k, Knode *n, int i)
{
	return ktextwidth(k, Fbold, n->item[i]) + 2*kspace(k, 4);
}

static void
measure(Kit *k, Knode *n)
{
	int i, w;

	w = 0;
	for(i=0; i<n->nitem; i++)
		w += tabw(k, n, i);
	n->want = Pt(w, k->theme->control + 4);
}

static void
drawtabs(Kit *k, Knode *n, Image *dst)
{
	Ktheme *t;
	Rectangle r;
	int i, x, w;

	t = k->theme;
	draw(dst, Rect(n->r.min.x, n->r.max.y-1, n->r.max.x, n->r.max.y), t->col[Cborder], nil, ZP);
	x = n->r.min.x;
	for(i=0; i<n->nitem; i++){
		w = tabw(k, n, i);
		r = Rect(x, n->r.min.y, x+w, n->r.max.y-1);
		if(i == n->hot && i != n->value && k->hover == n)
			kfill(dst, insetrect(r, 3), t->radius-2, t->col[Chover]);
		ktext(k, dst, r, i == n->value ? Fbold : Fbody, t->col[i == n->value ? Ctext : Cmuted], n->item[i], 'c');
		if(i == n->value){
			kfill(dst, Rect(r.min.x + kspace(k, 2), n->r.max.y-3, r.max.x - kspace(k, 2), n->r.max.y), 1, t->col[Cprimary]);
			if(k->focus == n && k->focusring)
				kstroke(dst, insetrect(r, 2), t->radius, 2, t->col[Cfocus]);
		}
		x += w;
	}
}

static int
tabat(Kit *k, Knode *n, Point p)
{
	int i, x;

	x = n->r.min.x;
	for(i=0; i<n->nitem; i++){
		x += tabw(k, n, i);
		if(p.x < x)
			return i;
	}
	return -1;
}

static int
pick(Kit *k, Knode *n, int i)
{
	Knode *page;
	char *id;

	if(i < 0 || i >= n->nitem || i == n->value)
		return 0;
	n->value = i;
	id = kattr(n, "for");
	if(id != nil && (page = kitget(k, id)) != nil)
		page->value = i;
	k->relayout = 1;
	kemit(k, n, Kchange);
	return 1;
}

static int
mouse(Kit *k, Knode *n, int what, Mouse *m)
{
	int old;

	switch(what){
	case Mdown:
		pick(k, n, tabat(k, n, m->xy));
		return 1;
	case Mmove:
		old = n->hot;
		n->hot = tabat(k, n, m->xy);
		return old != n->hot;
	case Mleave:
		n->hot = -1;
		return 1;
	}
	return 0;
}

static int
key(Kit *k, Knode *n, Rune r)
{
	if(r == Kleft)
		return pick(k, n, n->value-1);
	if(r == Kright)
		return pick(k, n, n->value+1);
	return 0;
}

Kclass ktabs = { "tabs", Kfocusable|Kfillx, init, measure, nil, drawtabs, mouse, key };
