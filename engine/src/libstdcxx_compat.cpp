// BB10 only: definitions missing from the static libstdc++ that the GCC 9 QNX
// toolchain builds.
//
// libstdc++ defines basic_istream<char/wchar_t>::ignore(streamsize) in
// compatibility.cc, which relies on shared-library symbol versioning and so
// is left out of libstdc++.a. istream.o in the static archive still references
// them, so linking the engine with -static-libstdc++ fails without these.
// The engine itself never calls ignore(); this keeps the link complete.
#include <istream>

namespace {
template <typename CharT>
std::basic_istream<CharT>& ignoreImpl(std::basic_istream<CharT>& in, std::streamsize n) {
  using Traits = typename std::basic_istream<CharT>::traits_type;
  typename std::basic_istream<CharT>::sentry ok(in, true);
  if (!ok || n <= 0) return in;
  std::streamsize done = 0;
  while (done < n) {
    if (Traits::eq_int_type(in.rdbuf()->sbumpc(), Traits::eof())) {
      in.setstate(std::ios_base::eofbit);
      break;
    }
    ++done;
  }
  return in;
}
}  // namespace

namespace std {
template <>
basic_istream<char>& basic_istream<char>::ignore(streamsize n) {
  return ignoreImpl(*this, n);
}
#ifdef _GLIBCXX_USE_WCHAR_T
template <>
basic_istream<wchar_t>& basic_istream<wchar_t>::ignore(streamsize n) {
  return ignoreImpl(*this, n);
}
#endif
}  // namespace std
