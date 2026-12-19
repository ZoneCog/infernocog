/* handlers for mail.ui: yours to edit; p9studio only ever adds to this file */
#include <u.h>
#include <libc.h>
#include <draw.h>
#include <thread.h>
#include <mouse.h>
#include <keyboard.h>
#include "ui.h"

/* every row the layout came with; the list shows the ones that match */
static char **all;
static int nall;

/* runs once, after the window opens */
void
appinit(UI *ui)
{
	Widget *w;
	int i;

	w = uiwidget(ui, "inbox");
	nall = w->nitem;
	all = malloc(nall * sizeof(char*));
	for(i = 0; i < nall; i++)
		all[i] = strdup(w->item[i]);
	uisettext(ui, "status", "%d messages", nall);
}

static void
filter(UI *ui)
{
	char **show, *q;
	int i, n;

	q = uitext(ui, "search");
	show = malloc(nall * sizeof(char*));
	n = 0;
	for(i = 0; i < nall; i++){
		if(uichecked(ui, "unread") && i >= 3)	/* pretend the newest three are unread */
			continue;
		if(q[0] == 0 || cistrstr(all[i], q) != nil)
			show[n++] = all[i];
	}
	uisetitems(ui, "inbox", show, n);
	free(show);
	if(n == nall)
		uisettext(ui, "status", "%d messages", nall);
	else
		uisettext(ui, "status", "%d of %d messages", n, nall);
}

void
on_compose(UI *ui, Widget *w)
{
	USED(w);
	uisettext(ui, "status", "Compose: nothing behind this yet");
}

void
on_search(UI *ui, Widget *w)
{
	USED(w);
	filter(ui);
}

void
on_unread(UI *ui, Widget *w)
{
	USED(w);
	filter(ui);
}

void
on_refresh(UI *ui, Widget *w)
{
	USED(w);
	uisettext(ui, "search", "");
	filter(ui);
}

void
on_inbox(UI *ui, Widget *w)
{
	char *from, *subj, *e;

	from = strdup(w->item[w->sel]);
	subj = strchr(from, '\t');
	if(subj != nil){
		*subj++ = 0;
		e = strchr(subj, '\t');
		if(e != nil)
			*e = 0;
	}
	uisettext(ui, "status", "%s: %s", from, subj != nil ? subj : "");
	free(from);
}
