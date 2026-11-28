// ac_tests: checks that B0 (pointer), B2 (succinct) and the KMP baseline
// report exactly the same occurrences as a brute-force matcher, and that the co-lex layout B2 is
// built from satisfies properties P1-P3. No test framework: prints one line
// per test and exits non-zero on the first failure.
#include <sac/automaton.hpp>
#include <sac/colex.hpp>
#include <sac/kmp.hpp>
#include <sac/pointer.hpp>
#include <sac/succinct.hpp>

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <random>
#include <string>
#include <vector>

using namespace sac;

namespace {

int failures = 0;

void check(bool ok, const std::string& what) {
  if (!ok) {
    ++failures;
    std::cerr << "FAIL: " << what << '\n';
  }
}

// O(n * d) oracle: every (end, id) with pats[id] == text[end-|p|+1 .. end].
std::vector<Match> brute_force(const std::vector<std::string>& pats, const std::string& text) {
  std::vector<Match> out;
  for (pattern_t id = 0; id < pats.size(); ++id) {
    const auto& p = pats[id];
    if (p.empty() || p.size() > text.size()) continue;
    for (std::size_t s = 0; s + p.size() <= text.size(); ++s)
      if (text.compare(s, p.size(), p) == 0) out.push_back({s + p.size() - 1, id});
  }
  std::sort(out.begin(), out.end());
  return out;
}

template <class B>
std::vector<Match> run(const std::vector<std::string>& pats, const std::string& text) {
  auto v = Matcher<B>(pats).find_all(text);
  std::sort(v.begin(), v.end());
  return v;
}

std::vector<Match> run_kmp(const std::vector<std::string>& pats, const std::string& text) {
  auto v = KmpSet(pats).find_all(text);
  std::sort(v.begin(), v.end());
  return v;
}

// B0, B2 and KMP must all agree with the oracle on (pats, text), both when
// reporting every occurrence and when reporting only which patterns occur.
void agree(const std::vector<std::string>& pats, const std::string& text, const std::string& name) {
  const auto want = brute_force(pats, text);
  check(run<PointerAC>(pats, text) == want, name + " [B0]");
  check(run<SuccinctAC<>>(pats, text) == want, name + " [B2]");
  check(run_kmp(pats, text) == want, name + " [KMP]");
  std::vector<pattern_t> present;
  for (const auto& m : want) present.push_back(m.id);
  std::sort(present.begin(), present.end());
  present.erase(std::unique(present.begin(), present.end()), present.end());
  check(Matcher<PointerAC>(pats).present_ids(text) == present, name + " [B0 presence]");
  check(Matcher<SuccinctAC<>>(pats).present_ids(text) == present, name + " [B2 presence]");
  check(KmpSet(pats).present_ids(text) == present, name + " [KMP presence]");
}

std::vector<std::vector<rank_t>> ranked(const std::vector<std::string>& pats) {
  Dictionary d = Dictionary::from_strings(pats);
  Alphabet a(d.keys());
  std::vector<std::vector<rank_t>> out;
  for (const auto& k : d.keys()) out.push_back(a.ranks(k));
  return out;
}

}  // namespace

int main() {
  // 1. The textbook example: {he, she, his, hers} in "ushers".
  {
    const std::vector<std::string> pats = {"he", "she", "his", "hers"};
    const std::vector<Match> want = {{3, 0}, {3, 1}, {5, 3}};
    check(run<PointerAC>(pats, "ushers") == want, "ushers [B0]");
    check(run<SuccinctAC<>>(pats, "ushers") == want, "ushers [B2]");
    check(run_kmp(pats, "ushers") == want, "ushers [KMP]");
    std::cout << "ok  classic example {he, she, his, hers} in \"ushers\"\n";
  }

  // 2. Edge cases: empty inputs, nested/overlapping patterns, duplicates,
  //    symbols outside the alphabet, high bytes, NUL.
  {
    using V = std::vector<std::string>;
    const std::vector<std::pair<V, std::string>> cases = {
        {{}, "abc"},
        {{"", ""}, "abc"},
        {{"abc"}, ""},
        {{"abc"}, "abc"},
        {{"abcd"}, "abc"},
        {{"a", "aa", "aaa", "aaaa"}, "aaaaaaa"},
        {{"ab", "ab", "b", "", "ab"}, "abab"},
        {{"abcab", "bcab", "cab", "ab", "b"}, "xabcabcabx"},
        {{"abcd", "bce"}, "abce"},
        {{"abc", "xyz"}, "ab#bc!abc?xyz"},
        {{"\xff\x80", "\x80"}, "\x80\xff\x80\x80"},
        {{std::string(1, '\0') + "a"}, std::string("b\0a\0a", 5)},
        {{"aab", "ab", "b"}, "aaaab"},
    };
    for (std::size_t i = 0; i < cases.size(); ++i) agree(cases[i].first, cases[i].second, "edge case " + std::to_string(i));
    std::cout << "ok  " << cases.size() << " edge cases\n";
  }

  // 3. Random differential testing against brute force, small and large alphabets.
  {
    std::mt19937_64 rng(42);
    int n = 0;
    for (unsigned sigma : {2u, 4u, 26u, 200u}) {
      for (int it = 0; it < 300; ++it, ++n) {
        auto sym = [&] { return static_cast<char>('!' + rng() % sigma); };
        std::vector<std::string> pats(1 + rng() % 40);
        for (auto& p : pats) {
          p.resize(1 + rng() % 8);
          for (auto& c : p) c = sym();
        }
        std::string text;
        const std::size_t len = rng() % 400;
        while (text.size() < len) {
          if (rng() % 3 == 0) text += pats[rng() % pats.size()];  // plant matches
          else text += sym();
        }
        agree(pats, text, "random sigma=" + std::to_string(sigma) + " #" + std::to_string(it));
        if (failures) return 1;
      }
    }
    std::cout << "ok  " << n << " random dictionaries vs brute force (sigma 2, 4, 26, 200),\n"
              << "    all occurrences and presence only\n";
  }

  // 4. Co-lex layout: properties P1 (failure tree = preorder), P2 (last-symbol
  //    blocks) and P3 (goto = C[c] + rank_c(L, pos)) hold on random tries.
  {
    std::mt19937_64 rng(7);
    for (int it = 0; it < 200; ++it) {
      std::vector<std::string> pats(1 + rng() % 60);
      for (auto& p : pats) {
        p.resize(1 + rng() % 10);
        for (auto& c : p) c = static_cast<char>('a' + rng() % (2 + it % 10));
      }
      PointerAC b0(ranked(pats), Alphabet(Dictionary::from_strings(pats).keys()).sigma());
      const std::string err = verify_colex_layout(make_colex_layout(b0), b0);
      check(err.empty(), "colex layout #" + std::to_string(it) + ": " + err);
    }
    std::cout << "ok  co-lex properties P1, P2, P3 on 200 random tries\n";
  }

  // 5. Space: B2 must be far smaller than B0 on a non-trivial dictionary.
  {
    std::mt19937_64 rng(3);
    std::vector<std::string> pats(20000);
    for (auto& p : pats) {
      p.resize(8 + rng() % 24);
      for (auto& c : p) c = static_cast<char>('a' + rng() % 26);
    }
    Matcher<PointerAC> b0(pats);
    Matcher<SuccinctAC<>> b2(pats);
    const double r = double(b0.backend().space_bytes()) / b2.backend().space_bytes();
    check(r > 10, "B2 should be >10x smaller than B0");
    std::cout << "ok  space on 20,000 random patterns: B0 " << b0.backend().space_bytes() / 1024 << " KB, B2 "
              << b2.backend().space_bytes() / 1024 << " KB (" << r << "x smaller)\n";
  }

  if (failures) {
    std::cerr << failures << " check(s) failed\n";
    return 1;
  }
  std::cout << "all tests passed\n";
  return 0;
}
