/*
 * kit: a themed widget framework for Plan 9's draw(3).
 *
 * Include after <u.h> <libc.h> <draw.h> <thread.h> <mouse.h> <keyboard.h>.
 * See README.md for the layout language, the theme tokens and how to
 * add a widget.
 */
typedef struct Kattr Kattr;
typedef struct Kclass Kclass;
typedef struct Kevent Kevent;
typedef struct Kit Kit;
typedef struct Knode Knode;
typedef struct Ktheme Ktheme;
typedef void Khandler(Kevent*);

/* colour tokens: every widget draws with these, never with literal colours */
enum {
	Cbg,		/* window background */
	Csurface,	/* bars, cards */
	Craised,	/* secondary buttons, knobs */
	Cborder,
	Ctext,
	Cmuted,
	Cprimary,
	Cprimaryhover,
	Conprimary,	/* text and icons on Cprimary */
	Cdanger,
	Condanger,
	Chover,
	Cpress,
	Cfield,		/* inside of inputs and lists */
	Cselect,
	Conselect,
	Cfocus,		/* keyboard focus ring */
	Ncolor
};

enum { Fbody, Fbold, Ftitle, Nfont };

/* event types sent to handlers */
enum { Kclick, Kchange, Ksubmit, Kselect };

/* what a widget's mouse function is being told */
enum { Mdown, Mdrag, Mup, Mmove, Mleave, Mwheel };

/* class flags */
enum {
	Kfocusable	= 1<<0,
	Kbox		= 1<<1,		/* may contain other elements */
	Kfillx		= 1<<2,		/* stretches across a column */
	Kfilly		= 1<<3,		/* stretches across a row */
	Kpick		= 1<<4,		/* a box that shows only the child numbered by its value */
};

struct Kattr {
	char *key;
	char *val;
};

struct Ktheme {
	char *name;
	ulong rgb[Ncolor];
	Image *col[Ncolor];
	Image *black;
	char *fontname[Nfont];
	Font *font[Nfont];
	int radius;		/* corner radius of controls */
	int control;		/* height of buttons and fields */
	int space;		/* spacing unit; default padding and gaps are multiples */
	int attached;
};

struct Kclass {
	char *name;
	int flags;
	int (*init)(Kit*, Knode*);		/* -1 with kiterror set if attributes are bad */
	void (*measure)(Kit*, Knode*);		/* set n->want */
	void (*arrange)(Kit*, Knode*);		/* boxes: place children inside n->r */
	void (*draw)(Kit*, Knode*, Image*);
	int (*mouse)(Kit*, Knode*, int, Mouse*);	/* 1 if a redraw is needed */
	int (*key)(Kit*, Knode*, Rune);
};

struct Knode {
	Kclass *class;
	char *id;
	Kattr *attr;
	int nattr;
	Knode *parent, *child, *last, *next;
	int line;
	Rectangle r;		/* where it is now */
	Point want;		/* natural size */
	int grow, fixw, fixh;
	int padx, pady, gap;
	int hidden, disabled;
	char *text;
	int value;		/* on/off, slider 0-100, selected row or tab */
	int scroll, cursor, hot;
	char **item;
	int nitem;
	Khandler *fn;
	void *aux;
};

struct Kevent {
	int type;
	Kit *kit;
	Knode *node;
	void *aux;
};

struct Kit {
	char *title;
	char *dir;		/* where relative file names are looked up */
	char *themesrc;		/* the window's theme= value */
	char *themepath;	/* its file, when it names one */
	int winw, winh;
	Ktheme *theme;
	Knode *root;
	Knode *hover, *press, *focus;
	int focusring;		/* focus came from the keyboard, so show it */
	int buttons;
	int relayout;
};

/* building a UI */
Kit*	kitparse(char *layout, char *dir);
int	kitthemetext(Kit*, char *theme);
void	kitfree(Kit*);
char*	kiterror(void);
char*	kitfmt(Kit*, int standalone);
int	kitbind(Kit*, char *id, Khandler*, void *aux);
Knode*	kitget(Kit*, char *id);
void	kregister(Kclass*);
Kclass*	kclass(char *name);

/* running it */
void	kitrun(Kit*);
void	kitattach(Kit*);
void	kitlayout(Kit*, Rectangle);
void	kitdraw(Kit*, Image*);
int	kitmouse(Kit*, Mouse);
int	kitkey(Kit*, Rune);

/* elements */
char*	kattr(Knode*, char *key);
int	kattrint(Knode*, char *key, int def);
int	kattris(Knode*, char *key, char *val);
void	ksettext(Knode*, char*);
void	kitemsclear(Knode*);
void	kitemadd(Knode*, char*);
void	kemit(Kit*, Knode*, int type);
void	kfocus(Kit*, Knode*);

/* themes */
Ktheme*	kthemenew(char *builtin);
int	kthemeload(Ktheme*, char *text);
void	kthemeattach(Ktheme*);
void	kthemefree(Ktheme*);
int	kcolorindex(char *name);
extern char *kcolorname[];

/* painting: the effects libdraw lacks, built from cached masks */
void	kfill(Image*, Rectangle, int radius, Image *col);
void	kstroke(Image*, Rectangle, int radius, int width, Image *col);
void	kshadow(Image*, Rectangle, int radius, int blur, int dy, int alpha);
int	kicon(Image*, Rectangle, char *name, Image *col);
int	kiconexists(char *name);
void	ktext(Kit*, Image*, Rectangle, int font, Image *col, char *s, int align);
int	ktextwidth(Kit*, int font, char *s);
int	ktextnwidth(Kit*, int font, char *s, int nbytes);
int	kfontheight(Kit*, int font);
void	kfocusring(Kit*, Knode*, Image*, Rectangle, int radius);
void	kpaintreset(void);

/* the platform file: the only code that differs between plan9port and Plan 9 */
int	kplatopen(char *title, int w, int h);
void	kplatresize(int w, int h);

/* helpers shared by widgets and tools */
void*	kmalloc(ulong);
char*	kstrdup(char*);
char*	kreadfile(char *path);
void	kseterror(char *fmt, ...);
int	kloaditems(Kit*, Knode*, char *spec, int sep);
