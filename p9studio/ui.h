/*
 * ui: a small widget runtime over libdraw (plan9port).
 * A layout is text, one widget per line:
 *
 *	kind name x y w h [key=value ...]
 *
 * x,y < 0 count from the right/bottom edge of the window;
 * w,h <= 0 run to that edge (less the given margin).
 * The same parser serves the studio's live preview and generated apps.
 */

typedef struct Widget Widget;
typedef struct Theme Theme;
typedef struct Handler Handler;
typedef struct UI UI;

enum {
	Wlabel,
	Wbutton,
	Wfield,
	Wlist,
	Wcheck,
	Wpanel,
	Nkind
};

enum {
	Cbg,
	Ctext,
	Cdim,
	Cpanel,
	Cborder,
	Cbutton,
	Chover,
	Cpress,
	Caccent,
	Caccenttext,
	Cfield,
	Csel,
	Cseltext,
	Ncol
};

enum {
	Maxattr = 16,
	Maxcol = 8
};

struct Widget {
	int	kind;
	char	*name;
	int	x, y, w, h;	/* as written in the layout */
	int	line;		/* line number in the layout text, from 1 */
	int	nattr;
	char	*akey[Maxattr];
	char	*aval[Maxattr];

	Rectangle	r;	/* where uilayout put it */
	char	*text;		/* label, button, check: caption; field: contents */
	char	**item;		/* list rows; columns separated by tabs */
	int	nitem;
	int	sel;		/* selected row, -1 if none */
	int	top;		/* first visible row */
	int	col[Maxcol];	/* column widths */
	int	ncol;
	int	on;		/* check state */
	int	hover;
	int	down;
	void	(*fn)(UI*, Widget*);
};

struct Theme {
	ulong	col[Ncol];	/* 0xRRGGBB */
	char	*font;
	char	*bold;
	int	radius;
};

struct Handler {
	char	*name;
	void	(*fn)(UI*, Widget*);
};

struct UI {
	char	*title;
	int	ww, wh;		/* window size asked for */
	char	*themefile;
	char	*dir;		/* where relative paths in the layout resolve */
	Widget	*w;
	int	nw;
	Theme	th;
	void	(*init)(UI*);	/* called by uirun once the display is up */

	Display	*d;
	Image	*col[Ncol];
	Font	*font;
	Font	*bold;
	Rectangle	r;
	Widget	*focus;
	Widget	*grab;
	int	scrolling;
	int	lastb;
};

extern char *uikind[Nkind];

/* building; on failure these return nil/-1 and set errstr */
UI*	uiparse(char *layout, char *dir);
int	uitheme(UI*, char *theme);
UI*	uinew(char *layout, char *theme, Handler*);
void	uiattach(UI*, Display*);
void	uifree(UI*);
char*	uifmtline(Widget*, int inlineitems);

/* drawing and input; uimouse and uikey report whether to redraw */
void	uilayout(UI*, Rectangle);
void	uidraw(UI*, Image*);
int	uimouse(UI*, Mouse);
int	uikey(UI*, Rune);
Widget*	uihit(UI*, Point, int all);
void	uirun(UI*);

/* for handlers */
Widget*	uiwidget(UI*, char *name);
char*	uitext(UI*, char *name);
void	uisettext(UI*, char *name, char *fmt, ...);
void	uisetitems(UI*, char *name, char **item, int n);
int	uisel(UI*, char *name);
int	uichecked(UI*, char *name);
