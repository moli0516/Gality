#pragma once
// ============================================================================
// FXRegistry — singleton factory registry for FXBase modules
//
// Uses a Meyers singleton to avoid static-initialization-order problems:
// registration objects created during static initialization call
// FXRegistry::instance(), which constructs the registry on first use.
//
// REGISTER_FX(ClassName, "name") creates an inline variable, so header-only
// modules included from multiple translation units still register once.
// Duplicate names are rejected with a clear error log.
// ============================================================================

#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "FXBase.hpp"

class FXRegistry {
public:
    using Factory = std::function<std::unique_ptr<FXBase>()>;

    static FXRegistry& instance() {
        static FXRegistry registry;
        return registry;
    }

    FXRegistry(const FXRegistry&) = delete;
    FXRegistry& operator=(const FXRegistry&) = delete;

    bool registerFactory(const std::string& name, Factory factory) {
        if (name.empty()) {
            std::cerr << "[FXRegistry] Error: refusing to register FX with empty name"
                      << std::endl;
            return false;
        }
        if (!factory) {
            std::cerr << "[FXRegistry] Error: null factory for FX '" << name << "'"
                      << std::endl;
            return false;
        }
        if (factories_.find(name) != factories_.end()) {
            std::cerr << "[FXRegistry] Error: duplicate FX name '" << name
                      << "' rejected (existing registration kept)" << std::endl;
            return false;
        }
        factories_.emplace(name, std::move(factory));
        return true;
    }

    bool has(const std::string& name) const {
        return factories_.find(name) != factories_.end();
    }

    std::unique_ptr<FXBase> create(const std::string& name) const {
        auto it = factories_.find(name);
        if (it == factories_.end()) return nullptr;
        return it->second();
    }

    std::vector<std::string> listNames() const {
        std::vector<std::string> names;
        names.reserve(factories_.size());
        for (const auto& [name, _] : factories_) {
            names.push_back(name);
        }
        return names;
    }

    std::size_t size() const { return factories_.size(); }

private:
    FXRegistry() = default;

    std::map<std::string, Factory> factories_;
};

// Static auto-registration. Guarded by the class name so one header included
// in several TUs still produces a single inline variable.
#define REGISTER_FX(ClassName, FXName)                                        \
    namespace gality_fx_auto_register_##ClassName {                           \
        inline const bool registered =                                        \
            ::FXRegistry::instance().registerFactory(                         \
                FXName, []() -> std::unique_ptr<::FXBase> {                   \
                    return std::make_unique<ClassName>();                     \
                });                                                           \
    }
