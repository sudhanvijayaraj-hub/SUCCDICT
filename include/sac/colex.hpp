#pragma once
// Co-lexicographic ("reverse-label") state numbering.
//
// Let s(u) be the label of state u (root = empty string). Number the states
// by the lexicographic order of their REVERSED labels, rev(s(u)). With this
// numbering (Belazzougui, CPM 2010) three properties hold, and every succinct
// component of B2 rests on one of them:
//
//  (P1) Failure tree = preorder. fail(u) is the longest proper suffix of s(u)
//       that is a state, i.e. rev(s(fail(u))) is the longest proper prefix of
//       rev(s(u)) that is a state. So the failure tree is the trie of reversed
//       labels, and lexicographic order of reversed labels is its preorder.
//       => store it as balanced parentheses; fail(u) = parent(u).
//
//  (P2) Last-symbol blocks. rev(s(u)) starts with the last symbol of s(u),
//       so states whose label ends in c form one contiguous block
//       [C[c], C[c+1]).
//
//  (P3) Goto preserves order. For fixed c, rev(s(u)c) = c . rev(s(u)), so
//       u < v  =>  g(u,c) < g(v,c). Together with (P2):
//           g(u,c) = C[c] + #{ c-edges leaving states < u }
//                  = C[c] + rank_c(L, pos)        (XBW / FM-index LF step)
//       where L lists every state's out-edge labels in state order and pos is
//       the position of u's c-edge in L.
//
// This header computes the numbering (prefix doubling over parent pointers,
// O(m log m log depth)), materialises a ColexLayout of plain arrays in the
// new numbering, and verifies P1-P3. B2 (succinct.hpp) is a compressed
// version of exactly these arrays.
#include <sac/pointer.hpp>
#include <sac/sac.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <string>
#include <utility>
#include <vector>

namespace sac {

// The functions below take any trie type with PointerAC's introspection API
// (num_states, root, parent, in_symbol, depth, edges, fail, report, key, sigma).

// colex rank of every B0 state (index = B0 id). rounds_out = doubling rounds.
template <class Trie>
std::vector<state_t> colex_ranks(const Trie& a, unsigned* rounds_out = nullptr) {
  const std::size_t m = a.num_states();
  // rank[u] encodes the first 2^j symbols of rev(s(u)); 0 = empty string (root
  // only), so labels that run out sort before any symbol, as required.
  std::vector<std::uint64_t> rank(m), next(m);
  std::vector<state_t> anc(m), anc2(m);  // anc[u] = 2^j-th ancestor (root is absorbing)
  for (state_t u = 0; u < m; ++u) {
    rank[u] = (u == a.root()) ? 0 : a.in_symbol(u);
    anc[u] = (u == a.root()) ? a.root() : a.parent(u);
  }
  std::vector<state_t> idx(m);
  std::iota(idx.begin(), idx.end(), state_t{0});

  unsigned rounds = 0;
  for (;;) {
    ++rounds;
    auto key = [&](state_t u) { return std::make_pair(rank[u], rank[anc[u]]); };
    std::sort(idx.begin(), idx.end(), [&](state_t x, state_t y) { return key(x) < key(y); });
    std::uint64_t r = 0;
    next[idx[0]] = 0;
    for (std::size_t i = 1; i < m; ++i) {
      if (key(idx[i]) != key(idx[i - 1])) ++r;
      next[idx[i]] = r;
    }
    rank.swap(next);
    if (r + 1 == m) break;  // all labels distinguished
    for (state_t u = 0; u < m; ++u) anc2[u] = anc[anc[u]];
    anc.swap(anc2);
  }
  if (rounds_out) *rounds_out = rounds;
  return std::vector<state_t>(rank.begin(), rank.end());
}

// Plain arrays in colex numbering (state 0 = root).
struct ColexLayout {
  std::size_t m = 0;
  rank_t sigma = 0;
  unsigned rounds = 0;

  std::vector<state_t> colex_of;  // B0 id -> colex id
  std::vector<state_t> b0_of;     // colex id -> B0 id

  std::vector<state_t> fail;              // fail[v] < v (v > 0)
  std::vector<state_t> report;            // npos or a proper fail-ancestor
  std::vector<pattern_t> key;             // npos_pattern if not terminal
  std::vector<std::uint32_t> depth;
  std::vector<rank_t> in;                 // last symbol of s(v); 0 for root; non-decreasing
  std::vector<state_t> fail_end;          // fail subtree of v = [v, fail_end[v])

  // Goto (XBW): edges of v are L[L_start[v] .. L_start[v+1]), sorted by symbol.
  std::vector<rank_t> L;
  std::vector<std::size_t> L_start;       // size m + 1
  std::vector<std::size_t> L_rank;        // L_rank[i] = #{ j < i : L[j] == L[i] }
  std::vector<state_t> C;                 // size sigma + 2; block of c = [C[c], C[c+1])

  // g(v, c) via (P3); npos if v has no c-edge.
  state_t go(state_t v, rank_t c) const {
    auto first = L.begin() + L_start[v], last = L.begin() + L_start[v + 1];
    auto it = std::lower_bound(first, last, c);
    if (it == last || *it != c) return npos;
    return C[c] + L_rank[it - L.begin()];
  }
};

template <class Trie>
ColexLayout make_colex_layout(const Trie& a) {
  ColexLayout X;
  X.m = a.num_states();
  X.sigma = a.sigma();
  X.colex_of = colex_ranks(a, &X.rounds);
  X.b0_of.assign(X.m, 0);
  for (state_t u = 0; u < X.m; ++u) X.b0_of[X.colex_of[u]] = u;

  X.fail.resize(X.m);
  X.report.resize(X.m);
  X.key.resize(X.m);
  X.depth.resize(X.m);
  X.in.resize(X.m);
  X.L.reserve(X.m ? X.m - 1 : 0);
  X.L_start.reserve(X.m + 1);
  for (state_t v = 0; v < X.m; ++v) {
    const state_t u = X.b0_of[v];
    X.fail[v] = X.colex_of[a.fail(u)];
    X.report[v] = a.report(u) == npos ? npos : X.colex_of[a.report(u)];
    X.key[v] = a.key(u);
    X.depth[v] = static_cast<std::uint32_t>(a.depth(u));
    X.in[v] = a.in_symbol(u);
    X.L_start.push_back(X.L.size());
    for (const auto& e : a.edges(u)) X.L.push_back(e.c);  // B0 edges are sorted by symbol
  }
  X.L_start.push_back(X.L.size());

  std::vector<std::size_t> seen(X.sigma + 2, 0);
  X.L_rank.resize(X.L.size());
  for (std::size_t i = 0; i < X.L.size(); ++i) X.L_rank[i] = seen[X.L[i]]++;

  // C[c] = #states whose last symbol is < c  (root has "symbol" 0)
  std::vector<std::size_t> cnt(X.sigma + 2, 0);
  for (state_t v = 0; v < X.m; ++v) ++cnt[X.in[v]];
  X.C.assign(X.sigma + 2, 0);
  for (rank_t c = 1; c < X.sigma + 2; ++c) X.C[c] = X.C[c - 1] + cnt[c - 1];

  // Fail-subtree ends. Accumulate sizes deepest-first: the trie's own ids are
  // BFS (depth-monotone) and fail always has smaller depth, so this stays
  // correct even when P1 fails (structural tries, M7). fail_end is only
  // meaningful as an interval when P1 holds.
  std::vector<state_t> size(X.m, 1);
  for (state_t u = X.m; u-- > 1;) {
    const state_t v = X.colex_of[u];
    size[X.fail[v]] += size[v];
  }
  X.fail_end.resize(X.m);
  for (state_t v = 0; v < X.m; ++v) X.fail_end[v] = v + size[v];
  return X;
}

// Checks P1-P3 (and bookkeeping) against the B0 automaton the layout came
// from. Returns "" if everything holds, else a description of the first failure.
template <class Trie>
std::string verify_colex_layout(const ColexLayout& X, const Trie& a) {
  auto fail_msg = [](const std::string& what, state_t v) { return what + " (colex state " + std::to_string(v) + ")"; };
  const std::size_t m = X.m;
  if (m != a.num_states()) return "state count differs";
  if (m == 0) return "empty automaton";
  if (X.colex_of[a.root()] != 0) return "root is not colex state 0";
  {
    std::vector<bool> hit(m, false);
    for (auto v : X.colex_of) {
      if (v >= m || hit[v]) return "colex_of is not a permutation";
      hit[v] = true;
    }
  }
  // Contents: fail/report/key are the B0 values, renumbered. (The structural
  // checks below alone would accept e.g. a leaf re-hung under the root.)
  for (state_t v = 0; v < m; ++v) {
    const state_t u = X.b0_of[v];
    if (X.colex_of[u] != v) return fail_msg("b0_of is not the inverse of colex_of", v);
    if (X.fail[v] != X.colex_of[a.fail(u)]) return fail_msg("fail differs from B0", v);
    const state_t r = a.report(u) == npos ? npos : X.colex_of[a.report(u)];
    if (X.report[v] != r) return fail_msg("report differs from B0", v);
    if (X.key[v] != a.key(u)) return fail_msg("key differs from B0", v);
  }
  // P2: last symbols non-decreasing; blocks agree with C.
  for (state_t v = 1; v < m; ++v) {
    if (X.in[v] == 0) return fail_msg("non-root state with empty last symbol", v);
    if (X.in[v] < X.in[v - 1]) return fail_msg("last symbols not non-decreasing (P2)", v);
    if (v < X.C[X.in[v]] || v >= X.C[X.in[v] + 1]) return fail_msg("state outside its C block (P2)", v);
  }
  // P1: fail[v] < v, and ids are exactly the preorder of the failure tree
  // (DFS with children in id order must visit 0, 1, 2, ...).
  if (X.fail[0] != 0) return "fail(root) != root";
  for (state_t v = 1; v < m; ++v)
    if (X.fail[v] >= v) return fail_msg("fail(v) >= v (P1)", v);
  {
    std::vector<std::size_t> first_child(m + 1, 0);
    for (state_t v = 1; v < m; ++v) ++first_child[X.fail[v] + 1];
    for (std::size_t i = 1; i <= m; ++i) first_child[i] += first_child[i - 1];
    std::vector<state_t> kids(m ? m - 1 : 0);
    {
      auto pos = first_child;
      for (state_t v = 1; v < m; ++v) kids[pos[X.fail[v]]++] = v;  // ascending v
    }
    std::vector<std::pair<state_t, std::size_t>> st{{0, first_child[0]}};
    state_t expect = 1;
    while (!st.empty()) {
      auto& [u, i] = st.back();
      if (i < first_child[u + 1]) {
        const state_t c = kids[i++];
        if (c != expect) return fail_msg("failure-tree preorder != colex order (P1)", c);
        ++expect;
        st.push_back({c, first_child[c]});
      } else {
        st.pop_back();
      }
    }
    if (expect != m) return "failure tree does not reach all states";
  }
  for (state_t v = 0; v < m; ++v) {
    // subtree intervals must nest: fail_end of v within its parent's
    if (v > 0 && X.fail_end[v] > X.fail_end[X.fail[v]]) return fail_msg("fail subtree not nested", v);
    const state_t r = X.report[v];
    if (r != npos) {
      if (r >= v || X.fail_end[r] <= v) return fail_msg("report(v) is not a proper fail-ancestor", v);
      if (X.key[r] == npos_pattern) return fail_msg("report(v) is not terminal", v);
    }
  }
  // P3: formula agrees with the real targets, and per-symbol targets increase.
  std::vector<state_t> last_target(X.sigma + 2, npos);
  for (state_t v = 0; v < m; ++v) {
    const state_t u = X.b0_of[v];
    for (const auto& e : a.edges(u)) {
      const state_t want = X.colex_of[e.to];
      if (X.go(v, e.c) != want) return fail_msg("goto formula C[c] + rank_c(L) wrong (P3)", v);
      if (last_target[e.c] != npos && want <= last_target[e.c]) return fail_msg("goto not order-preserving (P3)", v);
      last_target[e.c] = want;
    }
  }
  return "";
}

}  // namespace sac
