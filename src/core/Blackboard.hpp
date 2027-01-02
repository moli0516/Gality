#pragma once
#include <iostream>
#include <string>
#include <unordered_map>

#include "MetaBlackboard.hpp"

class Blackboard {
private:
    std::unordered_map<std::string, int> intVars;
    std::unordered_map<std::string, bool> boolVars;

    // Non-owning; nullptr means reserved `meta.*` / `profile.*` reads yield the
    // default value (e.g. unit tests that never attach a store).
    MetaBlackboard* metaStore_ = nullptr;

    // Writes to reserved meta keys are ignored; warn once per key so a stale
    // script JSON or the debug overlay cannot spam the log.
    static void warnReadOnlyWrite(const std::string& key) {
        static std::unordered_map<std::string, bool> warned;
        if (warned.emplace(key, true).second) {
            std::cerr << "[Blackboard] Ignoring write to read-only meta key '"
                      << key << "'" << std::endl;
        }
    }

public:
    Blackboard() = default;

    // 🔗 掛接引擎持有的 meta 計數器 (不取得所有權，store 必須比 Blackboard 活得久)
    void attachMetaStore(MetaBlackboard* store) {
        metaStore_ = store;
    }

    // 是否已掛接 meta store (DebugOverlay 的 Meta 分頁用；未掛接時唯讀顯示提示)
    bool hasMetaStore() const {
        return metaStore_ != nullptr;
    }

    void setInt(const std::string& key, int value) {
        if (MetaKeys::isReservedName(key)) { warnReadOnlyWrite(key); return; }
        intVars[key] = value;
    }

    int getInt(const std::string& key, int defaultValue = 0) const {
        auto it = intVars.find(key);
        if (it != intVars.end()) {
            return it->second;
        }
        return defaultValue;
    }

    void addInt(const std::string& key, int delta) {
        if (MetaKeys::isReservedName(key)) { warnReadOnlyWrite(key); return; }
        intVars[key] = getInt(key, 0) + delta;
    }

    // 📖 DSL 統一讀取入口：`meta.*` / `profile.*` 走 meta store，其餘為一般變數。
    // meta 值刻意不進 intVars，因此不會被 SaveSnapshot / rollback 記錄。
    int readValue(const std::string& name, int defaultValue = 0) const {
        if (MetaKeys::isReservedName(name)) {
            return metaStore_ ? metaStore_->read(name, defaultValue) : defaultValue;
        }
        return getInt(name, defaultValue);
    }

    // 🧹 清空腳本變數但保留已掛接的 meta store (新遊戲用；取代 `blackboard = Blackboard()`)
    void clearVars() {
        intVars.clear();
        boolVars.clear();
    }

    void setBool(const std::string& key, bool value) {
        if (MetaKeys::isReservedName(key)) { warnReadOnlyWrite(key); return; }
        boolVars[key] = value;
    }

    bool getBool(const std::string& key, bool defaultValue = false) const {
        auto it = boolVars.find(key);
        if (it != boolVars.end()) {
            return it->second;
        }
        return defaultValue;
    }

    // 💾 匯出所有整數旗標 (用於序列化 Save)
    const std::unordered_map<std::string, int>& getAllInts() const {
        return intVars;
    }

    // 📂 批量寫入整數旗標 (用於反序列化 Load)
    void setAllInts(const std::unordered_map<std::string, int>& flags) {
        intVars = flags;
    }
};