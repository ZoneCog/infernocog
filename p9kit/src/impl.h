/* internal to the library */
typedef struct Kdata Kdata;

struct Kdata {
	char *name;
	char *text;
};

extern Kdata kthemedata[];	/* theme_data.c, generated from themes/ */
extern Kdata kicondata[];	/* icons_data.c, generated from icons/ */

extern Kclass *kbuiltin[];	/* every built-in class, nil-terminated */

Knode*	khit(Kit*, Knode*, Point);
void	kmeasure(Kit*, Knode*);
int	kpadparse(Knode*, char*);
int	kspace(Kit*, int units);
void	kboxdraw(Kit*, Knode*, Image*);
Image*	kstatecol(Kit*, Knode*, int idle, int hover, int press);
