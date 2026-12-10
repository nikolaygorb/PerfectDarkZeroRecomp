// Standalone: clang++ -std=c++23 tests/confirmation_pointer_test.cpp -o confirmation_test
#include "../src/mouse/confirmation_pointer.h"
#include <cassert>
#include <limits>
int main() {
  using namespace confirmation_pointer;
  assert(Action(u"A_Button", u"buttonOK", 480, 20, 500, 40) == 0x1000);
  assert(Action(u"B_Button", u"buttonCancel", 480, 20, 500, 40) == 0x2000);
  assert(!Action(u"A_Button", u"buttonCancel", 480, 20, 500, 40));
  assert(!Action(u"A_Button", u"buttonOK", 100, 20, 500, 40));
  assert(!Action(u"A_Button", u"buttonOK", 501, 20, 500, 40));
  assert(!Action(u"A_Button", u"buttonOK", 480, 41, 500, 80));
  assert(!Action(u"A_Button", u"buttonOK", 480, 20, std::numeric_limits<float>::infinity(), 40));
  Press p; assert(!p.Poll(100)); p.Start(0x1000, 100);
  assert(p.Poll(100) == 0x1000 && p.Poll(179) == 0x1000);
  assert(!p.Poll(180)); p.Start(0x2000, 200); assert(p.Poll(220) == 0x2000);
  p.Clear(); assert(!p.Poll(221));
}
