#include "session/wubi_full_code_index.h"
#include "tests/includes/test_framework.h"

TEST_CASE(WubiFullCodeIsIndependentOfTypedPrefix)
{
    sqlite3 *raw = nullptr;
    REQUIRE_EQ(sqlite3_open(":memory:", &raw), SQLITE_OK);
    std::unique_ptr<sqlite3, decltype(&sqlite3_close)> db(raw, sqlite3_close);
    REQUIRE_EQ(sqlite3_exec(raw, "CREATE TABLE wubi86(key TEXT,value TEXT);"
                                 "INSERT INTO wubi86 VALUES ('rrg','拍'),('khq','跑'),('khqn','跑'),('nrg','怕'),"
                                 "('zzzz','跑'),('1234','拍'),('abcd','词组');", nullptr, nullptr, nullptr), SQLITE_OK);
    WubiFullCodeIndex index;
    REQUIRE(!index.loaded());
    index.load(raw);
    REQUIRE(index.loaded());
    REQUIRE_EQ(index.lookup("拍"), "rrg");
    REQUIRE_EQ(index.lookup("跑"), "khqn");
    REQUIRE_EQ(index.lookup("怕"), "nrg");
    REQUIRE_EQ(index.lookup("词组"), "abcd");
    REQUIRE(index.lookup("无").empty());
    index.load(static_cast<sqlite3 *>(nullptr));
    REQUIRE(index.lookup("跑").empty());
}
