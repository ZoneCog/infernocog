#
# opencog for Inferno: a small AtomSpace with pattern matching,
# tensor-logic inference and ECAN-style attention.
#
# cogfs(4) serves a Space as files; the same files, requests and
# replies are implemented in C for Plan 9 (cogplan9: sys/src/cmd/opencog).
#
Opencog: module
{
	PATH:	con "/dis/lib/opencog.dis";

	Funds:	con 10000;	# total attention in circulation
	Focus:	con 10;		# default size of attentional focus
	Maxvar:	con 32;

	# files served; also the kinds of conversation
	Fctl, Fatoms, Fquery, Ftln, Fecan, Fstats, Nfile: con iota;

	# a value of an atom: numbers kept under a key, which is an atom
	Val: adt {
		key:	cyclic ref Atom;
		v:	array of real;
	};

	Atom: adt {
		id:	int;
		kind:	string;		# its type: Concept, Inheritance, ...
		name:	string;
		isnode:	int;
		out:	cyclic array of ref Atom;
		in:	cyclic list of ref Atom;	# links that hold this atom
		nin:	int;
		hasvar:	int;		# is or holds a Variable: a pattern, not a fact
		vals:	cyclic list of ref Val;	# in the order their keys were first set
		sti:	int;

		text:	fn(a: self ref Atom): string;
		settext:	fn(a: self ref Atom, key: ref Atom): string;
		value:	fn(a: self ref Atom, key: ref Atom): ref Val;
		setvalue:	fn(a: self ref Atom, key: ref Atom, v: array of real);
	};

	# a parsed expression, not (yet) in any space.
	# (FloatValue n ...) is not an atom: it has numbers and isval set.
	Term: adt {
		kind:	string;
		name:	string;
		isnode:	int;
		kids:	cyclic array of ref Term;
		isval:	int;
		num:	array of real;
	};

	Space: adt {
		atoms:	array of ref Atom;	# in order of creation; id is the index
		natoms:	int;
		hash:	array of list of ref Atom;
		funds:	int;

		new:	fn(): ref Space;
		clear:	fn(sp: self ref Space);
		addnode:	fn(sp: self ref Space, kind, name: string): ref Atom;
		addlink:	fn(sp: self ref Space, kind: string, out: array of ref Atom): ref Atom;
		findnode:	fn(sp: self ref Space, kind, name: string): ref Atom;
		findlink:	fn(sp: self ref Space, kind: string, out: array of ref Atom): ref Atom;
		addterm:	fn(sp: self ref Space, t: ref Term): ref Atom;
		findterm:	fn(sp: self ref Space, t: ref Term): ref Atom;

		# each returns the lines of its reply, or an error
		query:	fn(sp: self ref Space, t: ref Term): (list of string, string);
		tln:	fn(sp: self ref Space, req: string): (list of string, string);
		ecan:	fn(sp: self ref Space, req: string): (list of string, string);
		focus:	fn(sp: self ref Space, n: int): list of string;
		dump:	fn(sp: self ref Space): list of string;
		rules:	fn(sp: self ref Space): list of string;
		weight:	fn(sp: self ref Space, a: ref Atom): array of real;
		totalsti:	fn(sp: self ref Space): int;
	};

	# state of one open file
	Conv: adt {
		sp:	ref Space;
		file:	int;
		replied:	int;		# reply is valid
		partial:	array of byte;	# tail of a write that split a character
		pend:	string;		# unparsed tail of what was written to atoms
		reply:	array of byte;

		new:	fn(sp: ref Space, file: int): ref Conv;
		write:	fn(c: self ref Conv, data: array of byte): string;
		read:	fn(c: self ref Conv): array of byte;
	};

	init:	fn();
	filename:	fn(file: int): string;
	parse:	fn(s: string, i: int): (ref Term, int);
};
