/* list: rows of text, tab-separated into columns by cols=230,0 */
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

	n->value = kattrint(n, "value", -1);
	v = kattr(n, "items");
	if(v != nil && kloaditems(k, n, v, '|') < 0)
		return -1;
	return 0;
}

static int
rowh(Kit *k)
{
	return kfontheight(k, Fbody) + 12;
}

static void
measure(Kit *k, Knode *n)
{
	n->want = Pt(200, 4*rowh(k) + 2);
}

static int
visrows(Kit *k, Knode *n)
{
	return (Dy(n->r) - 2)/rowh(k);
}

static void
clamp(Kit *k, Knode *n)
{
	int vis;

	vis = visrows(k, n);
	if(n->scroll > n->nitem - vis)
		n->scroll = n->nitem - vis;
	if(n->scroll < 0)
		n->scroll = 0;
}

static void
drawlist(Kit *k, Knode *n, Image *dst)
{
	Ktheme *t;
	Rectangle in, row, cell, old, clip;
	char *cols, *p, *e, *item, *q;
	Image *fg;
	int i, rh, x, cw, vis, th, ty, rad;

	t = k->theme;
	rad = t->radius;
	kfill(dst, n->r, rad, t->col[k->focus == n && k->focusring ? Cfocus : Cborder]);
	kfill(dst, insetrect(n->r, 1), rad-1, t->col[Cfield]);
	in = insetrect(n->r, 1);
	rh = rowh(k);
	vis = visrows(k, n);
	clamp(k, n);
	old = dst->clipr;
	clip = in;
	if(!rectclip(&clip, old))
		return;
	replclipr(dst, 0, clip);
	cols = kattr(n, "cols");
	for(i=n->scroll; i<n->nitem; i++){
		row = Rect(in.min.x, in.min.y + (i-n->scroll)*rh, in.max.x, in.min.y + (i-n->scroll+1)*rh);
		if(row.min.y >= in.max.y)
			break;
		fg = t->col[Ctext];
		if(i == n->value){
			kfill(dst, insetrect(row, 2), rad-2, t->col[Cselect]);
			fg = t->col[Conselect];
		}else if(i == n->hot && k->hover == n)
			kfill(dst, insetrect(row, 2), rad-2, t->col[Chover]);
		item = kstrdup(n->item[i]);
		x = row.min.x + kspace(k, 3);
		p = cols;
		for(q=item; q!=nil; q=e){
			e = strchr(q, '\t');
			if(e != nil)
				*e++ = 0;
			cw = 0;
			if(p != nil && *p != 0){
				cw = atoi(p);
				p = strchr(p, ',');
				if(p != nil)
					p++;
			}
			if(cw <= 0 || e == nil)
				cell = Rect(x, row.min.y, row.max.x - kspace(k, 4), row.max.y);
			else
				cell = Rect(x, row.min.y, x + cw - kspace(k, 3), row.max.y);
			if(Dx(cell) > 0)
				ktext(k, dst, cell, q == item && e != nil ? Fbold : Fbody, fg, q, 'l');
			if(cw <= 0)
				break;
			x += cw;
		}
		free(item);
	}
	replclipr(dst, 0, old);
	if(n->nitem > vis && vis > 0){
		th = Dy(in)*vis/n->nitem;
		if(th < 16)
			th = 16;
		ty = in.min.y + (Dy(in)-th)*n->scroll/(n->nitem-vis);
		kfill(dst, Rect(in.max.x-8, ty+3, in.max.x-3, ty+th-3), 2, t->col[Cborder]);
	}
}

static int
rowat(Kit *k, Knode *n, Point p)
{
	int row;

	row = n->scroll + (p.y - n->r.min.y - 1)/rowh(k);
	if(p.y < n->r.min.y+1 || row < 0 || row >= n->nitem)
		return -1;
	return row;
}

static int
mouse(Kit *k, Knode *n, int what, Mouse *m)
{
	int row, old;

	switch(what){
	case Mwheel:
		old = n->scroll;
		n->scroll += (m->buttons & 8) ? -3 : 3;
		clamp(k, n);
		n->hot = rowat(k, n, m->xy);
		return n->scroll != old;
	case Mmove:
		old = n->hot;
		n->hot = rowat(k, n, m->xy);
		return n->hot != old;
	case Mleave:
		n->hot = -1;
		return 1;
	case Mdown:
		row = rowat(k, n, m->xy);
		if(row >= 0){
			n->value = row;
			kemit(k, n, Kselect);
		}
		return 1;
	}
	return 0;
}

static int
key(Kit *k, Knode *n, Rune r)
{
	int v, vis;

	if(n->nitem == 0)
		return 0;
	v = n->value;
	switch(r){
	case Kup:	v--; break;
	case Kdown:	v++; break;
	case Khome:	v = 0; break;
	case Kend:	v = n->nitem-1; break;
	case '\n':
		if(n->value >= 0)
			kemit(k, n, Ksubmit);
		return 1;
	default:
		return 0;
	}
	if(v < 0)
		v = 0;
	if(v >= n->nitem)
		v = n->nitem-1;
	if(v == n->value)
		return 0;
	n->value = v;
	vis = visrows(k, n);
	if(v < n->scroll)
		n->scroll = v;
	if(vis > 0 && v >= n->scroll + vis)
		n->scroll = v - vis + 1;
	kemit(k, n, Kselect);
	return 1;
}

Kclass klist = { "list", Kfocusable|Kfillx|Kfilly, init, measure, nil, drawlist, mouse, key };
