// ac_match — small demo: search TEXT for every PATTERN with B0, B2 and KMP.
//
//   ac_match TEXT PATTERN [PATTERN ...]
//   ac_match "ushers" he she his hers
//
// Prints each occurrence (start, end, pattern) as found by B0, checks that B2
// and the KMP baseline find exactly the same ones, and prints the sizes.
#include <sac/automaton.hpp>
#include <sac/kmp.hpp>
#include <sac/pointer.hpp>
#include <sac/succinct.hpp>

#include <algorithm>
#include <iostream>
#include <string>
#include <vector>

int main(int argc, char** argv) {
  if (argc < 3) {
    std::cerr << "usage: ac_match TEXT PATTERN [PATTERN ...]\n";
    return 2;
  }
  const std::string text = argv[1];
  const std::vector<std::string> pats(argv + 2, argv + argc);

  sac::Matcher<sac::PointerAC> b0(pats);
  sac::Matcher<sac::SuccinctAC<>> b2(pats);
  const auto m0 = b0.find_all(text);
  const auto m2 = b2.find_all(text);
  const sac::KmpSet kmp(pats);
  auto mk = kmp.find_all(text), s0 = m0;  // KMP reports pattern by pattern: compare sorted
  std::sort(mk.begin(), mk.end());
  std::sort(s0.begin(), s0.end());
  const bool ok = m0 == m2 && s0 == mk;

  std::cout << "text: \"" << text << "\"  (" << pats.size() << " patterns, "
            << b0.backend().num_states() << " automaton states)\n";
  for (const auto& m : m0) {
    const std::size_t start = m.end + 1 - b0.dictionary().length(m.id);
    std::cout << "  [" << start << ", " << m.end << "]  " << pats[m.id] << '\n';
  }
  std::cout << m0.size() << " occurrence(s)\n"
            << "B2 agrees with B0: " << (m0 == m2 ? "yes" : "NO") << '\n'
            << "KMP agrees with B0: " << (s0 == mk ? "yes" : "NO") << '\n'
            << "B0 pointer  automaton: " << b0.backend().space_bytes() << " bytes\n"
            << "B2 succinct automaton: " << b2.backend().space_bytes() << " bytes\n"
            << "KMP patterns + tables: " << kmp.space_bytes() << " bytes\n";
  return ok ? 0 : 1;
}
