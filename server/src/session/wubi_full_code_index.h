#pragma once

#include <sqlite3.h>
#include <memory>
#include <string>
#include <unordered_map>

// The dictionary indexes key, not value. Scan once per session/cache generation,
// never once per candidate or keystroke. Failed loads stay empty until reset.
class WubiFullCodeIndex
{
  public:
    bool loaded() const { return attempted_; }

    void load(const std::string &path)
    {
        sqlite3 *raw = nullptr;
        const int status = sqlite3_open_v2(path.c_str(), &raw, SQLITE_OPEN_READONLY, nullptr);
        std::unique_ptr<sqlite3, decltype(&sqlite3_close)> db(raw, sqlite3_close);
        load(status == SQLITE_OK ? db.get() : nullptr);
    }

    void load(sqlite3 *db)
    {
        attempted_ = true;
        codes_.clear();
        sqlite3_stmt *raw = nullptr;
        constexpr auto query = "SELECT value,key FROM wubi86 WHERE length(value)=1 AND length(key) BETWEEN 1 AND 4 "
                               "AND key NOT GLOB '*[^a-z]*'";
        if (!db || sqlite3_prepare_v2(db, query, -1, &raw, nullptr) != SQLITE_OK)
            return;
        std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> stmt(raw, sqlite3_finalize);
        int rc;
        while ((rc = sqlite3_step(raw)) == SQLITE_ROW)
        {
            const auto *word = sqlite3_column_text(raw, 0);
            const auto *key = sqlite3_column_text(raw, 1);
            if (!word || !key)
                continue;
            auto &best = codes_[reinterpret_cast<const char *>(word)];
            std::string code(reinterpret_cast<const char *>(key));
            if (code.size() > best.size() || (code.size() == best.size() && code < best))
                best = code;
        }
        if (rc != SQLITE_DONE)
            codes_.clear();
    }

    std::string lookup(const std::string &word) const
    {
        const auto it = codes_.find(word);
        return it == codes_.end() ? std::string{} : it->second;
    }

  private:
    bool attempted_ = false;
    std::unordered_map<std::string, std::string> codes_;
};
