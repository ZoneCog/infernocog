/* plan9port: the window size is asked for through the winsize global */
#include <u.h>
#include <libc.h>
#include <draw.h>
#include <thread.h>
#include <mouse.h>
#include <keyboard.h>
#include "kit.h"

int
kplatopen(char *title, int w, int h)
{
	winsize = smprint("%dx%d", w, h);
	return initdraw(nil, nil, title);
}

void
kplatresize(int w, int h)
{
	drawresizewindow(Rect(0, 0, w, h));
}
