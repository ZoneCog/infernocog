/* Tests that need no display: parsing, layout arithmetic, input handling, round trips. */
#include <u.h>
#include <libc.h>
#include <draw.h>
#include <thread.h>
#include <mouse.h>
#include <keyboard.h>
#include "kit.h"

static int failed, ran;

static void
check(char *what, int ok)
{
	ran++;
	if(!ok){
		failed++;
		print("FAIL  %s\n", what);
	}
}

static Kit*
must(char *layout)
{
	Kit *k;

	k = kitparse(layout, nil);
	if(k == nil)
		sysfatal("unexpected parse error: %s", kiterror());
	return k;
}

static void
bad(char *what, char *layout, char *expect)
{
	Kit *k;

	k = kitparse(layout, nil);
	check(what, k == nil && strstr(kiterror(), expect) != nil);
	if(k != nil)
		kitfree(k);
	else if(strstr(kiterror(), expect) == nil)
		print("      got: %s\n", kiterror());
}

static int clicks, changes, submits;

static void
count(Kevent *e)
{
	if(e->type == Kclick)
		clicks++;
	if(e->type == Kchange)
		changes++;
	if(e->type == Ksubmit)
		submits++;
}

static void
click(Kit *k, Point p)
{
	Mouse m;

	memset(&m, 0, sizeof m);
	m.xy = p;
	kitmouse(k, m);
	m.buttons = 1;
	kitmouse(k, m);
	m.buttons = 0;
	kitmouse(k, m);
}

static Point
mid(Knode *n)
{
	return Pt((n->r.min.x+n->r.max.x)/2, (n->r.min.y+n->r.max.y)/2);
}

void
threadmain(int argc, char **argv)
{
	Kit *k, *k2;
	Knode *a, *b, *f, *s;
	Mouse m;
	char *t1, *t2;

	USED(argc);
	USED(argv);
	quotefmtinstall();

	/* without a display text is 7 pixels a character and controls are 30 high */
	k = must("row pad=10 gap=5\n\tbutton id=a text=A\n\tspacer\n\tbutton id=b text=B\n");
	kitlayout(k, Rect(0, 0, 400, 100));
	a = kitget(k, "a");
	b = kitget(k, "b");
	check("row: first child starts after the padding", a->r.min.x == 10);
	check("row: button keeps its natural width", Dx(a->r) == 7 + 32);
	check("row: button is centred vertically", a->r.min.y == 35 && a->r.max.y == 65);
	check("row: spacer pushes the last child to the far edge", b->r.max.x == 390);
	kitfree(k);

	k = must("col pad=10\n\tfield id=f\n\tbutton id=b text=OK\n\tlist id=l grow=1\n");
	kitlayout(k, Rect(0, 0, 300, 400));
	check("col: a field stretches across", Dx(kitget(k, "f")->r) == 280);
	check("col: a button does not", Dx(kitget(k, "b")->r) == 14 + 32);
	check("col: grow takes the remaining height", kitget(k, "l")->r.max.y == 390);
	check("col: default gap is two spacing units", kitget(k, "b")->r.min.y == kitget(k, "f")->r.max.y + 8);
	kitfree(k);

	k = must("row\n\tbutton id=a text=A grow=1\n\tbutton id=b text=B grow=3\n");
	kitlayout(k, Rect(0, 0, 486, 40));
	check("grow shares extra space in proportion", Dx(kitget(k, "a")->r) == 39+100 && Dx(kitget(k, "b")->r) == 39+300);
	kitfree(k);

	k = must("col\n\ttabs id=t items='One|Two|Three' for=p\n\tstack id=p grow=1\n\t\tlabel id=x text=1\n\t\tlabel id=y text=2\n\t\tlabel id=z text=3\n");
	kitlayout(k, Rect(0, 0, 400, 300));
	check("stack: only the first page shows at first", !kitget(k, "x")->hidden && kitget(k, "y")->hidden);
	a = kitget(k, "t");
	click(k, Pt(a->r.min.x + (21+32) + 10, a->r.min.y + 10));
	kitlayout(k, Rect(0, 0, 400, 300));
	check("tabs: clicking the second tab selects it", a->value == 1);
	check("tabs: for= switches the stack's page", kitget(k, "x")->hidden && !kitget(k, "y")->hidden);
	kitfree(k);

	k = must("row pad=10\n\tbutton id=a text=Go\n\tcheck id=c text=Tick\n\tbutton id=d text=No disabled=1\n");
	kitbind(k, "a", count, nil);
	kitbind(k, "c", count, nil);
	kitbind(k, "d", count, nil);
	kitlayout(k, Rect(0, 0, 400, 60));
	click(k, mid(kitget(k, "a")));
	check("button: a click calls the handler once", clicks == 1);
	click(k, mid(kitget(k, "d")));
	check("button: a disabled button ignores clicks", clicks == 1);
	click(k, mid(kitget(k, "c")));
	check("check: a click toggles and reports a change", kitget(k, "c")->value == 1 && changes == 1);
	memset(&m, 0, sizeof m);
	m.xy = mid(kitget(k, "a"));
	m.buttons = 1;
	kitmouse(k, m);
	m.xy = Pt(390, 5);
	m.buttons = 0;
	kitmouse(k, m);
	check("button: releasing outside does not click", clicks == 1);
	k->focus = nil;
	kitkey(k, '\t');
	check("keyboard: Tab focuses the first control and shows the ring", k->focus == kitget(k, "a") && k->focusring);
	kitkey(k, ' ');
	check("keyboard: Space presses the focused button", clicks == 2);
	kitkey(k, '\t');
	kitkey(k, '\t');
	check("keyboard: Tab skips disabled controls and wraps", k->focus == kitget(k, "a"));
	kitfree(k);

	k = must("col pad=10\n\tfield id=f\n\tslider id=s value=50 w=216\n");
	kitbind(k, "f", count, nil);
	kitlayout(k, Rect(0, 0, 300, 200));
	f = kitget(k, "f");
	click(k, mid(f));
	changes = 0;
	kitkey(k, 'a');
	kitkey(k, 'b');
	kitkey(k, Kleft);
	kitkey(k, L'é');
	check("field: typing inserts at the cursor", strcmp(f->text, "aéb") == 0);
	kitkey(k, Kbs);
	check("field: backspace removes a whole character", strcmp(f->text, "ab") == 0);
	kitkey(k, Kdel);
	check("field: delete removes the character after the cursor", strcmp(f->text, "a") == 0);
	check("field: each edit reports a change", changes == 5);
	kitkey(k, '\n');
	check("field: Enter submits", submits == 1);
	s = kitget(k, "s");
	memset(&m, 0, sizeof m);
	m.buttons = 1;
	m.xy = Pt(s->r.min.x + 8 + 150, mid(s).y);	/* the track is 200 wide after the knob's margins */
	kitmouse(k, m);
	check("slider: pressing three quarters along sets 75", s->value == 75);
	m.xy.x = s->r.max.x + 500;
	kitmouse(k, m);
	check("slider: dragging past the end stops at 100", s->value == 100);
	m.buttons = 0;
	kitmouse(k, m);
	kitfree(k);

	k = must("window 300 200 title='Round trip' theme=light\ncol pad=4,8\n\tlabel text='it''s quoted'\n\tlist id=l items='a|b c|d' cols=10,0\n");
	t1 = kitfmt(k, 0);
	k2 = must(t1);
	t2 = kitfmt(k2, 0);
	check("format: writing and re-reading a layout is stable", strcmp(t1, t2) == 0);
	check("format: quoted values survive", strcmp(kitget(k2, "l")->item[1], "b c") == 0);
	check("window: size, title and built-in theme are read", k2->winw == 300 && strcmp(k2->title, "Round trip") == 0 && strcmp(k2->theme->name, "light") == 0);
	kitfree(k);
	kitfree(k2);

	bad("error: unknown element", "col\n\tgizmo\n", "unknown element 'gizmo'");
	bad("error: indented too far", "col\n\t\tlabel text=x\n", "indented too far");
	bad("error: spaces for indentation", "col\n    label text=x\n", "indent with tabs");
	bad("error: child of something that is not a box", "button text=x\n\tlabel text=y\n", "cannot contain");
	bad("error: two top-level elements", "col\ncol\n", "only one element");
	bad("error: duplicate id", "col\n\tlabel id=a\n\tlabel id=a\n", "used twice");
	bad("error: unknown icon", "col\n\tbutton icon=nosuch\n", "no icon named");
	bad("error: bad variant", "col\n\tbutton text=x variant=loud\n", "variant must be");
	bad("error: bad colour token", "col bg=pink\n", "not a colour token");
	bad("error: empty layout", "# nothing\n", "no elements");
	bad("error: unknown theme", "window 300 200 theme=nosuch\ncol\n", "cannot be read");
	bad("error: line numbers are reported", "col\n\tlabel text=ok\n\tgizmo\n", "line 3");

	print("%d checks, %d failed\n", ran, failed);
	threadexitsall(failed ? "fail" : nil);
}
