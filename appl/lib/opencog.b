implement Opencog;

#
# A small AtomSpace with pattern matching, PLN-style inference
# and ECAN-style attention.  The Plan 9 implementation in C
# (cogplan9: sys/src/cmd/opencog) behaves identically; changes here
# should be made there too, and tests/opencog/conform.cog run on both.
#

include "sys.m";
	sys: Sys;

include "opencog.m";

Nhash: con 1<<14;
K: con 800.0;		# evidence at which confidence is 1/2
EPS: con 1e-9;

Tvariable: con "Variable";
Tand: con "And";
Tbind: con "Bind";
Tinh: con "Inheritance";
Timp: con "Implication";

Esyntax: con "syntax error";

names := array[] of {"ctl", "atoms", "query", "pln", "ecan", "stats"};

init()
{
	sys = load Sys Sys->PATH;
}

filename(file: int): string
{
	if(file < 0 || file >= len names)
		return nil;
	return names[file];
}

Tv.isdefault(tv: self Tv): int
{
	return tv.s == 1.0 && tv.c == 0.0;
}

#
# the space
#

Space.new(): ref Space
{
	return ref Space(nil, 0, array[Nhash] of list of ref Atom, Funds);
}

Space.clear(sp: self ref Space)
{
	sp.atoms = nil;
	sp.natoms = 0;
	sp.hash = array[Nhash] of list of ref Atom;
	sp.funds = Funds;
}

strhash(s: string): int
{
	h := 0;
	for(i := 0; i < len s; i++)
		h = h*31 + s[i];
	return h;
}

nodehash(kind, name: string): int
{
	return ((strhash(kind)*131 + strhash(name)) & 16r7fffffff) % Nhash;
}

linkhash(kind: string, out: array of ref Atom): int
{
	h := strhash(kind);
	for(i := 0; i < len out; i++)
		h = h*131 + out[i].id + 1;
	return (h & 16r7fffffff) % Nhash;
}

newatom(sp: ref Space, kind: string, h: int): ref Atom
{
	if(sp.natoms == len sp.atoms){
		n := 2 * len sp.atoms;
		if(n == 0)
			n = 256;
		na := array[n] of ref Atom;
		na[0:] = sp.atoms;
		sp.atoms = na;
	}
	a := ref Atom(sp.natoms, kind, nil, 0, nil, nil, 0, Tv(1.0, 0.0), 0);
	sp.hash[h] = a :: sp.hash[h];
	sp.atoms[sp.natoms++] = a;
	return a;
}

Space.findnode(sp: self ref Space, kind, name: string): ref Atom
{
	for(l := sp.hash[nodehash(kind, name)]; l != nil; l = tl l){
		a := hd l;
		if(a.isnode && a.kind == kind && a.name == name)
			return a;
	}
	return nil;
}

Space.findlink(sp: self ref Space, kind: string, out: array of ref Atom): ref Atom
{
	for(l := sp.hash[linkhash(kind, out)]; l != nil; l = tl l){
		a := hd l;
		if(a.isnode || a.kind != kind || len a.out != len out)
			continue;
		for(i := 0; i < len out; i++)
			if(a.out[i] != out[i])
				break;
		if(i == len out)
			return a;
	}
	return nil;
}

# an atom exists once: adding it again returns the one already there
Space.addnode(sp: self ref Space, kind, name: string): ref Atom
{
	a := sp.findnode(kind, name);
	if(a != nil)
		return a;
	a = newatom(sp, kind, nodehash(kind, name));
	a.name = name;
	a.isnode = 1;
	return a;
}

Space.addlink(sp: self ref Space, kind: string, out: array of ref Atom): ref Atom
{
	a := sp.findlink(kind, out);
	if(a != nil)
		return a;
	a = newatom(sp, kind, linkhash(kind, out));
	a.out = array[len out] of ref Atom;
	a.out[0:] = out;
	for(i := 0; i < len out; i++){
		o := out[i];
		o.in = a :: o.in;
		o.nin++;
	}
	return a;
}

#
# Atoms are written as in OpenCog's Atomese:
#	(Concept "cat")
#	(Inheritance (Concept "cat") (Concept "animal") (stv 0.9 0.8))
# A node has a type and a quoted name, a link a type and atoms.
# Either may end with a truth value (stv strength confidence).
# $x is short for (Variable "$x").
#

skipws(s: string, i: int): int
{
	while(i < len s && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r'))
		i++;
	return i;
}

isdelim(s: string, i: int): int
{
	if(i >= len s)
		return 1;
	c := s[i];
	return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '(' || c == ')' || c == '"';
}

isstv(s: string, i: int): int
{
	return i+4 <= len s && s[i:i+4] == "(stv" && isdelim(s, i+4);
}

# the word at i, and where it ends
word(s: string, i: int): (string, int)
{
	for(j := i; !isdelim(s, j); j++)
		;
	return (s[i:j], j);
}

# "..." with \" and \\; the end is -1 if it is not closed
quoted(s: string, i: int): (string, int)
{
	name := "";
	for(i++; i < len s && s[i] != '"'; i++){
		if(s[i] == '\\' && i+1 < len s && (s[i+1] == '"' || s[i+1] == '\\'))
			i++;
		name[len name] = s[i];
	}
	if(i >= len s)
		return (nil, -1);
	return (name, i+1);
}

number(s: string, i: int): (real, int)
{
	for(j := i; j < len s; j++){
		c := s[j];
		if(!(c >= '0' && c <= '9' || c == '.' || c == '+' || c == '-' || c == 'e' || c == 'E'))
			break;
	}
	if(j == i)
		return (0.0, -1);
	return (real s[i:j], j);
}

# an optional truth value and the closing parenthesis; -1 if malformed
tail(s: string, i: int, t: ref Term): int
{
	i = skipws(s, i);
	if(isstv(s, i)){
		tv: Tv;
		(tv.s, i) = number(s, skipws(s, i+4));
		if(i < 0)
			return -1;
		(tv.c, i) = number(s, skipws(s, i));
		if(i < 0)
			return -1;
		i = skipws(s, i);
		if(i >= len s || s[i] != ')')
			return -1;
		if(tv.s < 0.0 || tv.s > 1.0 || tv.c < 0.0 || tv.c > 1.0)
			return -1;
		t.tv = tv;
		t.hastv = 1;
		i = skipws(s, i+1);
	}
	if(i >= len s || s[i] != ')')
		return -1;
	return i+1;
}

# parse one expression at s[i:]; returns it and where it ends,
# or nil if it is malformed (or incomplete)
parse(s: string, i: int): (ref Term, int)
{
	start := i;
	w: string;

	i = skipws(s, i);
	if(i < len s && s[i] == '$'){
		(w, i) = word(s, i);
		return (ref Term(Tvariable, w, 1, nil, 0, Tv(1.0, 0.0)), i);
	}
	if(i >= len s || s[i] != '(')
		return (nil, start);
	(w, i) = word(s, skipws(s, i+1));
	if(w == nil)
		return (nil, start);
	t := ref Term(w, nil, 0, nil, 0, Tv(1.0, 0.0));
	i = skipws(s, i);
	if(i < len s && s[i] == '"'){
		t.isnode = 1;
		(t.name, i) = quoted(s, i);
		if(i < 0)
			return (nil, start);
		i = tail(s, i, t);
		if(i < 0)
			return (nil, start);
		return (t, i);
	}
	kids: list of ref Term;
	n := 0;
	for(;;){
		i = skipws(s, i);
		if(i < len s && s[i] == ')' || isstv(s, i))
			break;
		k: ref Term;
		(k, i) = parse(s, i);
		if(k == nil)
			return (nil, start);
		kids = k :: kids;
		n++;
	}
	t.kids = array[n] of ref Term;
	for(; kids != nil; kids = tl kids)
		t.kids[--n] = hd kids;
	i = tail(s, i, t);
	if(i < 0)
		return (nil, start);
	return (t, i);
}

# enter a term in the space; truth values given in the text are set
Space.addterm(sp: self ref Space, t: ref Term): ref Atom
{
	a: ref Atom;

	if(t.isnode)
		a = sp.addnode(t.kind, t.name);
	else{
		out := array[len t.kids] of ref Atom;
		for(i := 0; i < len out; i++)
			out[i] = sp.addterm(t.kids[i]);
		a = sp.addlink(t.kind, out);
	}
	if(t.hastv)
		a.tv = t.tv;
	return a;
}

# the atom a term denotes, if it is in the space
Space.findterm(sp: self ref Space, t: ref Term): ref Atom
{
	if(t.isnode)
		return sp.findnode(t.kind, t.name);
	out := array[len t.kids] of ref Atom;
	for(i := 0; i < len out; i++){
		out[i] = sp.findterm(t.kids[i]);
		if(out[i] == nil)
			return nil;
	}
	return sp.findlink(t.kind, out);
}

Atom.text(a: self ref Atom, withtv: int): string
{
	s := "(" + a.kind;
	if(a.isnode){
		s += " \"";
		for(i := 0; i < len a.name; i++){
			c := a.name[i];
			if(c == '"' || c == '\\')
				s[len s] = '\\';
			s[len s] = c;
		}
		s += "\"";
	}else
		for(i := 0; i < len a.out; i++)
			s += " " + a.out[i].text(0);
	if(withtv && !a.tv.isdefault())
		s += sys->sprint(" (stv %.4f %.4f)", a.tv.s, a.tv.c);
	return s + ")";
}

rev(l: list of string): list of string
{
	r: list of string;
	for(; l != nil; l = tl l)
		r = hd l :: r;
	return r;
}

#
# Pattern matching.  A pattern is an expression in which variables
# stand for any atom; (And p1 p2 ...) asks for all of several
# patterns at once.  Each way of filling the variables so that
# every pattern is an atom of the space is a solution.
#
# (Bind pattern rewrite) adds, for each solution, the atom made by
# filling the variables of the rewrite.
#

Match: adt {
	sp:	ref Space;
	natoms:	int;		# atoms present when the search began
	clause:	array of ref Term;
	found:	array of ref Atom;	# atom matched by each clause
	vars:	array of string;
	val:	array of ref Atom;
	nvar:	int;
	rewrite:	ref Term;
	made:	list of ref Atom;	# atoms a Bind has produced, latest first
	out:	list of string;		# reply, latest line first
};

varindex(m: ref Match, name: string): int
{
	for(i := 0; i < m.nvar; i++)
		if(m.vars[i] == name)
			return i;
	return -1;
}

# note the variables of t; with add unset, complain of unknown ones
notevars(m: ref Match, t: ref Term, add: int): string
{
	if(t.isnode && t.kind == Tvariable){
		if(varindex(m, t.name) >= 0)
			return nil;
		if(!add)
			return "unbound variable";
		if(m.nvar == Maxvar)
			return "too many variables";
		m.vars[m.nvar++] = t.name;
		return nil;
	}
	for(i := 0; i < len t.kids; i++)
		if((e := notevars(m, t.kids[i], add)) != nil)
			return e;
	return nil;
}

unify(m: ref Match, t: ref Term, a: ref Atom): int
{
	if(t.isnode){
		if(t.kind == Tvariable){
			i := varindex(m, t.name);
			if(m.val[i] == nil){
				m.val[i] = a;
				return 1;
			}
			return m.val[i] == a;
		}
		return a.isnode && a.kind == t.kind && a.name == t.name;
	}
	if(a.isnode || a.kind != t.kind || len a.out != len t.kids)
		return 0;
	for(i := 0; i < len t.kids; i++)
		if(!unify(m, t.kids[i], a.out[i]))
			return 0;
	return 1;
}

# the atom a rewrite denotes under the current bindings
instance(m: ref Match, t: ref Term): ref Atom
{
	a: ref Atom;

	if(t.isnode){
		if(t.kind == Tvariable)
			return m.val[varindex(m, t.name)];
		a = m.sp.addnode(t.kind, t.name);
	}else{
		out := array[len t.kids] of ref Atom;
		for(i := 0; i < len out; i++)
			out[i] = instance(m, t.kids[i]);
		a = m.sp.addlink(t.kind, out);
	}
	if(t.hastv)
		a.tv = t.tv;
	return a;
}

solution(m: ref Match)
{
	if(m.rewrite != nil){
		a := instance(m, m.rewrite);
		for(l := m.made; l != nil; l = tl l)
			if(hd l == a)
				return;
		m.made = a :: m.made;
		return;
	}
	if(m.nvar == 0){
		for(i := 0; i < len m.clause; i++)
			m.out = m.found[i].text(1) :: m.out;
		return;
	}
	s := "";
	for(i := 0; i < m.nvar; i++){
		if(i > 0)
			s += " ";
		s += m.vars[i] + "=" + m.val[i].text(0);
	}
	m.out = s :: m.out;
}

solve(m: ref Match, c: int)
{
	if(c == len m.clause){
		solution(m);
		return;
	}
	save := array[Maxvar] of ref Atom;
	save[0:] = m.val;
	for(i := 0; i < m.natoms; i++){
		if(unify(m, m.clause[c], m.sp.atoms[i])){
			m.found[c] = m.sp.atoms[i];
			solve(m, c+1);
		}
		m.val[0:] = save;
	}
}

Space.query(sp: self ref Space, t: ref Term): (list of string, string)
{
	m := ref Match(sp, sp.natoms, nil, nil, array[Maxvar] of string,
		array[Maxvar] of ref Atom, 0, nil, nil, nil);
	pat := t;
	if(!t.isnode && t.kind == Tbind){
		if(len t.kids != 2)
			return (nil, "Bind needs a pattern and a rewrite");
		pat = t.kids[0];
		m.rewrite = t.kids[1];
	}
	if(!pat.isnode && pat.kind == Tand)
		m.clause = pat.kids;
	else
		m.clause = array[] of {pat};
	if(len m.clause == 0)
		return (nil, "empty pattern");
	e: string;
	for(i := 0; i < len m.clause; i++)
		if((e = notevars(m, m.clause[i], 1)) != nil)
			return (nil, e);
	if(m.rewrite != nil && (e = notevars(m, m.rewrite, 0)) != nil)
		return (nil, e);
	m.found = array[len m.clause] of ref Atom;
	solve(m, 0);
	# made is latest first, so this leaves the lines in order
	for(l := m.made; l != nil; l = tl l)
		m.out = (hd l).text(1) :: m.out;
	if(m.rewrite != nil)
		return (m.out, nil);
	return (rev(m.out), nil);
}

#
# Inference over truth values, after OpenCog's PLN.
# A truth value is a strength and a confidence; an atom with
# confidence 0 carries no evidence and is not used as a premise.
#
# Only three rules are implemented: deduction and modus ponens,
# applied by the forward chainer, and revision, applied on request.
#

clamp(x: real): real
{
	if(x < 0.0)
		return 0.0;
	if(x > 1.0)
		return 1.0;
	return x;
}

# A->B, B->C gives A->C.  When the strengths of B and C are known
# the independence formula is used, otherwise the plain product.
deduction(ab, bc, b, c: Tv): Tv
{
	r: Tv;

	if(b.c > 0.0 && c.c > 0.0 && b.s < 0.9999)
		r.s = clamp(ab.s*bc.s + (1.0 - ab.s)*(c.s - b.s*bc.s)/(1.0 - b.s));
	else
		r.s = ab.s*bc.s;
	r.c = ab.c*bc.c;
	return r;
}

# A, A->B gives B
modusponens(a, ab: Tv): Tv
{
	return Tv(a.s*ab.s, a.c*ab.c);
}

evidence(c: real): real
{
	if(c > 0.9999)
		c = 0.9999;
	return K*c/(1.0 - c);
}

# two independent estimates of one atom, weighted by their evidence
revision(a, b: Tv): Tv
{
	na := evidence(a.c);
	nb := evidence(b.c);
	if(na + nb == 0.0)
		return a;
	return Tv((na*a.s + nb*b.s)/(na + nb), (na + nb)/(na + nb + K));
}

Changed: adt {
	a:	list of ref Atom;	# latest first
};

# give a the truth value tv if it is better founded than what a has
conclude(ch: ref Changed, a: ref Atom, tv: Tv): int
{
	if(tv.c <= a.tv.c + EPS)
		return 0;
	a.tv = tv;
	for(l := ch.a; l != nil; l = tl l)
		if(hd l == a)
			return 1;
	ch.a = a :: ch.a;
	return 1;
}

premise(a: ref Atom): int
{
	return !a.isnode && len a.out == 2 && a.tv.c > 0.0
		&& (a.kind == Tinh || a.kind == Timp);
}

# one round over the atoms present when it starts
step(sp: ref Space, ch: ref Changed): int
{
	n := sp.natoms;
	did := 0;
	for(i := 0; i < n; i++){
		ab := sp.atoms[i];
		if(!premise(ab))
			continue;
		for(j := 0; j < n; j++){
			bc := sp.atoms[j];
			if(!premise(bc) || bc.kind != ab.kind
			|| bc.out[0] != ab.out[1] || bc.out[1] == ab.out[0])
				continue;
			concl := sp.addlink(ab.kind, array[] of {ab.out[0], bc.out[1]});
			did |= conclude(ch, concl,
				deduction(ab.tv, bc.tv, ab.out[1].tv, bc.out[1].tv));
		}
	}
	for(i = 0; i < n; i++){
		ab := sp.atoms[i];
		if(premise(ab) && ab.kind == Timp && ab.out[0].tv.c > 0.0)
			did |= conclude(ch, ab.out[1], modusponens(ab.out[0].tv, ab.tv));
	}
	return did;
}

hasprefix(s, p: string): int
{
	return len s >= len p && s[0:len p] == p;
}

# a decimal count, or -1
count(s: string): int
{
	if(len s == 0 || len s > 9)
		return -1;
	for(i := 0; i < len s; i++)
		if(s[i] < '0' || s[i] > '9')
			return -1;
	return int s;
}

Space.pln(sp: self ref Space, req: string): (list of string, string)
{
	out: list of string;

	if(hasprefix(req, "forward") && (len req == 7 || req[7] == ' ')){
		arg := req[skipws(req, 7):];
		n := 1;
		if(arg != nil){
			n = count(arg);
			if(n < 1)
				return (nil, "bad step count");
		}
		ch := ref Changed(nil);
		while(n-- > 0 && step(sp, ch))
			;
		# ch.a is latest first, so this leaves the lines in order
		for(l := ch.a; l != nil; l = tl l)
			out = (hd l).text(1) :: out;
		return (out, nil);
	}
	if(hasprefix(req, "revise ")){
		(t, i) := parse(req, 7);
		if(t == nil || skipws(req, i) != len req)
			return (nil, Esyntax);
		if(!t.hastv)
			return (nil, "revise needs a truth value");
		a := sp.findterm(t);
		if(a == nil)
			return (nil, "no such atom");
		a.tv = revision(a.tv, t.tv);
		return (a.text(1) :: nil, nil);
	}
	return (nil, "unknown request");
}

#
# Attention allocation, after OpenCog's ECAN.
# Attention is a currency: a fixed amount (Funds) is shared between
# a central fund and the short-term importance (sti) of the atoms.
# Stimulating an atom pays it from the fund, importance spreads
# between an atom and its neighbours, and rent returns it to the fund.
# The atoms with most importance are the attentional focus.
#

Space.totalsti(sp: self ref Space): int
{
	n := 0;
	for(i := 0; i < sp.natoms; i++)
		n += sp.atoms[i].sti;
	return n;
}

# every atom passes a fifth of its importance to its neighbours
# (the atoms it links and the links that hold it), in equal whole
# shares; all amounts are taken from the state before the round.
spread(sp: ref Space)
{
	delta := array[sp.natoms] of {* => 0};
	for(i := 0; i < sp.natoms; i++){
		a := sp.atoms[i];
		k := len a.out + a.nin;
		if(a.sti <= 0 || k == 0)
			continue;
		share := a.sti/5/k;
		if(share == 0)
			continue;
		for(j := 0; j < len a.out; j++)
			delta[a.out[j].id] += share;
		for(l := a.in; l != nil; l = tl l)
			delta[(hd l).id] += share;
		delta[i] -= share*k;
	}
	for(i = 0; i < sp.natoms; i++)
		sp.atoms[i].sti += delta[i];
}

# every atom with importance pays a tenth of it, at least 1, to the fund
rent(sp: ref Space)
{
	for(i := 0; i < sp.natoms; i++){
		a := sp.atoms[i];
		if(a.sti <= 0)
			continue;
		r := a.sti/10;
		if(r == 0)
			r = 1;
		a.sti -= r;
		sp.funds += r;
	}
}

# more important first; atoms of equal importance in order of creation
before(a, b: ref Atom): int
{
	if(a.sti != b.sti)
		return a.sti > b.sti;
	return a.id < b.id;
}

sort(v: array of ref Atom, n: int)
{
	for(gap := n/2; gap > 0; gap /= 2)
		for(i := gap; i < n; i++){
			a := v[i];
			for(j := i; j >= gap && before(a, v[j-gap]); j -= gap)
				v[j] = v[j-gap];
			v[j] = a;
		}
}

# the n most important atoms, most important first
Space.focus(sp: self ref Space, n: int): list of string
{
	v := array[sp.natoms] of ref Atom;
	nv := 0;
	for(i := 0; i < sp.natoms; i++)
		if(sp.atoms[i].sti > 0)
			v[nv++] = sp.atoms[i];
	sort(v, nv);
	if(n > nv)
		n = nv;
	out: list of string;
	while(--n >= 0)
		out = sys->sprint("%d %s", v[n].sti, v[n].text(0)) :: out;
	return out;
}

Space.ecan(sp: self ref Space, req: string): (list of string, string)
{
	if(hasprefix(req, "stimulate ")){
		(t, i) := parse(req, 10);
		if(t == nil)
			return (nil, Esyntax);
		a := sp.findterm(t);
		i = skipws(req, i);
		if(i >= len req)
			return (nil, "stimulate needs an amount");
		n := count(req[i:]);
		if(n < 1)
			return (nil, "bad amount");
		if(a == nil)
			return (nil, "no such atom");
		if(n > sp.funds)
			return (nil, "insufficient funds");
		sp.funds -= n;
		a.sti += n;
		return (sys->sprint("%d %s", a.sti, a.text(0)) :: nil, nil);
	}
	if(req == "spread"){
		spread(sp);
		return (sys->sprint("funds %d", sp.funds) :: nil, nil);
	}
	if(req == "rent"){
		rent(sp);
		return (sys->sprint("funds %d", sp.funds) :: nil, nil);
	}
	if(hasprefix(req, "focus") && (len req == 5 || req[5] == ' ')){
		arg := req[skipws(req, 5):];
		n := Focus;
		if(arg != nil){
			n = count(arg);
			if(n < 1)
				return (nil, "bad count");
		}
		return (sp.focus(n), nil);
	}
	return (nil, "unknown request");
}

# the atoms that are not implied by others: those no link holds
# and those with a truth value.  written back, they rebuild the space.
Space.dump(sp: self ref Space): list of string
{
	out: list of string;
	for(i := sp.natoms-1; i >= 0; i--){
		a := sp.atoms[i];
		if(a.nin > 0 && a.tv.isdefault())
			continue;
		out = a.text(1) :: out;
	}
	return out;
}

#
# A conversation is the state of one open file.
# Writing a request computes a reply, which is then read from the
# start of the file; reading a file that has not been written gives
# its default contents.
#

Conv.new(sp: ref Space, file: int): ref Conv
{
	return ref Conv(sp, file, 0, nil, nil, nil);
}

# lines to the bytes of a reply
join(lines: list of string): array of byte
{
	n := 0;
	parts: list of array of byte;
	for(; lines != nil; lines = tl lines){
		b := array of byte (hd lines + "\n");
		n += len b;
		parts = b :: parts;
	}
	a := array[n] of byte;
	for(; parts != nil; parts = tl parts){
		b := hd parts;
		n -= len b;
		a[n:] = b;
	}
	return a;
}

# end of the parenthesised expression at s[i:], or -1 if it is not all there
complete(s: string, i: int): int
{
	depth := 0;
	instr := 0;
	for(; i < len s; i++){
		c := s[i];
		if(instr){
			if(c == '\\' && i+1 < len s)
				i++;
			else if(c == '"')
				instr = 0;
		}else if(c == '"')
			instr = 1;
		else if(c == '(')
			depth++;
		else if(c == ')' && --depth <= 0)
			return i+1;
	}
	return -1;
}

# text written to atoms may arrive in pieces that split an expression
# (or a character), as when a dump of one space is copied to another,
# so the unfinished tail is kept for the next write.
writeatoms(c: ref Conv, data: array of byte): string
{
	if(len c.partial > 0){
		d := array[len c.partial + len data] of byte;
		d[0:] = c.partial;
		d[len c.partial:] = data;
		data = d;
	}
	n := sys->utfbytes(data, len data);
	c.partial = data[n:];
	s := c.pend + string data[0:n];
	c.pend = nil;
	out: list of string;
	i := 0;
	for(;;){
		i = skipws(s, i);
		if(i >= len s)
			break;
		if(s[i] != '(')
			return Esyntax;
		e := complete(s, i);
		if(e < 0){
			c.pend = s[i:];
			break;
		}
		(t, j) := parse(s, i);
		if(t == nil || j != e)
			return Esyntax;
		out = c.sp.addterm(t).text(1) :: out;
		i = j;
	}
	c.reply = join(rev(out));
	return nil;
}

Conv.write(c: self ref Conv, data: array of byte): string
{
	c.reply = nil;
	c.replied = 1;
	if(c.file == Fatoms)
		return writeatoms(c, data);
	if(c.file == Fstats)
		return "read only";

	s := string data;
	n := len s;
	while(n > 0 && (s[n-1] == '\n' || s[n-1] == '\r' || s[n-1] == ' ' || s[n-1] == '\t'))
		n--;
	s = s[skipws(s[0:n], 0):n];
	out: list of string;
	e: string;
	case c.file {
	Fctl =>
		if(s == "clear")
			c.sp.clear();
		else
			e = "unknown request";
	Fquery =>
		(t, i) := parse(s, 0);
		if(t == nil || skipws(s, i) != len s)
			e = Esyntax;
		else
			(out, e) = c.sp.query(t);
	Fpln =>
		(out, e) = c.sp.pln(s);
	Fecan =>
		(out, e) = c.sp.ecan(s);
	}
	if(e == nil)
		c.reply = join(out);
	return e;
}

# the reply, made if need be
Conv.read(c: self ref Conv): array of byte
{
	if(c.replied)
		return c.reply;
	c.replied = 1;
	sp := c.sp;
	case c.file {
	Fctl =>
		c.reply = array of byte "opencog inferno 1\n";
	Fatoms =>
		c.reply = join(sp.dump());
	Fecan =>
		c.reply = join(sp.focus(Focus));
	Fstats =>
		nodes := 0;
		for(i := 0; i < sp.natoms; i++)
			if(sp.atoms[i].isnode)
				nodes++;
		c.reply = array of byte sys->sprint("atoms %d\nnodes %d\nlinks %d\nfunds %d\nsti %d\n",
			sp.natoms, nodes, sp.natoms - nodes, sp.funds, sp.totalsti());
	}
	return c.reply;
}
