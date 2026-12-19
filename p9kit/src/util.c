#include <u.h>
#include <libc.h>
#include <draw.h>
#include <thread.h>
#include <mouse.h>
#include <keyboard.h>
#include "kit.h"

static char errbuf[256];

char*
kiterror(void)
{
	return errbuf;
}

void
kseterror(char *fmt, ...)
{
	va_list arg;

	va_start(arg, fmt);
	vsnprint(errbuf, sizeof errbuf, fmt, arg);
	va_end(arg);
}

void*
kmalloc(ulong n)
{
	void *v;

	v = mallocz(n, 1);
	if(v == nil)
		sysfatal("out of memory");
	return v;
}

char*
kstrdup(char *s)
{
	s = strdup(s);
	if(s == nil)
		sysfatal("out of memory");
	return s;
}

char*
kreadfile(char *path)
{
	int fd, n, tot, max;
	char *buf;

	fd = open(path, OREAD);
	if(fd < 0)
		return nil;
	max = 8192;
	tot = 0;
	buf = kmalloc(max+1);
	while((n = read(fd, buf+tot, max-tot)) > 0){
		tot += n;
		if(tot == max){
			max *= 2;
			buf = realloc(buf, max+1);
			if(buf == nil)
				sysfatal("out of memory");
		}
	}
	close(fd);
	buf[tot] = 0;
	return buf;
}

char*
kattr(Knode *n, char *key)
{
	int i;

	for(i=0; i<n->nattr; i++)
		if(strcmp(n->attr[i].key, key) == 0)
			return n->attr[i].val;
	return nil;
}

int
kattrint(Knode *n, char *key, int def)
{
	char *v;

	v = kattr(n, key);
	return v != nil ? atoi(v) : def;
}

int
kattris(Knode *n, char *key, char *val)
{
	char *v;

	v = kattr(n, key);
	return v != nil && strcmp(v, val) == 0;
}

void
ksettext(Knode *n, char *s)
{
	char *t;

	t = kstrdup(s);
	free(n->text);
	n->text = t;
	if(n->cursor > strlen(t))
		n->cursor = strlen(t);
}

void
kitemsclear(Knode *n)
{
	int i;

	for(i=0; i<n->nitem; i++)
		free(n->item[i]);
	free(n->item);
	n->item = nil;
	n->nitem = 0;
	n->scroll = 0;
}

void
kitemadd(Knode *n, char *s)
{
	n->item = realloc(n->item, (n->nitem+1)*sizeof n->item[0]);
	if(n->item == nil)
		sysfatal("out of memory");
	n->item[n->nitem++] = kstrdup(s);
}

/* items=a|b|c or items=@file with one item per line */
int
kloaditems(Kit *k, Knode *n, char *spec, int sep)
{
	char *s, *p, *e, *path;

	if(spec[0] == '@'){
		if(k->dir != nil && spec[1] != '/')
			path = smprint("%s/%s", k->dir, spec+1);
		else
			path = kstrdup(spec+1);
		s = kreadfile(path);
		if(s == nil){
			kseterror("line %d: cannot read %s", n->line, path);
			free(path);
			return -1;
		}
		free(path);
		sep = '\n';
	}else
		s = kstrdup(spec);
	for(p=s; p!=nil && *p!=0; p=e){
		e = strchr(p, sep);
		if(e != nil)
			*e++ = 0;
		if(*p != 0)
			kitemadd(n, p);
	}
	free(s);
	return 0;
}
