// Rebuild an entire private branch, allowing any independent operand.
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <cstdio>
#include <cstdlib>
using namespace std;
using U=unsigned long long;using W=unsigned __int128;
struct Step{U v,a,b;char op;};
struct Leaf{int a,b;char op;};
U lim,rs;
int ns;
vector<U> starts,goals,vals;
vector<Step> steps;
unordered_map<U,int> id;
unordered_map<U,Leaf> first;
vector<char> blocked;
vector<pair<U,Leaf>> ones;
vector<int> slots;
size_t hashMask;
size_t bucket(U x){
    x^=x>>29;x*=0x9e3779b97f4a7c15ULL;x^=x>>32;
    return x&hashMask;
}
const Leaf* get(U x){
    for(size_t at=bucket(x);slots[at]!=-1;at=(at+1)&hashMask)
        if(ones[slots[at]].first==x)return &ones[slots[at]].second;
    return nullptr;
}
vector<int> A,B;
U rnd(){rs^=rs<<13;rs^=rs>>7;rs^=rs<<17;return rs;}
void init(){
 vals=starts;for(auto s:steps)vals.push_back(s.v);
 id.clear();A.assign(vals.size(),0);B=A;
 for(int i=0;i<int(vals.size());i++)id[vals[i]]=i;
 for(int i=ns;i<int(vals.size());i++){A[i]=id.at(steps[i-ns].a);B[i]=id.at(steps[i-ns].b);}
 first.clear();first.reserve(vals.size()*vals.size()*2);
 for(int i=0;i<int(vals.size());i++)for(int j=0;j<=i;j++){
    int a=i,b=j;if(vals[a]<vals[b])swap(a,b);
    U x=vals[a],y=vals[b];
    auto add=[&](U v,char op){if(v&&v<=lim)first.emplace(v,Leaf{a,b,op});};
    add(x+y,'+');add(x-y,'-');if(W(x)*y<=lim)add(x*y,'*');if(x%y==0)add(x/y,'/');
 }

 ones.assign(first.begin(),first.end());
 size_t cap=256;while(cap<ones.size()*3)cap*=2;
 slots.assign(cap,-1);hashMask=cap-1;
 for(int i=0;i<int(ones.size());i++){
    size_t at=bucket(ones[i].first);
    while(slots[at]!=-1)at=(at+1)&hashMask;
    slots[at]=i;
 }
}
template<class F>void inv(U t,U p,F emit){
 if(t>p)emit(t-p,Step{t,t-p,p,'+'});
 if(t+p<=lim)emit(t+p,Step{t,t+p,p,'-'});
 if(p>t)emit(p-t,Step{t,p,p-t,'-'});
 if(p>1&&t%p==0)emit(t/p,Step{t,t/p,p,'*'});
 if(p>1&&W(t)*p<=lim)emit(t*p,Step{t,t*p,p,'/'});
 if(p>t&&p%t==0)emit(p/t,Step{t,p,p/t,'/'});
}
bool commit(int root,const vector<Step>& plan){
 unordered_map<U,Step> d;
 for(auto s:steps)d[s.v]=s;
 for(auto s:plan)if(s.v)d[s.v]=s;
 unordered_set<U> done(starts.begin(),starts.end()),stack;
 vector<Step> out;
 auto visit=[&](auto&& self,U v)->bool{
  if(done.count(v))return true;
  if(!stack.insert(v).second||!d.count(v))return false;
  auto s=d.at(v);
  if(!self(self,s.a)||!self(self,s.b))return false;
  stack.erase(v);out.push_back(s);done.insert(v);return true;
 };
 unordered_set<U> live(goals.begin(),goals.end());
 vector<U> todo=goals;
 while(!todo.empty()){
    U x=todo.back();todo.pop_back();
    if(d.count(x))for(U y:{d[x].a,d[x].b})if(live.insert(y).second)todo.push_back(y);
 }
 for(auto s:steps)if(live.count(s.v)&&!visit(visit,s.v))return false;
 for(U x:goals)if(!visit(visit,x))return false;
 if(out.size()>=steps.size())return false;
 steps.swap(out);return true;
}
int cuts=0;
// Reuse the same one-step residue dictionary across cuts. Only
// dependencies outside the current cut may be used as leaves.
struct Mod {
 U m;int id;vector<int> head,next;
 size_t slot(U x)const{return (x*11400714819323198485ULL>>28)&(head.size()-1);}
};
vector<Mod> mods;
void prepare(){
 mods.clear();
 vector<int> ids;
 for(int i=0;i<(int)vals.size();i++)if(vals[i]>=512&&vals[i]<(1ULL<<42))ids.push_back(i);
 sort(ids.begin(),ids.end(),[](int i,int j){return vals[i]<vals[j];});
 if(ids.size()>90)ids.resize(90);
 for(int i:ids){
   mods.push_back({vals[i],i,{},{}});auto& r=mods.back();
   size_t cap=1;while(cap<ones.size()&&cap<r.m)cap*=2;
   r.head.assign(cap,-1);r.next.resize(ones.size());
   for(int j=0;j<(int)ones.size();j++){
      auto& h=r.head[r.slot(ones[j].first%r.m)];r.next[j]=h;h=j;
   }
 }
}
struct Path{U t;int prev;Step op[3];double score;};
bool searchcut(int root,int width){
 int n=vals.size();
 vector<char> live(n,0);for(U v:goals)live[id.at(v)]=1;
 int budget=n-ns-1;
 for(int i=n-1;i>=ns;i--)if(live[i]&&i!=root){--budget;live[A[i]]=live[B[i]]=1;}
 if(budget<3)return false;
 budget=min(10,budget);cuts++;
 blocked.assign(n,0);vector<U> src;
 for(int i=0;i<n;i++){
    if(i>=ns)blocked[i]=!live[i]||i==root||blocked[A[i]]||blocked[B[i]];
    if(!blocked[i])src.push_back(vals[i]);
 }
 vector<Path> tree={{vals[root],-1,{},0}};
 vector<vector<int>> levels(budget+1);levels[0].push_back(0);
 unordered_map<U,int> seen;
 for(int cost=0;cost<=budget-2;cost++){
   auto& q=levels[cost];int len=min(width,(int)q.size());
   partial_sort(q.begin(),q.begin()+len,q.end(),[&](int i,int j){return tree[i].score<tree[j].score;});
   for(int a=0;a<len;a++){
     int j=q[a];U t=tree[j].t;
     if(seen.count(t))continue;
     seen[t]=cost;
     bool won=false;
     auto push=[&](U x,Step s,Step b=Step{},Step c=Step{}){
       if(!x||won||x==t||x>lim)return;
       int k=cost+1+(b.v>0)+(c.v>0);
       auto f=get(x);
       if(f&&!blocked[f->a]&&!blocked[f->b]&&k<budget){
          vector<Step> plan={{x,vals[f->a],vals[f->b],f->op},s,b,c};
          for(int u=j;u>0;u=tree[u].prev)for(auto op:tree[u].op)if(op.v)plan.push_back(op);
          won=commit(root,plan);
          if(won)return;
       }
       if(k+2>budget||seen.count(x))return;
       double rank=log2(double(x))-.45*min(14,__builtin_ctzll(x))+.001*(rnd()%1800);
       tree.push_back({x,j,{s,b,c},rank});levels[k].push_back(tree.size()-1);
     };
     for(U x:src){inv(t,x,push);if(won)return true;}
     if(cost+3<=budget){
       for(U m:src)if(m>3&&m<t)for(U d:src){
          if(t>d&&(t-d)%m==0)push((t-d)/m,{t-d,(t-d)/m,m,'*'},{t,t-d,d,'+'});
          if(t+d<=lim&&(t+d)%m==0)push((t+d)/m,{t+d,(t+d)/m,m,'*'},{t,t+d,d,'-'});
          if(won)return true;
       }
     }
     if(cost+3<=budget&&a<2){
       for(auto& rec:ones){
          auto d=rec.first;
          if(d<128||d>=t||t%d)continue;
          auto l=rec.second;
          if(blocked[l.a]||blocked[l.b])continue;
          push(t/d,{d,vals[l.a],vals[l.b],l.op},{t,t/d,d,'*'});
          if(won)return true;
       }
     }
     if(cost+4>budget)continue;
     for(auto& r:mods)if(!blocked[r.id]&&r.m<t){
        U m=r.m;
        for(bool sub:{false,true}){
          U residue=sub?(m-t%m)%m:t%m;
          int tested=0;
          for(int h=r.head[r.slot(residue)];h!=-1;h=r.next[h]){
            auto [d,l]=ones[h];if(blocked[l.a]||blocked[l.b]||d%m!=residue)continue;
            if((sub&&t+d>lim)||(!sub&&t<=d))continue;
            U prod=sub?t+d:t-d,x=prod/m;
            push(x,{d,vals[l.a],vals[l.b],l.op},{prod,x,m,'*'},{t,prod,d,sub?'-':'+'});
            if(won)return true;
            if(++tested==16)break;
          }
        }
     }
   }
 }
 return false;
}
int main(int argc,char**argv){
 int nt,n;
 if(argc!=3||scanf("%llu%d",&lim,&ns)!=2||lim>(1ULL<<62))return 1;
 rs=strtoull(argv[1],nullptr,10)|1;
 starts.resize(ns);for(auto& x:starts)if(scanf("%llu",&x)!=1)return 1;
 if(scanf("%d",&nt)!=1)return 1;
 goals.resize(nt);for(auto& v:goals)if(scanf("%llu",&v)!=1)return 1;
 if(scanf("%d",&n)!=1)return 1;
 steps.resize(n);for(auto& s:steps)if(scanf("%llu %c%llu%llu",&s.v,&s.op,&s.a,&s.b)!=4)return 1;
 for(int r=0;r<8;r++){
   init();prepare();bool won=false;
   int ntest=int(vals.size())-ns,shift=rnd()%max(1,ntest);
   for(int i=0;i<ntest;i++)if(searchcut(ns+(i+shift)%ntest,atoi(argv[2]))){won=true;break;}
   if(!won)break;
   printf("%zu\n",steps.size());
   for(auto s:steps)printf("%llu %c %llu %llu\n",s.v,s.op,s.a,s.b);
 }
 fprintf(stderr,"%d cuts\n",cuts);
}
