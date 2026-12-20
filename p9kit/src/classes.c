/* The list of built-in elements.  A new widget is added here and in the mkfile. */
#include <u.h>
#include <libc.h>
#include <draw.h>
#include <thread.h>
#include <mouse.h>
#include <keyboard.h>
#include "kit.h"
#include "impl.h"

extern Kclass krow, kcol, kstack, kcard;
extern Kclass klabel, kiconclass, kdivider, kspacer;
extern Kclass kbutton, kfield, kcheck, kswitch, kslider, klist, ktabs;

Kclass *kbuiltin[] = {
	&krow, &kcol, &kstack, &kcard,
	&klabel, &kiconclass, &kdivider, &kspacer,
	&kbutton, &kfield, &kcheck, &kswitch, &kslider, &klist, &ktabs,
	nil,
};
