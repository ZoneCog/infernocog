/* input: which element the pointer is on, presses, keyboard focus */
#include <u.h>
#include <libc.h>
#include <ctype.h>
#include <draw.h>
#include <thread.h>
#include <mouse.h>
#include <keyboard.h>
#include "kit.h"
#include "impl.h"

Knode*
khit(Kit *k, Knode *n, Point p)
{
	Knode *c, *h, *best;

	if(n == nil || n->hidden || !ptinrect(p, n->r))
		return nil;
	best = nil;
	for(c=n->child; c!=nil; c=c->next)
		if((h = khit(k, c, p)) != nil)
			best = h;
	if(best != nil)
		return best;
	if(n->class->mouse != nil && !n->disabled)
		return n;
	return nil;
}

int
kitmouse(Kit *k, Mouse m)
{
	Knode *h, *p;
	int changed;

	changed = 0;
	h = khit(k, k->root, m.xy);
	if(h != k->hover){
		if(k->hover != nil)
			k->hover->class->mouse(k, k->hover, Mleave, &m);
		k->hover = h;
		changed = 1;
	}
	if(h != nil && (m.buttons & (8|16)))
		changed |= h->class->mouse(k, h, Mwheel, &m);
	else if(h != nil && k->press == nil)
		changed |= h->class->mouse(k, h, Mmove, &m);
	if((m.buttons & 1) && !(k->buttons & 1)){
		k->press = h;
		k->focusring = 0;
		k->focus = h != nil && (h->class->flags & Kfocusable) ? h : nil;
		if(h != nil)
			h->class->mouse(k, h, Mdown, &m);
		changed = 1;
	}else if((m.buttons & 1) && k->press != nil)
		changed |= k->press->class->mouse(k, k->press, Mdrag, &m);
	else if(!(m.buttons & 1) && (k->buttons & 1)){
		p = k->press;
		k->press = nil;
		if(p != nil)
			p->class->mouse(k, p, Mup, &m);
		changed = 1;
	}
	k->buttons = m.buttons;
	return changed;
}

static void
collect(Knode *n, Knode **v, int *nv, int max)
{
	Knode *c;

	if(n->hidden)
		return;
	if((n->class->flags & Kfocusable) && !n->disabled && *nv < max)
		v[(*nv)++] = n;
	for(c=n->child; c!=nil; c=c->next)
		collect(c, v, nv, max);
}

int
kitkey(Kit *k, Rune r)
{
	Knode *v[256];
	int i, nv;

	if(r == '\t'){
		nv = 0;
		collect(k->root, v, &nv, nelem(v));
		if(nv == 0)
			return 0;
		for(i=0; i<nv; i++)
			if(v[i] == k->focus)
				break;
		k->focus = v[(i+1) % nv];
		if(i == nv)
			k->focus = v[0];
		k->focusring = 1;
		return 1;
	}
	if(k->focus == nil || k->focus->class->key == nil)
		return 0;
	if(r == Kesc){
		k->focus = nil;
		return 1;
	}
	return k->focus->class->key(k, k->focus, r);
}

/* the colour for an element that reacts to the pointer */
Image*
kstatecol(Kit *k, Knode *n, int idle, int hover, int press)
{
	if(k->press == n && k->hover == n)
		return k->theme->col[press];
	if(k->hover == n && k->press == nil)
		return k->theme->col[hover];
	return k->theme->col[idle];
}
