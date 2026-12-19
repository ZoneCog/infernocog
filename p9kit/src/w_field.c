/* field: one line of editable text; hint=, icon= */
#include <u.h>
#include <libc.h>
#include <draw.h>
#include <thread.h>
#include <mouse.h>
#include <keyboard.h>
#include "kit.h"
#include "impl.h"

enum { Isize = 16 };

static void
measure(Kit *k, Knode *n)
{
	n->want = Pt(180, k->theme->control);
}

static Rectangle
textrect(Kit *k, Knode *n)
{
	Rectangle in;

	in = insetrect(n->r, 1);
	in.min.x += kspace(k, 2);
	in.max.x -= kspace(k, 2);
	if(kattr(n, "icon") != nil)
		in.min.x += Isize + kspace(k, 2);
	return in;
}

static void
drawfield(Kit *k, Knode *n, Image *dst)
{
	Ktheme *t;
	Rectangle in, old, clip;
	char *hint, *icon;
	int rad, cx, fh, y;

	t = k->theme;
	rad = t->radius;
	kfill(dst, n->r, rad, t->col[k->focus == n ? Cprimary : Cborder]);
	kfill(dst, insetrect(n->r, k->focus == n ? 2 : 1), rad - (k->focus == n ? 2 : 1), t->col[n->disabled ? Csurface : Cfield]);
	icon = kattr(n, "icon");
	if(icon != nil)
		kicon(dst, Rect(n->r.min.x + kspace(k, 2) + 1, n->r.min.y + (Dy(n->r)-Isize)/2,
			n->r.min.x + kspace(k, 2) + 1 + Isize, n->r.min.y + (Dy(n->r)-Isize)/2 + Isize), icon, t->col[Cmuted]);
	in = textrect(k, n);
	if(n->text[0] == 0 && k->focus != n){
		hint = kattr(n, "hint");
		if(hint != nil)
			ktext(k, dst, in, Fbody, t->col[Cmuted], hint, 'l');
		return;
	}
	/* keep the cursor in view */
	cx = ktextnwidth(k, Fbody, n->text, n->cursor);
	if(cx - n->scroll > Dx(in) - 2)
		n->scroll = cx - (Dx(in) - 2);
	if(cx - n->scroll < 0)
		n->scroll = cx;
	if(n->scroll < 0)
		n->scroll = 0;
	fh = kfontheight(k, Fbody);
	y = in.min.y + (Dy(in) - fh)/2;
	old = dst->clipr;
	clip = in;
	if(!rectclip(&clip, old))
		return;
	replclipr(dst, 0, clip);
	string(dst, Pt(in.min.x - n->scroll, y), t->col[n->disabled ? Cmuted : Ctext], ZP, t->font[Fbody], n->text);
	if(k->focus == n)
		draw(dst, Rect(in.min.x + cx - n->scroll, y, in.min.x + cx - n->scroll + 1, y + fh), t->col[Ctext], nil, ZP);
	replclipr(dst, 0, old);
}

static int
rlen(char *s)
{
	Rune r;

	return chartorune(&r, s);
}

static int
prev(char *s, int i)
{
	if(i <= 0)
		return 0;
	i--;
	while(i > 0 && (s[i] & 0xC0) == 0x80)
		i--;
	return i;
}

static int
mouse(Kit *k, Knode *n, int what, Mouse *m)
{
	Rectangle in;
	int i, x, w, pw;

	if(what != Mdown && what != Mdrag)
		return 0;
	in = textrect(k, n);
	x = m->xy.x - in.min.x + n->scroll;
	pw = 0;
	for(i=0; n->text[i] != 0; i += rlen(n->text+i)){
		w = ktextnwidth(k, Fbody, n->text, i + rlen(n->text+i));
		if(x < (pw + w)/2)
			break;
		pw = w;
	}
	n->cursor = i;
	return 1;
}

static void
splice(Knode *n, int from, int to, char *ins)
{
	char *s;

	s = smprint("%.*s%s%s", from, n->text, ins, n->text+to);
	if(s == nil)
		sysfatal("out of memory");
	free(n->text);
	n->text = s;
	n->cursor = from + strlen(ins);
}

static int
key(Kit *k, Knode *n, Rune r)
{
	char buf[UTFmax+1];
	int len, i;

	len = strlen(n->text);
	switch(r){
	case '\n':
		kemit(k, n, Ksubmit);
		return 1;
	case Kleft:
		n->cursor = prev(n->text, n->cursor);
		return 1;
	case Kright:
		if(n->cursor < len)
			n->cursor += rlen(n->text + n->cursor);
		return 1;
	case Khome:
	case 0x01:	/* ^A */
		n->cursor = 0;
		return 1;
	case Kend:
	case 0x05:	/* ^E */
		n->cursor = len;
		return 1;
	case 0x15:	/* ^U */
		if(len == 0)
			return 0;
		splice(n, 0, len, "");
		break;
	case Kbs:
		if(n->cursor == 0)
			return 0;
		splice(n, prev(n->text, n->cursor), n->cursor, "");
		break;
	case Kdel:
		if(n->cursor >= len)
			return 0;
		splice(n, n->cursor, n->cursor + rlen(n->text + n->cursor), "");
		break;
	default:
		if(r < 0x20 || (r >= KF && r < KF+0x1000))
			return 0;
		i = runetochar(buf, &r);
		buf[i] = 0;
		splice(n, n->cursor, n->cursor, buf);
		break;
	}
	kemit(k, n, Kchange);
	return 1;
}

Kclass kfield = { "field", Kfocusable|Kfillx, nil, measure, nil, drawfield, mouse, key };
