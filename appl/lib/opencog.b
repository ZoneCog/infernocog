implement Opencog;

#
# A small AtomSpace with pattern matching, tensor-logic inference
# and ECAN-style attention.  The Plan 9 implementation in C
# (cogplan9: sys/src/cmd/opencog) behaves identically; changes here
# should be made there too, and tests/opencog/conform.cog run on both.
#

include "sys.m";
	sys: Sys;

include "opencog.m";

Nhash: con 1<<14;
EPS: con 1e-9;
Maxnum: con 1e15;	# numbers are at most this in size

Tvariable: con "Variable";
Tand: con "And";
Tbind: con "Bind";
Tsetvalue: con "SetValue";
Tfloatvalue: con "FloatValue";
Trule: con "Rule";
Tmaxrule: con "MaxRule";
Tpredicate: con "Predicate";

# the key under which tensor logic keeps the weight of an atom
Weight: con "weight";

Esyntax: con "syntax error";

names := array[] of {"ctl", "atoms", "query", "tln", "ecan", "stats"};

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

Atom.value(a: self ref Atom, key: ref Atom): ref Val
{
	for(l := a.vals; l != nil; l = tl l)
		if((hd l).key == key)
			return hd l;
	return nil;
}

# keep numbers under key, in place of any there; none removes the key
Atom.setvalue(a: self ref Atom, key: ref Atom, v: array of real)
{
	r: list of ref Val;	# latest first
	found := 0;
	for(l := a.vals; l != nil; l = tl l){
		val := hd l;
		if(val.key == key){
			found = 1;
			if(len v == 0)
				continue;
			val = ref Val(key, v);
		}
		r = val :: r;
	}
	if(!found && len v > 0)
		r = ref Val(key, v) :: r;
	a.vals = nil;
	for(; r != nil; r = tl r)
		a.vals = hd r :: a.vals;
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
	a := ref Atom(sp.natoms, kind, nil, 0, nil, nil, 0, 0, nil, 0);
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
	a.hasvar = kind == Tvariable;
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
		if(o.hasvar)
			a.hasvar = 1;
		o.in = a :: o.in;
		o.nin++;
	}
	return a;
}

#
# Atoms are written as in OpenCog's Atomese:
#	(Concept "cat")
#	(Inheritance (Concept "cat") (Concept "animal"))
# A node has a type and a quoted name, a link a type and atoms.
# $x is short for (Variable "$x").
#
# (SetValue atom key (FloatValue n ...)) is not an atom.  Where atoms
# are added it keeps the numbers on atom under key, and stands for atom.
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

# a number: digits with an optional sign, point and exponent
isnumber(w: string): int
{
	n := len w;
	i := 0;
	if(i < n && (w[i] == '+' || w[i] == '-'))
		i++;
	d := 0;
	for(; i < n && w[i] >= '0' && w[i] <= '9'; i++)
		d++;
	if(i < n && w[i] == '.')
		for(i++; i < n && w[i] >= '0' && w[i] <= '9'; i++)
			d++;
	if(d == 0)
		return 0;
	if(i < n && (w[i] == 'e' || w[i] == 'E')){
		i++;
		if(i < n && (w[i] == '+' || w[i] == '-'))
			i++;
		d = 0;
		for(; i < n && w[i] >= '0' && w[i] <= '9'; i++)
			d++;
		if(d == 0)
			return 0;
	}
	return i == n;
}

# the numbers of (FloatValue n ...) and its closing parenthesis; -1 if malformed
numbers(s: string, i: int, t: ref Term): int
{
	l: list of real;
	n := 0;
	for(;;){
		i = skipws(s, i);
		if(i < len s && s[i] == ')')
			break;
		w: string;
		(w, i) = word(s, i);
		if(!isnumber(w))
			return -1;
		x := real w;
		if(x > Maxnum || x < -Maxnum)
			return -1;
		l = x :: l;
		n++;
	}
	t.num = array[n] of real;
	for(; l != nil; l = tl l)
		t.num[--n] = hd l;
	return i+1;
}

# a value may appear only as the last part of a SetValue, and a
# SetValue only by itself or as the rewrite of an outermost Bind.
wellformed(t: ref Term, depth: int): int
{
	for(i := 0; i < len t.kids; i++){
		k := t.kids[i];
		if(k.isval && !(t.kind == Tsetvalue && i == 2))
			return 0;
		if(!k.isnode && k.kind == Tsetvalue && !(t.kind == Tbind && i == 1 && depth == 0))
			return 0;
	}
	if(t.kind == Tsetvalue)
		return len t.kids == 3 && t.kids[2].isval
			&& !t.kids[0].isval && !t.kids[1].isval;
	return 1;
}

parse1(s: string, i: int, depth: int): (ref Term, int)
{
	start := i;
	w: string;

	i = skipws(s, i);
	if(i < len s && s[i] == '$'){
		(w, i) = word(s, i);
		return (ref Term(Tvariable, w, 1, nil, 0, nil), i);
	}
	if(i >= len s || s[i] != '(')
		return (nil, start);
	(w, i) = word(s, skipws(s, i+1));
	if(w == nil)
		return (nil, start);
	t := ref Term(w, nil, 0, nil, 0, nil);
	i = skipws(s, i);
	if(w == Tfloatvalue){
		t.isval = 1;
		i = numbers(s, i, t);
		if(i < 0)
			return (nil, start);
		return (t, i);
	}
	if(i < len s && s[i] == '"'){
		t.isnode = 1;
		(t.name, i) = quoted(s, i);
		if(i < 0 || w == Tsetvalue)
			return (nil, start);
		i = skipws(s, i);
		if(i >= len s || s[i] != ')')
			return (nil, start);
		return (t, i+1);
	}
	kids: list of ref Term;
	n := 0;
	for(;;){
		i = skipws(s, i);
		if(i < len s && s[i] == ')')
			break;
		k: ref Term;
		(k, i) = parse1(s, i, depth+1);
		if(k == nil)
			return (nil, start);
		kids = k :: kids;
		n++;
	}
	t.kids = array[n] of ref Term;
	for(; kids != nil; kids = tl kids)
		t.kids[--n] = hd kids;
	if(!wellformed(t, depth))
		return (nil, start);
	return (t, i+1);
}

# parse one expression at s[i:]; returns it and where it ends,
# or nil if it is malformed (or incomplete)
parse(s: string, i: int): (ref Term, int)
{
	(t, j) := parse1(s, i, 0);
	if(t == nil || t.isval)
		return (nil, i);
	return (t, j);
}

# an atom as an expression, so that it can serve as a pattern
toterm(a: ref Atom): ref Term
{
	if(a.isnode)
		return ref Term(a.kind, a.name, 1, nil, 0, nil);
	kids := array[len a.out] of ref Term;
	for(i := 0; i < len kids; i++)
		kids[i] = toterm(a.out[i]);
	return ref Term(a.kind, nil, 0, kids, 0, nil);
}

# enter a term in the space; a SetValue sets its value
Space.addterm(sp: self ref Space, t: ref Term): ref Atom
{
	if(t.isnode)
		return sp.addnode(t.kind, t.name);
	if(t.kind == Tsetvalue){
		a := sp.addterm(t.kids[0]);
		k := sp.addterm(t.kids[1]);
		a.setvalue(k, t.kids[2].num);
		return a;
	}
	out := array[len t.kids] of ref Atom;
	for(i := 0; i < len out; i++)
		out[i] = sp.addterm(t.kids[i]);
	return sp.addlink(t.kind, out);
}

# the atom a term denotes, if it is in the space
Space.findterm(sp: self ref Space, t: ref Term): ref Atom
{
	if(t.isnode)
		return sp.findnode(t.kind, t.name);
	if(t.isval || t.kind == Tsetvalue)
		return nil;
	out := array[len t.kids] of ref Atom;
	for(i := 0; i < len out; i++){
		out[i] = sp.findterm(t.kids[i]);
		if(out[i] == nil)
			return nil;
	}
	return sp.findlink(t.kind, out);
}

Atom.text(a: self ref Atom): string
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
			s += " " + a.out[i].text();
	return s + ")";
}

# a number to six places, without trailing zeros
numtext(x: real): string
{
	s := sys->sprint("%.6f", x);
	n := len s;
	while(n > 0 && s[n-1] == '0')
		n--;
	if(n > 0 && s[n-1] == '.')
		n--;
	s = s[0:n];
	if(s == "-0")
		return "0";
	return s;
}

# the SetValue that gives a what it now has under key
Atom.settext(a: self ref Atom, key: ref Atom): string
{
	s := "(" + Tsetvalue + " " + a.text() + " " + key.text() + " (" + Tfloatvalue;
	v := a.value(key);
	if(v != nil)
		for(i := 0; i < len v.v; i++)
			s += " " + numtext(v.v[i]);
	return s + "))";
}

# push every value of a, one SetValue a line, on lines kept latest first
addvalues(a: ref Atom, out: list of string): list of string
{
	for(l := a.vals; l != nil; l = tl l)
		out = a.settext((hd l).key) :: out;
	return out;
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
# every pattern is an atom of the space is a solution.  An atom that
# holds a variable is itself a pattern, as in a rule, and is passed over.
#
# (Bind pattern rewrite) adds, for each solution, the atom made by
# filling the variables of the rewrite.
#

Sum, Max: con iota;

Rule: adt {
	mode:	int;
	head:	ref Term;
	link:	array of ref Term;	# clauses that must be atoms of the space
	bare:	array of ref Term;	# clauses that are just a variable
};

# what one rule gives each head it derives, in order of first appearance
Pass: adt {
	r:	ref Rule;
	a:	array of ref Atom;
	w:	array of array of real;
	isnew:	array of int;
	n:	int;
};

Match: adt {
	sp:	ref Space;
	natoms:	int;		# atoms present when the search began
	clause:	array of ref Term;
	found:	array of ref Atom;	# atom matched by each clause
	vars:	array of string;
	val:	array of ref Atom;
	nvar:	int;
	rewrite:	ref Term;
	made:	list of (ref Atom, ref Atom);	# atoms a Bind has produced, and the key each was given a value under; latest first
	out:	list of string;		# reply, latest line first
	pass:	ref Pass;		# set when a rule is being applied
};

newmatch(sp: ref Space): ref Match
{
	n := 0;
	if(sp != nil)
		n = sp.natoms;
	return ref Match(sp, n, nil, nil, array[Maxvar] of string,
		array[Maxvar] of ref Atom, 0, nil, nil, nil, nil);
}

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

# the atom a term denotes under the current bindings, added if need be
instance(m: ref Match, t: ref Term): ref Atom
{
	if(t.isnode){
		if(t.kind == Tvariable)
			return m.val[varindex(m, t.name)];
		return m.sp.addnode(t.kind, t.name);
	}
	out := array[len t.kids] of ref Atom;
	for(i := 0; i < len out; i++)
		out[i] = instance(m, t.kids[i]);
	return m.sp.addlink(t.kind, out);
}

solution(m: ref Match)
{
	if(m.pass != nil){
		derive(m);
		return;
	}
	if(m.rewrite != nil){
		t := m.rewrite;
		a, k: ref Atom;
		if(!t.isnode && t.kind == Tsetvalue){
			a = instance(m, t.kids[0]);
			k = instance(m, t.kids[1]);
			a.setvalue(k, t.kids[2].num);
		}else
			a = instance(m, t);
		for(l := m.made; l != nil; l = tl l){
			(ma, mk) := hd l;
			if(ma == a && mk == k)
				return;
		}
		m.made = (a, k) :: m.made;
		return;
	}
	if(m.nvar == 0){
		for(i := 0; i < len m.clause; i++){
			m.out = m.found[i].text() :: m.out;
			m.out = addvalues(m.found[i], m.out);
		}
		return;
	}
	s := "";
	for(i := 0; i < m.nvar; i++){
		if(i > 0)
			s += " ";
		s += m.vars[i] + "=" + m.val[i].text();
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
		a := m.sp.atoms[i];
		if(a.hasvar)
			continue;
		if(unify(m, m.clause[c], a)){
			m.found[c] = a;
			solve(m, c+1);
		}
		m.val[0:] = save;
	}
}

Space.query(sp: self ref Space, t: ref Term): (list of string, string)
{
	m := newmatch(sp);
	pat := t;
	if(!t.isnode && t.kind == Tbind){
		if(len t.kids != 2)
			return (nil, "Bind needs a pattern and a rewrite");
		pat = t.kids[0];
		m.rewrite = t.kids[1];
	}
	if(!pat.isnode && pat.kind == Tsetvalue)
		return (nil, "a pattern cannot set a value");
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
	for(l := m.made; l != nil; l = tl l){
		(a, k) := hd l;
		if(k != nil)
			m.out = a.settext(k) :: m.out;
		else
			m.out = a.text() :: m.out;
	}
	if(m.rewrite != nil)
		return (m.out, nil);
	return (rev(m.out), nil);
}

#
# Inference by tensor logic.
#
# Every atom has a weight: the numbers it holds under the key
# (Predicate "weight") or, if it holds none, 1 for a link and 0 for a
# node.  A link states something, and holds unless it is given a lesser
# weight; a node only names something.  An atom that is not in the
# space weighs 0.  So the links of one type are a tensor, indexed by
# the atoms they join, and the weights of the atoms are a vector.
#
# A weight may be several numbers, its channels.  Weights are
# multiplied, added and compared channel by channel, and a weight of
# one number applies to every channel of another.
#
# A rule is an atom, (Rule head clause ...), read as a tensor equation:
#	(Rule (Inheritance $x $z) (Inheritance $x $y) (Inheritance $y $z))
# is Inheritance[x,z] = Inheritance[x,y] Inheritance[y,z].  For each
# way of filling the variables so that every clause is an atom, the
# weights of the clauses are multiplied; the products are summed over
# the variables that the head leaves out; and the sum, kept between 0
# and 1, is the weight of the head.  A clause that is just a variable
# stands for the weight of the atom it is bound to, so
#	(Rule $y $x (Implication $x $y))
# is modus ponens: w[y] = w[x] Implication[x,y].
#
# (MaxRule head clause ...) takes, in place of the sum, the one product
# whose last number is greatest.  With weights of a strength and a
# confidence that is PLN: a conclusion has the product of the strengths
# and of the confidences of its premises, and the best founded of
# several conclusions is kept.
#
# Weights only rise: a head takes its new weight only if that exceeds
# what it has, so repeated rounds approach a fixed point from below.
#

# the weight of an atom; it is the atom's own and must not be changed
Space.weight(sp: self ref Space, a: ref Atom): array of real
{
	k := sp.findnode(Tpredicate, Weight);
	if(k != nil){
		v := a.value(k);
		if(v != nil)
			return v.v;
	}
	if(a.isnode)
		return array[] of {0.0};
	return array[] of {1.0};
}

# w multiplied by (or, with add set, added to) f, channel by channel;
# one number applies to every channel.  nil if the lengths differ.
combine(w, f: array of real, add: int): array of real
{
	n := len w;
	if(len f != 1 && n == 1)
		n = len f;
	if(len f != 1 && len f != n)
		return nil;
	r := array[n] of real;
	for(i := 0; i < n; i++){
		x := w[0];
		if(len w != 1)
			x = w[i];
		y := f[0];
		if(len f != 1)
			y = f[i];
		if(add)
			r[i] = x + y;
		else
			r[i] = x * y;
	}
	return r;
}

# prepare the rule an atom states, checking that it can be applied
compile(a: ref Atom): (ref Rule, string)
{
	mode := Sum;
	if(a.kind == Tmaxrule)
		mode = Max;
	if(len a.out < 2)
		return (nil, "a rule needs a head and a body");
	nl := 0;
	nb := 0;
	link := array[len a.out] of ref Term;
	bare := array[len a.out] of ref Term;
	for(i := 1; i < len a.out; i++){
		t := toterm(a.out[i]);
		if(t.isnode && t.kind == Tvariable)
			bare[nb++] = t;
		else
			link[nl++] = t;
	}
	if(nl == 0)
		return (nil, "a rule needs a clause that is not a variable");
	r := ref Rule(mode, toterm(a.out[0]), link[0:nl], bare[0:nb]);
	m := newmatch(nil);
	e: string;
	for(i = 0; i < nl; i++)
		if((e = notevars(m, r.link[i], 1)) != nil)
			return (nil, e);
	for(i = 0; i < nb; i++)
		if((e = notevars(m, r.bare[i], 0)) != nil)
			return (nil, e);
	if((e = notevars(m, r.head, 0)) != nil)
		return (nil, e);
	return (r, nil);
}

# one solution of the body: give its product to its head.
# a solution whose weights differ in length is passed over, and so
# is one that supports nothing: all zeros or, for a MaxRule, a last
# number of zero.
derive(m: ref Match)
{
	p := m.pass;
	sp := m.sp;
	w := array[] of {1.0};
	for(i := 0; i < len m.clause; i++){
		w = combine(w, sp.weight(m.found[i]), 0);
		if(w == nil)
			return;
	}
	for(i = 0; i < len p.r.bare; i++){
		w = combine(w, sp.weight(instance(m, p.r.bare[i])), 0);
		if(w == nil)
			return;
	}
	any := 0;
	for(i = 0; i < len w; i++)
		if(w[i] != 0.0)
			any = 1;
	if(p.r.mode == Max)
		any = w[len w - 1] != 0.0;
	if(!any)
		return;
	n := sp.natoms;
	a := instance(m, p.r.head);
	for(i = 0; i < p.n; i++)
		if(p.a[i] == a){
			if(p.r.mode == Sum){
				s := combine(p.w[i], w, 1);
				if(s != nil)
					p.w[i] = s;
			}else if(w[len w - 1] > p.w[i][len p.w[i] - 1])
				p.w[i] = w;
			return;
		}
	if(p.n == len p.a){
		na := array[p.n + 64] of ref Atom;
		nw := array[p.n + 64] of array of real;
		ni := array[p.n + 64] of int;
		na[0:] = p.a;
		nw[0:] = p.w;
		ni[0:] = p.isnew;
		p.a = na;
		p.w = nw;
		p.isnew = ni;
	}
	p.a[p.n] = a;
	p.w[p.n] = w;
	p.isnew[p.n++] = sp.natoms > n;
}

Changed: adt {
	a:	list of ref Atom;	# latest first
};

changed(ch: ref Changed, a: ref Atom)
{
	for(l := ch.a; l != nil; l = tl l)
		if(hd l == a)
			return;
	ch.a = a :: ch.a;
}

# the weight a head is to have, given what it has (c) and what a rule
# gives it (w); nil if it is to keep what it has.
# a Rule raises each channel that it exceeds; a MaxRule replaces the
# weight if its last number is exceeded.
lift(mode: int, w, c: array of real): array of real
{
	if(mode == Max){
		if(w[len w - 1] > c[len c - 1] + EPS)
			return w;
		return nil;
	}
	if(len w != 1 && len c != 1 && len w != len c)
		return nil;
	n := len w;
	if(len c > n)
		n = len c;
	x := array[n] of real;
	set := 0;
	for(j := 0; j < n; j++){
		wj := w[0];
		if(len w != 1)
			wj = w[j];
		cj := c[0];
		if(len c != 1)
			cj = c[j];
		if(wj > cj + EPS){
			x[j] = wj;
			set = 1;
		}else
			x[j] = cj;
	}
	if(!set)
		return nil;
	return x;
}

# apply one rule to the atoms present; say whether a weight rose
apply(sp: ref Space, r: ref Rule, ch: ref Changed): int
{
	m := newmatch(sp);
	p := ref Pass(r, nil, nil, nil, 0);
	m.pass = p;
	m.clause = r.link;
	for(i := 0; i < len r.link; i++)
		notevars(m, r.link[i], 1);
	m.found = array[len m.clause] of ref Atom;
	solve(m, 0);
	did := 0;
	for(i = 0; i < p.n; i++){
		w := p.w[i];
		for(j := 0; j < len w; j++){
			if(w[j] > 1.0)
				w[j] = 1.0;
			if(w[j] < 0.0)
				w[j] = 0.0;
		}
		# a link just made would otherwise weigh 1
		if(!p.isnew[i])
			w = lift(r.mode, w, sp.weight(p.a[i]));
		if(w != nil){
			p.a[i].setvalue(sp.addnode(Tpredicate, Weight), w);
			changed(ch, p.a[i]);
			did = 1;
		}
	}
	return did;
}

isrule(a: ref Atom): int
{
	return !a.isnode && (a.kind == Trule || a.kind == Tmaxrule);
}

# the rules, one a line
Space.rules(sp: self ref Space): list of string
{
	out: list of string;
	for(i := sp.natoms-1; i >= 0; i--)
		if(isrule(sp.atoms[i]))
			out = sp.atoms[i].text() :: out;
	return out;
}

# up to n rounds of every rule, stopping when a round changes nothing
forward(sp: ref Space, n: int): (list of string, string)
{
	rl: list of ref Rule;	# latest first
	for(i := 0; i < sp.natoms; i++)
		if(isrule(sp.atoms[i])){
			(r, e) := compile(sp.atoms[i]);
			if(e != nil)
				return (nil, e);
			rl = r :: rl;
		}
	nr := len rl;
	ra := array[nr] of ref Rule;
	for(; rl != nil; rl = tl rl)
		ra[--nr] = hd rl;
	ch := ref Changed(nil);
	while(n-- > 0){
		did := 0;
		for(i = 0; i < len ra; i++)
			did |= apply(sp, ra[i], ch);
		if(!did)
			break;
	}
	# ch.a is latest first, so this leaves the lines in order
	out: list of string;
	k := sp.findnode(Tpredicate, Weight);
	for(l := ch.a; l != nil; l = tl l)
		out = (hd l).settext(k) :: out;
	return (out, nil);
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

Space.tln(sp: self ref Space, req: string): (list of string, string)
{
	if(hasprefix(req, "forward") && (len req == 7 || req[7] == ' ')){
		arg := req[skipws(req, 7):];
		n := 1;
		if(arg != nil){
			n = count(arg);
			if(n < 1)
				return (nil, "bad step count");
		}
		return forward(sp, n);
	}
	return (nil, "unknown request");
}

#
# The shape of an expression, by Matula number.
#
# An expression is a rooted tree: a node is a leaf, and a link is the
# parent of its parts.  The order of the parts is not counted.  A leaf
# has number 1, and a tree whose root has subtrees numbered m1 ... mk
# has p(m1) ... p(mk), the product of the m1'th to the mk'th primes.
# Each number names exactly one unordered rooted tree, and the trees of
# n vertices are the terms of order n in the expansion of the solution
# of an ODE, so the numbers also index its elementary differentials.
#
# With its edges undirected the tree is a free tree.  Rooting it at
# each vertex in turn gives the numbers of its rootings.  Vertices that
# a symmetry of the free tree exchanges give the same number, so the
# count of distinct numbers is the count of orbits of its vertices, and
# the least of them stands for the free tree.
#

Maxvert: con 1000;	# most vertices an expression may have
Maxprime: con 100000;	# most primes used
Sieve: con 1299710;	# the 100000th prime is 1299709
Bigmax: con big 16r7FFFFFFFFFFFFFFF;

Shape: adt {
	n:	int;
	par:	array of int;
	kid:	array of int;	# first part
	sib:	array of int;	# next part of the same parent
};

primes: array of big;

# the m'th prime, counting from 1, or 0 if it is not kept
nthprime(m: big): big
{
	if(primes == nil){
		comp := array[Sieve] of {* => byte 0};
		primes = array[Maxprime + 1] of big;
		n := 0;
		for(i := 2; i < Sieve && n < Maxprime; i++){
			if(comp[i] != byte 0)
				continue;
			primes[++n] = big i;
			if(i <= Sieve/i)
				for(j := i*i; j < Sieve; j += i)
					comp[j] = byte 1;
		}
	}
	if(m < big 1 || m > big Maxprime)
		return big 0;
	return primes[int m];
}

# x times the m'th prime, or 0 if that is too large to keep
primetimes(x, m: big): big
{
	if(x == big 0 || m == big 0)
		return big 0;
	p := nthprime(m);
	if(p == big 0 || x > Bigmax / p)
		return big 0;
	return x * p;
}

addvert(sh: ref Shape, t: ref Term, parent: int): int
{
	if(sh.n == Maxvert)
		return -1;
	v := sh.n++;
	sh.par[v] = parent;
	sh.kid[v] = -1;
	sh.sib[v] = -1;
	if(parent >= 0){
		sh.sib[v] = sh.kid[parent];
		sh.kid[parent] = v;
	}
	for(i := 0; i < len t.kids; i++)
		if(addvert(sh, t.kids[i], v) < 0)
			return -1;
	return 0;
}

# the number of the tree rooted at r, or 0 if it is too large.
# vertices are taken in breadth-first order from r and then given to
# their parents in reverse, so each is complete when it is given.
rooted(sh: ref Shape, r: int, order, rpar: array of int, val: array of big): big
{
	i, u, v: int;

	order[0] = r;
	rpar[r] = -1;
	h := 1;
	for(i = 0; i < h; i++){
		v = order[i];
		for(u = sh.kid[v]; u >= 0; u = sh.sib[u])
			if(u != rpar[v]){
				rpar[u] = v;
				order[h++] = u;
			}
		u = sh.par[v];
		if(u >= 0 && u != rpar[v]){
			rpar[u] = v;
			order[h++] = u;
		}
	}
	for(i = 0; i < sh.n; i++)
		val[i] = big 1;
	for(i = sh.n - 1; i > 0; i--){
		v = order[i];
		val[rpar[v]] = primetimes(val[rpar[v]], val[v]);
	}
	return val[r];
}

shapereq(s: string): (list of string, string)
{
	(t, i) := parse(s, 0);
	if(t == nil || skipws(s, i) != len s)
		return (nil, Esyntax);
	if(!t.isnode && t.kind == Tsetvalue)
		return (nil, "a SetValue is not an atom");
	sh := ref Shape(0, array[Maxvert] of int, array[Maxvert] of int, array[Maxvert] of int);
	if(addvert(sh, t, -1) < 0)
		return (nil, "too large");
	n := sh.n;
	m := array[n] of big;
	val := array[n] of big;
	order := array[n] of int;
	rpar := array[n] of int;
	for(r := 0; r < n; r++){
		m[r] = rooted(sh, r, order, rpar, val);
		if(m[r] == big 0)
			return (nil, "too large");
	}
	# the expression's own number, then the rootings sorted
	out := sys->sprint("matula %bd", m[0]) :: nil;
	for(i = 1; i < n; i++){
		x := m[i];
		for(j := i; j > 0 && m[j-1] > x; j--)
			m[j] = m[j-1];
		m[j] = x;
	}
	nd := 1;
	for(i = 1; i < n; i++)
		if(m[i] != m[i-1])
			nd++;
	out = sys->sprint("rootings %d", nd) :: sys->sprint("free %bd", m[0]) :: out;
	return (rev(out), nil);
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
		out = sys->sprint("%d %s", v[n].sti, v[n].text()) :: out;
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
		return (sys->sprint("%d %s", a.sti, a.text()) :: nil, nil);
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

# the atoms that no link holds, which imply the rest, and then the
# values.  written back, they rebuild the space.
Space.dump(sp: self ref Space): list of string
{
	out: list of string;	# latest first
	for(i := 0; i < sp.natoms; i++)
		if(sp.atoms[i].nin == 0)
			out = sp.atoms[i].text() :: out;
	for(i = 0; i < sp.natoms; i++)
		out = addvalues(sp.atoms[i], out);
	return rev(out);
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
		a := c.sp.addterm(t);
		if(!t.isnode && t.kind == Tsetvalue)
			out = a.settext(c.sp.findterm(t.kids[1])) :: out;
		else
			out = a.text() :: out;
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
		if(hasprefix(s, "shape") && (len s == 5 || s[5] == ' ' || s[5] == '\t'))
			(out, e) = shapereq(s[5:]);
		else{
			(t, i) := parse(s, 0);
			if(t == nil || skipws(s, i) != len s)
				e = Esyntax;
			else
				(out, e) = c.sp.query(t);
		}
	Ftln =>
		(out, e) = c.sp.tln(s);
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
		c.reply = array of byte "opencog inferno 2\n";
	Fatoms =>
		c.reply = join(sp.dump());
	Ftln =>
		c.reply = join(sp.rules());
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
