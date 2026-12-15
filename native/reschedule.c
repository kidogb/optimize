// Search topological orders of a value DAG. Input/output follow lnsio.py.
// reschedule [seed] [iterations] [register cap]. Exit 2 if still above cap.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>

#define N 4096
typedef unsigned long long U;
static U value[N], state;
static char op[N];
static int a[N], b[N], ord[N], trial[N], best[N], n, start, cap;
static int mark[N], live[N], block[N], rest[N], iter;
static double cost[N+2];
static unsigned rnd(void) {
    state ^= state << 13; state ^= state >> 7; state ^= state << 17;
    return (unsigned)(state >> 16);
}
static int find(U x, int end) {
    for (int i = 0; i < end; ++i) if (value[i] == x) return i;
    fprintf(stderr,"Unknown operand %llu\n",x); exit(1);
}
// Walking backwards, every value needed later except the current output
// must survive this instruction. The destination needs one more slot.
static double evaluate(const int *o, int *peak) {
    int count = 0, pk = 0;
    double sum = 0;
    ++iter;
    for (int t = n-1; t >= 0; --t) {
        int v = o[t];
        count -= live[v] == iter;
        int used = count+1;
        if (pk < used) pk = used;
        sum += cost[used];
        if (live[a[v]] != iter) { ++count; live[a[v]] = iter; }
        if (live[b[v]] != iter) { ++count; live[b[v]] = iter; }
    }
    *peak = pk;
    return sum;
}
// Move a node across an interval, carrying just the ancestors or descendants
// in that interval required to keep the new order topological.
static void move(int i, int j) {
    int step = i < j ? 1 : -1, m = 0, r = 0;
    memcpy(trial, ord, n*sizeof(int));
    int tag = iter;
    mark[ord[i]] = tag;
    for (int t = i; ; t += step) {
        int v = ord[t];
        if (mark[v] == tag || (step > 0 && (mark[a[v]] == tag || mark[b[v]] == tag))) {
            mark[v] = tag;
            if (step < 0) mark[a[v]] = mark[b[v]] = tag;
            block[m++] = v;
        } else rest[r++] = v;
        if (t == j) break;
    }
    for (int t = 0; t < r; ++t) trial[i+t*step] = rest[t];
    for (int t = 0; t < m; ++t) trial[i+(r+t)*step] = block[t];
}
int main(int argc, char **argv) {
    state = argc>1 ? strtoull(argv[1],0,10) : 1;
    int steps = argc>2 ? atoi(argv[2]) : 1000000;
    cap = argc>3 ? atoi(argv[3]) : 48;
    U dummy; int nt;
    if (!state || steps < 0 || steps > 1000000000 || cap < 1 ||
        scanf("%llu%d",&dummy,&start)!=2 || start<1 || start>=N) return 1;
    for (int i=0; i<start; ++i) if (scanf("%llu",&value[i])!=1) return 1;
    if (scanf("%d",&nt)!=1 || nt<0) return 1;
    for (int i=0; i<nt; ++i) if (scanf("%llu",&dummy)!=1) return 1;
    if (scanf("%d",&n)!=1 || n<=0 || n>N-start) return 1;
    for (int t=0;t<n;t++) {
        int v=start+t; U x,y;
        if (scanf("%llu %c%llu%llu",&value[v],&op[v],&x,&y)!=4) return 1;
        a[v]=find(x,v); b[v]=find(y,v); ord[t]=v;
    }
    for (int i=0;i<=n+1;i++) cost[i] = i>cap ? (i-cap)*(i-cap) : 0.05*pow(0.4,cap-i);
    int pk, bestpk;
    double cur=evaluate(ord,&pk), low=cur;
    bestpk=pk; memcpy(best,ord,n*sizeof(int));
    fprintf(stderr,"initial=%d cost=%.4f\n",pk,low);
    for (int k=0; k<steps && bestpk>cap && n>1; ++k) {
        int cycle = k%60000;
        if (cycle==0) { memcpy(ord,best,n*sizeof(int)); cur=low; }
        int i=rnd()%n, j=rnd()%n;
        if (rnd()%2) j=i+(int)(rnd()%33)-16;
        if (j<0 || j>=n || i==j) continue;
        move(i,j);
        double score=evaluate(trial,&pk);
        double temp=(0.25+(k/60000)%5*0.5)*exp(-6.0*cycle/60000);
        if (pk<=cap || score<low) {
            memcpy(best,trial,n*sizeof(int)); bestpk=pk; low=score;
        }
        if (score<=cur || rnd()/4294967296.0 < exp((cur-score)/temp)) {
            cur=score; memcpy(ord,trial,n*sizeof(int));
        }
    }
    fprintf(stderr,"best=%d cost=%.4f evaluations=%d\n",bestpk,low,iter);
    printf("%d\n",n);
    for (int t=0;t<n;t++) {
        int v=best[t]; printf("%llu %c %llu %llu\n",value[v],op[v],value[a[v]],value[b[v]]);
    }
    return bestpk<=cap ? 0 : 2;
}
