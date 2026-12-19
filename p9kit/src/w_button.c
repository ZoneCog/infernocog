/* button: variant=primary|secondary|ghost|danger, optional icon=, text optional */
#include <u.h>
#include <libc.h>
#include <draw.h>
#include <thread.h>
#include <mouse.h>
#include <keyboard.h>
#include "kit.h"
#include "impl.h"

enum { Secondary, Primary, Ghost, Danger, Isize = 16 };

static int
variant(Knode *n)
{
	if(kattris(n, "variant", "primary"))
		return Primary;
	if(kattris(n, "variant", "ghost"))
		return Ghost;
	if(kattris(n, "variant", "danger"))
		return Danger;
	return Secondary;
}

static int
init(Kit *k, Knode *n)
{
	char *v;

	USED(k);
	v = kattr(n, "variant");
	if(v != nil && variant(n) == Secondary && strcmp(v, "secondary") != 0){
		kseterror("line %d: variant must be primary, secondary, ghost or danger", n->line);
		return -1;
	}
	if(n->text[0] == 0 && kattr(n, "icon") == nil){
		kseterror("line %d: a button needs text= or icon=", n->line);
		return -1;
	}
	return 0;
}

static void
measure(Kit *k, Knode *n)
{
	int w;

	if(n->text[0] == 0)
		w = k->theme->control;
	else{
		w = ktextwidth(k, Fbold, n->text) + 2*kspace(k, 4);
		if(kattr(n, "icon") != nil)
			w += Isize + kspace(k, 2) - kspace(k, 1);
	}
	n->want = Pt(w, k->theme->control);
}

static void
drawbutton(Kit *k, Knode *n, Image *dst)
{
	Ktheme *t;
	Rectangle r, in;
	Image *bg, *fg;
	char *icon;
	int rad, down, w, x;

	t = k->theme;
	r = n->r;
	rad = t->radius;
	down = k->press == n && k->hover == n;
	fg = t->col[Ctext];
	if(n->disabled){
		kfill(dst, r, rad, t->col[Cborder]);
		kfill(dst, insetrect(r, 1), rad-1, t->col[Csurface]);
		fg = t->col[Cmuted];
	}else switch(variant(n)){
	case Primary:
	case Danger:
		bg = variant(n) == Danger ? t->col[Cdanger] : kstatecol(k, n, Cprimary, Cprimaryhover, Cprimary);
		fg = t->col[variant(n) == Danger ? Condanger : Conprimary];
		if(!down)
			kshadow(dst, r, rad, 3, 1, 80);
		kfill(dst, r, rad, bg);
		break;
	case Ghost:
		if(k->hover == n || k->press == n)
			kfill(dst, r, rad, kstatecol(k, n, Chover, Chover, Cpress));
		break;
	default:
		kfill(dst, r, rad, t->col[Cborder]);
		kfill(dst, insetrect(r, 1), rad-1, kstatecol(k, n, Craised, Chover, Cpress));
		break;
	}
	kfocusring(k, n, dst, r, rad);

	icon = kattr(n, "icon");
	in = down ? rectaddpt(r, Pt(0, 1)) : r;
	if(n->text[0] == 0){
		kicon(dst, insetrect(in, (Dy(in)-Isize)/2), icon, fg);
		return;
	}
	w = ktextwidth(k, Fbold, n->text);
	if(icon != nil)
		w += Isize + kspace(k, 2);
	x = in.min.x + (Dx(in) - w)/2;
	if(icon != nil){
		kicon(dst, Rect(x, in.min.y + (Dy(in)-Isize)/2, x+Isize, in.min.y + (Dy(in)-Isize)/2 + Isize), icon, fg);
		x += Isize + kspace(k, 2);
	}
	ktext(k, dst, Rect(x, in.min.y, in.max.x - kspace(k, 1), in.max.y), Fbold, fg, n->text, 'l');
}

static int
mouse(Kit *k, Knode *n, int what, Mouse *m)
{
	if(what == Mup && ptinrect(m->xy, n->r))
		kemit(k, n, Kclick);
	return what == Mdrag;	/* so the pressed look follows the pointer on and off */
}

static int
key(Kit *k, Knode *n, Rune r)
{
	if(r != ' ' && r != '\n')
		return 0;
	kemit(k, n, Kclick);
	return 1;
}

Kclass kbutton = { "button", Kfocusable, init, measure, nil, drawbutton, mouse, key };
