/*
 * The paint layer: the visual effects that draw(3) does not have,
 * built from the one thing it does have for this: drawing a colour
 * through a mask.  Each effect computes a small greyscale mask once
 * (edge pixels hold the fraction of the pixel covered), keeps it in a
 * cache on the display server, and then every use is a few draw calls.
 */
#include <u.h>
#include <libc.h>
#include <draw.h>
#include <thread.h>
#include <mouse.h>
#include <keyboard.h>
#include "kit.h"
#include "impl.h"

enum {
	Ncache = 96,
	Sub = 8,		/* samples per pixel edge when computing coverage */
	Mdisc = 1, Mring, Mshadow, Micon,
};

typedef struct Mask Mask;
struct Mask {
	int kind, a, b, c;
	Image *img[4];
};

static Mask cache[Ncache];
static int ncache;

void
kpaintreset(void)
{
	int i, j;

	for(i=0; i<ncache; i++)
		for(j=0; j<4; j++)
			if(cache[i].img[j] != nil)
				freeimage(cache[i].img[j]);
	ncache = 0;
}

static Mask*
lookup(int kind, int a, int b, int c)
{
	int i;

	for(i=0; i<ncache; i++)
		if(cache[i].kind == kind && cache[i].a == a && cache[i].b == b && cache[i].c == c)
			return &cache[i];
	return nil;
}

static Mask*
slot(int kind, int a, int b, int c)
{
	Mask *m;

	if(ncache == Ncache)
		kpaintreset();
	m = &cache[ncache++];
	memset(m, 0, sizeof *m);
	m->kind = kind;
	m->a = a;
	m->b = b;
	m->c = c;
	return m;
}

static Image*
grey(int w, int h, int repl, uchar *buf)
{
	Image *m;

	m = allocimage(display, Rect(0, 0, w, h), GREY8, repl, DTransparent);
	if(m == nil)
		return nil;
	if(loadimage(m, m->r, buf, w*h) < 0){
		freeimage(m);
		return nil;
	}
	return m;
}

/* a disc of radius rad, or the ring between rad-width and rad */
static Image*
discmask(int rad, int width)
{
	Mask *m;
	uchar *buf;
	int x, y, sx, sy, n, d;
	double dx, dy, r2, in2, q;

	m = lookup(width > 0 ? Mring : Mdisc, rad, width, 0);
	if(m != nil)
		return m->img[0];
	d = 2*rad;
	buf = kmalloc(d*d);
	r2 = (double)rad*rad;
	in2 = width > 0 && rad > width ? (double)(rad-width)*(rad-width) : -1;
	for(y=0; y<d; y++)
		for(x=0; x<d; x++){
			n = 0;
			for(sy=0; sy<Sub; sy++)
				for(sx=0; sx<Sub; sx++){
					dx = x + (sx+0.5)/Sub - rad;
					dy = y + (sy+0.5)/Sub - rad;
					q = dx*dx + dy*dy;
					if(q <= r2 && q >= in2)
						n++;
				}
			buf[y*d+x] = n*255/(Sub*Sub);
		}
	m = slot(width > 0 ? Mring : Mdisc, rad, width, 0);
	m->img[0] = grey(d, d, 0, buf);
	free(buf);
	return m->img[0];
}

static void
corners(Image *dst, Rectangle r, int rad, Image *col, Image *m)
{
	draw(dst, Rect(r.min.x, r.min.y, r.min.x+rad, r.min.y+rad), col, m, Pt(0, 0));
	draw(dst, Rect(r.max.x-rad, r.min.y, r.max.x, r.min.y+rad), col, m, Pt(rad, 0));
	draw(dst, Rect(r.min.x, r.max.y-rad, r.min.x+rad, r.max.y), col, m, Pt(0, rad));
	draw(dst, Rect(r.max.x-rad, r.max.y-rad, r.max.x, r.max.y), col, m, Pt(rad, rad));
}

static int
fitradius(Rectangle r, int rad)
{
	int w;

	w = Dx(r) < Dy(r) ? Dx(r) : Dy(r);
	if(rad > w/2)
		rad = w/2;
	return rad;
}

/* a filled rounded rectangle; a radius of half the height gives a pill, of a square a disc */
void
kfill(Image *dst, Rectangle r, int rad, Image *col)
{
	Image *m;

	if(Dx(r) <= 0 || Dy(r) <= 0)
		return;
	rad = fitradius(r, rad);
	m = rad > 0 ? discmask(rad, 0) : nil;
	if(m == nil){
		draw(dst, r, col, nil, ZP);
		return;
	}
	draw(dst, Rect(r.min.x+rad, r.min.y, r.max.x-rad, r.max.y), col, nil, ZP);
	draw(dst, Rect(r.min.x, r.min.y+rad, r.min.x+rad, r.max.y-rad), col, nil, ZP);
	draw(dst, Rect(r.max.x-rad, r.min.y+rad, r.max.x, r.max.y-rad), col, nil, ZP);
	corners(dst, r, rad, col, m);
}

/* the outline of a rounded rectangle, width pixels wide, inside r */
void
kstroke(Image *dst, Rectangle r, int rad, int width, Image *col)
{
	Image *m;

	if(Dx(r) <= 0 || Dy(r) <= 0 || width <= 0)
		return;
	rad = fitradius(r, rad);
	m = rad > 0 ? discmask(rad, width) : nil;
	if(m == nil){
		border(dst, r, width, col, ZP);
		return;
	}
	draw(dst, Rect(r.min.x+rad, r.min.y, r.max.x-rad, r.min.y+width), col, nil, ZP);
	draw(dst, Rect(r.min.x+rad, r.max.y-width, r.max.x-rad, r.max.y), col, nil, ZP);
	draw(dst, Rect(r.min.x, r.min.y+rad, r.min.x+width, r.max.y-rad), col, nil, ZP);
	draw(dst, Rect(r.max.x-width, r.min.y+rad, r.max.x, r.max.y-rad), col, nil, ZP);
	corners(dst, r, rad, col, m);
}

static double
smooth(double lo, double hi, double x)
{
	double t;

	t = (x - lo)/(hi - lo);
	if(t <= 0)
		return 0;
	if(t >= 1)
		return 1;
	return t*t*(3 - 2*t);
}

/*
 * A soft shadow under r.  The shadow of a rounded rectangle is the
 * same along each straight edge and the same in each corner, so only
 * one corner tile and one edge profile are computed; the edge profile
 * is a one-pixel strip that the server replicates along the edge.
 * img[0] corners, img[1] top/bottom profile, img[2] left/right, img[3] middle.
 */
void
kshadow(Image *dst, Rectangle r, int rad, int blur, int dy, int alpha)
{
	Mask *m;
	Rectangle s;
	uchar *buf, *col, *row, one;
	int c, x, y, v;
	double px, py, d;

	if(blur <= 0 || alpha <= 0)
		return;
	rad = fitradius(r, rad);
	c = rad + 2*blur;
	s = Rect(r.min.x-blur, r.min.y-blur+dy, r.max.x+blur, r.max.y+blur+dy);
	if(Dx(s) < 2*c || Dy(s) < 2*c)
		return;
	m = lookup(Mshadow, rad, blur, alpha);
	if(m == nil){
		buf = kmalloc(4*c*c);
		col = kmalloc(2*c);
		row = kmalloc(2*c);
		for(y=0; y<c; y++)
			for(x=0; x<c; x++){
				px = x + 0.5 - blur;
				py = y + 0.5 - blur;
				if(px >= rad && py >= rad)
					d = -(px < py ? px : py);
				else if(px >= rad)
					d = -py;
				else if(py >= rad)
					d = -px;
				else
					d = sqrt((rad-px)*(rad-px) + (rad-py)*(rad-py)) - rad;
				v = alpha*(1 - smooth(-blur, blur, d));
				buf[y*2*c + x] = v;
				buf[y*2*c + (2*c-1-x)] = v;
				buf[(2*c-1-y)*2*c + x] = v;
				buf[(2*c-1-y)*2*c + (2*c-1-x)] = v;
			}
		for(y=0; y<2*c; y++)
			col[y] = buf[y*2*c + c-1];
		for(x=0; x<2*c; x++)
			row[x] = buf[(c-1)*2*c + x];
		one = alpha;
		m = slot(Mshadow, rad, blur, alpha);
		m->img[0] = grey(2*c, 2*c, 0, buf);
		m->img[1] = grey(1, 2*c, 1, col);
		m->img[2] = grey(2*c, 1, 1, row);
		m->img[3] = grey(1, 1, 1, &one);
		free(buf);
		free(col);
		free(row);
	}
	if(m->img[0] == nil || m->img[1] == nil || m->img[2] == nil || m->img[3] == nil)
		return;
	corners(dst, s, c, display->black, m->img[0]);
	draw(dst, Rect(s.min.x+c, s.min.y, s.max.x-c, s.min.y+c), display->black, m->img[1], Pt(0, 0));
	draw(dst, Rect(s.min.x+c, s.max.y-c, s.max.x-c, s.max.y), display->black, m->img[1], Pt(0, c));
	draw(dst, Rect(s.min.x, s.min.y+c, s.min.x+c, s.max.y-c), display->black, m->img[2], Pt(0, 0));
	draw(dst, Rect(s.max.x-c, s.min.y+c, s.max.x, s.max.y-c), display->black, m->img[2], Pt(c, 0));
	draw(dst, Rect(s.min.x+c, s.min.y+c, s.max.x-c, s.max.y-c), display->black, m->img[3], ZP);
}

/*
 * Icons.  An icon is a few strokes on a 24 by 24 grid (see icons/README);
 * it is turned into a coverage mask at whatever size is asked for.
 */
enum { Nseg = 400 };

typedef struct Seg Seg;
struct Seg {
	double x0, y0, x1, y1;
	double r;	/* 0: a stroke; otherwise a filled dot at x0,y0 */
};

static void
addseg(Seg *s, int *n, double x0, double y0, double x1, double y1, double r)
{
	if(*n >= Nseg)
		return;
	s[*n].x0 = x0; s[*n].y0 = y0;
	s[*n].x1 = x1; s[*n].y1 = y1;
	s[*n].r = r;
	(*n)++;
}

static void
addarc(Seg *s, int *n, double cx, double cy, double r, double a0, double a1)
{
	int i, steps;
	double a, b;

	steps = fabs(a1-a0)/10 + 1;
	for(i=0; i<steps; i++){
		a = (a0 + (a1-a0)*i/steps)*PI/180;
		b = (a0 + (a1-a0)*(i+1)/steps)*PI/180;
		addseg(s, n, cx+r*cos(a), cy+r*sin(a), cx+r*cos(b), cy+r*sin(b), 0);
	}
}

static int
nums(char **pp, double *v, int max)
{
	char *p, *e;
	int n;

	p = *pp;
	for(n=0; n<max; n++){
		v[n] = strtod(p, &e);
		if(e == p)
			break;
		p = e;
	}
	*pp = p;
	return n;
}

static int
iconsegs(char *src, Seg *s)
{
	char *p, op[16];
	double v[64];
	int i, n, k;

	n = 0;
	for(p=src; *p; ){
		while(*p == ' ' || *p == ';' || *p == '\n' || *p == '\t')
			p++;
		if(*p == 0)
			break;
		for(i=0; *p && *p != ' ' && *p != ';' && i < nelem(op)-1; i++)
			op[i] = *p++;
		op[i] = 0;
		k = nums(&p, v, nelem(v));
		if(strcmp(op, "line") == 0 && k == 4)
			addseg(s, &n, v[0], v[1], v[2], v[3], 0);
		else if(strcmp(op, "poly") == 0 && k >= 4)
			for(i=0; i+3<k; i+=2)
				addseg(s, &n, v[i], v[i+1], v[i+2], v[i+3], 0);
		else if(strcmp(op, "circle") == 0 && k == 3)
			addarc(s, &n, v[0], v[1], v[2], 0, 360);
		else if(strcmp(op, "arc") == 0 && k == 5)
			addarc(s, &n, v[0], v[1], v[2], v[3], v[4]);
		else if(strcmp(op, "dot") == 0 && k == 3)
			addseg(s, &n, v[0], v[1], v[0], v[1], v[2]);
		else if(strcmp(op, "rect") == 0 && k == 5){
			double x = v[0], y = v[1], w = v[2], h = v[3], r = v[4];

			addseg(s, &n, x+r, y, x+w-r, y, 0);
			addseg(s, &n, x+w, y+r, x+w, y+h-r, 0);
			addseg(s, &n, x+w-r, y+h, x+r, y+h, 0);
			addseg(s, &n, x, y+h-r, x, y+r, 0);
			if(r > 0){
				addarc(s, &n, x+r, y+r, r, 180, 270);
				addarc(s, &n, x+w-r, y+r, r, 270, 360);
				addarc(s, &n, x+w-r, y+h-r, r, 0, 90);
				addarc(s, &n, x+r, y+h-r, r, 90, 180);
			}
		}else
			return -1;
		while(*p && *p != ';' && *p != '\n')
			p++;
	}
	return n;
}

static int
inside(Seg *s, int n, double x, double y, double half)
{
	int i;
	double dx, dy, t, l2, qx, qy;

	for(i=0; i<n; i++){
		dx = s[i].x1 - s[i].x0;
		dy = s[i].y1 - s[i].y0;
		l2 = dx*dx + dy*dy;
		t = 0;
		if(l2 > 0){
			t = ((x-s[i].x0)*dx + (y-s[i].y0)*dy)/l2;
			if(t < 0)
				t = 0;
			if(t > 1)
				t = 1;
		}
		qx = x - (s[i].x0 + t*dx);
		qy = y - (s[i].y0 + t*dy);
		t = s[i].r > 0 ? s[i].r : half;
		if(qx*qx + qy*qy <= t*t)
			return 1;
	}
	return 0;
}

static int
iconindex(char *name)
{
	int i;

	if(name != nil)
		for(i=0; kicondata[i].name != nil; i++)
			if(strcmp(kicondata[i].name, name) == 0)
				return i;
	return -1;
}

int
kiconexists(char *name)
{
	return iconindex(name) >= 0;
}

static Image*
iconmask(int idx, int size)
{
	enum { S = 4 };
	static Seg seg[Nseg];
	Mask *m;
	uchar *buf;
	int n, x, y, sx, sy, cnt;
	double half;

	m = lookup(Micon, idx, size, 0);
	if(m != nil)
		return m->img[0];
	n = iconsegs(kicondata[idx].text, seg);
	if(n <= 0)
		return nil;
	/* strokes are 2 units of 24; keep them at least about 1.4 pixels at small sizes */
	half = 1.0;
	if(half*size/24 < 0.7)
		half = 0.7*24/size;
	buf = kmalloc(size*size);
	for(y=0; y<size; y++)
		for(x=0; x<size; x++){
			cnt = 0;
			for(sy=0; sy<S; sy++)
				for(sx=0; sx<S; sx++)
					cnt += inside(seg, n, (x + (sx+0.5)/S)*24.0/size, (y + (sy+0.5)/S)*24.0/size, half);
			buf[y*size+x] = cnt*255/(S*S);
		}
	m = slot(Micon, idx, size, 0);
	m->img[0] = grey(size, size, 0, buf);
	free(buf);
	return m->img[0];
}

/* draw the named icon centred in r, as large as fits; 0 if there is no such icon */
int
kicon(Image *dst, Rectangle r, char *name, Image *col)
{
	Image *m;
	int idx, size;
	Point p;

	idx = iconindex(name);
	if(idx < 0)
		return 0;
	size = Dx(r) < Dy(r) ? Dx(r) : Dy(r);
	if(size < 6)
		return 1;
	if(size > 96)
		size = 96;
	m = iconmask(idx, size);
	if(m == nil)
		return 0;
	p = Pt(r.min.x + (Dx(r)-size)/2, r.min.y + (Dy(r)-size)/2);
	draw(dst, Rect(p.x, p.y, p.x+size, p.y+size), col, m, ZP);
	return 1;
}

/*
 * text
 */
int
kfontheight(Kit *k, int f)
{
	if(!k->theme->attached)
		return 16;
	return k->theme->font[f]->height;
}

int
ktextnwidth(Kit *k, int f, char *s, int nbytes)
{
	if(!k->theme->attached)
		return 7*utfnlen(s, nbytes);
	return stringnwidth(k->theme->font[f], s, utfnlen(s, nbytes));
}

int
ktextwidth(Kit *k, int f, char *s)
{
	return ktextnwidth(k, f, s, strlen(s));
}

/* text in r, clipped to it, centred vertically; align is 'l', 'c' or 'r' */
void
ktext(Kit *k, Image *dst, Rectangle r, int f, Image *col, char *s, int align)
{
	Rectangle clip, old;
	Font *ft;
	Point p;
	int w;

	old = dst->clipr;
	clip = r;
	if(!rectclip(&clip, old))
		return;
	ft = k->theme->font[f];
	w = stringwidth(ft, s);
	p.y = r.min.y + (Dy(r) - ft->height)/2;
	if(align == 'c')
		p.x = r.min.x + (Dx(r) - w)/2;
	else if(align == 'r')
		p.x = r.max.x - w;
	else
		p.x = r.min.x;
	replclipr(dst, 0, clip);
	string(dst, p, col, ZP, ft, s);
	replclipr(dst, 0, old);
}

void
kfocusring(Kit *k, Knode *n, Image *dst, Rectangle r, int rad)
{
	if(k->focus == n && k->focusring)
		kstroke(dst, insetrect(r, -3), rad+3, 2, k->theme->col[Cfocus]);
}
