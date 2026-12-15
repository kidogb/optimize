// Integer product model. Input: one puzzle per line, count followed by targets.
#include <algorithm>
#include <cmath>
#include <vector>
#include <set>
#include <cstdio>
#include <map>
using namespace std;
using I=long long;
using V=vector<I>;
using H=vector<pair<int,double>>;
V solve(V t){
 sort(t.begin(),t.end());
 int n=t.size(),l=min(14,n);
 set<I> seeds;
 for(int i=0;i<l;i++)for(I m=1;m<=32;m++){
    I x=llround(sqrt(double(t[i])/m));
    if(x>=150&&x<=1000000&&abs(t[i]-x*x*m)<min(18000LL,x/3)*m)seeds.insert(x);
 }
 map<pair<I,I>,H> cache;
 auto hits=[&](I x,I y)->const H& {
    if(x>y)swap(x,y);
    auto [it,fresh]=cache.try_emplace(make_pair(x,y));auto& h=it->second;
    if(!fresh)return h;
    I z=x*y;
    for(int i=0;i<n;i++){
        I k=(t[i]+z/2)/z;if(!k)continue;
        I e=abs(t[i]-z*k);
        if(e>z/400 || double(e)>20000.*k)continue;
        double v=log2(double(z)/(e+2))-.65*log2(double(k))-8;
        if(v>0)h.emplace_back(i,min(20.,v));
    }
    return h;
 };
 // Distinct pair products xy, xz, yz form a triangle even without x^2.
 for(int a=0;a<l;a++)for(int b=a+1;b<l;b++)for(int c=0;c<l;c++){
    if(c==a||c==b||t[b]-t[a]<20000)continue;
    I x=llround(sqrt(double(t[a])*t[b]/t[c]));
    if(x<200||x>1000000)continue;
    I y=(t[a]+x/2)/x,z=(t[b]+x/2)/x;
    if(y==z||y<200||z>1000000)continue;
    if(abs(t[c]-y*z)+abs(t[a]-x*y)+abs(t[b]-x*z)>min(35000LL,min(x,y)/4))continue;
    seeds.insert(x);seeds.insert(y);seeds.insert(z);
 }
 vector<pair<double,I>> rank;
 for(I x:seeds){
    set<I> ys{x};
    for(int i=0;i<l;i++)for(I k=1;k<=12;k++){
        I y=(t[i]+k*x/2)/(k*x);
        if(y>=150&&y<=1000000&&y<=30*x&&x<=30*y&&abs(t[i]-x*y*k)<=18000*k)ys.insert(y);
    }
    double value=0;
    vector<double> best(n);
    for(I y:ys){
        auto& h=hits(x,y);double score=0;
        for(auto [i,w]:h)score+=w;
        if(score>10||x==y)for(auto [i,w]:h)best[i]=max(best[i],w);
    }
    for(auto a:best)value+=a;
    rank.push_back({-value,x});
 }
 sort(rank.begin(),rank.end());if(rank.size()>15)rank.resize(15);
 set<I> pool;
 for(auto [_,x]:rank){
    pool.insert(x);
    for(int i=0;i<l;i++)for(I k=1;k<=4;k++){
        I y=(t[i]+k*x/2)/(k*x);
        if(y>=150&&y<=1000000&&y<=30*x&&x<=30*y&&abs(t[i]-x*y*k)<=18000*k)pool.insert(y);
    }
 }
 V answer;double top=0;
 for(auto [_,x]:rank){
    V R{x};vector<double> state(n);
    for(auto [i,w]:hits(x,x))state[i]=w;
    for(int j=0;j<6;j++){
        double score=0;for(double v:state)score+=v;
        score-=R.size()*16;
        if(score>top){top=score;answer=R;}
        double gain=0;I choose=0;vector<double> next;
        for(I y:pool){
            if(find(R.begin(),R.end(),y)!=R.end())continue;
            auto a=state;
            for(I r:R)for(auto [i,w]:hits(y,r))a[i]=max(a[i],w);
            for(auto [i,w]:hits(y,y))a[i]=max(a[i],w);
            double delta=0;for(int i=0;i<n;i++)delta+=a[i]-state[i];
            if(delta>gain){gain=delta;choose=y;next=std::move(a);}
        }
        if(!choose)break;
        R.push_back(choose);state=std::move(next);
    }
 }
 return answer;
}
int main(){
 int n;while(scanf("%d",&n)==1){
    V t(n);for(auto& x:t)if(scanf("%lld",&x)!=1)return 1;
    auto r=solve(t);for(auto x:r)printf("%lld ",x);puts("");
 }
}
