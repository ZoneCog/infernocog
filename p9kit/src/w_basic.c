/* label, icon, divider, spacer */
#include <u.h>
#include <libc.h>
#include <draw.h>
#include <thread.h>
#include <mouse.h>
#include <keyboard.h>
#include "kit.h"
#include "impl.h"

static int
labelfont(Knode *n)
{
	if(kattris(n, "style", "title"))
		return Ftitle;
	if(kattris(n, "style", "bold"))
		return Fbold;
	return Fbody;
}

static int
toneinit(Kit *k, Knode *n)
{
	char *v;

	USED(k);
	v = kattr(n, "tone");
	if(v != nil && kcolorindex(v) < 0){
		kseterror("line %d: tone=%s is not a colour token", n->line, v);
		return -1;
	}
	return 0;
}

static Image*
tone(Kit *k, Knode *n, int def)
{
	int i;

	i = kcolorindex(kattr(n, "tone"));
	return k->theme->col[i >= 0 ? i : def];
}

static void
labelmeasure(Kit *k, Knode *n)
{
	n->want = Pt(ktextwidth(k, labelfont(n), n->text), kfontheight(k, labelfont(n)) + 2);
}

static void
labeldraw(Kit *k, Knode *n, Image *dst)
{
	char *v;
	int al;

	v = kattr(n, "align");
	al = 'l';
	if(v != nil && (v[0] == 'c' || v[0] == 'r'))
		al = v[0];
	ktext(k, dst, n->r, labelfont(n), tone(k, n, Ctext), n->text, al);
}

static int
iconinit(Kit *k, Knode *n)
{
	if(kattr(n, "icon") == nil){
		kseterror("line %d: an icon element needs icon=<name>", n->line);
		return -1;
	}
	return toneinit(k, n);
}

static void
iconmeasure(Kit *k, Knode *n)
{
	int s;

	USED(k);
	s = kattrint(n, "size", 18);
	n->want = Pt(s, s);
}

static void
icondraw(Kit *k, Knode *n, Image *dst)
{
	kicon(dst, n->r, kattr(n, "icon"), tone(k, n, Ctext));
}

static void
dividermeasure(Kit *k, Knode *n)
{
	USED(k);
	n->want = Pt(1, 1);
}

static void
dividerdraw(Kit *k, Knode *n, Image *dst)
{
	draw(dst, n->r, k->theme->col[Cborder], nil, ZP);
}

static int
spacerinit(Kit *k, Knode *n)
{
	USED(k);
	if(kattr(n, "grow") == nil && n->fixw == 0 && n->fixh == 0)
		n->grow = 1;
	return 0;
}

Kclass klabel = { "label", Kfillx, toneinit, labelmeasure, nil, labeldraw, nil, nil };
Kclass kiconclass = { "icon", 0, iconinit, iconmeasure, nil, icondraw, nil, nil };
Kclass kdivider = { "divider", Kfillx|Kfilly, nil, dividermeasure, nil, dividerdraw, nil, nil };
Kclass kspacer = { "spacer", 0, spacerinit, nil, nil, nil, nil, nil };
