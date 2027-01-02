#pragma once
#include <string>

// ============================================================================
// MetaKeys — single source of truth for the meta blackboard counter registry.
//
// Every entry is a fully qualified `<namespace>.<key>` name:
//   meta.<key>     session/save-scoped counter (survives rollback + save/load)
//   profile.<key>  installation-scoped counter (survives across saves)
//
// The C++ side builds its table from GALITY_META_COUNTERS(X);
// devtools/scripts/validate_script.py scans this header for `X("<name>")`
// (same technique it uses for REGISTER_FX in src/fx/*.hpp), so the DSL
// validator and the engine cannot drift apart.
//
// Entries are string literals because a dot is not a valid C++ token inside
// a macro argument (`X(meta.rollbacks)` would not compile).
// ============================================================================
#define GALITY_META_COUNTERS(X) \
    X("meta.rollbacks")         \
    X("meta.saves")             \
    X("meta.autosaves")         \
    X("meta.loads")             \
    X("profile.launches")       \
    X("profile.playthroughs")

namespace MetaKeys {

#define GALITY_META_NAME_ENTRY(name) name,
inline constexpr const char* kCounterNames[] = {
    GALITY_META_COUNTERS(GALITY_META_NAME_ENTRY)
};
#undef GALITY_META_NAME_ENTRY

inline bool isSessionKey(const std::string& name) {
    return name.rfind("meta.", 0) == 0;
}

inline bool isProfileKey(const std::string& name) {
    return name.rfind("profile.", 0) == 0;
}

// Reserved names may be read in IF conditions but never written by scripts.
inline bool isReservedName(const std::string& name) {
    return isSessionKey(name) || isProfileKey(name);
}

inline bool isKnownKey(const std::string& name) {
    for (const char* key : kCounterNames) {
        if (name == key) return true;
    }
    return false;
}

} // namespace MetaKeys
