/* Your code for app.ui. */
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
on_ok(Kevent *e)
{
	ksettext(kitget(e->kit, "message"), "You pressed OK.");
}
