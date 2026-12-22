#include	"u.h"
#include	"../port/lib.h"
#include	"mem.h"
#include	"dat.h"
#include	"fns.h"

/*
 * OpenCog Kernel-based AGI Operating System
 * Revolutionary approach: cognitive processing as fundamental kernel services
 * Instead of layering cognitive architectures on top of OS, intelligence emerges from the kernel itself
 */

/* Global OpenCog kernel state */
OpenCogKernel opencog_kernel;
Lock opencog_lock;

/* Initialize OpenCog kernel services */
void
opencoginit(void)
{
	lock(&opencog_lock);
	
	/* Initialize global atomspace */
	opencog_kernel.global_space = atomspace_create(1024);
	if(opencog_kernel.global_space == nil)
		panic("opencoginit: failed to create global atomspace");
	
	/* Initialize global pattern matcher */
	opencog_kernel.pm = patternmatcher_create();
	if(opencog_kernel.pm == nil)
		panic("opencoginit: failed to create pattern matcher");
	
	/* Initialize global reasoning engine */
	opencog_kernel.global_reasoner = reasoner_create(opencog_kernel.global_space, opencog_kernel.pm);
	if(opencog_kernel.global_reasoner == nil)
		panic("opencoginit: failed to create reasoning engine");
	
	/* Initialize system goals */
	opencog_kernel.system_goals = goal_create(0, "system_survival", 1.0, 1.0);
	goal_add(opencog_kernel.system_goals, goal_create(1, "resource_optimization", 0.8, 0.9));
	goal_add(opencog_kernel.system_goals, goal_create(2, "distributed_coherence", 0.9, 0.8));
	goal_add(opencog_kernel.system_goals, goal_create(3, "cognitive_efficiency", 0.7, 0.8));
	
	opencog_kernel.cognitive_processes = 0;
	opencog_kernel.total_atoms = 0;
	opencog_kernel.reasoning_cycles = 0;
	opencog_kernel.system_attention = 1.0;
	opencog_kernel.distributed_nodes = 1;
	
	unlock(&opencog_lock);
	
	print("OpenCog kernel initialized: distributed AGI operating system active\n");
}

/* Create atomspace */
AtomSpace*
atomspace_create(int maxatoms)
{
	AtomSpace *as;
	
	as = smalloc(sizeof(AtomSpace));
	as->atoms = smalloc(maxatoms * sizeof(Atom*));
	as->natoms = 0;
	as->maxatoms = maxatoms;
	as->next_id = 1;
	as->parent = nil;
	as->children = nil;
	as->nchildren = 0;
	
	return as;
}

/* Create atom in atomspace */
Atom*
atom_create(AtomSpace *as, int type, char *name)
{
	Atom *atom;
	ulong hash;
	
	if(as == nil || name == nil)
		return nil;
	
	lock(&as->Lock);
	
	atom = smalloc(sizeof(Atom));
	atom->id = as->next_id++;
	atom->type = type;
	atom->name = smalloc(strlen(name) + 1);
	strcpy(atom->name, name);
	
	atom->values = nil;
	atom->outgoing = nil;
	atom->arity = 0;
	
	/* Add to hash table */
	hash = atom->id % as->maxatoms;
	atom->next = as->atoms[hash];
	as->atoms[hash] = atom;
	as->natoms++;
	
	unlock(&as->Lock);
	
	lock(&opencog_lock);
	opencog_kernel.total_atoms++;
	unlock(&opencog_lock);
	
	return atom;
}

/*
 * Set the value stored on atom under key to a copy of the n floats at v.
 * A nil v or n <= 0 removes the value.  Keys are compared by identity.
 */
int
atom_setvalue(Atom *atom, Atom *key, double *v, int n)
{
	CogValue *cv, *new, **l;
	double *nv, *old;
	
	if(atom == nil || key == nil)
		return -1;
	
	if(v == nil || n <= 0) {
		lock(&atom->Lock);
		for(l = &atom->values; (cv = *l) != nil; l = &cv->next) {
			if(cv->key == key) {
				*l = cv->next;
				break;
			}
		}
		unlock(&atom->Lock);
		if(cv != nil) {
			free(cv->v);
			free(cv);
		}
		return 0;
	}
	
	/* allocate outside the lock */
	nv = smalloc(n * sizeof(double));
	memmove(nv, v, n * sizeof(double));
	new = smalloc(sizeof(CogValue));
	old = nil;
	
	lock(&atom->Lock);
	for(cv = atom->values; cv != nil; cv = cv->next)
		if(cv->key == key)
			break;
	if(cv != nil) {
		old = cv->v;
		cv->v = nv;
		cv->n = n;
	} else {
		new->key = key;
		new->n = n;
		new->v = nv;
		new->next = atom->values;
		atom->values = new;
		new = nil;
	}
	unlock(&atom->Lock);
	
	free(old);
	free(new);
	return 0;
}

/*
 * Copy up to max floats of the value stored on atom under key into v.
 * Returns the length of the stored value, 0 if there is none.
 */
int
atom_getvalue(Atom *atom, Atom *key, double *v, int max)
{
	CogValue *cv;
	int n;
	
	if(atom == nil || key == nil)
		return 0;
	
	n = 0;
	lock(&atom->Lock);
	for(cv = atom->values; cv != nil; cv = cv->next) {
		if(cv->key == key) {
			n = cv->n;
			if(v != nil && max > 0)
				memmove(v, cv->v, (n < max ? n : max) * sizeof(double));
			break;
		}
	}
	unlock(&atom->Lock);
	
	return n;
}

/* Free an atom that is no longer in any atomspace, with its values */
void
atom_free(Atom *atom)
{
	CogValue *cv, *next;
	
	if(atom == nil)
		return;
	
	for(cv = atom->values; cv != nil; cv = next) {
		next = cv->next;
		free(cv->v);
		free(cv);
	}
	free(atom->outgoing);
	free(atom->name);
	free(atom);
}

/* Delete every atom in an atomspace */
void
atomspace_clear(AtomSpace *as)
{
	Atom *atom, *next, *list;
	int i, n;
	
	if(as == nil)
		return;
	
	/* unhook all hash chains under the lock, free afterwards */
	list = nil;
	n = 0;
	lock(&as->Lock);
	for(i = 0; i < as->maxatoms; i++) {
		for(atom = as->atoms[i]; atom != nil; atom = next) {
			next = atom->next;
			atom->next = list;
			list = atom;
			n++;
		}
		as->atoms[i] = nil;
	}
	as->natoms = 0;
	as->next_id = 1;
	unlock(&as->Lock);
	
	for(atom = list; atom != nil; atom = next) {
		next = atom->next;
		atom_free(atom);
	}
	
	lock(&opencog_lock);
	opencog_kernel.total_atoms -= n;
	unlock(&opencog_lock);
}

/* Create goal */
Goal*
goal_create(ulong id, char *description, float urgency, float importance)
{
	Goal *goal;
	
	goal = smalloc(sizeof(Goal));
	goal->id = id;
	goal->description = smalloc(strlen(description) + 1);
	strcpy(goal->description, description);
	goal->urgency = urgency;
	goal->importance = importance;
	goal->satisfaction = 0.0;
	goal->target = nil;
	goal->subgoals = nil;
	goal->next = nil;
	goal->created = nsec();
	goal->deadline = 0;
	
	return goal;
}

/* Add subgoal */
void
goal_add(Goal *parent, Goal *subgoal)
{
	if(parent == nil || subgoal == nil)
		return;
	
	lock(&parent->Lock);
	subgoal->next = parent->subgoals;
	parent->subgoals = subgoal;
	unlock(&parent->Lock);
}

/* Create pattern matcher */
PatternMatcher*
patternmatcher_create(void)
{
	PatternMatcher *pm;
	
	pm = smalloc(sizeof(PatternMatcher));
	pm->patterns = nil;
	pm->npatterns = 0;
	pm->similarity = atom_similarity;
	pm->unify = atom_unify;
	
	return pm;
}

/* Create reasoning engine */
ReasoningEngine*
reasoner_create(AtomSpace *as, PatternMatcher *pm)
{
	ReasoningEngine *re;
	
	if(as == nil || pm == nil)
		return nil;
	
	re = smalloc(sizeof(ReasoningEngine));
	re->atomspace = as;
	re->pm = pm;
	re->goals = nil;
	re->inference_steps = 100;
	re->weight_threshold = 0.1;
	re->last_cycle = 0;
	
	return re;
}

/* Create cognitive state for process */
CognitiveState*
cognitive_create(void)
{
	CognitiveState *cs;
	
	cs = smalloc(sizeof(CognitiveState));
	cs->local_space = atomspace_create(256);
	cs->active_goals = nil;
	cs->reasoner = reasoner_create(cs->local_space, opencog_kernel.pm);
	cs->attention_level = 0.5;
	cs->motivation = 0.5;
	cs->context = nil;
	cs->think_time = 0;
	cs->cognitive_load = 0;
	
	lock(&opencog_lock);
	opencog_kernel.cognitive_processes++;
	unlock(&opencog_lock);
	
	return cs;
}

/* Cognitive scheduler - integrates reasoning with process scheduling */
void
cognitive_schedule(void)
{
	Proc *p;
	CognitiveState *cs;
	vlong now = nsec();
	int i;
	
	/* Iterate through all processes and update cognitive states */
	for(i = 0; i < conf.nproc; i++) {
		p = proctab(i);
		if(p->state == Dead || p->cognitive == nil)
			continue;
		
		cs = p->cognitive;
		lock(&cs->Lock);
		
		/* Update attention based on process priority and goals */
		cs->attention_level = (float)p->pri / 100.0;
		if(cs->attention_level > 1.0)
			cs->attention_level = 1.0;
		
		/* Run cognitive processing if process is active */
		if(p->state == Running || p->state == Ready) {
			reasoning_cycle(cs->reasoner);
			cs->think_time += (now - cs->reasoner->last_cycle);
		}
		
		unlock(&cs->Lock);
	}
	
	/* Update global reasoning state */
	lock(&opencog_lock);
	reasoning_cycle(opencog_kernel.global_reasoner);
	opencog_kernel.reasoning_cycles++;
	unlock(&opencog_lock);
}

/* Perform reasoning cycle */
void
reasoning_cycle(ReasoningEngine *re)
{
	vlong now = nsec();
	int i;
	
	if(re == nil)
		return;
	
	lock(&re->Lock);
	
	/* Simple inference cycle: a bounded number of TLN steps */
	for(i = 0; i < re->inference_steps && i < 10; i++)
		tln_step(re);
	
	re->last_cycle = now;
	unlock(&re->Lock);
}

/*
 * Single TLN (Tensor Logic Network) step.
 *
 * In TLN a link type is a relation held as a tensor indexed by atoms and
 * a link carries one weight.  A rule is a tensor equation: a join over the
 * shared indices of its premises, a projection onto the indices of its
 * conclusion, then a step at re->weight_threshold or a sigmoid.
 *
 * This is a stub: no rule is evaluated over the atomspace.  It only moves
 * the single satisfaction weight of each goal towards 0.9.
 */
void
tln_step(ReasoningEngine *re)
{
	Goal *goal;
	
	for(goal = re->goals; goal != nil; goal = goal->next) {
		if(goal->satisfaction < 0.9)
			goal->satisfaction += 0.01;
	}
}

/* Atom similarity function */
float
atom_similarity(Atom *a1, Atom *a2)
{
	if(a1 == nil || a2 == nil)
		return 0.0;
	
	if(a1->type != a2->type)
		return 0.1;
	
	if(strcmp(a1->name, a2->name) == 0)
		return 1.0;
	
	/* Simple string similarity */
	return string_similarity(a1->name, a2->name);
}

/* Atom unification */
int
atom_unify(Atom *pattern, Atom *target, Atom ***bindings)
{
	/* Simplified unification - would be much more complex in full implementation */
	if(pattern == nil || target == nil)
		return 0;
	
	if(pattern->type == target->type && strcmp(pattern->name, target->name) == 0)
		return 1;
	
	return 0;
}

/* String similarity helper */
float
string_similarity(char *s1, char *s2)
{
	int len1, len2, i, j, common = 0;
	
	if(s1 == nil || s2 == nil)
		return 0.0;
	
	len1 = strlen(s1);
	len2 = strlen(s2);
	
	if(len1 == 0 && len2 == 0)
		return 1.0;
	
	/* Simple character overlap */
	for(i = 0; i < len1; i++) {
		for(j = 0; j < len2; j++) {
			if(s1[i] == s2[j]) {
				common++;
				break;
			}
		}
	}
	
	return (float)(2 * common) / (len1 + len2);
}

/* Get OpenCog kernel statistics */
void
opencog_stats(void)
{
	lock(&opencog_lock);
	print("OpenCog Kernel Statistics:\n");
	print("  Cognitive processes: %d\n", opencog_kernel.cognitive_processes);
	print("  Total atoms: %lld\n", opencog_kernel.total_atoms);
	print("  Reasoning cycles: %lld\n", opencog_kernel.reasoning_cycles);
	print("  System attention: %.2f\n", opencog_kernel.system_attention);
	print("  Distributed nodes: %d\n", opencog_kernel.distributed_nodes);
	unlock(&opencog_lock);
}

/* Initialize cognitive state for new process */
void
proc_cognitive_init(Proc *p)
{
	if(p == nil)
		return;
	
	p->cognitive = cognitive_create();
	
	/* Add basic goals for the process */
	if(p->cognitive != nil && p->cognitive->reasoner != nil) {
		Goal *survival = goal_create(p->pid * 1000, "process_survival", 1.0, 1.0);
		Goal *efficiency = goal_create(p->pid * 1000 + 1, "resource_efficiency", 0.7, 0.8);
		
		p->cognitive->reasoner->goals = survival;
		goal_add(survival, efficiency);
	}
}

/* Clean up cognitive state when process exits */
void
proc_cognitive_cleanup(Proc *p)
{
	CognitiveState *cs;
	
	if(p == nil || p->cognitive == nil)
		return;
	
	cs = p->cognitive;
	
	/* TODO: Clean up atomspace, goals, etc. */
	lock(&opencog_lock);
	opencog_kernel.cognitive_processes--;
	unlock(&opencog_lock);
	
	free(cs);
	p->cognitive = nil;
}