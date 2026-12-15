import os
from itertools import combinations_with_replacement
SUFFIX='.exe' if os.name=='nt' else ''
from pathlib import Path
import subprocess
ROOT=Path(__file__).resolve().parent
NREG=48
MAX_INSTRUCTIONS=4096
OPS={'+':lambda x,y:x+y, '-':lambda x,y:x-y, '*':lambda x,y:x*y, '/':lambda x,y:x//y}

def program_to_steps(puzzle, program):
    """Replay a valid program and return its value list, without dead values."""
    start = puzzle["start"]
    regs = list(start) + [None] * (NREG - len(start))
    known = set(start)
    defs, order = {}, []
    for op, i, j, d in program:
        a, b = regs[i], regs[j]
        res = OPS[op](a, b)
        regs[d] = res
        if res not in known:
            known.add(res)
            defs[res] = (op, a, b)
            order.append(res)
    needed = set(puzzle["targets"]) - set(start)
    keep = []
    for v in reversed(order):
        if v in needed:
            op, a, b = defs[v]
            keep.append((v, op, a, b))
            needed.add(a)
            needed.add(b)
    keep.reverse()
    return keep

def steps_to_program(puzzle, steps):
    """Assign registers to a value list. Returns None if it needs more than 48."""
    start = puzzle["start"]
    last_use = {}
    for i, (v, op, a, b) in enumerate(steps):
        last_use[a] = i
        last_use[b] = i
    reg, free = {}, []
    for r in range(NREG - 1, len(start) - 1, -1):
        free.append(r)
    for r, v in enumerate(start):
        if v in reg or v not in last_use:
            free.append(r)
        else:
            reg[v] = r
    program = []
    for i, (v, op, a, b) in enumerate(steps):
        if a not in reg or b not in reg:
            return None
        ra, rb = reg[a], reg[b]
        for x in {a, b}:
            if last_use[x] == i:
                free.append(reg.pop(x))
        if not free:
            return None
        rd = free.pop()
        program.append([op, ra, rb, rd])
        if v in last_use:
            reg[v] = rd
        else:
            free.append(rd)
    return program

def steps_to_text(puzzle, steps):
    """Input format of the lns binary."""
    start = list(dict.fromkeys(puzzle["start"]))
    targets = sorted(set(puzzle["targets"]))
    lines = [
        str(puzzle["limit"]),
        " ".join(map(str, [len(start)] + start)),
        " ".join(map(str, [len(targets)] + targets)),
        str(len(steps)),
    ]
    lines += [f"{v} {op} {a} {b}" for v, op, a, b in steps]
    return "\n".join(lines) + "\n"

def text_to_steps(text):
    """Output format of the lns binary: a count, then 'value op a b' lines."""
    lines = text.split("\n")
    n = int(lines[0])
    steps = []
    for line in lines[1:1 + n]:
        v, op, a, b = line.split()
        steps.append((int(v), op, int(a), int(b)))
    return steps

def check_program(puzzle, program):
    """Replay one program. Returns an error message, or None if valid."""
    if not isinstance(program, list):
        return "program is not a JSON array"
    if len(program) > MAX_INSTRUCTIONS:
        return f"{len(program)} instructions > {MAX_INSTRUCTIONS}"
    n = puzzle["registers"]
    limit = puzzle["limit"]
    regs = [None] * n
    for k, v in enumerate(puzzle["start"]):
        regs[k] = v
    remaining = set(puzzle["targets"]) - {v for v in regs if v is not None}
    for step, ins in enumerate(program, 1):
        if not (isinstance(ins, list) and len(ins) == 4):
            return f"step {step}: instruction must have 4 elements"
        op, i, j, d = ins
        if op not in OPS:
            return f"step {step}: bad operator {op!r}"
        for r in (i, j, d):
            if type(r) is not int or not 0 <= r < n:
                return f"step {step}: bad register {r!r}"
        a, b = regs[i], regs[j]
        if a is None or b is None:
            return f"step {step}: reads an undefined register"
        if op == "+":
            res = a + b
        elif op == "-":
            if a <= b:
                return f"step {step}: {a} - {b} is not positive"
            res = a - b
        elif op == "*":
            res = a * b
        else:
            if a % b:
                return f"step {step}: {a} / {b} is not exact"
            res = a // b
        if res > limit:
            return f"step {step}: {res} exceeds value_limit {limit}"
        regs[d] = res
        remaining.discard(res)
    if remaining:
        return f"{len(remaining)} targets never produced, e.g. {min(remaining)}"
    return None

def verify(p,steps):
    seen=set(p['start'])
    for v,op,x,y in steps:
        assert x in seen and y in seen and v not in seen
        assert 0<v<=p['limit'] and OPS[op](x,y)==v and (op!='/' or x%y==0)
        seen.add(v)
    assert set(p['targets'])<=seen

def cmd(name,options,data):
    return subprocess.run([str(ROOT/'bin'/(name+SUFFIX)),*map(str,options)],input=data,text=True,capture_output=True,check=True)

def assign(p,steps):
    prog=steps_to_program(p,steps)
    if prog is None:
        r=subprocess.run([str(ROOT/'bin'/('reschedule'+SUFFIX)),'1','30000','48'],input=steps_to_text(p,steps),text=True,capture_output=True)
        if r.returncode==2:return None
        r.check_returncode()
        prog=steps_to_program(p,text_to_steps(r.stdout))
    if prog is not None:
        assert len(prog)==len(steps) and not check_program(p,prog)
    return prog

def rematerialize(p,steps):
    # Protect starts. Evict the computed value used farthest in the future.
    # If that value is needed later, replay its recipe before the next use.
    from bisect import bisect_right
    defs={v:(op,x,y) for v,op,x,y in steps}
    uses={}
    for i,(v,op,x,y) in enumerate(steps):
        for a in (x,y):uses.setdefault(a,[]).append(i)
    reg={x:i for i,x in enumerate(p['start'])}
    free=list(range(len(p['start']),48))
    prog=[];fixed=set(reg)
    def future(v):
        idx=uses.get(v,[])
        k=bisect_right(idx,i)
        return idx[k] if k<len(idx) else len(steps)
    def ensure(v,locked):
        if v in reg:return
        op,x,y=defs[v]
        ensure(x,locked);ensure(y,locked|{x})
        a,b=reg[x],reg[y]
        if free:dst=free.pop()
        else:
            victim=max((x for x in reg if x not in fixed and x not in locked),key=future)
            dst=reg.pop(victim)
        prog.append([op,a,b,dst]);reg[v]=dst
    for i,(v,*_) in enumerate(steps):ensure(v,set())
    if len(prog)>4096:return None
    assert not check_program(p,prog)
    return prog

def near(t,x):
    return (t+x//2)//x

def roots(T):
    return list(map(int,cmd('gridtri',[],' '.join(map(str,[len(T),*T]))).stdout.split()))

def model(p,R,mode):
    needs=set();ops=[]
    for t in sorted(p['targets']):
        if mode==0:break
        choices=[]
        for x,y in combinations_with_replacement(R,2):
            z=x*y;m=near(t,z);d=t-m*z
            if m and m*z<=p['limit'] and abs(d)<=min(z/512,20000*m):
                choices.append(((abs(d)+1)*m,x,y,m,d))
        if not choices:continue
        _,x,y,m,d=min(choices)
        needs.update([x,y])
        ops.append((x*y,'*',x,y))
        if m>1:
            needs.add(m);ops.append((x*y*m,'*',x*y,m))
        if d:
            needs.add(abs(d));ops.append((t,'+' if d>0 else '-',m*x*y,abs(d)))
    if not mode:needs.update(R)
    return needs,ops

def build(p,R,mode,budget=9,order=1,seed=628):
    goals,ops=model(p,R,mode)
    data=steps_to_text(p,[])+'\n'+' '.join(map(str,[len(goals),*sorted(goals),len(ops)]))+'\n'+''.join('%d %s %d %d\n'%s for s in ops)
    r=cmd('gridchain',[budget,5,156,1,seed,1,order],data)
    st=text_to_steps(r.stdout);verify(p,st)
    return st
