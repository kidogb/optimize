// Cut & regrow local search, working on the set of values.
//
//   lns <seconds> <seed>  < puzzle.txt  > result.txt
//
// A program is a set of values; each non-start value is one operation on two
// other values. One move:
//   1. cut: pick a value. A helper is removed (its users lose their derivation);
//      a target only loses its derivation. Helpers left without users go too.
//   2. regrow: every value that lost its derivation is re-derived from the
//      values still present, using 0, 1 or 2 new helper values.
//   3. keep the result if it is not longer and fits in 48 registers.
// Equal-length results are kept: the search walks across that plateau.
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <queue>
#include <unordered_map>
#include <vector>
using namespace std;
typedef unsigned long long u64;
typedef unsigned __int128 u128;

static const int NREG = 48;
static int regCap = NREG;     // > NREG only while squeezing an input that does not fit yet
static int lastPeak = 0;      // peak live values of the order schedule() chose
static const int MAXN = 4096;
static u64 LIMIT;

static u64 rs = 88172645463325252ULL;
static inline u64 rnd() { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs; }
static inline int rbelow(int n) { return (int)(rnd() % (u64)n); }
static inline double runi() { return (double)(rnd() >> 11) * (1.0 / 9007199254740992.0); }

// ------------------------------------------------------------------ state
struct State {
    int n, len;                 // ids in use, number of non-start values
    u64 val[MAXN];
    char op[MAXN];              // + - * /  |  0 = start value  |  '?' = lost its derivation
    int A[MAXN], B[MAXN];
    bool alive[MAXN];
    double pos[MAXN];           // position in the current computation order
};
static State cur, pre, best;
static bool isT[MAXN], isS[MAXN];
static vector<int> freeIds;

static inline bool isReal(char c) { return c == '+' || c == '-' || c == '*' || c == '/'; }
static void copyState(State& d, const State& s) {
    d.n = s.n; d.len = s.len;
    memcpy(d.val, s.val, s.n * sizeof(u64));
    memcpy(d.op, s.op, s.n);
    memcpy(d.A, s.A, s.n * sizeof(int));
    memcpy(d.B, s.B, s.n * sizeof(int));
    memcpy(d.alive, s.alive, s.n);
    memcpy(d.pos, s.pos, s.n * sizeof(double));
}

// ------------------------------------------------- one-step table (D1)
// key -> cnt: number of ways the key is one operation on two present values
//        id : id of the present value with that key, or -1
struct Slot { u64 key; int cnt; int id; };
static Slot* tab = nullptr;
static int tbits = 0;
static u64 tmask = 0;
static size_t tocc = 0;
static const int BLOOM_BITS = 22;
static u64 bloom[1 << (BLOOM_BITS - 6)];
static vector<int> pool;        // ids of present values
static int poolIdx[MAXN];

static inline size_t hsh(u64 k) { return (size_t)((k * 0x9E3779B97F4A7C15ULL) >> (64 - tbits)); }
static inline u64 bh(u64 k) { return (k * 0xD6E8FEB86659FD93ULL) >> (64 - BLOOM_BITS); }
static inline bool bloomHas(u64 k) { u64 h = bh(k); return (bloom[h >> 6] >> (h & 63)) & 1; }
static inline Slot* tfind(u64 k) {
    size_t i = hsh(k);
    while (true) {
        Slot& s = tab[i];
        if (s.key == k) return &s;
        if (s.key == 0) return nullptr;
        i = (i + 1) & tmask;
    }
}
static inline Slot* tget(u64 k) {
    size_t i = hsh(k);
    while (true) {
        Slot& s = tab[i];
        if (s.key == k) return &s;
        if (s.key == 0) {
            s.key = k; s.cnt = 0; s.id = -1; tocc++;
            u64 h = bh(k); bloom[h >> 6] |= 1ULL << (h & 63);
            return &s;
        }
        i = (i + 1) & tmask;
    }
}
static inline Slot* look(u64 k) { return bloomHas(k) ? tfind(k) : nullptr; }
static inline int poolId(u64 k) { Slot* s = look(k); return s ? s->id : -1; }
// known = present, or one step away from the present values
static inline bool isNewD1(u64 k) { Slot* s = look(k); return s && s->id < 0 && s->cnt > 0; }
static inline bool isUnknown(u64 k) { Slot* s = look(k); return !s || (s->id < 0 && s->cnt == 0); }

template <class F> static inline void pairResults(u64 r, u64 p, F f) {
    if (r + p <= LIMIT) f(r + p);
    if (r > p) f(r - p); else if (p > r) f(p - r);
    if ((u128)r * p <= LIMIT) f(r * p);
    if (r >= p) { if (r % p == 0) f(r / p); }
    else if (p % r == 0) f(p / r);
}
static void d1_add(int id) {
    u64 v = cur.val[id];
    for (int p : pool) pairResults(v, cur.val[p], [](u64 k) { tget(k)->cnt++; });
    pairResults(v, v, [](u64 k) { tget(k)->cnt++; });
    poolIdx[id] = (int)pool.size(); pool.push_back(id);
    tget(v)->id = id;
}
static void d1_remove(int id) {
    u64 v = cur.val[id];
    int i = poolIdx[id], last = pool.back();
    pool[i] = last; poolIdx[last] = i; pool.pop_back(); poolIdx[id] = -1;
    for (int p : pool) pairResults(v, cur.val[p], [](u64 k) { tfind(k)->cnt--; });
    pairResults(v, v, [](u64 k) { tfind(k)->cnt--; });
    tfind(v)->id = -1;
}
static void rebuildTable(bool grow) {
    vector<int> ids = pool;
    if (!tab || grow) {
        int want = 16; size_t P = ids.size();
        while (want < 23 && ((size_t)1 << want) < 8 * P * P) want++;
        if (grow && want <= tbits) want = min(tbits + 1, 24);
        free(tab); tbits = want; tmask = ((u64)1 << tbits) - 1;
        tab = (Slot*)malloc(sizeof(Slot) << tbits);
    }
    memset(tab, 0, sizeof(Slot) << tbits);
    memset(bloom, 0, sizeof(bloom));
    tocc = 0; pool.clear();
    for (int id : ids) d1_add(id);
}
static void loadState(const State& S) {
    for (int id = 0; id < cur.n; id++)
        if (poolIdx[id] >= 0 && (id >= S.n || !S.alive[id] || S.val[id] != cur.val[id])) d1_remove(id);
    int oldn = cur.n;
    copyState(cur, S);
    for (int id = oldn; id < S.n; id++) poolIdx[id] = -1;
    freeIds.clear();
    for (int id = 0; id < S.n; id++) {
        if (S.alive[id]) { if (poolIdx[id] < 0) d1_add(id); }
        else freeIds.push_back(id);
    }
}
static int allocId() {
    if (!freeIds.empty()) { int id = freeIds.back(); freeIds.pop_back(); return id; }
    if (cur.n >= MAXN) { fprintf(stderr, "too many values\n"); exit(3); }
    poolIdx[cur.n] = -1;
    return cur.n++;
}

// small exact set of the present values (rebuilt when needed)
static u64 presTab[1 << 14];
static inline size_t ph(u64 k) { return (size_t)((k * 0x9E3779B97F4A7C15ULL) >> 50); }
static inline bool presHas(u64 k) {
    size_t i = ph(k);
    while (presTab[i]) { if (presTab[i] == k) return true; i = (i + 1) & 16383; }
    return false;
}
static void presBuild() {
    memset(presTab, 0, sizeof(presTab));
    for (int p : pool) { u64 k = cur.val[p]; size_t i = ph(k); while (presTab[i]) i = (i + 1) & 16383; presTab[i] = k; }
}

// ---------------------------------------------------------------- users
static int ucnt[MAXN], uoff[MAXN + 1], ufill[MAXN], ulist[2 * MAXN];
static void buildUsers() {
    int n = cur.n;
    for (int i = 0; i < n; i++) ucnt[i] = 0;
    for (int i = 0; i < n; i++)
        if (cur.alive[i] && isReal(cur.op[i])) { ucnt[cur.A[i]]++; if (cur.B[i] != cur.A[i]) ucnt[cur.B[i]]++; }
    uoff[0] = 0;
    for (int i = 0; i < n; i++) { uoff[i + 1] = uoff[i] + ucnt[i]; ufill[i] = uoff[i]; }
    for (int i = 0; i < n; i++)
        if (cur.alive[i] && isReal(cur.op[i])) {
            ulist[ufill[cur.A[i]]++] = i;
            if (cur.B[i] != cur.A[i]) ulist[ufill[cur.B[i]]++] = i;
        }
}

// ------------------------------------------------------------ scheduling
static vector<int> order;
static int needCnt[MAXN], remUse[MAXN];
static bool kahnOrder() {
    buildUsers();
    order.clear();
    priority_queue<pair<double, int>, vector<pair<double, int>>, greater<pair<double, int>>> pq;
    int total = 0;
    for (int i = 0; i < cur.n; i++) {
        if (!cur.alive[i] || isS[i]) continue;
        if (!isReal(cur.op[i])) return false;
        total++;
        int a = cur.A[i], b = cur.B[i];
        needCnt[i] = (isS[a] ? 0 : 1) + ((b != a && !isS[b]) ? 1 : 0);
        if (needCnt[i] == 0) pq.push({cur.pos[i], i});
    }
    while (!pq.empty()) {
        int i = pq.top().second; pq.pop();
        order.push_back(i);
        for (int k = uoff[i]; k < uoff[i + 1]; k++) { int w = ulist[k]; if (--needCnt[w] == 0) pq.push({cur.pos[w], w}); }
    }
    return (int)order.size() == total;
}
static int peakLive() {   // needs ucnt from buildUsers
    int live = 0;
    for (int i = 0; i < cur.n; i++) { remUse[i] = ucnt[i]; if (cur.alive[i] && isS[i] && ucnt[i] > 0) live++; }
    int peak = live;
    for (int i : order) {
        int a = cur.A[i], b = cur.B[i];
        if (--remUse[a] == 0) live--;
        if (b != a && --remUse[b] == 0) live--;
        live++;
        if (live > peak) peak = live;
        if (ucnt[i] == 0) live--;
    }
    return peak;
}
static char doneMark[MAXN];
static int dfsVariant;
static void dfsVisit(int i) {
    if (doneMark[i]) return;
    doneMark[i] = 1;
    int a = cur.A[i], b = cur.B[i];
    bool swap = dfsVariant == 1 || (dfsVariant >= 2 && (rnd() & 1));
    if (swap) { dfsVisit(b); dfsVisit(a); } else { dfsVisit(a); dfsVisit(b); }
    order.push_back(i);
}
static bool dfsOrder(int variant) {
    dfsVariant = variant;
    order.clear();
    vector<pair<double, int>> ts;
    int total = 0;
    for (int i = 0; i < cur.n; i++) {
        doneMark[i] = (!cur.alive[i] || isS[i]) ? 1 : 0;
        if (cur.alive[i] && !isS[i]) { total++; if (isT[i]) ts.push_back({cur.pos[i] + (variant >= 3 ? runi() * 8 : 0), i}); }
    }
    sort(ts.begin(), ts.end());
    for (auto& t : ts) dfsVisit(t.second);
    return (int)order.size() == total;
}
static long long nSchedFallback = 0, nSchedFail = 0;
static vector<int> bestOrder;
static bool schedule() {
    if (!kahnOrder()) return false;
    int pk = peakLive();
    if (pk <= NREG) { lastPeak = pk; return true; }
    nSchedFallback++;
    int bestPk = pk;
    if (regCap > NREG) bestOrder = order;
    for (int v = 0; v < 6; v++)
        if (dfsOrder(v)) {
            int q = peakLive();
            if (q <= NREG) { lastPeak = q; return true; }
            if (regCap > NREG && q < bestPk) { bestPk = q; bestOrder = order; }
        }
    if (regCap > NREG && bestPk <= regCap) { order = bestOrder; lastPeak = bestPk; return true; }
    nSchedFail++;
    return false;
}

// ------------------------------------------------------------------ cut
static double pKeep = 0.0;   // chance that a cut helper is kept and re-derived instead of removed
static int uc[MAXN];
static vector<int> gcq, broken;
static int Rcnt;
static inline void decUse(int o) { if (--uc[o] == 0 && cur.alive[o] && !isT[o] && !isS[o]) gcq.push_back(o); }
static void clearDeriv(int w) {
    int a = cur.A[w], b = cur.B[w];
    cur.op[w] = '?';
    decUse(a); if (b != a) decUse(b);
}
static void removeNode(int x) {
    if (isReal(cur.op[x])) clearDeriv(x);
    cur.alive[x] = false; d1_remove(x); freeIds.push_back(x); Rcnt++;
    for (int k = uoff[x]; k < uoff[x + 1]; k++) {
        int w = ulist[k];
        if (cur.alive[w] && isReal(cur.op[w]) && (cur.A[w] == x || cur.B[w] == x)) { clearDeriv(w); broken.push_back(w); }
    }
}
static void cutRoot(int x) {
    if (!cur.alive[x] || isS[x]) return;
    if (isT[x] || (pKeep > 0 && runi() < pKeep)) { if (isReal(cur.op[x])) { clearDeriv(x); broken.push_back(x); } }
    else removeNode(x);
    while (!gcq.empty()) {
        int o = gcq.back(); gcq.pop_back();
        if (cur.alive[o] && uc[o] == 0 && !isT[o] && !isS[o]) removeNode(o);
    }
}

// --------------------------------------------------------------- regrow
static int forb[MAXN], forbStamp = 0;
static inline bool F(int id) { return forb[id] == forbStamp; }
static void markDescendants(int u) {
    buildUsers();
    forbStamp++;
    vector<int> st = {u}; forb[u] = forbStamp;
    while (!st.empty()) {
        int x = st.back(); st.pop_back();
        for (int k = uoff[x]; k < uoff[x + 1]; k++) { int w = ulist[k]; if (forb[w] != forbStamp) { forb[w] = forbStamp; st.push_back(w); } }
    }
}
// one operation on two present, allowed values that gives x
static bool findDeriv(u64 x, char& o, int& a, int& b) {
    int n = (int)pool.size(), st = rbelow(n);
    for (int t = 0; t < n; t++) {
        int ia = pool[st + t < n ? st + t : st + t - n];
        if (F(ia)) continue;
        u64 va = cur.val[ia]; int ib;
        if (x > va) {
            if ((ib = poolId(x - va)) >= 0 && !F(ib)) { o = '+'; a = ia; b = ib; return true; }
            if (x % va == 0 && (ib = poolId(x / va)) >= 0 && !F(ib)) { o = '*'; a = ia; b = ib; return true; }
        } else if (va > x) {
            if (va % x == 0 && (ib = poolId(va / x)) >= 0 && !F(ib)) { o = '/'; a = ia; b = ib; return true; }
        }
        if (x + va <= LIMIT && (ib = poolId(x + va)) >= 0 && !F(ib)) { o = '-'; a = ib; b = ia; return true; }
        if ((u128)x * va <= LIMIT && (ib = poolId(x * va)) >= 0 && !F(ib)) { o = '/'; a = ib; b = ia; return true; }
    }
    return false;
}
// every x with t = x op d or t = d op x:  f(x, op, xIsLeft)
template <class Fn> static inline void inv6(u64 t, u64 d, Fn f) {
    if (t > d) { f(t - d, '+', true); if (t % d == 0) f(t / d, '*', true); }
    else if (d > t) { f(d - t, '-', false); if (d % t == 0) f(d / t, '/', false); }
    if (t + d <= LIMIT) f(t + d, '-', true);
    if ((u128)t * d <= LIMIT) f(t * d, '/', true);
}
static inline u64 isqrt64(u64 x) {
    u64 r = (u64)__builtin_sqrtl((long double)x);
    while (r * r > x) r--;
    while ((r + 1) * (r + 1) <= x) r++;
    return r;
}

struct Cand { int n; u64 v[4]; char o[4]; u64 l[4], r[4]; bool need[4]; };
static const int KC = 24;
static Cand cands[KC];
static int ncand; static long long seenCand;
static inline void pushCand(const Cand& c) {
    seenCand++;
    if (ncand < KC) cands[ncand++] = c;
    else { long long j = (long long)(rnd() % (u64)seenCand); if (j < KC) cands[j] = c; }
}
static inline void setDef(Cand& c, int i, u64 v, char o, bool xLeft, u64 x, u64 d) {
    c.v[i] = v; c.o[i] = o; c.l[i] = xLeft ? x : d; c.r[i] = xLeft ? d : x; c.need[i] = false;
}
static bool applyCand(const Cand& c, int u) {
    char o[4]; int a[4], b[4];
    for (int i = 0; i < c.n - 1; i++)
        if (c.need[i] && !findDeriv(c.v[i], o[i], a[i], b[i])) return false;
    for (int i = 0; i < c.n - 1; i++) {
        int id = allocId();
        cur.val[id] = c.v[i]; isT[id] = isS[id] = false;
        if (c.need[i]) { cur.op[id] = o[i]; cur.A[id] = a[i]; cur.B[id] = b[i]; }
        else { cur.op[id] = c.o[i]; cur.A[id] = tfind(c.l[i])->id; cur.B[id] = tfind(c.r[i])->id; }
        cur.pos[id] = cur.pos[u] - 0.5 + 0.1 * i;
        cur.alive[id] = true;
        d1_add(id);
    }
    int i = c.n - 1;
    cur.op[u] = c.o[i]; cur.A[u] = tfind(c.l[i])->id; cur.B[u] = tfind(c.r[i])->id;
    return true;
}
static bool tryCands(int u) {
    for (int i = ncand - 1; i > 0; i--) swap(cands[i], cands[rbelow(i + 1)]);
    for (int i = 0; i < ncand; i++) if (applyCand(cands[i], u)) return true;
    return false;
}
static long long nL0 = 0, nL1 = 0, nL2 = 0, nL2try = 0, nL3 = 0, nL3try = 0;
static bool doChain = true;
static double p3 = 0.0;      // chance to try a 3-value repair when the budget allows
// every pair of allowed present values -> each result that is not present: f(x)
template <class Fn> static inline void eachNewD1(Fn f) {
    int n = (int)pool.size();
    for (int i = 0; i < n; i++) {
        int a = pool[i]; if (F(a)) continue;
        u64 va = cur.val[a];
        for (int j = i; j < n; j++) {
            int b = pool[j]; if (F(b)) continue;
            pairResults(va, cur.val[b], [&](u64 x) { if (!presHas(x)) f(x); });
        }
    }
}
// returns the number of new values used, or -1
static int repair(int u, int budget) {
    markDescendants(u);
    u64 U = cur.val[u];
    {   // 0 new values
        Slot* s = tfind(U); char o; int a, b;
        if (s && s->cnt > 0 && findDeriv(U, o, a, b)) { cur.op[u] = o; cur.A[u] = a; cur.B[u] = b; nL0++; return 0; }
    }
    if (budget < 1) return -1;
    // 1 new value x (one step away): U = x op d, or U = x op x
    ncand = 0; seenCand = 0;
    Cand c;
    for (int d : pool) {
        if (F(d)) continue;
        u64 vd = cur.val[d];
        inv6(U, vd, [&](u64 x, char o, bool xl) {
            if (isNewD1(x)) { c.n = 2; c.v[0] = x; c.need[0] = true; setDef(c, 1, U, o, xl, x, vd); pushCand(c); }
        });
    }
    if (!(U & 1) && isNewD1(U / 2)) { c.n = 2; c.v[0] = U / 2; c.need[0] = true; setDef(c, 1, U, '+', true, U / 2, U / 2); pushCand(c); }
    { u64 q = isqrt64(U); if (q * q == U && isNewD1(q)) { c.n = 2; c.v[0] = q; c.need[0] = true; setDef(c, 1, U, '*', true, q, q); pushCand(c); } }
    if (ncand && tryCands(u)) { nL1++; return 1; }
    if (budget < 2) return -1;
    nL2try++;
    // 2 new values, both one step away: U = x op y
    ncand = 0; seenCand = 0;
    presBuild();
    eachNewD1([&](u64 x) {
        inv6(U, x, [&](u64 y, char o, bool yl) {
            if (y != x && isNewD1(y)) {
                c.n = 3; c.v[0] = x; c.need[0] = true; c.v[1] = y; c.need[1] = true; setDef(c, 2, U, o, yl, y, x); pushCand(c);
            }
        });
    });
    // 2 new values in a chain: U = y op d, y = x op e (or x op x), x one step away
    if (doChain) {
        for (int d : pool) {
            if (F(d)) continue;
            u64 vd = cur.val[d];
            inv6(U, vd, [&](u64 y, char o, bool yl) {
                if (!isUnknown(y)) return;
                for (int e : pool) {
                    if (F(e)) continue;
                    u64 ve = cur.val[e];
                    inv6(y, ve, [&](u64 x, char o2, bool xl) {
                        if (isNewD1(x)) {
                            c.n = 3; c.v[0] = x; c.need[0] = true;
                            setDef(c, 1, y, o2, xl, x, ve); setDef(c, 2, U, o, yl, y, vd); pushCand(c);
                        }
                    });
                }
                if (!(y & 1) && isNewD1(y / 2)) {
                    c.n = 3; c.v[0] = y / 2; c.need[0] = true;
                    setDef(c, 1, y, '+', true, y / 2, y / 2); setDef(c, 2, U, o, yl, y, vd); pushCand(c);
                }
                u64 q = isqrt64(y);
                if (q * q == y && isNewD1(q)) {
                    c.n = 3; c.v[0] = q; c.need[0] = true;
                    setDef(c, 1, y, '*', true, q, q); setDef(c, 2, U, o, yl, y, vd); pushCand(c);
                }
            });
        }
    }
    if (ncand && tryCands(u)) { nL2++; return 2; }
    if (budget < 3 || p3 <= 0 || runi() >= p3) return -1;
    nL3try++;
    ncand = 0; seenCand = 0;
    {
        // a few random (d, op) give candidate values w; each is split in the middle
        u64 ws[6]; char wo[6]; bool wl[6]; u64 wd[6]; int nw = 0; long long seenW = 0;
        for (int d : pool) {
            if (F(d)) continue;
            u64 vd = cur.val[d];
            inv6(U, vd, [&](u64 w, char o, bool wLeft) {
                if (!isUnknown(w)) return;
                seenW++;
                int j = nw < 6 ? nw++ : (int)(rnd() % (u64)seenW);
                if (j < 6) { ws[j] = w; wo[j] = o; wl[j] = wLeft; wd[j] = vd; }
            });
        }
        if (nw) eachNewD1([&](u64 x) {
            for (int k = 0; k < nw; k++) {
                u64 W = ws[k];
                inv6(W, x, [&](u64 y, char o, bool yl) {
                    if (y != x && isNewD1(y)) {
                        Cand c4; c4.n = 4; c4.v[0] = x; c4.need[0] = true; c4.v[1] = y; c4.need[1] = true;
                        c4.v[2] = W; c4.o[2] = o; c4.l[2] = yl ? y : x; c4.r[2] = yl ? x : y; c4.need[2] = false;
                        c4.v[3] = U; c4.o[3] = wo[k]; c4.l[3] = wl[k] ? W : wd[k]; c4.r[3] = wl[k] ? wd[k] : W; c4.need[3] = false;
                        pushCand(c4);
                    }
                });
            }
        });
    }
    if (ncand && tryCands(u)) { nL3++; return 3; }
    return -1;
}

// ----------------------------------------------------------------- main
static void printState(const State& S) {
    vector<pair<double, int>> v;
    for (int i = 0; i < S.n; i++) if (S.alive[i] && !isS[i]) v.push_back({S.pos[i], i});
    sort(v.begin(), v.end());
    printf("%d\n", (int)v.size());
    for (auto& p : v) { int i = p.second; printf("%llu %c %llu %llu\n", S.val[i], S.op[i], S.val[S.A[i]], S.val[S.B[i]]); }
}

int main(int argc, char** argv) {
    double seconds = argc > 1 ? atof(argv[1]) : 5.0;
    u64 seed = argc > 2 ? strtoull(argv[2], nullptr, 10) : 1;
    double pUp = argc > 3 ? atof(argv[3]) : 0.02;
    doChain = argc > 4 ? atoi(argv[4]) != 0 : true;
    int maxUp = argc > 5 ? atoi(argv[5]) : 2;          // how far above the best length the walk may go
    p3 = argc > 6 ? atof(argv[6]) : 0.0;
    pKeep = argc > 7 ? atof(argv[7]) : 0.0;
    long long backAfter = argc > 8 ? atoll(argv[8]) : 2000;   // moves above the best before returning to it
    rs ^= seed * 0x9E3779B97F4A7C15ULL; if (!rs) rs = 1;
    for (int i = 0; i < 20; i++) rnd();

    int k, m, n;
    if (scanf("%llu", &LIMIT) != 1) return 2;
    unordered_map<u64, int> idOf;
    cur.n = 0; cur.len = 0;
    if (scanf("%d", &k) != 1) return 2;
    for (int i = 0; i < k; i++) {
        u64 v; if (scanf("%llu", &v) != 1) return 2;
        int id = cur.n++; cur.val[id] = v; cur.op[id] = 0; cur.A[id] = cur.B[id] = -1; cur.alive[id] = true; cur.pos[id] = -1;
        isS[id] = true; isT[id] = false; idOf[v] = id;
    }
    if (scanf("%d", &m) != 1) return 2;
    vector<u64> targets(m);
    for (auto& t : targets) if (scanf("%llu", &t) != 1) return 2;
    if (scanf("%d", &n) != 1) return 2;
    for (int i = 0; i < n; i++) {
        u64 v, a, b; char o;
        if (scanf("%llu %c %llu %llu", &v, &o, &a, &b) != 4) return 2;
        if (!idOf.count(a) || !idOf.count(b) || idOf.count(v)) { fprintf(stderr, "bad input line %d\n", i); return 2; }
        int id = cur.n++; cur.val[id] = v; cur.op[id] = o; cur.A[id] = idOf[a]; cur.B[id] = idOf[b]; cur.alive[id] = true; cur.pos[id] = i;
        isS[id] = false; isT[id] = false; idOf[v] = id; cur.len++;
    }
    for (u64 t : targets) {
        if (!idOf.count(t)) { fprintf(stderr, "target missing\n"); return 2; }
        int id = idOf[t]; if (!isS[id]) isT[id] = true;
    }
    for (int i = 0; i < MAXN; i++) poolIdx[i] = -1;
    for (int i = 0; i < cur.n; i++) pool.push_back(i);
    rebuildTable(true);

    if (!schedule()) {
        // The input does not fit 48 registers in any order we try. Accept it with a
        // larger cap and squeeze: the cap only goes down, to the peak of each accepted state.
        regCap = MAXN;
        if (!schedule()) { fprintf(stderr, "input cannot be ordered\n"); printState(cur); return 0; }
        regCap = lastPeak;
        fprintf(stderr, "input needs %d registers: squeezing\n", regCap);
    }
    for (size_t i = 0; i < order.size(); i++) cur.pos[order[i]] = (double)i;
    copyState(best, cur);
    int startLen = cur.len;

    auto t0 = chrono::steady_clock::now();
    long long moves = 0, accepted = 0, lastBest = 0, plateau = 0;
    vector<int> roots;
    while (true) {
        if ((moves & 15) == 0) {
            double el = chrono::duration<double>(chrono::steady_clock::now() - t0).count();
            if (el >= seconds) break;
        }
        moves++;
        size_t cap = (size_t)1 << tbits;
        if (tocc * 10 > cap * 6) { rebuildTable(false); if (tocc * 10 > cap * 3) rebuildTable(true); }
        copyState(pre, cur);
        buildUsers();
        memcpy(uc, ucnt, cur.n * sizeof(int));
        Rcnt = 0; broken.clear(); gcq.clear();
        double r = runi();
        int nroots = r < 0.85 ? 1 : (r < 0.95 ? 2 : 3);
        for (int q = 0; q < nroots; q++) {
            int x = pool[rbelow((int)pool.size())];
            for (int tries = 0; tries < 20 && isS[x]; tries++) x = pool[rbelow((int)pool.size())];
            cutRoot(x);
        }
        size_t w = 0;
        for (int u : broken) if (cur.alive[u] && cur.op[u] == '?') {
            bool dup = false; for (size_t j = 0; j < w; j++) if (broken[j] == u) dup = true;
            if (!dup) broken[w++] = u;
        }
        broken.resize(w);
        if (broken.empty() && Rcnt == 0) continue;
        for (int i = (int)broken.size() - 1; i > 0; i--) swap(broken[i], broken[rbelow(i + 1)]);
        int slack = (cur.len < best.len + maxUp && runi() < pUp) ? 1 : 0;
        int added = 0; bool ok = true;
        for (int u : broken) {
            int got = repair(u, Rcnt + slack - added);
            if (got < 0) { ok = false; break; }
            added += got;
        }
        if (ok) { cur.len = pre.len - Rcnt + added; ok = schedule(); }
        if (!ok) { loadState(pre); continue; }
        for (size_t i = 0; i < order.size(); i++) cur.pos[order[i]] = (double)i;
        accepted++;
        if (regCap > NREG) {      // squeezing: best follows the current state until it fits
            if (lastPeak < regCap) regCap = lastPeak < NREG ? NREG : lastPeak;
            if (regCap == NREG) fprintf(stderr, "fits %d registers at move %lld, len %d\n", NREG, moves, cur.len);
            if (cur.len <= best.len || regCap == NREG) { copyState(best, cur); lastBest = moves; }
            continue;
        }
        if (cur.len < best.len) fprintf(stderr, "improved %d -> %d at move %lld\n", best.len, cur.len, moves);
        if (cur.len <= best.len) { if (cur.len == best.len) plateau++; copyState(best, cur); lastBest = moves; }
        else if (moves - lastBest > backAfter) { loadState(best); lastBest = moves; }
    }
    double el = chrono::duration<double>(chrono::steady_clock::now() - t0).count();
    fprintf(stderr, "len %d -> %d | moves %lld (%.0f/s) accepted %lld plateau %lld | L0 %lld L1 %lld L2 %lld/%lld L3 %lld/%lld | sched fallback %lld fail %lld | table 2^%d\n",
            startLen, best.len, moves, moves / el, accepted, plateau, nL0, nL1, nL2, nL2try, nL3, nL3try, nSchedFallback, nSchedFail, tbits);
    printState(best);
    return 0;
}
