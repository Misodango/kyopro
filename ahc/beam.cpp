// 出典: https://github.com/Misodango/kyopro/blob/main/ahc/beam.cpp
// ビームサーチ (acc の main.cpp の `// clang-format on` より下に貼る)
// 例題: N x N グリッドの (0, 0) から T 手で上下左右に動き、
//       初めて踏んだマスの得点を集める。「問題ごと」の所を書き換える。
// 候補は (評価値, hash, 親, 行動) だけで作り、残ったものだけ状態を作る。
// 環境変数 P_<name> があればその値、なければ def を返す (ジャッジ上は常に def)
// 例: P_T0=50 ./a.out。run.py / tune.py はこれで値を変えて回す
double param(const char *name, double def) {
  const char *v = getenv(("P_" + string(name)).c_str());
  return v ? atof(v) : def;
}

const double TL = param("TL", 1900); // ms

struct Timer {
  chrono::steady_clock::time_point st = chrono::steady_clock::now();
  double ms() const {
    return chrono::duration<double, milli>(chrono::steady_clock::now() - st)
        .count();
  }
};

struct Rng {
  ull x = 88172645463325252ULL;
  ull next() {
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    return x;
  }
  int nextInt(int n) { return next() % n; }                    // [0, n)
  int nextInt(int l, int r) { return l + nextInt(r - l + 1); } // [l, r]
  double nextDouble() { return (next() >> 11) * 0x1.0p-53; }   // [0, 1)
};

Timer timer;
Rng rng;

// 評価値の重み。eval = score + W1 * f1 + ... の形にして tune.py で決める
const double W1 = param("W1", 0);
const int WIDTH = param("WIDTH", 500);

// ---- 入力 (問題ごと) ----
constexpr int N = 20, T = 100;
constexpr int dx[4] = {0, 1, 0, -1}, dy[4] = {1, 0, -1, 0};
int cell[N * N];
ull zobPos[N * N], zobVis[N * N]; // Zobrist hash 用の乱数
void input() {
  // 例: 本番は cin で読む
  rep(i, N * N) cell[i] = rng.nextInt(1, 99);
  rep(i, N * N) zobPos[i] = rng.next(), zobVis[i] = rng.next();
}

// ---- 状態 (問題ごと) ----
struct State {
  int pos = 0;
  ll score = 0;
  ull hash = 0; // 同じ局面を同じ値にする (Zobrist)
  bitset<N * N> vis;
};

State initState() {
  State s;
  s.vis[0] = 1;
  s.score = cell[0];
  s.hash = zobPos[0] ^ zobVis[0];
  return s;
}

// s から行動 d を取れるならその先のマス、取れないなら -1
int nextPos(const State &s, int d) {
  int x = s.pos / N + dx[d], y = s.pos % N + dy[d];
  if (x < 0 || x >= N || y < 0 || y >= N)
    return -1;
  return x * N + y;
}

void applyAction(State &s, int d) {
  int np = nextPos(s, d);
  s.hash ^= zobPos[s.pos] ^ zobPos[np];
  s.pos = np;
  if (!s.vis[np]) {
    s.vis[np] = 1;
    s.score += cell[np];
    s.hash ^= zobVis[np];
  }
}

// ---- ビームサーチ ----
struct Cand {
  double eval; // ビームで比べる値 (大きいほど良い)
  ull hash;
  int parent; // cur での添字
  int act;
};

vector<pii> hist; // hist[id] = (親の id, 行動)。行動列の復元用

vi restore(int id) {
  vi acts;
  for (; hist[id].fi >= 0; id = hist[id].fi)
    acts.pb(hist[id].se);
  reverse(all(acts));
  return acts;
}

// 問題ごと: 途中解を合法な完成解へ補完する。この例では未訪問得点が
// 最大の隣接マスへ進む。固定長出力が必要なら、時間切れでも補完を行う。
vi greedyComplete(vi acts) {
  State s = initState();
  if ((int)acts.size() > T)
    return {};
  for (int d : acts) {
    if (d < 0 || d >= 4 || nextPos(s, d) < 0)
      return {};
    applyAction(s, d);
  }
  while ((int)acts.size() < T) {
    int best = -1;
    ll gain = -1;
    rep(d, 4) {
      int np = nextPos(s, d);
      if (np >= 0) {
        ll value = s.vis[np] ? 0 : cell[np];
        if (best < 0 || value > gain)
          best = d, gain = value;
      }
    }
    if (best < 0)
      return {}; // 補完不能。探索側は保存済みの完成解へ戻す
    acts.pb(best);
    applyAction(s, best);
  }
  return acts;
}

ll replay(const vi &acts);

vi beamSearch(int width) {
  vi fallback = greedyComplete({});
  // 例題では必ず完成できる。移植先では別の確実な初期解を用意する。
  assert((int)fallback.size() == T);
  const double limitMs = TL - 20; // 補完・復元・出力用の余裕
  if (width <= 0 || timer.ms() >= limitMs)
    return fallback;
  hist = {{-1, -1}};
  vector<pair<State, int>> cur = {{initState(), 0}}; // (状態, hist の id)
  rep(turn, T) {
    if (timer.ms() >= limitMs)
      break;
    // 候補を列挙する (問題ごと)。状態はまだ作らない
    vector<Cand> cand;
    bool timedOut = false;
    rep(i, cur.size()) {
      if ((i & 63) == 0 && timer.ms() >= limitMs) {
        timedOut = true;
        break;
      }
      const State &s = cur[i].fi;
      rep(d, 4) {
        int np = nextPos(s, d);
        if (np < 0)
          continue;
        ll score = s.score;
        ull hash = s.hash ^ zobPos[s.pos] ^ zobPos[np];
        if (!s.vis[np])
          score += cell[np], hash ^= zobVis[np];
        // 特徴量 f1 (例): 移動先の隣にある未訪問マスの得点の合計
        double f1 = 0;
        rep(e, 4) {
          int x = np / N + dx[e], y = np % N + dy[e];
          if (0 <= x && x < N && 0 <= y && y < N && !s.vis[x * N + y] &&
              x * N + y != np)
            f1 += cell[x * N + y];
        }
        cand.pb({score + W1 * f1, hash, (int)i, (int)d});
      }
    }
    if (timedOut || cand.empty())
      break;

    // 評価値の降順に、同じ hash を除きながら width 個まで残す
    sort(all(cand),
         [](const Cand &a, const Cand &b) { return a.eval > b.eval; });
    if (timer.ms() >= limitMs)
      break;
    unordered_set<ull> seen;
    vector<pair<State, int>> nxt;
    for (const Cand &c : cand) {
      if ((int)nxt.size() >= width)
        break;
      if (!seen.insert(c.hash).se)
        continue;
      State s = cur[c.parent].fi;
      applyAction(s, c.act);
      hist.pb({cur[c.parent].se, c.act});
      nxt.pb({s, (int)hist.size() - 1});
    }
    if (nxt.empty())
      break;
    cur.swap(nxt);
    if (timer.ms() >= limitMs)
      break;
  }
  int best = 0;
  rep(i, cur.size()) if (cur[i].fi.score > cur[best].fi.score) best = i;
  vi candidate = greedyComplete(restore(cur[best].se));
  if ((int)candidate.size() == T && replay(candidate) > replay(fallback))
    return candidate;
  return fallback;
}

// 行動列を最初からなぞってスコアを出す (探索とは別に検証する)
ll replay(const vi &acts) {
  State s = initState();
  for (int d : acts) {
    if (nextPos(s, d) < 0)
      return -1;
    applyAction(s, d);
  }
  return s.score;
}

int main() {
  cin.tie(0)->sync_with_stdio(0);
  input();
  ll greedy = replay(beamSearch(1)); // width = 1 は貪欲
  vi acts = beamSearch(WIDTH);
  ll score = replay(acts);
  cerr << "greedy=" << greedy << " beam=" << score << " time=" << timer.ms()
       << "ms" << endl;
  assert((int)acts.size() == T); // 重みを入れると greedy に負けることもある
  for (int d : acts)
    cout << "RDLU"[d];
  cout << '\n';
}
