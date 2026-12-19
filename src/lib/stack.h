#ifndef LIB_STACK_H_
#define LIB_STACK_H_

#include "lua_api.h"

// Restores the Lua stack to the depth it had when the guard was created,
// unless the caller releases it. Failed multi-step pushes use this so they
// leave no partial values behind.
class LUAWRAPPER_LOCAL StackRestore {
public:
  explicit StackRestore(lua_State *L) : L_(L), top_(lua_gettop(L)) {}
  ~StackRestore() {
    if (armed_) {
      lua_settop(L_, top_);
    }
  }

  StackRestore(const StackRestore &) = delete;
  StackRestore &operator=(const StackRestore &) = delete;

  void release() { armed_ = false; }

private:
  lua_State *L_;
  int top_;
  bool armed_ = true;
};

#endif /* LIB_STACK_H_ */
