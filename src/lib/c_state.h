#ifndef LIB_C_STATE_H_
#define LIB_C_STATE_H_

#include "lua_api.h"

#include <memory>
#include <utility>
#include <vector>

//--- C_State
// Lua uses setjmp/longjmp to handle Lua exceptions by default,
// unfortunately the approach may cause memory leakage in C++. It's
// possible to let Lua use C++ exceptions, but little of freestanding
// Lua libraries are compiled with C++.
//
// To workaround it, the code sequence protected by lua_pcall() should
// not rely on destructors. Instead the resources should be registered
// here, so that they can be freed outside the call when exception
// happens.
class LUAWRAPPER_LOCAL C_State {
  struct B {
    virtual ~B() {};
  };

  template<typename T>
  struct I : public B {
    T value;
    template<typename... Args>
    I(Args &&... args)
      : value(std::forward<Args>(args)...) {}
  };

  std::vector<std::unique_ptr<B>> list;
public:
  template<typename T, typename... Args>
  T &alloc(Args &&... args) {
    auto r = new I<T>(std::forward<Args>(args)...);
    list.emplace_back(r);
    return r->value;
  }
};

#endif /* LIB_C_STATE_H_ */
