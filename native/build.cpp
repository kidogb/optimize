// From-scratch constructor.
//
//   build <seconds> <seed> [beam=48] [keepBelow=0] [noise=0.3] < puzzle.txt > result.txt
//
// Same text format as lns. The input program is only used when keepBelow > 0:
// then its values below keepBelow (with their recipes) are kept as a starting
// layer, and everything above is rebuilt from scratch.
//
// One construction:
//   P  = present values (starts, kept layer, everything built so far)
//   D1 = new values one operation away from P
//   Repeat until every target is present:
//     for each missing target t, search backwards from t for a short chain
//       t <- x op p          (p in P, cost 1 per step)
//       t <- x*m + d, x*m - d (m small in P, d in P, cost 2)
//     that ends in a value of P (cost 0) or of D1 (cost 1);
//     build the cheapest chain (ties broken at random) and add its values to P.
// Restarts with different random choices until time is up; prints the best.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unordered_map>
#include <unordered_set>
#include <vector>
using namespace std;
typedef unsigned long long u64;
typedef unsigned __int128 u128;

static u64 LIMIT;
static u64 rs = 88172645463325252ULL;
static inline u64 rnd() { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs; }
static inline double runi() { return (double)(rnd() >> 11) * (1.0 / 9007199254740992.0); }

struct Rec { char op; u64 a, b; };
struct Step { u64 v; char op; u64 a, b; };

// ------------------------------------------------------------ construction state
struct Builder {
    vector<u64> P;                       // present values
    unordered_map<u64, Rec> rec;         // recipe of every non-start present value
    unordered_set<u64> pset;
    unordered_map<u64, Rec> d1;          // one step away (not present)
    vector<Step> steps;
    vector<u64> smallP;                  // present values usable as multipliers
    void addD1(u64 a, u64 b) {
        auto put = [&](u64 r, char o, u64 x, u64 y) {
            if (r == 0 || r > LIMIT || pset.count(r)) return;
            d1.emplace(r, Rec{o, x, y});
        };
        if (a + b <= LIMIT) put(a + b, '+', a, b);
        if ((u128)a * b <= LIMIT) put(a * b, '*', a, b);
        if (a > b) put(a - b, '-', a, b); else if (b > a) put(b - a, '-', b, a);
        if (a >= b) { if (a % b == 0) put(a / b, '/', a, b); }
        else if (b % a == 0) put(b / a, '/', b, a);
    }
    void add(u64 v, char op, u64 a, u64 b, bool start) {
        if (pset.count(v)) return;
        pset.insert(v);
        d1.erase(v);
        if (!start) { rec[v] = Rec{op, a, b}; steps.push_back({v, op, a, b}); }
        P.push_back(v);
        if (v > 1 && v < 4096) smallP.push_back(v);
        for (u64 p : P) addD1(v, p);
    }
};

// ------------------------------------------------------------ backward chain search
struct Node { u64 x; int parent; char kind; char op; u64 p, d; };   // kind 1: w = x op p ; 2: w = x*p + d or x*p - d (op '+'/'-')
static vector<Node> nodes;

// Plan for one target: list of forward steps to add, cost = its size.
static bool planTarget(Builder& B, u64 t, int beam, double noise, int maxDepth, vector<Step>& out, int bound) {
    nodes.clear();
    nodes.push_back({t, -1, 0, 0, 0, 0});
    vector<int> layer = {0};
    int bestCost = bound, bestNode = -1; bool bestViaD1 = false;
    unordered_set<u64> seen; seen.insert(t);
    vector<pair<double, int>> cand;
    for (int depth = 0; depth < maxDepth && !layer.empty(); depth++) {
        if (depth + 1 >= bestCost) break;
        cand.clear();
        for (int ni : layer) {
            u64 w = nodes[ni].x;
            auto child = [&](u64 x, char kind, char op, u64 p, u64 d, int c) {
                if (x == 0 || x > LIMIT || seen.count(x)) return;
                int cost = depth + c;
                if (B.pset.count(x)) {
                    if (cost < bestCost) { nodes.push_back({x, ni, kind, op, p, d}); bestCost = cost; bestNode = (int)nodes.size() - 1; bestViaD1 = false; }
                    return;
                }
                if (cost + 1 < bestCost && B.d1.count(x)) {
                    nodes.push_back({x, ni, kind, op, p, d}); bestCost = cost + 1; bestNode = (int)nodes.size() - 1; bestViaD1 = true;
                    return;
                }
                if (cost + 2 >= bestCost) return;
                seen.insert(x);
                nodes.push_back({x, ni, kind, op, p, d});
                double h = log2((double)x) + (c - 1) * 6.0 + noise * runi() * 4.0;
                cand.push_back({h, (int)nodes.size() - 1});
            };
            for (u64 p : B.P) {
                if (w > p) child(w - p, 1, '+', p, 0, 1);
                if (w + p <= LIMIT) child(w + p, 1, '-', p, 0, 1);     // w = x - p
                if (p > w) child(p - w, 1, 'r', p, 0, 1);               // w = p - x
                if (p > 1) {
                    if (w % p == 0) child(w / p, 1, '*', p, 0, 1);
                    if ((u128)w * p <= LIMIT) child(w * p, 1, '/', p, 0, 1);  // w = x / p
                    if (p > w && p % w == 0) child(p / w, 1, 'q', p, 0, 1);  // w = p / x
                }
            }
            int nm = 0;
            for (u64 m : B.smallP) {
                if (++nm > 24) break;
                u64 r = w % m;
                for (u64 d : B.P) {
                    if (d >= w) continue;
                    if (d % m == r && d != 0 && w > d) child((w - d) / m, 2, '+', m, d, 2);  // w = x*m + d
                    if ((d % m) == (m - r) % m && w + d <= LIMIT) child((w + d) / m, 2, '-', m, d, 2); // w = x*m - d
                }
            }
        }
        if (cand.empty()) break;
        sort(cand.begin(), cand.end());
        layer.clear();
        for (size_t i = 0; i < cand.size() && (int)layer.size() < beam; i++) layer.push_back(cand[i].second);
    }
    if (bestNode < 0) return false;
    // forward steps: first the D1 value, then walk the parents back up to t
    out.clear();
    int ni = bestNode;
    if (bestViaD1) { u64 x = nodes[ni].x; Rec r = B.d1[x]; out.push_back({x, r.op, r.a, r.b}); }
    while (nodes[ni].parent >= 0) {
        const Node& nd = nodes[ni];
        u64 w = nodes[nd.parent].x, x = nd.x;
        if (nd.kind == 1) {
            switch (nd.op) {
                case '+': out.push_back({w, '+', x, nd.p}); break;
                case '-': out.push_back({w, '-', x, nd.p}); break;
                case 'r': out.push_back({w, '-', nd.p, x}); break;
                case '*': out.push_back({w, '*', x, nd.p}); break;
                case '/': out.push_back({w, '/', x, nd.p}); break;
                case 'q': out.push_back({w, '/', nd.p, x}); break;
            }
        } else {
            u64 xm = x * nd.p;
            out.push_back({xm, '*', x, nd.p});
            if (nd.op == '+') out.push_back({w, '+', xm, nd.d}); else out.push_back({w, '-', xm, nd.d});
        }
        ni = nd.parent;
    }
    return true;
}

static vector<u64> starts, targets;
static chrono::steady_clock::time_point deadline;
static vector<Step> input;

static bool construct(int beam, u64 keepBelow, double noise, int bound, vector<Step>& result) {
    Builder B;
    for (u64 s : starts) B.add(s, 0, 0, 0, true);
    if (keepBelow) for (auto& s : input) if (s.v < keepBelow && B.pset.count(s.a) && B.pset.count(s.b)) B.add(s.v, s.op, s.a, s.b, false);
    vector<u64> todo;
    for (u64 t : targets) if (!B.pset.count(t)) todo.push_back(t);
    vector<Step> plan, bestPlan;
    while (!todo.empty()) {
        if ((int)B.steps.size() >= bound) return false;
        if (chrono::steady_clock::now() > deadline) return false;
        // cheapest plan among missing targets, random ties; look at a random subset when many remain
        int bestCost = 1 << 30; int bestI = -1; double bestKey = 1e18;
        for (size_t i = 0; i < todo.size(); i++) {
            if (!planTarget(B, todo[i], beam, noise, 24, plan, min(bestCost + 1, 40))) continue;
            int c = (int)plan.size();
            double key = c + noise * runi();
            if (key < bestKey) { bestKey = key; bestCost = c; bestI = (int)i; bestPlan = plan; }
        }
        if (bestI < 0) return false;
        for (auto& s : bestPlan) B.add(s.v, s.op, s.a, s.b, false);
        // the target and any other targets made along the way are done
        vector<u64> rest;
        for (u64 t : todo) if (!B.pset.count(t)) rest.push_back(t);
        todo.swap(rest);
    }
    // drop values nobody needs
    unordered_set<u64> need(targets.begin(), targets.end());
    vector<Step> keep;
    for (int i = (int)B.steps.size() - 1; i >= 0; i--) {
        auto& s = B.steps[i];
        if (need.count(s.v)) { keep.push_back(s); need.insert(s.a); need.insert(s.b); }
    }
    reverse(keep.begin(), keep.end());
    result = keep;
    return true;
}

int main(int argc, char** argv) {
    double secs = argc > 1 ? atof(argv[1]) : 10;
    u64 seed = argc > 2 ? strtoull(argv[2], 0, 10) : 1;
    int beam = argc > 3 ? atoi(argv[3]) : 48;
    u64 keepBelow = argc > 4 ? strtoull(argv[4], 0, 10) : 0;
    double noise = argc > 5 ? atof(argv[5]) : 0.3;
    rs ^= seed * 0x9E3779B97F4A7C15ULL; for (int i = 0; i < 8; i++) rnd();
    int k, m, n;
    if (scanf("%llu", &LIMIT) != 1) return 2;
    if (scanf("%d", &k) != 1) return 2;
    starts.resize(k); for (auto& s : starts) if (scanf("%llu", &s) != 1) return 2;
    if (scanf("%d", &m) != 1) return 2;
    targets.resize(m); for (auto& t : targets) if (scanf("%llu", &t) != 1) return 2;
    if (scanf("%d", &n) != 1) n = 0;
    for (int i = 0; i < n; i++) { Step s; if (scanf("%llu %c %llu %llu", &s.v, &s.op, &s.a, &s.b) != 4) return 2; input.push_back(s); }

    auto t0 = chrono::steady_clock::now();
    deadline = t0 + chrono::milliseconds((long long)(secs * 3000) + 5000);   // a single construction may overrun a little
    vector<Step> best, cur;
    int tries = 0, ok = 0, first = -1;
    int bound = n > 0 ? 2 * n + 20 : 1000;
    while (true) {
        double el = chrono::duration<double>(chrono::steady_clock::now() - t0).count();
        if (tries > 0 && el >= secs) break;
        tries++;
        if (tries > 1) deadline = t0 + chrono::milliseconds((long long)(secs * 1000));
        if (construct(beam, keepBelow, tries == 1 ? 0.0 : noise, best.empty() ? bound : (int)best.size(), cur)) {
            ok++;
            if (first < 0) first = (int)cur.size();
            if (best.empty() || cur.size() < best.size()) best = cur;
        }
    }
    fprintf(stderr, "input %d  first %d  best %zu  tries %d ok %d\n", n, first, best.size(), tries, ok);
    printf("%zu\n", best.size());
    for (auto& s : best) printf("%llu %c %llu %llu\n", s.v, s.op, s.a, s.b);
    return best.empty() ? 1 : 0;
}
