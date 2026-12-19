/* Your code for app.ui: filtering, selection and the two action buttons. */
#include <u.h>
#include <libc.h>
#include <draw.h>
#include <thread.h>
#include <mouse.h>
#include <keyboard.h>
#include "kit.h"

enum { Max = 500 };

static char *all[Max];
static int nall;

static void
show(Kit *k)
{
	Knode *list, *search;
	char buf[64];
	int i;

	list = kitget(k, "items");
	search = kitget(k, "search");
	kitemsclear(list);
	list->value = -1;
	for(i=0; i<nall; i++)
		if(search->text[0] == 0 || cistrstr(all[i], search->text) != nil)
			kitemadd(list, all[i]);
	snprint(buf, sizeof buf, "%d of %d items", list->nitem, nall);
	ksettext(kitget(k, "status"), buf);
	ksettext(kitget(k, "title"), "Nothing selected");
	ksettext(kitget(k, "detail"), "Pick an item on the left.");
	kitget(k, "remove")->disabled = 1;
	kitget(k, "edit")->disabled = 1;
}

void
appinit(Kit *k)
{
	Knode *list;
	int i;

	list = kitget(k, "items");
	for(i=0; i<list->nitem && nall<Max; i++)
		all[nall++] = strdup(list->item[i]);
	show(k);
}

void
on_search(Kevent *e)
{
	if(e->type == Ksubmit)
		show(e->kit);
}

void
on_items(Kevent *e)
{
	char buf[128];

	if(e->node->value < 0)
		return;
	ksettext(kitget(e->kit, "title"), e->node->item[e->node->value]);
	snprint(buf, sizeof buf, "Row %d of %d.", e->node->value+1, e->node->nitem);
	ksettext(kitget(e->kit, "detail"), buf);
	kitget(e->kit, "remove")->disabled = 0;
	kitget(e->kit, "edit")->disabled = 0;
}

void
on_add(Kevent *e)
{
	char buf[64];

	if(nall >= Max)
		return;
	snprint(buf, sizeof buf, "New item %d", nall+1);
	all[nall++] = strdup(buf);
	show(e->kit);
}

void
on_remove(Kevent *e)
{
	Knode *list;
	int i;

	list = kitget(e->kit, "items");
	if(list->value < 0)
		return;
	for(i=0; i<nall; i++)
		if(strcmp(all[i], list->item[list->value]) == 0){
			free(all[i]);
			memmove(all+i, all+i+1, (nall-i-1)*sizeof all[0]);
			nall--;
			break;
		}
	show(e->kit);
}

void
on_edit(Kevent *e)
{
	ksettext(kitget(e->kit, "status"), "Edit is yours to write: see on_edit in app_handlers.c");
}
