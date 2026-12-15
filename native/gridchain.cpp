// Reuse the palette dictionary scoring and Builder. The chain planner below
// orders its beam levels by actual operation count, including signed offsets.
// Standalone constructor. The input contains starts and goals, never a program.
#define main legacy_build_main
#include "build.cpp"
#undef main
#include <numeric>
static void append(Builder& b,u64 v){
    if(b.pset.count(v))return;
    auto r=b.d1.at(v);
    b.add(v,r.op,r.a,r.b,false);
}
static double quality(u64 t,u64 m,u64 d){
    if(m<2||m>65536||t<=m)return 0;
    u64 r=t%m,q=d%m;
    if(!(d<t && r==q) && !(t+d<=LIMIT && (r+q)%m==0))return 0;
    return log2(double(m))/(d?2.0:1.0);
}
// Score one-operation dictionary additions by marginal gain over all targets.
// Each candidate can be used both as a radix and as a signed remainder.
static void dictionary(Builder &b,int budget,double noise){
    vector<double> covered(targets.size(),0);
    for(int j=0;j<budget;j++){
        vector<u64> small;
        for(u64 a:b.P)if(a<=65536)small.push_back(a);
        for(size_t i=0;i<targets.size();i++){
            for(u64 m:small){
                covered[i]=max(covered[i],quality(targets[i],m,0));
                for(u64 d:small)covered[i]=max(covered[i],quality(targets[i],m,d));
            }
        }
        vector<u64> opts;
        for(auto &it:b.d1)if(it.first<=65536)opts.push_back(it.first);
        sort(opts.begin(),opts.end());
        double best=-1;u64 winner=0;
        for(u64 v:opts){
            double score=0;int support=0;
            for(size_t i=0;i<targets.size();i++){
                u64 t=targets[i];
                double gain=quality(t,v,0);
                if(gain==0)for(u64 d:small)if((gain=quality(t,v,d))>0)break;
                for(u64 m:small)gain=max(gain,quality(t,m,v));
                if(gain>covered[i]){score+=min(5.,gain-covered[i]);support++;}
                if(t==v)score+=5;
            }
            score+=0.4*support+noise*runi();
            if(score>best){best=score;winner=v;}
        }
        if(!winner||best<0.45)break;
        append(b,winner);
    }
}
static void binary(Builder& b,u64 t){
    if(b.pset.count(t))return;
    if(b.d1.count(t)){append(b,t);return;}
    u64 a=t/2;
    binary(b,a);b.add(2*a,'+',a,a,false);
    if(t%2)b.add(t,'+',2*a,1,false);
}

#include <array>
using U=u64;
struct Link {U x;int prev;array<Step,3> ops;int cost;double priority;};
struct Residues {
 U m;vector<U> table;
 size_t slot(U r) const {
    size_t mask=table.size()-1;
    size_t i=(r^(r>>17))&mask;
    while(table[i]&&table[i]%m!=r)i=(i+1)&mask;
    return i;
 }
};
static long long examined=0,swapsMade=0,paidExtra=0;
static int policy=1;
static vector<Step> all;
static unordered_set<U> known;
// Compute actual peak and congestion in the proposed topological order.
// A destination can overwrite an input at its last use.
static pair<int,double> pressure(const vector<Step>& plan){
 unordered_set<U> needed;
 int peak=0; double congestion=0;
 auto back=[&](const Step& s){
    needed.erase(s.v);
    int count=int(needed.size())+1;
    peak=max(peak,count);
    double risk=max(0,count-38);
    congestion+=risk*risk;
    needed.insert(s.a);needed.insert(s.b);
 };
 for(auto i=plan.rbegin();i!=plan.rend();++i)back(*i);
 for(auto i=all.rbegin();i!=all.rend();++i)back(*i);
 return {peak,congestion};
}
static vector<Residues> makeIndex(Builder &b,U target,int mode){
 vector<Residues> mod;
 if(mode)for(U m:b.P)if(m>=512&&m<(1ULL<<32)){
    mod.push_back({m,{}});
    auto& mp=mod.back();size_t cap=32;
    while(cap<b.d1.size()*2)cap*=2;
    mp.table.assign(cap,0);
    for(auto &kv:b.d1){
        U d=kv.first;if(d>=target)continue;
        U& cell=mp.table[mp.slot(d%m)];
        if(!cell||d<cell)cell=d;
    }
 }
 return mod;
}
static bool radix(Builder &b,U target,int width,vector<Step>& result,const vector<Residues>& mod){
 int mode=1;
 vector<Link> tree={{target,-1,{},0,0}};
 vector<vector<int>> levels(45);levels[0].push_back(0);
 unordered_map<U,int> dist={{target,0}};
 int best=44,hit=-1;vector<pair<int,int>> options;
 for(int cost=0;cost<min(44,best+policy);cost++){
    auto &q=levels[cost];
    int size=min(width,int(q.size()));
    partial_sort(q.begin(),q.begin()+size,q.end(),[&](int i,int j){return tree[i].priority<tree[j].priority;});
    for(int z=0;z<size;z++){
        int idx=q[z];U v=tree[idx].x;
        if(dist.at(v)<cost)continue;
        auto step=[&](U x,Step a,Step second=Step{},Step third=Step{}){
            int c=cost+1+int(second.v!=0)+int(third.v!=0);
            if(!x||x>LIMIT||c>=min(44,best+policy+1)||x==v)return;
            auto it=dist.find(x);if(it!=dist.end()&&it->second<=c)return;
            dist[x]=c;
            int j=tree.size();
            bool free=b.pset.count(x),easy=b.d1.count(x);
            if(free||easy){
                int full=c+int(!free);
                if(full<44 && (full<best || (full<=best+policy&&options.size()<140))){
                    if(full<best){best=full;hit=j;}
                    options.push_back({j,full});
                    tree.push_back({x,idx,{a,second,third},c,0});
                }
                return;
            }
            if(c+2>best+policy)return;
            double score=log2(double(x))-0.42*min(16,__builtin_ctzll(x))+runi()*1.3;
            tree.push_back({x,idx,{a,second,third},c,score});levels[c].push_back(j);
        };
        for(U s:b.P){
            if(s>1&&v%s==0)step(v/s,{v,'*',v/s,s});
            if(v>s)step(v-s,{v,'+',v-s,s});
            if(v+s<=LIMIT)step(v+s,{v,'-',v+s,s});
            if(s>v)step(s-v,{v,'-',s,s-v});
            if(s>v&&s%v==0)step(s/v,{v,'/',s,s/v});
            if(u128(s)*v<=LIMIT)step(v*s,{v,'/',v*s,s});
        }
        if(cost+2>best+policy)continue;
        for(U m:b.P)if(m>1&&m<v&&(mode?m<(1ULL<<32):m<4096)){
            for(U d:b.P){
                if(d<v&&(v-d)%m==0)step((v-d)/m,{v-d,'*',(v-d)/m,m},{v,'+',v-d,d});
                if(v+d<=LIMIT&&(v+d)%m==0)step((v+d)/m,{v+d,'*',(v+d)/m,m},{v,'-',v+d,d});
            }
        }
        if(cost+3>best+policy)continue;
        for(auto &r:mod){
            U m=r.m;
            for(int sign:{1,-1}){
                U residue=sign==1?v%m:(m-v%m)%m;
                U d=r.table[r.slot(residue)];if(!d)continue;
                if((sign==1&&d>=v)||(sign==-1&&d+v>LIMIT))continue;
                U prod=sign==1?v-d:v+d,x=prod/m;
                auto op=b.d1.at(d);
                step(x,{d,op.op,op.a,op.b},{prod,'*',x,m},{v,sign==1?'+':'-',prod,d});
            }
        }
    }
 }
 if(hit<0)return false;
 double low=1e100;
 int pick=-1,delta=0;
 for(auto [id,full]:options){
    if(full>best+policy)continue;
    vector<Step> path;
    U x=tree[id].x;
    if(!b.pset.count(x)){auto s=b.d1.at(x);path.push_back({x,s.op,s.a,s.b});}
    for(int j=id;j>0;j=tree[j].prev)
      for(auto s:tree[j].ops)if(s.v)path.push_back(s);
    if(int(path.size())!=full)abort();
    vector<Step> fresh;
    for(auto s:path)if(!known.count(s.v)&&none_of(fresh.begin(),fresh.end(),[&](auto a){return a.v==s.v;}))fresh.push_back(s);
    auto [pk,congestion]=pressure(fresh);
    ++examined;
    double score=fresh.size()+1.35*max(0,pk-47)+0.055*pk+0.0013*congestion;
    if(score<low){low=score;result=std::move(fresh);pick=id;delta=full-best;}
 }
 swapsMade+=pick!=hit;paidExtra+=delta;
 return pick>=0;
}


// Re-evaluate after every target. Score residuals in approximate bits
// plus a charge per instruction. No random numbers consumed by ranking.
static double estimate(const Builder& b,U t){
 if(b.d1.count(t))return 1;
 double price=log2(double(t))+5;
 auto test=[&](U x,int n){
    if(!x||x>LIMIT)return;
    if(b.pset.count(x)){price=min(price,double(n));return;}
    if(b.d1.count(x)){price=min(price,double(n+1));return;}
    price=min(price,log2(double(x))+5*n-.3*min(12,__builtin_ctzll(x)));
 };
 for(U a:b.P){
    if(t>a)test(t-a,1);
    if(a>t)test(a-t,1);
    test(t+a,1);
    if(a>1&&t%a==0)test(t/a,1);
    if(a>t&&a%t==0)test(a/t,1);
 }
 if(price<=2)return price;
 for(U m:b.P)if(m>=32&&m<t){
    for(U d:b.P){
        if(d<t&&(t-d)%m==0)test((t-d)/m,2);
        if(t+d<=LIMIT&&(t+d)%m==0)test((t+d)/m,2);
    }
 }
 return price;
}
// Build any target reachable immediately. Score a missing intermediate by
// how many independent goals it would unlock in one more operation.
static void bridges(Builder& b,const vector<U>& goals,int trials){
 vector<Step> chosen;double low=1e90;
 for(int trial=0;trial<trials;trial++){
    Builder a=b;vector<U> todo=goals;
    while(!todo.empty()){
        bool changed=false;
        for(auto t:todo)if(a.d1.count(t)){append(a,t);changed=true;}
        todo.erase(remove_if(todo.begin(),todo.end(),[&](U v){return a.pset.count(v);}),todo.end());
        if(changed)continue;
        unordered_map<U,pair<int,U>> freq;
        for(U t:todo){
            auto give=[&](U v){
                if(!v||v>LIMIT||!a.d1.count(v))return;
                auto& f=freq[v];
                if(f.second!=t){f.first++;f.second=t;}
            };
            for(U x:a.P){
                if(t>x)give(t-x);
                give(x+t);
                if(x>t)give(x-t);
                if(x%t==0)give(x/t);
                if(t%x==0)give(t/x);
                if(t<=LIMIT/x)give(t*x);
            }
            U q=sqrt(double(t));if(q*q==t)give(q);
            if(!(t%2))give(t/2);
        }
        U best=0;double high=-1e9;
        for(auto& e:freq){
            double merit=e.second.first-.035*log2(double(e.first))+(trial?1.5*runi():0.);
            if(merit>high){high=merit;best=e.first;}
        }
        if(!best)break;
        append(a,best);
    }
    double cost=a.steps.size();
    for(auto x:todo)cost+=2.2+.075*log2(double(x));
    if(cost<low){chosen=a.steps;low=cost;}
 }
 for(auto s:chosen)b.add(s.v,s.op,s.a,s.b,false);
}

int main(int argc,char **argv){
 int ns,nt,n;
 if((argc!=8&&argc!=9)||scanf("%llu%d",&LIMIT,&ns)!=2||!ns||LIMIT>(1ULL<<62))return 1;
 Builder init;
 starts.resize(ns);for(auto &x:starts){if(scanf("%llu",&x)!=1||!x)return 1;init.add(x,0,0,0,true);}
 if(scanf("%d",&nt)!=1)return 1;
 targets.resize(nt);for(auto &v:targets)if(scanf("%llu",&v)!=1||!v)return 1;
 if(scanf("%d",&n)!=1||n)return 2;
 int budget=atoi(argv[1]),width=atoi(argv[2]),active=atoi(argv[3]),mode=atoi(argv[4]);
 rs^=strtoull(argv[5],nullptr,10)*0x9E3779B97F4A7C15ULL;
 append(init,1);if(LIMIT>1)append(init,2);
 int ng,nf;if(scanf("%d",&ng)!=1||ng<0)return 4;
 vector<U> todo(ng);for(auto& x:todo)if(scanf("%llu",&x)!=1||!x||x>LIMIT)return 4;
 if(scanf("%d",&nf)!=1||nf<0)return 4;
 vector<Step> forced(nf);
 for(auto& s:forced)if(scanf("%llu %c %llu %llu",&s.v,&s.op,&s.a,&s.b)!=4)return 4;
 bool staged=false;
 if(!todo.empty())targets.swap(todo);
 if(budget<0)bridges(init,targets,-budget);else dictionary(init,budget,0.);
 if(!todo.empty())targets.swap(todo);
 policy=atoi(argv[6]);if(policy<0||policy>2)return 1;
 all=init.steps;
 known=init.pset;int fallback=0,large=0;
 int ordering=atoi(argv[7]),changed=0;
 while(true){
    todo.erase(remove_if(todo.begin(),todo.end(),[](U v){return known.count(v);}),todo.end());
    if(todo.empty()&&!staged){
        for(auto s:forced)if(!known.count(s.v)){
            if(!known.count(s.a)||!known.count(s.b))return 5;
            all.push_back(s);known.insert(s.v);
        }
        staged=true;todo=targets;continue;
    }
    if(todo.empty())break;
    Builder b=init;
    if(argc==8||int(all.size()+starts.size())<=active){
        for(auto it=all.rbegin();it!=all.rend()&&int(b.P.size())<active;it++)b.add(it->v,0,0,0,true);
    }else{
        // Extending the lifetime of x until now adds one live slot
        // after its previous last use. Penalize crossing crowded rows.
        unordered_map<U,int> last;
        unordered_set<U> pending;
        vector<double> risk(all.size()+1);
        for(int i=int(all.size())-1;i>=0;--i){
            auto &s=all[i];pending.erase(s.v);
            double excess=max(0,int(pending.size())+1-39);
            risk[i]=risk[i+1]+0.003*excess*excess;
            for(U y:{s.a,s.b}){pending.insert(y);last.emplace(y,i);}
        }
        vector<pair<double,U>> ranks;
        for(int i=0;i<int(all.size());++i){
            U v=all[i].v;if(init.pset.count(v))continue;
            int end=last.count(v)?last[v]:i;
            double bonus=(v<65536?32.0:(v<(1ULL<<30)?8.:0.));
            double rank=risk[end+1]+0.023*(all.size()-end)-bonus-(last.count(v)?2.:0.);
            ranks.push_back({rank,v});
        }
        sort(ranks.begin(),ranks.end());
        for(auto r:ranks)if(int(b.P.size())<active)b.add(r.second,0,0,0,true);
    }
    int pick=0;
    if(ordering&&ordering!=3){
        double low=1e100;
        for(int i=0;i<int(todo.size());i++){
            double q=estimate(b,todo[i]);
            if(ordering==2)q+=.65*log2(double(todo[i]));
            if(q<low){low=q;pick=i;}
        }
    }
    vector<Step> plan;
    if(ordering==3){
        // Share a residue index between trial plans for this decision.
        vector<pair<double,int>> shortlist;
        for(int i=0;i<int(todo.size());i++){
            double price=estimate(b,todo[i]);
            shortlist.emplace_back(price+0.2*log2(double(todo[i])),i);
        }
        sort(shortlist.begin(),shortlist.end());
        if(shortlist.size()>4)shortlist.resize(4);
        U ceiling=0;
        for(auto z:shortlist)ceiling=max(ceiling,todo[z.second]);
        auto index=makeIndex(b,ceiling,mode);
        double lowest=1e100;
        for(auto z:shortlist){
            U goal=todo[z.second];
            vector<Step> trial;
            auto it=b.d1.find(goal);
            if(it!=b.d1.end()){
                auto r=it->second;trial.push_back({goal,r.op,r.a,r.b});
            }else if(!radix(b,goal,width,trial,index))continue;
            auto [pk,cong]=pressure(trial);
            double score=trial.size()+.35*max(0,pk-48)+.0004*cong+.002*z.first;
            if(score<lowest){lowest=score;pick=z.second;plan=std::move(trial);}
            if(lowest<1.5)break;
        }
    }
    U t=todo[pick];changed+=pick!=0;
    if(!plan.empty()){}
    else if(b.d1.count(t)){append(b,t);plan={b.steps.back()};}
    else if(!radix(b,t,width,plan,makeIndex(b,t,mode))){
        fallback++;plan.clear();size_t pos=b.steps.size();
        binary(b,t);plan.assign(b.steps.begin()+pos,b.steps.end());
    }
    for(auto s:plan)if(known.insert(s.v).second){
        all.push_back(s);large+=s.op=='*'&&min(s.a,s.b)>=4096;
    }
    if(!known.count(t))return 3;
 }
 unordered_set<U> live(targets.begin(),targets.end());vector<Step> keep;
 for(auto it=all.rbegin();it!=all.rend();it++)if(live.count(it->v)){
    keep.push_back(*it);live.insert(it->a);live.insert(it->b);
 }
 printf("%zu\n",keep.size());
 for(auto it=keep.rbegin();it!=keep.rend();it++)printf("%llu %c %llu %llu\n",it->v,it->op,it->a,it->b);
 fprintf(stderr,"%d %d %lld %lld %lld %d %d\n",fallback,large,examined,swapsMade,paidExtra,pressure({}).first,changed);
}
