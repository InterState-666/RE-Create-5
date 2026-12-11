#include <gtest/gtest.h>

int main()
{
  int failures = 0;
  for(auto &t: gtest_shim::tests())
  {
    gtest_shim::failed() = false;
    t.body();
    std::cout << (gtest_shim::failed() ? "FAIL " : "PASS ") << t.name << std::endl;
    failures += gtest_shim::failed() ? 1 : 0;
  }
  std::cout << failures << " failed out of " << gtest_shim::tests().size() << std::endl;
  return failures == 0 ? 0 : 1;
}
