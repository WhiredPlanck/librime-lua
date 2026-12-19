#ifndef LIB_USERDATA_H_
#define LIB_USERDATA_H_

#include "lua_api.h"

#include <memory>
#include <type_traits>
#include <typeinfo>

struct LUAWRAPPER_LOCAL LuaTypeInfo {
  const std::type_info *ti;
  size_t hash;

  template<typename T>
  static const LuaTypeInfo &make() {
    auto &i = typeid(T);
    static LuaTypeInfo r = {&i, i.hash_code()};
    return r;
  }

  const char *name() const {
    return ti->name();
  }

  bool operator==(const LuaTypeInfo &o) const {
    return hash == o.hash && *ti == *o.ti;
  }
};

namespace LuaImpl {

// Metatables are registered under the address of their LuaTypeInfo, so that
// pushing and checking userdata never interns the (long) mangled type name.
inline char kTypeFieldKey = 0;   // metatable field: const LuaTypeInfo*
inline char kUdataCacheKey = 0;  // registry key: userdata cache
inline char kMethodsKey = 0;     // metatable field: method table
inline char kVarsGetKey = 0;     // metatable field: property getters
inline char kVarsSetKey = 0;     // metatable field: property setters

template <typename T>
struct IsSharedPtr : std::false_type {};
template <typename U>
struct IsSharedPtr<std::shared_ptr<U>> : std::true_type {};

// Pushing the same object across the boundary repeatedly would otherwise add
// one userdata per crossing. The cache maps (type, object) to a single
// userdata, so scripts also see stable object identity. Values are weak: an
// entry disappears together with the last script reference. While an entry
// exists its userdata owns the object, so a different object can never be
// allocated at that address and returned for it.
inline bool push_cached(lua_State *L, const LuaTypeInfo *type,
                        const void *obj) {
  lua_rawgetp(L, LUA_REGISTRYINDEX, &kUdataCacheKey);
  if (lua_isnil(L, -1)) {
    lua_pop(L, 1);
    return false;
  }
  lua_rawgetp(L, -1, type);
  if (lua_isnil(L, -1)) {
    lua_pop(L, 2);
    return false;
  }
  lua_rawgetp(L, -1, obj);
  if (lua_isnil(L, -1)) {
    lua_pop(L, 3);
    return false;
  }
  lua_remove(L, -2);  // per-type table
  lua_remove(L, -2);  // cache
  return true;
}

inline void store_cached(lua_State *L, const LuaTypeInfo *type,
                         const void *obj, int idx) {
  idx = xlua_absindex(L, idx);
  lua_rawgetp(L, LUA_REGISTRYINDEX, &kUdataCacheKey);
  if (lua_isnil(L, -1)) {
    lua_pop(L, 1);
    lua_newtable(L);
    lua_newtable(L);
    lua_pushliteral(L, "v");
    lua_setfield(L, -2, "__mode");
    lua_setmetatable(L, -2);
    lua_pushvalue(L, -1);
    lua_rawsetp(L, LUA_REGISTRYINDEX, &kUdataCacheKey);
  }
  const int cache = xlua_absindex(L, -1);
  lua_rawgetp(L, cache, type);
  if (lua_isnil(L, -1)) {
    lua_pop(L, 1);
    lua_newtable(L);
    lua_pushvalue(L, -1);
    lua_rawsetp(L, cache, type);
  }
  const int by_type = xlua_absindex(L, -1);
  lua_pushvalue(L, idx);
  lua_rawsetp(L, by_type, obj);
  lua_pop(L, 2);
}

#if LUA_VERSION_NUM == 501
// Lua 5.1 (and LuaJIT, which reports the same version) separates finalizable
// userdata before clearing weak tables, so an entry can outlive the object's
// finalizer and later resolve to a userdata whose object was already
// destroyed. Drop the entry while the object is still owned.
inline void erase_cached(lua_State *L, const LuaTypeInfo *type,
                         const void *obj) {
  lua_rawgetp(L, LUA_REGISTRYINDEX, &kUdataCacheKey);
  if (lua_isnil(L, -1)) {
    lua_pop(L, 1);
    return;
  }
  lua_rawgetp(L, -1, type);
  if (!lua_isnil(L, -1)) {
    lua_pushnil(L);
    lua_rawsetp(L, -2, obj);
  }
  lua_pop(L, 2);
}
#endif

inline void push_metatable(lua_State *L, const LuaTypeInfo *type) {
  lua_rawgetp(L, LUA_REGISTRYINDEX, type);
}

inline void register_metatable(lua_State *L, const LuaTypeInfo *type) {
  lua_pushvalue(L, -1);
  lua_rawsetp(L, LUA_REGISTRYINDEX, type);
}

inline void *testudata(lua_State *L, int i, const LuaTypeInfo *type) {
  void *p = lua_touserdata(L, i);
  if (!p || !lua_getmetatable(L, i))
    return nullptr;
  lua_rawgetp(L, LUA_REGISTRYINDEX, type);
  const bool match = lua_rawequal(L, -1, -2);
  lua_pop(L, 2);
  return match ? p : nullptr;
}

inline const char *received_type(lua_State *L, int i) {
  if (lua_type(L, i) == LUA_TUSERDATA && lua_getmetatable(L, i)) {
    lua_rawgetp(L, -1, &kTypeFieldKey);
    const LuaTypeInfo *other = (const LuaTypeInfo *)lua_touserdata(L, -1);
    lua_pop(L, 2);
    if (other)
      return other->name();
  }
  return luaL_typename(L, i);
}

inline void type_error(lua_State *L, int i, const LuaTypeInfo *type) {
  luaL_argerror(L, i, lua_pushfstring(L, "%s expected, got %s",
                                      type->name(), received_type(L, i)));
}

inline void *checkudata(lua_State *L, int i, const LuaTypeInfo *type) {
  void *p = testudata(L, i, type);
  if (!p)
    type_error(L, i, type);
  return p;
}

// Pushes the metatable registered for `type`, creating it if needed. Types
// that share a metatable (a value type and its reference type) reuse the
// table the name is already registered under.
inline void push_metatable(lua_State *L, const LuaTypeInfo *type,
                           lua_CFunction gc) {
  push_metatable(L, type);
  if (lua_isnil(L, -1)) {
    lua_pop(L, 1);
    luaL_newmetatable(L, type->name());
    lua_pushlightuserdata(L, (void *)type);
    lua_rawsetp(L, -2, &kTypeFieldKey);
  }
  if (gc) {
    lua_pushcfunction(L, gc);
    lua_setfield(L, -2, "__gc");
  }
  register_metatable(L, type);
}

}  // namespace LuaImpl

#endif /* LIB_USERDATA_H_ */
