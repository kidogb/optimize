"""Optimize arithmetic programs over positive integers."""
import argparse,json,sys
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
from engine import (check_program,program_to_steps,verify,assign,rematerialize,
                    build,roots,cmd,steps_to_text,text_to_steps)

def validate(p,v):
    err=check_program(p,v)
    if err:raise ValueError(err)

def solve(p,args):
    p['registers']=48
    start=p['start'];targets=p['targets'];limit=p['limit']
    if not (type(limit)==int and 2<=limit<=10**18 and 1<=len(start)<=48
            and 1<=len(targets)<=32 and all(type(x)==int and 1<=x<=limit for x in start+targets)):
        raise ValueError('Invalid input dimensions or values')
    best=p.get('program')
    if best is not None:validate(p,best)
    if args.check:
        if best is None:raise ValueError('Missing program')
        return p
    if set(targets)<=set(start):best=[]
    if best is None:
        if len(start)>12:raise ValueError('Construction supports up to 12 initial numbers')
        plans=[build(p,[],0)]
        if len(targets)>=6 and min(targets)<10**13:
            factors=roots(sorted(targets))
            if factors:plans.append(build(p,factors,1,-5))
        for st in plans:
            v=assign(p,st) or rematerialize(p,st)
            if v is not None and (best is None or len(v)<len(best)):best=v
        if best is None:raise ValueError('No feasible program found')
    for i in range(args.rounds):
        if not best:break
        st=program_to_steps(p,best)
        lines=cmd('modrotate',[731001+7919*i,16],steps_to_text(p,st)).stdout.splitlines()
        paths=[];j=0
        while j<len(lines):
            n=int(lines[j]);paths.append(text_to_steps('\n'.join(lines[j:j+n+1])));j+=n+1
        for path in reversed(paths):
            verify(p,path)
            v=assign(p,path)
            if v is not None and len(v)<len(best):
                best=v;st=path;break
        if args.seconds and len(st)>5:
            path=text_to_steps(cmd('lns_cap',[args.seconds,419+i],steps_to_text(p,st)).stdout)
            verify(p,path)
            if len(path)<len(best):
                v=assign(p,path)
                if v is not None:best=v
    if args.sat and best:
        from logic import run
        _,best=run(('case',p,best,[],.12))
    validate(p,best)
    p['program']=best
    return p

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('input',type=Path,nargs='?',default=Path(__file__).with_name('examples.jsonl'))
    ap.add_argument('-o',type=Path)
    ap.add_argument('--jobs',type=int,default=1)
    ap.add_argument('--rounds',type=int,default=1)
    ap.add_argument('--seconds',type=float,default=.08)
    ap.add_argument('--check',action='store_true')
    ap.add_argument('--sat',action='store_true')
    args=ap.parse_args()
    if args.jobs<1 or args.rounds<0 or not 0<=args.seconds<=3600:ap.error('Invalid search parameters')
    if args.o and args.o.resolve()==args.input.resolve():ap.error('Use a separate output file')
    if args.sat and args.jobs>1:ap.error('Use --jobs 1 with --sat')
    rows=[json.loads(s) for s in args.input.read_text(encoding='utf-8-sig').splitlines() if s.strip()]
    if not rows:ap.error('Empty input')
    with ThreadPoolExecutor(args.jobs) as pool:
        results=list(pool.map(lambda p:solve(p,args),rows))
    if not args.check:
        text=''.join(json.dumps(r,separators=(',',':'))+'\n' for r in results)
        if args.o:args.o.write_text(text,encoding='utf-8')
        else:sys.stdout.write(text)
    print('Valid programs:',len(results),'  Operations:',sum(len(r['program']) for r in results),file=sys.stderr)
if __name__=='__main__':main()
