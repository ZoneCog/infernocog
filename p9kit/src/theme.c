#include <u.h>
#include <libc.h>
#include <draw.h>
#include <thread.h>
#include <mouse.h>
#include <keyboard.h>
#include "kit.h"
#include "impl.h"

char *kcolorname[Ncolor] = {
	"bg", "surface", "raised", "border", "text", "muted",
	"primary", "primaryhover", "onprimary", "danger", "ondanger",
	"hover", "press", "field", "select", "onselect", "focus",
};

static char *fontkey[Nfont] = { "font", "bold", "title" };

int
kcolorindex(char *name)
{
	int i;

	if(name != nil)
		for(i=0; i<Ncolor; i++)
			if(strcmp(kcolorname[i], name) == 0)
				return i;
	return -1;
}

int
kthemeload(Ktheme *t, char *text)
{
	char *copy, *p, *e, *tok[4], *end;
	int i, n, ln;
	ulong rgb;

	copy = kstrdup(text);
	ln = 0;
	for(p=copy; p!=nil && *p!=0; p=e){
		ln++;
		e = strchr(p, '\n');
		if(e != nil)
			*e++ = 0;
		while(*p==' ' || *p=='\t')
			p++;
		if(*p==0 || *p=='#')
			continue;
		n = tokenize(p, tok, nelem(tok));
		if(n != 2){
			kseterror("theme line %d: expected 'name value'", ln);
			goto Bad;
		}
		for(i=0; i<Nfont; i++)
			if(strcmp(tok[0], fontkey[i]) == 0){
				free(t->fontname[i]);
				t->fontname[i] = kstrdup(tok[1]);
				break;
			}
		if(i < Nfont)
			continue;
		if(strcmp(tok[0], "radius") == 0)
			t->radius = atoi(tok[1]);
		else if(strcmp(tok[0], "control") == 0)
			t->control = atoi(tok[1]);
		else if(strcmp(tok[0], "space") == 0)
			t->space = atoi(tok[1]);
		else if((i = kcolorindex(tok[0])) >= 0){
			rgb = strtoul(tok[1], &end, 16);
			if(*end != 0 || strlen(tok[1]) != 6){
				kseterror("theme line %d: %s is not a colour like FFEEDD", ln, tok[1]);
				goto Bad;
			}
			t->rgb[i] = rgb;
		}else{
			kseterror("theme line %d: unknown token '%s'", ln, tok[0]);
			goto Bad;
		}
	}
	if(t->control < 16 || t->control > 80 || t->radius < 0 || t->space < 1 || t->space > 16){
		kseterror("theme: control must be 16-80, radius 0 or more, space 1-16");
		goto Bad;
	}
	free(copy);
	return 0;
Bad:
	free(copy);
	return -1;
}

/* a built-in theme by name; nil if there is none of that name */
Ktheme*
kthemenew(char *builtin)
{
	Ktheme *t;
	int i;

	if(builtin == nil)
		builtin = "dark";
	for(i=0; kthemedata[i].name != nil; i++)
		if(strcmp(kthemedata[i].name, builtin) == 0)
			break;
	if(kthemedata[i].name == nil)
		return nil;
	t = kmalloc(sizeof *t);
	t->name = kstrdup(builtin);
	t->radius = 6;
	t->control = 30;
	t->space = 4;
	if(kthemeload(t, kthemedata[i].text) < 0)
		sysfatal("built-in theme %s: %s", builtin, kiterror());
	return t;
}

void
kthemeattach(Ktheme *t)
{
	int i;

	for(i=0; i<Ncolor; i++){
		if(t->col[i] != nil)
			freeimage(t->col[i]);
		t->col[i] = allocimage(display, Rect(0,0,1,1), RGB24, 1, (t->rgb[i]<<8)|0xFF);
		if(t->col[i] == nil)
			sysfatal("allocimage: %r");
	}
	t->black = display->black;
	for(i=0; i<Nfont; i++){
		t->font[i] = nil;
		if(t->fontname[i] != nil)
			t->font[i] = openfont(display, t->fontname[i]);
		if(t->font[i] == nil)
			t->font[i] = i > 0 && t->font[0] != nil ? t->font[0] : font;
	}
	t->attached = 1;
}

void
kthemefree(Ktheme *t)
{
	int i, j;

	if(t == nil)
		return;
	for(i=0; i<Ncolor; i++)
		if(t->col[i] != nil)
			freeimage(t->col[i]);
	for(i=0; i<Nfont; i++){
		if(t->font[i] != nil && t->font[i] != font){
			for(j=0; j<i; j++)
				if(t->font[j] == t->font[i])
					break;
			if(j == i)
				freefont(t->font[i]);
		}
		free(t->fontname[i]);
	}
	free(t->name);
	free(t);
}
