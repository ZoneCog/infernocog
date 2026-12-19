/* layout: natural sizes bottom-up, then rows and columns hand out space top-down */
#include <u.h>
#include <libc.h>
#include <ctype.h>
#include <draw.h>
#include <thread.h>
#include <mouse.h>
#include <keyboard.h>
#include "kit.h"
#include "impl.h"

static int
visible(Knode *n)
{
	return !n->hidden;
}

void
kmeasure(Kit *k, Knode *n)
{
	Knode *c;
	int i;

	if(n->class->flags & Kpick)
		for(c=n->child, i=0; c!=nil; c=c->next, i++)
			c->hidden = i != n->value;
	for(c=n->child; c!=nil; c=c->next)
		if(visible(c))
			kmeasure(k, c);
	n->want = ZP;
	if(n->class->measure != nil)
		n->class->measure(k, n);
	if(n->fixw > 0)
		n->want.x = n->fixw;
	if(n->fixh > 0)
		n->want.y = n->fixh;
}

void
kitlayout(Kit *k, Rectangle r)
{
	kmeasure(k, k->root);
	k->root->r = r;
	if(k->root->class->arrange != nil)
		k->root->class->arrange(k, k->root);
	k->relayout = 0;
}

static void
drawnode(Kit *k, Knode *n, Image *dst)
{
	Rectangle old, clip;
	Knode *c;

	if(!visible(n) || Dx(n->r) <= 0 || Dy(n->r) <= 0)
		return;
	if(n->class->draw != nil)
		n->class->draw(k, n, dst);
	if(n->child == nil)
		return;
	old = dst->clipr;
	clip = n->r;
	if(!rectclip(&clip, old))
		return;
	replclipr(dst, 0, clip);
	for(c=n->child; c!=nil; c=c->next)
		drawnode(k, c, dst);
	replclipr(dst, 0, old);
}

void
kitdraw(Kit *k, Image *dst)
{
	Rectangle old, clip;

	old = dst->clipr;
	clip = k->root->r;
	if(!rectclip(&clip, old))
		return;
	replclipr(dst, 0, clip);
	draw(dst, k->root->r, k->theme->col[Cbg], nil, ZP);
	drawnode(k, k->root, dst);
	replclipr(dst, 0, old);
}
