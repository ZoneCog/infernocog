/* Your code for app.ui: validation and what Save does. */
#include <u.h>
#include <libc.h>
#include <draw.h>
#include <thread.h>
#include <mouse.h>
#include <keyboard.h>
#include "kit.h"

void
appinit(Kit *k)
{
	USED(k);
}

void
on_interval(Kevent *e)
{
	char buf[16];

	snprint(buf, sizeof buf, "%d", e->node->value);
	ksettext(kitget(e->kit, "intervalv"), buf);
}

void
on_save(Kevent *e)
{
	Knode *name;
	char buf[256];

	name = kitget(e->kit, "name");
	if(name->text[0] == 0){
		ksettext(kitget(e->kit, "status"), "Enter a name first.");
		kfocus(e->kit, name);
		return;
	}
	snprint(buf, sizeof buf, "Saved for %s: server %s, every %d min, notifications %s.",
		name->text, kitget(e->kit, "server")->text, kitget(e->kit, "interval")->value,
		kitget(e->kit, "notify")->value ? "on" : "off");
	ksettext(kitget(e->kit, "status"), buf);
}

void
on_cancel(Kevent *e)
{
	USED(e);
	threadexitsall(nil);
}

void on_name(Kevent *e) { USED(e); }
void on_server(Kevent *e) { USED(e); }
void on_notify(Kevent *e) { USED(e); }
void on_startup(Kevent *e) { USED(e); }
