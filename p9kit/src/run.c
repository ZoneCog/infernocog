/* the main loop of a finished application */
#include <u.h>
#include <libc.h>
#include <ctype.h>
#include <draw.h>
#include <thread.h>
#include <mouse.h>
#include <keyboard.h>
#include "kit.h"
#include "impl.h"

static Image *canvas;

static void
paint(Kit *k)
{
	if(canvas == nil || !eqrect(canvas->r, screen->r)){
		if(canvas != nil)
			freeimage(canvas);
		canvas = allocimage(display, screen->r, screen->chan, 0, DNofill);
		if(canvas == nil)
			sysfatal("allocimage: %r");
		k->relayout = 1;
	}
	if(k->relayout)
		kitlayout(k, canvas->r);
	kitdraw(k, canvas);
	draw(screen, screen->r, canvas, nil, canvas->r.min);
	flushimage(display, 1);
}

void
kitrun(Kit *k)
{
	Mousectl *mc;
	Keyboardctl *kc;
	Rune r;
	Alt a[4];
	int dirty;

	quotefmtinstall();
	if(kplatopen(k->title, k->winw, k->winh) < 0)
		sysfatal("cannot open a window: %r");
	mc = initmouse(nil, screen);
	kc = initkeyboard(nil);
	if(mc == nil || kc == nil)
		sysfatal("cannot open mouse or keyboard: %r");
	kitattach(k);
	paint(k);

	a[0].c = mc->c;		a[0].v = &mc->m;	a[0].op = CHANRCV;
	a[1].c = mc->resizec;	a[1].v = nil;		a[1].op = CHANRCV;
	a[2].c = kc->c;		a[2].v = &r;		a[2].op = CHANRCV;
	a[3].op = CHANEND;
	for(;;){
		dirty = 0;
		switch(alt(a)){
		case 0:
			dirty = kitmouse(k, mc->m);
			break;
		case 1:
			if(getwindow(display, Refnone) < 0)
				sysfatal("getwindow: %r");
			dirty = 1;
			break;
		case 2:
			if(r == Kdel && k->focus == nil)
				threadexitsall(nil);
			dirty = kitkey(k, r);
			break;
		}
		if(dirty)
			paint(k);
	}
}
