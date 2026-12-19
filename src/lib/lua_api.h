#ifndef LIB_LUA_API_H_
#define LIB_LUA_API_H_

#ifdef __GNUC__
#define LUAWRAPPER_LOCAL __attribute__((visibility("hidden")))
#else
#define LUAWRAPPER_LOCAL
#endif

extern "C" {
#include <lua.h>
#include <lualib.h>
#include <lauxlib.h>
#include "lua-compat.h"
}

#endif /* LIB_LUA_API_H_ */
