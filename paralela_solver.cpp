/**
 * Programación Paralela – Juego del 15 (generalizado N×N)
 * Implementa T1–T12: impresión, movimientos, BFS, A* con h1/h2, versiones paralelas y métricas.
 * Compila: g++ -std=c++17 -O2 -pthread -o solver paralela_solver.cpp
 */

#include <iostream>
#include <vector>
#include <string>
#include <queue>
#include <unordered_set>
#include <array>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <chrono>
#include <iomanip>
#include <algorithm>
using namespace std;

// ========================= Utilidades de tiempo y métricas =========================
struct Metrics {
  uint64_t totalExpanded = 0;
  vector<uint64_t> expandedByThread; // tamaño = numThreads
  double elapsedSeconds = 0.0;
  double speedup = 1.0;   // secuencial_time / paralelo_time
  double efficiency = 1.0; // speedup / numThreads
};

static inline uint64_t nowNs() {
  return chrono::duration_cast<chrono::nanoseconds>(chrono::steady_clock::now().time_since_epoch()).count();
}

// =============================== Representación del tablero ===============================
struct Board {
  int N;            // N×N
  string cells;     // longitud N*N, '#' es vacío

  Board() : N(4), cells(16, '#') {}
  Board(int n, const string &s) : N(n), cells(s) {}

  int idx(int r, int c) const { return r * N + c; }
  pair<int,int> rc(int p) const { return {p / N, p % N}; }

  bool operator==(const Board &o) const { return N == o.N && cells == o.cells; }
};

struct BoardHasher {
  size_t operator()(const Board &b) const noexcept {
    return std::hash<string>()(b.cells) ^ (b.N * 1315423911u);
  }
};

// =============================== T1: impresión del tablero ===============================
static void printBoard(const Board &b) {
  for (int r = 0; r < b.N; ++r) {
    for (int c = 0; c < b.N; ++c) {
      cout << b.cells[b.idx(r, c)];
      if (c < b.N - 1) cout << " ";
    }
    if (r < b.N - 1) cout << "\n";
  }
}

// Construye objetivo "ABCDEFGHI...#" del tamaño adecuado
static string goalForN(int N) {
  string g;
  g.reserve(N * N);
  int total = N * N;
  // 1..(total-1) como letras consecutivas empezando en 'A'
  for (int i = 0; i < total - 1; ++i) g.push_back(char('A' + i));
  g.push_back('#');
  return g;
}

// =============================== Movimientos y utilidades ===============================
static int findBlank(const Board &b) {
  for (int i = 0; i < (int)b.cells.size(); ++i) if (b.cells[i] == '#') return i;
  return -1;
}

static inline bool inBounds(int x, int lo, int hi) { return x >= lo && x < hi; }

// T2: lista movimientos disponibles como strings exactos
static vector<string> listAvailableMoves(const Board &b) {
  vector<string> moves;
  int pos = findBlank(b);
  auto [r, c] = b.rc(pos);
  if (inBounds(r - 1, 0, b.N)) moves.push_back("UP");
  if (inBounds(r + 1, 0, b.N)) moves.push_back("DOWN");
  if (inBounds(c - 1, 0, b.N)) moves.push_back("LEFT");
  if (inBounds(c + 1, 0, b.N)) moves.push_back("RIGHT");
  return moves;
}

// T3: aplica un movimiento si es válido
static bool applyMove(Board &b, const string &move) {
  int pos = findBlank(b);
  auto [r, c] = b.rc(pos);
  int nr = r, nc = c;
  if (move == "UP") nr = r - 1; else if (move == "DOWN") nr = r + 1;
  else if (move == "LEFT") nc = c - 1; else if (move == "RIGHT") nc = c + 1; else return false;
  if (!inBounds(nr, 0, b.N) || !inBounds(nc, 0, b.N)) return false;
  int npos = b.idx(nr, nc);
  swap(b.cells[pos], b.cells[npos]);
  return true;
}

// Genera sucesores
static void generateSuccessors(const Board &b, vector<Board> &out) {
  static const array<string,4> MOV = {"UP","DOWN","LEFT","RIGHT"};
  out.clear();
  for (const string &m : MOV) {
    Board nb = b;
    if (applyMove(nb, m)) out.push_back(std::move(nb));
  }
}

// =============================== Heurísticas ===============================
// T6: h1 fichas fuera de lugar
static int h1_misplaced(const Board &b, const string &goal) {
  int mis = 0;
  for (int i = 0; i < (int)b.cells.size(); ++i) {
    if (b.cells[i] == '#') continue;
    if (b.cells[i] != goal[i]) ++mis;
  }
  return mis;
}

// T7: h2 Manhattan
static int h2_manhattan(const Board &b, const string &goal) {
  int N = b.N;
  int total = N * N;
  // mapa de destino por letra
  static thread_local array<int, 576> pos; // soporta hasta N<=24 (24*24=576)
  for (int i = 0; i < total; ++i) pos[i] = -1;
  for (int i = 0; i < total; ++i) {
    if (goal[i] == '#') continue;
    pos[goal[i] - 'A'] = i;
  }
  int sum = 0;
  for (int i = 0; i < total; ++i) {
    char ch = b.cells[i];
    if (ch == '#') continue;
    int gi = pos[ch - 'A'];
    int r1 = i / N, c1 = i % N;
    int r2 = gi / N, c2 = gi % N;
    sum += abs(r1 - r2) + abs(c1 - c2);
  }
  return sum;
}

// =============================== BFS (secuencial) ===============================
static int bfsShortestMoves(const Board &start, const string &goal, Metrics *metrics = nullptr) {
  if (start.cells == goal) return 0;
  unordered_set<string> visited;
  visited.reserve(100000);
  queue<pair<Board,int>> q;
  q.push({start, 0});
  visited.insert(start.cells);
  uint64_t expanded = 0;
  vector<Board> succ; succ.reserve(4);
  while (!q.empty()) {
    auto cur = q.front(); q.pop();
    generateSuccessors(cur.first, succ);
    for (const Board &nb : succ) {
      if (visited.insert(nb.cells).second) {
        if (nb.cells == goal) {
          if (metrics) { metrics->totalExpanded = expanded; }
          return cur.second + 1;
        }
        q.push({nb, cur.second + 1});
      }
    }
    ++expanded;
  }
  if (metrics) metrics->totalExpanded = expanded;
  return -1;
}

// =============================== A* (secuencial) ===============================
enum class Heur { H1, H2 };

static int aStarSolve(const Board &start, const string &goal, Heur heur, Metrics *metrics = nullptr) {
  if (start.cells == goal) return 0;
  struct Node { int f,g; Board b; };
  struct Cmp { bool operator()(const Node &a, const Node &b) const { return a.f > b.f; } };
  auto hfn = [&](const Board &b)->int { return heur==Heur::H1 ? h1_misplaced(b, goal) : h2_manhattan(b, goal); };
  priority_queue<Node, vector<Node>, Cmp> open;
  unordered_set<string> closed;
  open.push({hfn(start), 0, start});
  uint64_t expanded = 0;
  vector<Board> succ; succ.reserve(4);
  while (!open.empty()) {
    Node cur = open.top(); open.pop();
    if (!closed.insert(cur.b.cells).second) continue;
    if (cur.b.cells == goal) { if (metrics) metrics->totalExpanded = expanded; return cur.g; }
    generateSuccessors(cur.b, succ);
    for (const Board &nb : succ) {
      if (closed.find(nb.cells) != closed.end()) continue;
      int g2 = cur.g + 1;
      int f2 = g2 + hfn(nb);
      open.push({f2, g2, nb});
    }
    ++expanded;
  }
  if (metrics) metrics->totalExpanded = expanded;
  return -1;
}

// =============================== BFS paralela por niveles ===============================
static int bfsParallelLevel(const Board &start, const string &goal, int numThreads, Metrics &metrics) {
  if (start.cells == goal) return 0;
  unordered_set<string> visited;
  visited.reserve(100000);
  vector<Board> frontier, nextFrontier;
  frontier.push_back(start);
  visited.insert(start.cells);
  int depth = 0;
  metrics.expandedByThread.assign(numThreads, 0);

  while (!frontier.empty()) {
    // Explorar frontera actual en paralelo
    atomic<bool> found{false};
    string foundBoard;
    nextFrontier.clear();
    vector<vector<Board>> threadLocalNext(numThreads);

    auto t0 = nowNs();
    // Parallel for manual con std::threads
    vector<thread> threads;
    threads.reserve(numThreads);
    static mutex visMtx;
    for (int t = 0; t < numThreads; ++t) {
      threads.emplace_back([&, t]() {
        size_t total = frontier.size();
        size_t chunk = (total + numThreads - 1) / (size_t)numThreads;
        size_t begin = (size_t)t * chunk;
        size_t end = min(total, begin + chunk);
        vector<Board> succ; succ.reserve(4);
        for (size_t i = begin; i < end && !found.load(memory_order_relaxed); ++i) {
          generateSuccessors(frontier[i], succ);
          metrics.expandedByThread[t] += 1;
          for (const Board &nb : succ) {
            bool pushable = false;
            {
              lock_guard<mutex> lk(visMtx);
              if (visited.insert(nb.cells).second) pushable = true;
            }
            if (pushable) {
              if (nb.cells == goal) {
                found.store(true, memory_order_relaxed);
                foundBoard = nb.cells;
                break;
              }
              threadLocalNext[t].push_back(nb);
            }
          }
        }
      });
    }
    for (auto &th : threads) th.join();
    auto t1 = nowNs();
    metrics.elapsedSeconds += (t1 - t0) / 1e9;

    if (found.load()) return depth + 1;
    for (int t = 0; t < numThreads; ++t) {
      nextFrontier.insert(nextFrontier.end(), threadLocalNext[t].begin(), threadLocalNext[t].end());
    }
    frontier.swap(nextFrontier);
    ++depth;
  }
  return -1;
}

// =============================== A* paralela con cola prioritaria ===============================
static int aStarParallel(const Board &start, const string &goal, Heur heur, int numThreads, Metrics &metrics) {
  if (start.cells == goal) return 0;
  struct Node { int f,g; Board b; };
  struct Cmp { bool operator()(const Node &a, const Node &b) const { return a.f > b.f; } };
  auto hfn = [&](const Board &b)->int { return heur==Heur::H1 ? h1_misplaced(b, goal) : h2_manhattan(b, goal); };

  priority_queue<Node, vector<Node>, Cmp> open;
  unordered_set<string> closed;
  mutex pqMtx, closedMtx;
  condition_variable cv;
  bool done = false;
  int answer = -1;

  open.push({hfn(start), 0, start});

  metrics.expandedByThread.assign(numThreads, 0);
  auto worker = [&](int tid) {
    vector<Board> succ; succ.reserve(4);
    while (true) {
      Node cur;
      {
        unique_lock<mutex> lk(pqMtx);
        cv.wait(lk, [&]{ return done || !open.empty(); });
        if (done) return;
        cur = open.top();
        open.pop();
      }
      {
        lock_guard<mutex> lk(closedMtx);
        if (!closed.insert(cur.b.cells).second) continue;
      }
      if (cur.b.cells == goal) {
        answer = cur.g;
        done = true;
        cv.notify_all();
        return;
      }
      generateSuccessors(cur.b, succ);
      metrics.expandedByThread[tid] += 1;
      for (const Board &nb : succ) {
        {
          lock_guard<mutex> lk(closedMtx);
          if (closed.find(nb.cells) != closed.end()) continue;
        }
        int g2 = cur.g + 1;
        int f2 = g2 + hfn(nb);
        {
          lock_guard<mutex> lk(pqMtx);
          open.push({f2, g2, nb});
        }
        cv.notify_one();
      }
    }
  };

  auto t0 = nowNs();
  vector<thread> threads; threads.reserve(numThreads);
  for (int t = 0; t < numThreads; ++t) threads.emplace_back(worker, t);
  cv.notify_all();
  for (auto &th : threads) th.join();
  auto t1 = nowNs();
  metrics.elapsedSeconds = (t1 - t0) / 1e9;
  return answer;
}

// =============================== CLI y formatos de I/O ===============================
// Formatos exigidos:
// - Lectura de cadena de N*N chars, '#' para vacío.
// - Impresiones sin espacios extra, filas separadas por salto de línea.
// Modos:
//   print N BOARD
//   moves N BOARD           -> lista de movimientos en una línea separados por espacio
//   do N BOARD MOVE         -> imprime tablero resultante N×N
//   bfs N BOARD             -> mínimo número de movimientos
//   astar-h1 N BOARD        -> A* con h1
//   astar-h2 N BOARD        -> A* con h2
//   pbfs N BOARD T          -> BFS paralelo con T hilos + métricas
//   pastar-h1 N BOARD T     -> A* paralelo h1 con T hilos + métricas
//   pastar-h2 N BOARD T     -> A* paralelo h2 con T hilos + métricas

static void printMetrics(const Metrics &m, int /*numThreads*/) {
  cout << "\nMETRICS" << '\n';
  cout << fixed << setprecision(6);
  cout << "time=" << m.elapsedSeconds << "s" << '\n';
  cout << setprecision(3);
  cout << "speedup=" << m.speedup << '\n';
  cout << "efficiency=" << m.efficiency << '\n';
  cout << "expanded_by_thread=";
  for (int i = 0; i < (int)m.expandedByThread.size(); ++i) {
    if (i) cout << ' ';
    cout << m.expandedByThread[i];
  }
  cout << '\n';
}

int main(int argc, char **argv) {
  ios::sync_with_stdio(false);
  cin.tie(nullptr);
  if (argc < 4) {
    // Ejemplos exactos solicitados
    // Entrada de ejemplo (T1):
    // print 4 ABCDEFGHIJKLMNO#
    // Salida:
    // A B C D\nE F G H\nI J K L\nM N O #
    cerr << "Usage: [print|moves|do|bfs|astar-h1|astar-h2|pbfs|pastar-h1|pastar-h2] N BOARD [T]" << '\n';
    return 0;
  }
  string mode = argv[1];
  int N = stoi(argv[2]);
  string boardStr = argv[3];
  Board b(N, boardStr);
  string goal = goalForN(N);

  if (mode == "print") {
    printBoard(b);
    return 0;
  }
  if (mode == "moves") {
    auto mv = listAvailableMoves(b);
    for (size_t i = 0; i < mv.size(); ++i) { if (i) cout << ' '; cout << mv[i]; }
    return 0;
  }
  if (mode == "do") {
    if (argc < 5) { cerr << "MOVE required" << '\n'; return 1; }
    string mv = argv[4];
    applyMove(b, mv);
    printBoard(b);
    return 0;
  }
  if (mode == "bfs") {
    Metrics m; auto t0 = nowNs();
    int ans = bfsShortestMoves(b, goal, &m);
    auto t1 = nowNs();
    m.elapsedSeconds = (t1 - t0) / 1e9;
    cout << ans;
    return 0;
  }
  if (mode == "astar-h1" || mode == "astar-h2") {
    Heur h = (mode=="astar-h1"? Heur::H1 : Heur::H2);
    Metrics m; auto t0 = nowNs();
    int ans = aStarSolve(b, goal, h, &m);
    auto t1 = nowNs();
    m.elapsedSeconds = (t1 - t0) / 1e9;
    cout << ans;
    return 0;
  }
  if (mode == "pbfs" || mode == "pastar-h1" || mode == "pastar-h2") {
    if (argc < 5) { cerr << "T threads required" << '\n'; return 1; }
    int T = stoi(argv[4]);
    T = max(1, T);
    // medir secuencial para speedup/eficiencia
    Metrics mSeq; auto t0s = nowNs(); int seqAns = -1;
    if (mode == "pbfs") seqAns = bfsShortestMoves(b, goal, nullptr);
    else seqAns = aStarSolve(b, goal, mode=="pastar-h1"?Heur::H1:Heur::H2, nullptr);
    auto t1s = nowNs(); double seqTime = (t1s - t0s)/1e9;

    Metrics mPar;
    int parAns = -1;
    if (mode == "pbfs") parAns = bfsParallelLevel(b, goal, T, mPar);
    else parAns = aStarParallel(b, goal, mode=="pastar-h1"?Heur::H1:Heur::H2, T, mPar);

    mPar.speedup = (seqTime > 0 ? (seqTime / max(1e-12, mPar.elapsedSeconds)) : 0.0);
    mPar.efficiency = (T > 0 ? mPar.speedup / T : 0.0);
    cout << parAns;
    printMetrics(mPar, T);
    return 0;
  }

  cerr << "Unknown mode" << '\n';
  return 1;
}

/*
Paralelización y métricas:
- BFS paralela: se explora por niveles; la frontera se divide en bloques por hilo (std::thread). Se usa una tabla global de visitados con sección crítica corta; cada hilo acumula su conteo de nodos expandidos.
- A* paralelo: se comparte una cola prioritaria protegida por mutex/condvar. Cada hilo extrae el mejor nodo disponible, expande y re-inserta sucesores con su f=g+h. Se usa un conjunto cerrado con mutex para evitar estados repetidos. Terminación por bandera "done" cuando se alcanza la meta.
- Métricas: tiempo medido con clock monotónico; speedup = tiempo_secuencial / tiempo_paralelo; eficiencia = speedup / hilos; se reportan nodos expandidos por hilo.
*/


