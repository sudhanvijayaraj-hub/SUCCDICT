#pragma once
// B0: the uncompressed reference automaton. Speed baseline and the structure
// B2 is built from (colex.hpp converts a PointerAC into the co-lex layout).
//
// States are numbered in BFS order (root = 0), so depth is non-decreasing in
// the state id. Each node keeps its outgoing edges sorted by symbol rank.
// Space: Theta(m) machine words, ~ 40 bytes/state + 16 bytes/edge.
#include <sac/sac.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <queue>
#include <unordered_map>
#include <vector>

namespace sac {

class PointerAC {
 public:
  struct Edge {
    rank_t c;
    state_t to;
  };

  PointerAC(const std::vector<std::vector<rank_t>>& keys, rank_t sigma)
      : PointerAC(keys, sigma, [](rank_t c, std::size_t) { return c; }) {}

  // `rel(c, L)` gives the symbol that edge symbol c becomes when it is read
  // after a window of length L (0 = no such symbol). Plain matching: identity.
  template <class Rel>
  PointerAC(const std::vector<std::vector<rank_t>>& keys, rank_t sigma, Rel&& rel) : sigma_(sigma) {
    build_trie(keys);
    build_failure_and_report(rel);
  }

  // ---- Backend contract ---------------------------------------------------
  state_t root() const { return 0; }

  state_t go(state_t u, rank_t c) const {
    const auto& e = nodes_[u].edges;
    if (e.size() <= kLinearScan) {
      for (const auto& x : e)
        if (x.c == c) return x.to;
      return npos;
    }
    auto it = std::lower_bound(e.begin(), e.end(), c, [](const Edge& x, rank_t v) { return x.c < v; });
    return (it != e.end() && it->c == c) ? it->to : npos;
  }

  state_t fail(state_t u) const { return nodes_[u].fail; }
  bool is_terminal(state_t u) const { return nodes_[u].key != npos_pattern; }
  pattern_t key(state_t u) const { return nodes_[u].key; }
  state_t report(state_t u) const { return nodes_[u].report; }
  std::size_t num_states() const { return nodes_.size(); }

  std::size_t space_bytes() const {
    std::size_t b = sizeof(*this) + nodes_.capacity() * sizeof(Node);
    for (const auto& n : nodes_) b += n.edges.capacity() * sizeof(Edge);
    return b;
  }

  // ---- Introspection (tests, and conversion into other backends) ----------
  rank_t sigma() const { return sigma_; }
  std::size_t depth(state_t u) const { return nodes_[u].depth; }
  state_t parent(state_t u) const { return nodes_[u].parent; }
  rank_t in_symbol(state_t u) const { return nodes_[u].in; }  // label of edge parent->u
  const std::vector<Edge>& edges(state_t u) const { return nodes_[u].edges; }
  std::size_t num_edges() const { return nodes_.size() - 1; }

 private:
  static constexpr std::size_t kLinearScan = 8;

  struct Node {
    std::vector<Edge> edges;          // sorted by c
    state_t fail = 0;
    state_t report = npos;
    state_t parent = npos;
    pattern_t key = npos_pattern;
    std::uint32_t depth = 0;
    rank_t in = 0;
  };

  void build_trie(const std::vector<std::vector<rank_t>>& keys) {
    // Insert keys into a trie whose children are found through a temporary
    // hash map, so construction is O(d) expected even for huge alphabets.
    struct Tmp {
      state_t parent;
      rank_t in;
      std::uint32_t depth;
      pattern_t key;
    };
    std::vector<Tmp> tmp{{npos, 0, 0, npos_pattern}};
    std::unordered_map<std::uint64_t, state_t> child;
    child.reserve(keys.size() * 4);
    auto edge_key = [](state_t u, rank_t c) { return (static_cast<std::uint64_t>(u) << 32) | c; };

    for (pattern_t id = 0; id < keys.size(); ++id) {
      state_t u = 0;
      for (rank_t c : keys[id]) {
        auto [it, fresh] = child.emplace(edge_key(u, c), tmp.size());
        if (fresh) tmp.push_back({u, c, tmp[u].depth + 1, npos_pattern});
        u = it->second;
      }
      tmp[u].key = id;  // keys are unique, so each terminal gets exactly one
    }

    // Renumber in BFS order (by depth, then parent, then symbol) so ids are
    // deterministic and depth-monotone.
    std::vector<std::vector<Edge>> kids(tmp.size());
    for (state_t v = 1; v < tmp.size(); ++v) kids[tmp[v].parent].push_back({tmp[v].in, v});
    std::vector<state_t> new_id(tmp.size(), npos);
    std::vector<state_t> order{0};
    new_id[0] = 0;
    for (std::size_t i = 0; i < order.size(); ++i) {
      auto& ks = kids[order[i]];
      std::sort(ks.begin(), ks.end(), [](const Edge& a, const Edge& b) { return a.c < b.c; });
      for (const auto& e : ks) {
        new_id[e.to] = order.size();
        order.push_back(e.to);
      }
    }

    nodes_.resize(tmp.size());
    for (state_t old = 0; old < tmp.size(); ++old) {
      Node& n = nodes_[new_id[old]];
      n.key = tmp[old].key;
      n.depth = tmp[old].depth;
      n.in = tmp[old].in;
      n.parent = old == 0 ? npos : new_id[tmp[old].parent];
      n.edges.reserve(kids[old].size());
      for (const auto& e : kids[old]) n.edges.push_back({e.c, new_id[e.to]});
    }
  }

  template <class Rel>
  void build_failure_and_report(Rel& rel) {
    // BFS ids mean a plain loop over ids visits parents before children.
    nodes_[0].fail = 0;
    nodes_[0].report = npos;
    for (state_t u = 0; u < nodes_.size(); ++u) {
      for (const auto& [c, v] : nodes_[u].edges) {
        state_t f = 0;
        if (u != 0) {
          // label(v) = label(u) c. Its longest proper suffix in the trie is
          // (a suffix label(f) of label(u)) followed by c re-read after a
          // window of length depth(f).
          f = nodes_[u].fail;
          state_t w = npos;
          auto step = [&](state_t x) {
            const rank_t r = rel(c, nodes_[x].depth);
            return r == 0 ? npos : go(x, r);
          };
          while ((w = step(f)) == npos && f != 0) f = nodes_[f].fail;
          f = (w == npos) ? 0 : w;
        }
        nodes_[v].fail = f;
        nodes_[v].report = is_terminal(f) ? f : nodes_[f].report;
      }
    }
  }

  rank_t sigma_;
  std::vector<Node> nodes_;
};

}  // namespace sac
