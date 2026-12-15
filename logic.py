from collections import Counter
from itertools import combinations_with_replacement
from threading import Timer
from pysat.solvers import Glucose4
from pysat.card import CardEnc
from engine import SUFFIX,ROOT,program_to_steps,steps_to_program,steps_to_text,text_to_steps,verify,check_program
import subprocess

def regroup(steps, start, limit, targets):
    """Alternative two-instruction subtrees with the same three leaves."""
    known = set(start) | {v for v, *_ in steps}
    orig = {v: (a,b) for v, _, a, b in steps}
    uses = Counter(x for v,_,a,b in steps for x in {a,b})
    def outcomes(x,y):
        x,y = sorted((x,y))
        r = {x+y, y-x, x*y}
        if y % x == 0:
            r.add(y//x)
        return {z for z in r if 0 < z <= limit}
    supports = Counter()
    for v, _, a, b in steps:
        for u, z in [(a,b), (b,a)]:
            if u not in orig or u==z:
                continue
            x,y=orig[u]
            for other, leaf in [(x,y),(y,x)]:
                for h in outcomes(z,other) - known:
                    if v in outcomes(h,leaf):
                        supports[h] += 3 if uses[u]==1 and u not in targets else 1
    return supports

def bridges(pool, start, limit, count):
    """Numbers absent from the program with several distinct operand pairs.
    Generate by forward evaluation. A pair counts once per result.
    """
    existing = pool | set(start)
    counts = Counter()
    for x, y in combinations_with_replacement(sorted(existing), 2):
        outputs = {x+y, y-x, x*y}
        if y % x == 0:
            outputs.add(y//x)
        for z in outputs:
            if 0 < z <= limit and z not in existing:
                counts[z] += 1
    return {v for v, hits in sorted(counts.items(), key=lambda kv: (-kv[1], kv[0]))[:count] if hits >= 2}

def recipes(start, pool):
    # All unordered operand pairs. Division and subtraction use larger first.
    vals = sorted(start | pool)
    table = {v: [] for v in sorted(pool)}
    for i, x in enumerate(vals):
        for y in vals[:i+1]:
            for v, op in ((x+y, "+"), (x-y, "-"), (x*y, "*"), (x//y if x%y == 0 else 0, "/")):
                if v in table and v != x and v != y:
                    table[v].append((op, x, y))
    return table

def reduce_pool(table, start, targets):
    # Must[v] contains all values that every acyclic derivation of v uses.
    # Initializing from the full set gives the greatest fixed point.
    bit = {v: 1 << i for i, v in enumerate(table)}
    all_bits = (1 << len(bit)) - 1
    must = {v: 0 for v in start}
    must.update(dict.fromkeys(table, all_bits))
    while True:
        changed = False
        for v, row in table.items():
            m = all_bits
            for _, a, b in row:
                m &= must[a] | must[b]
            m |= bit[v]
            if m != must[v]:
                must[v] = m
                changed = True
        if not changed:
            break
    required = 0
    for v in targets:
        required |= must[v]
    hard = {v for v in table if required & bit[v]}
    # A recipe needing its own result through either operand is unusable.
    todo = list(targets - start)
    used = {}
    while todo:
        v = todo.pop()
        if v in used:
            continue
        row = [r for r in table[v] if not ((must[r[1]] | must[r[2]]) & bit[v])]
        used[v] = row
        for _, a, b in row:
            for x in (a, b):
                if x not in start and x not in used:
                    todo.append(x)
    return used, hard

def schedule(p, steps, iters):
    prog = steps_to_program(p, steps)
    if prog is None and iters:
        r = subprocess.run([str(ROOT/"bin"/("reschedule"+SUFFIX)), "1", str(iters), str(p["registers"])],
                           input=steps_to_text(p, steps), text=True, capture_output=True, check=False)
        if r.returncode == 0:
            prog = steps_to_program(p, text_to_steps(r.stdout))
        elif r.returncode != 2:
            raise RuntimeError(r.stderr)
    if prog is not None:
        err = check_program(p, prog)
        if err:
            raise ValueError(err)
    return prog

def optimize(start,goals,old,extra,seconds):
    tab,hard=reduce_pool(recipes(start,old|extra),start,goals)
    k=len(old)-1-len(hard)
    if k<0:return None,0
    idx={v:i for i,v in enumerate(tab,1)}
    opt=[idx[v] for v in tab if v not in hard]
    clauses=[[idx[v]] for v in hard]
    top=len(idx);rules={}
    for v,row in tab.items():
        picks=[]
        for op,a,b in row:
            top+=1;picks.append(top);clauses.append([-top,idx[v]])
            for x in {a,b}-start:clauses.append([-top,idx[x]])
        rules[v]=picks
        clauses.append([-idx[v]]+picks)
    if len(opt)<=k:return None,0
    clauses.extend(CardEnc.atmost(opt,bound=k,top_id=top).clauses)
    loops=0
    with Glucose4(bootstrap_with=clauses) as sat:
        sat.set_phases([i if v in old else -i for v,i in idx.items()])
        timer=Timer(seconds,sat.interrupt);timer.start()
        try:
            while loops<300 and sat.solve_limited(expect_interrupt=True):
                yes=set(sat.get_model())
                left={v for v,i in idx.items() if i in yes}
                known=start.copy();out=[]
                while left:
                    before=len(left)
                    for v in sorted(left):
                        for op,a,b in tab[v]:
                            if a in known and b in known:
                                out.append((v,op,a,b));known.add(v);left.remove(v);break
                    if len(left)==before:break
                if goals<=known:
                    assert len(out)<len(old)
                    return out,loops
                # The first value derived in this blocked set must have both
                # operands outside it. A required goal is in the set.
                exits=[r for v in left for r,(_,a,b) in zip(rules[v],tab[v]) if a not in left and b not in left]
                sat.add_clause(exits);loops+=1
                # A compact cycle provides a stronger cut than the entire
                # unreachable set. Ground at least one member from outside.
                nxt={}
                for v in left:
                    for r,(_,a,b) in zip(rules[v],tab[v]):
                        if r in yes:
                            nxt[v]=a if a in left else b
                            break
                visited=set()
                for startv in left:
                    if startv in visited:continue
                    trace={};v=startv
                    while v not in visited:
                        trace[v]=len(trace);visited.add(v);v=nxt[v]
                    if v not in trace:continue
                    cycle=set(list(trace)[trace[v]:])
                    outlinks=[r for u in cycle for r,(_,a,b) in zip(rules[u],tab[u]) if a not in cycle and b not in cycle]
                    for u in cycle:sat.add_clause([-idx[u],*outlinks])
        finally:
            timer.cancel();timer.join()
    return None,loops

def run(data):
    key,p,base,counts,seconds=data
    best=base;total=0;wins=0
    for offset,size in [(0,55),(10,96),(0,155),(0,320)]:
        st=program_to_steps(p,best)
        if offset>=len(st)-8:continue
        prefix=st[:offset];mid=st[offset:offset+size];suffix=st[offset+size:]
        start=set(p['start'])|{s[0] for s in prefix}
        old={s[0] for s in mid}
        goals=old&(set(p['targets'])|{x for _,_,a,b in suffix for x in (a,b)})
        if len(goals)>=len(old):continue
        banned=start|{s[0] for s in st}
        choices=[v for v in counts if v not in banned and v<=10**8]
        opts=set(choices[:10])
        bridge=bridges(old,start,p['limit'],12)
        support=regroup(mid,list(start),p['limit'],goals)
        opts|=bridge|{x for x,n in support.most_common(15)}
        opts-=banned
        out,loops=optimize(start,goals,old,opts,seconds)
        total+=loops
        if out is None:continue
        seq=prefix+out+suffix;verify(p,seq)
        prog=schedule(p,seq,60000)
        if prog and len(prog)<len(best):
            assert not check_program(p,prog)
            best=prog;wins+=1
    return (key,len(base),len(best),total,wins),best
