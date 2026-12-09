// Minimal stand-in for the parts of GoogleTest used by re-edit's TestMediaLibrary.cpp, so it can run unchanged
// without fetching GoogleTest. A failed ASSERT_* reports and returns from the test.
#pragma once

#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace gtest_shim {

struct Test
{
  const char *name;
  std::function<void()> body;
};

inline std::vector<Test> &tests()
{
  static std::vector<Test> t;
  return t;
}

inline bool &failed()
{
  static bool f = false;
  return f;
}

struct Registrar
{
  Registrar(const char *name, std::function<void()> body) { tests().push_back({name, std::move(body)}); }
};

template<typename T, typename = void>
struct streamable : std::false_type {};
template<typename T>
struct streamable<T, std::void_t<decltype(std::declval<std::ostream &>() << std::declval<const T &>())>> : std::true_type {};

template<typename T>
std::string show(const T &v)
{
  if constexpr(std::is_enum_v<T>)
    return std::to_string(static_cast<long long>(v));
  else
  {
    std::ostringstream s;
    if constexpr(streamable<T>::value)
      s << v;
    else
      s << "?";
    return s.str();
  }
}

inline void fail(const char *file, int line, const std::string &what)
{
  failed() = true;
  std::cerr << file << ":" << line << ": failure: " << what << std::endl;
}

} // namespace gtest_shim

#define GTEST_SHIM_CAT2(a, b) a##b
#define GTEST_SHIM_CAT(a, b) GTEST_SHIM_CAT2(a, b)
#define TEST(Suite, Name)                                                                                  \
  static void Suite##_##Name();                                                                            \
  static gtest_shim::Registrar GTEST_SHIM_CAT(gtest_shim_reg_, __LINE__)(#Suite "." #Name, Suite##_##Name); \
  static void Suite##_##Name()

#define GTEST_SHIM_CMP(a, b, op)                                                                                    \
  do                                                                                                                \
  {                                                                                                                 \
    const auto gtest_shim_a = (a);                                                                                 \
    const auto gtest_shim_b = (b);                                                                                 \
    if(!(gtest_shim_a op gtest_shim_b))                                                                             \
    {                                                                                                               \
      gtest_shim::fail(__FILE__, __LINE__,                                                                          \
                       std::string(#a " " #op " " #b " (") + gtest_shim::show(gtest_shim_a) + " vs " +              \
                         gtest_shim::show(gtest_shim_b) + ")");                                                     \
      return;                                                                                                       \
    }                                                                                                               \
  } while(false)

#define ASSERT_EQ(a, b) GTEST_SHIM_CMP(a, b, ==)
#define ASSERT_NE(a, b) GTEST_SHIM_CMP(a, b, !=)
#define ASSERT_LE(a, b) GTEST_SHIM_CMP(a, b, <=)
#define ASSERT_TRUE(c)                                         \
  do                                                           \
  {                                                            \
    if(!(c))                                                   \
    {                                                          \
      gtest_shim::fail(__FILE__, __LINE__, "expected true: " #c); \
      return;                                                  \
    }                                                          \
  } while(false)
#define ASSERT_FALSE(c) ASSERT_TRUE(!(c))
