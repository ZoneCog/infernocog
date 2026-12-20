#
# opencog for Inferno: a small AtomSpace with pattern matching,
# PLN-style inference and ECAN-style attention.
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
	Fctl, Fatoms, Fquery, Fpln, Fecan, Fstats, Nfile: con iota;

	Tv: adt {
		s:	real;	# strength
		c:	real;	# confidence; 0 means no evidence

		isdefault:	fn(tv: self Tv): int;
	};

	Atom: adt {
		id:	int;
		kind:	string;		# its type: Concept, Inheritance, ...
		name:	string;
		isnode:	int;
		out:	cyclic array of ref Atom;
		in:	cyclic list of ref Atom;	# links that hold this atom
		nin:	int;
		tv:	Tv;
		sti:	int;

		text:	fn(a: self ref Atom, withtv: int): string;
	};

	# a parsed expression, not (yet) in any space
	Term: adt {
		kind:	string;
		name:	string;
		isnode:	int;
		kids:	cyclic array of ref Term;
		hastv:	int;
		tv:	Tv;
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
		pln:	fn(sp: self ref Space, req: string): (list of string, string);
		ecan:	fn(sp: self ref Space, req: string): (list of string, string);
		focus:	fn(sp: self ref Space, n: int): list of string;
		dump:	fn(sp: self ref Space): list of string;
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
	deduction:	fn(ab, bc, b, c: Tv): Tv;
	modusponens:	fn(a, ab: Tv): Tv;
	revision:	fn(a, b: Tv): Tv;
};
