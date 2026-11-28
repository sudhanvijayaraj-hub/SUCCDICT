#pragma once
// B2: succinct backend (after Belazzougui, "Succinct dictionary matching with
// no slowdown", CPM 2010), built on the co-lex layout of colex.hpp.
//
// Components (m states, k terminal states, sigma symbols):
//
//   goto   L_    wavelet tree over the out-edge labels in state order   ~ m H0(L) bits
//          B_    unary degrees: for each state 1 0^deg, + select        ~ 2m bits
//          C_    first state of each last-symbol block                  sigma log m
//          g(u,c) = C[c] + rank_c(L, pos)   (property P3)
//   fail   BP_   failure tree as balanced parentheses (P1: preorder =
//                state order), fail(u) = rank(enclose(select(u+1))) - 1  ~ 2m bits
//   report T_    terminal bitvector + rank/select                       ~ m bits
//          R_    "u has a terminal proper suffix" filter                m bits
//          M_    marks, in BP_, the parentheses of terminal states (sd_vector)
//          BP2_  the marked subsequence of BP_ = report tree as BP      ~ 2k bits
//          report(u) = nearest marked parenthesis pair enclosing u's open paren
//   keys   key_  key id of the r-th terminal (co-lex order)            k log k bits
//
// Total: m (H0(L) + ~6) + O(k log k) bits. The k log k term is the price of
// returning the caller's pattern ids; Belazzougui's bound reports patterns
// by co-lex rank instead.
//
// Speed: goto = 1 select + 1-2 wavelet-tree traversals; fail = select +
// enclose + rank; report = O(1) BP operations. Every sdsl support structure
// holds a pointer into a member bitvector, so the classes are neither
// copyable nor movable; Matcher constructs them in place.
#include <sac/colex.hpp>
#include <sac/sac.hpp>

#include <sdsl/bit_vectors.hpp>
#include <sdsl/bits.hpp>
#include <sdsl/bp_support.hpp>
#include <sdsl/construct.hpp>
#include <sdsl/int_vector.hpp>
#include <sdsl/wavelet_trees.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace sac {

// Goto only needs rank/access on L, never select: drop select support (the
// sdsl default carries two select_support_mcl) and use the 6.25%-overhead rank.
using wt_lean = sdsl::wt_huff_int<sdsl::bit_vector, sdsl::rank_support_v5<>, sdsl::select_support_scan<1>,
                                  sdsl::select_support_scan<0>>;

inline std::uint8_t bits_for_value(std::uint64_t v) {
  std::uint8_t b = 1;
  while (b < 64 && (v >> b) != 0) ++b;
  return b;
}

// Succinct goto function (properties P2 + P3 of the co-lex layout).
template <class WT = wt_lean>
class SuccinctGoto {
 public:
  SuccinctGoto() = default;
  SuccinctGoto(const SuccinctGoto&) = delete;
  SuccinctGoto& operator=(const SuccinctGoto&) = delete;

  void build(const ColexLayout& X) {
    m_ = X.m;
    sigma_ = X.sigma;
    const std::size_t nL = X.L.size();
    if (nL > 0) {
      sdsl::int_vector<> iv(nL, 0, bits_for_value(sigma_));
      for (std::size_t i = 0; i < nL; ++i) iv[i] = X.L[i];
      sdsl::construct_im(L_, iv, 0);
    }
    B_ = sdsl::bit_vector(m_ + nL, 0);
    for (state_t v = 0; v < m_; ++v) B_[X.L_start[v] + v] = 1;
    B_sel_ = sdsl::select_support_mcl<>(&B_);
    C_ = sdsl::int_vector<>(X.C.size(), 0, bits_for_value(m_));
    for (std::size_t c = 0; c < X.C.size(); ++c) C_[c] = X.C[c];
  }

  state_t go(state_t u, rank_t c) const {
    std::size_t s, e;
    edge_range(u, s, e);
    if (s == e) return npos;
    if (e - s <= kScan) {
      // Sorted block: one traversal per edge gives (rank, symbol) at once.
      for (std::size_t i = s; i < e; ++i) {
        const auto rs = L_.inverse_select(i);
        if (rs.second == c) return C_[c] + rs.first;
        if (rs.second > c) break;
      }
      return npos;
    }
    if (c > sigma_) return npos;
    const std::size_t rs = L_.rank(s, c);
    return L_.rank(e, c) > rs ? C_[c] + rs : npos;
  }

  std::size_t bits_L() const { return 8 * sdsl::size_in_bytes(L_); }
  std::size_t bits_B() const { return 8 * (sdsl::size_in_bytes(B_) + sdsl::size_in_bytes(B_sel_)); }
  std::size_t bits_C() const { return 8 * sdsl::size_in_bytes(C_); }

 private:
  static constexpr std::size_t kScan = 6;

  // Edges of u occupy L[s, e). B_ = 1 0^deg(0) 1 0^deg(1) ... ; one select
  // finds u's 1, and the next 1 is found by scanning words (degrees are small).
  void edge_range(state_t u, std::size_t& s, std::size_t& e) const {
    const std::size_t p = B_sel_.select(u + 1);
    s = p - u;
    e = next_one(p + 1) - (u + 1);
  }
  std::size_t next_one(std::size_t i) const {  // first 1 at position >= i, or size
    const std::size_t n = B_.size();
    if (i >= n) return n;
    const std::uint64_t* w = B_.data();
    std::size_t wi = i >> 6;
    std::uint64_t x = w[wi] & (~0ull << (i & 63));
    const std::size_t nw = (n + 63) >> 6;
    while (x == 0) {
      if (++wi >= nw) return n;
      x = w[wi];
    }
    const std::size_t pos = (wi << 6) + sdsl::bits::lo(x);
    return pos < n ? pos : n;
  }

  std::size_t m_ = 0;
  rank_t sigma_ = 0;
  WT L_;
  sdsl::bit_vector B_;
  sdsl::select_support_mcl<> B_sel_;
  sdsl::int_vector<> C_;
};

template <class WT = wt_lean>
class SuccinctAC {
 public:
  SuccinctAC(const std::vector<std::vector<rank_t>>& keys, rank_t sigma) {
    build(make_colex_layout(PointerAC(keys, sigma)));
  }
  explicit SuccinctAC(const ColexLayout& X) { build(X); }

  SuccinctAC(const SuccinctAC&) = delete;
  SuccinctAC& operator=(const SuccinctAC&) = delete;

  // ---- Backend contract ---------------------------------------------------
  state_t root() const { return 0; }
  state_t go(state_t u, rank_t c) const { return goto_.go(u, c); }

  state_t fail(state_t u) const {
    if (u == 0) return 0;
    return bp_.rank(bp_.enclose(bp_.select(u + 1))) - 1;
  }

  bool is_terminal(state_t u) const { return T_[u]; }
  pattern_t key(state_t u) const { return key_[T_rank_.rank(u)]; }

  state_t report(state_t u) const {
    if (!R_[u]) return npos;  // cheap filter: no terminal proper suffix
    const std::size_t p = bp_.select(u + 1);
    const std::size_t j = M_rank_.rank(p);  // marked parens before u's open paren
    if (j == 0) return npos;
    std::size_t o = j - 1;
    if (!BP2_[o]) {  // last marked paren is a close: go to its parent pair
      o = bp2_.enclose(bp2_.find_open(o));
      if (o == BP2_.size()) return npos;
    }
    return T_sel_.select(bp2_.rank(o));  // r-th terminal in preorder = state id
  }

  std::size_t num_states() const { return m_; }

  // ---- Space ---------------------------------------------------------------
  struct Breakdown {
    std::size_t goto_L, goto_B, goto_C, fail_bp, term, report, keys;
    std::size_t total() const { return goto_L + goto_B + goto_C + fail_bp + term + report + keys; }
  };
  Breakdown breakdown_bits() const {
    using sdsl::size_in_bytes;
    Breakdown b{};
    b.goto_L = goto_.bits_L();
    b.goto_B = goto_.bits_B();
    b.goto_C = goto_.bits_C();
    b.fail_bp = 8 * (size_in_bytes(BP_) + size_in_bytes(bp_));
    b.term = 8 * (size_in_bytes(T_) + size_in_bytes(T_rank_) + size_in_bytes(T_sel_));
    b.report = 8 * (size_in_bytes(R_) + size_in_bytes(M_) + size_in_bytes(M_rank_) + size_in_bytes(BP2_) +
                    size_in_bytes(bp2_));
    b.keys = 8 * size_in_bytes(key_);
    return b;
  }
  std::size_t space_bytes() const { return sizeof(*this) + breakdown_bits().total() / 8; }

 private:
  void build(const ColexLayout& X) {
    m_ = X.m;
    goto_.build(X);

    // failure tree as BP (ids are its preorder), with marks for terminals
    BP_ = sdsl::bit_vector(2 * m_, 0);
    sdsl::bit_vector marks(2 * m_, 0);
    std::size_t k = 0;
    {
      std::vector<state_t> stack;
      std::size_t pos = 0;
      auto close_top = [&] {
        const state_t w = stack.back();
        stack.pop_back();
        if (X.key[w] != npos_pattern) marks[pos] = 1;
        BP_[pos++] = 0;
      };
      for (state_t v = 0; v < m_; ++v) {
        while (!stack.empty() && v >= X.fail_end[stack.back()]) close_top();
        if (X.key[v] != npos_pattern) {
          marks[pos] = 1;
          ++k;
        }
        BP_[pos++] = 1;
        stack.push_back(v);
      }
      while (!stack.empty()) close_top();
    }
    bp_ = sdsl::bp_support_sada<>(&BP_);

    // report tree = marked subsequence of BP_
    BP2_ = sdsl::bit_vector(2 * k, 0);
    for (std::size_t i = 0, j = 0; i < BP_.size(); ++i)
      if (marks[i]) BP2_[j++] = BP_[i];
    if (k > 0) bp2_ = sdsl::bp_support_sada<>(&BP2_);  // k == 0 => R_ is all zero
    M_ = sdsl::sd_vector<>(marks);
    M_rank_ = sdsl::sd_vector<>::rank_1_type(&M_);

    // terminals, report filter, keys
    T_ = sdsl::bit_vector(m_, 0);
    R_ = sdsl::bit_vector(m_, 0);
    pattern_t max_key = 0;
    for (state_t v = 0; v < m_; ++v) {
      T_[v] = X.key[v] != npos_pattern;
      R_[v] = X.report[v] != npos;
      if (T_[v]) max_key = std::max(max_key, X.key[v]);
    }
    T_rank_ = sdsl::rank_support_v5<>(&T_);
    T_sel_ = sdsl::select_support_mcl<>(&T_);
    key_ = sdsl::int_vector<>(k, 0, bits_for_value(max_key));
    for (state_t v = 0, r = 0; v < m_; ++v)
      if (T_[v]) key_[r++] = X.key[v];
  }

  std::size_t m_ = 0;
  SuccinctGoto<WT> goto_;

  sdsl::bit_vector BP_;
  sdsl::bp_support_sada<> bp_;

  sdsl::bit_vector T_;
  sdsl::rank_support_v5<> T_rank_;
  sdsl::select_support_mcl<> T_sel_;
  sdsl::bit_vector R_;
  sdsl::sd_vector<> M_;
  sdsl::sd_vector<>::rank_1_type M_rank_;
  sdsl::bit_vector BP2_;
  sdsl::bp_support_sada<> bp2_;

  sdsl::int_vector<> key_;
};

using SuccinctACDefault = SuccinctAC<>;

}  // namespace sac
