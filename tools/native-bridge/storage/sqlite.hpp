#pragma once

#include <Windows.h>
#include <array>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <string_view>

namespace stonks::sqlite {
struct sqlite3;
struct sqlite3_stmt;
struct DbError { int code; };

inline void Check(int result) {
    if (result != 0) throw DbError{result};
}
inline void RequireValue(bool valid) {
    if (!valid) throw DbError{20}; // SQLITE_MISMATCH
}
inline bool Busy(int result) {
    const int primary = result & 255;
    return primary == 5 || primary == 6; // SQLITE_BUSY or SQLITE_LOCKED
}

// Keep the system library loaded for the lifetime of the owning store.
class Api {
    HMODULE module = nullptr;
    template<class T> void Load(T& target, const char* name) {
        target = reinterpret_cast<T>(GetProcAddress(module, name));
        if (!target) throw std::runtime_error("System SQLite API unavailable");
    }
public:
    int (*open)(const char*, sqlite3**, int, const char*);
    int (*close)(sqlite3*);
    int (*exec)(sqlite3*, const char*, int (*)(void*, int, char**, char**), void*, char**);
    int (*prepare)(sqlite3*, const char*, int, sqlite3_stmt**, const char**);
    int (*step)(sqlite3_stmt*);
    int (*finalize)(sqlite3_stmt*);
    int (*bindBlob)(sqlite3_stmt*, int, const void*, int, void (*)(void*));
    int (*bindInt)(sqlite3_stmt*, int, std::int64_t);
    const void* (*columnBlob)(sqlite3_stmt*, int);
    int (*columnBytes)(sqlite3_stmt*, int);
    int (*columnType)(sqlite3_stmt*, int);
    std::int64_t (*columnInt)(sqlite3_stmt*, int);
    int (*busyTimeout)(sqlite3*, int);
    int (*limit)(sqlite3*, int, int);

    Api() {
        module = LoadLibraryExW(L"winsqlite3.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!module) throw std::runtime_error("System SQLite unavailable");
        try {
            Load(open, "sqlite3_open_v2");
            Load(close, "sqlite3_close_v2");
            Load(exec, "sqlite3_exec");
            Load(prepare, "sqlite3_prepare_v2");
            Load(step, "sqlite3_step");
            Load(finalize, "sqlite3_finalize");
            Load(bindBlob, "sqlite3_bind_blob");
            Load(bindInt, "sqlite3_bind_int64");
            Load(columnBlob, "sqlite3_column_blob");
            Load(columnBytes, "sqlite3_column_bytes");
            Load(columnType, "sqlite3_column_type");
            Load(columnInt, "sqlite3_column_int64");
            Load(busyTimeout, "sqlite3_busy_timeout");
            Load(limit, "sqlite3_limit");
        } catch (...) {
            FreeLibrary(module);
            throw;
        }
    }
    ~Api() { FreeLibrary(module); }
    Api(const Api&) = delete;
    Api& operator=(const Api&) = delete;
};

inline void Exec(Api& api, sqlite3* db, const char* sql) {
    Check(api.exec(db, sql, nullptr, nullptr, nullptr));
}

class Transaction {
    Api& api;
    sqlite3* db;
    bool committed = false;
public:
    Transaction(Api& api, sqlite3* db, bool readOnly = false) : api(api), db(db) {
        Exec(api, db, readOnly ? "BEGIN" : "BEGIN IMMEDIATE");
    }
    Transaction(const Transaction&) = delete;
    Transaction& operator=(const Transaction&) = delete;
    ~Transaction() {
        if (!committed) api.exec(db, "ROLLBACK", nullptr, nullptr, nullptr);
    }
    void Commit() {
        Exec(api, db, "COMMIT");
        committed = true;
    }
};

// Checkpoint stores distinguish corrupt values from database failures.
// Each store supplies its persisted ID limit and validation policy.
template<std::uint64_t MaxId, void (*Require)(bool) = RequireValue>
class Statement {
    Api& api;
    sqlite3_stmt* value = nullptr;
public:
    Statement(Api& api, sqlite3* db, const char* sql) : api(api) {
        const int result = api.prepare(db, sql, -1, &value, nullptr);
        if (result != 0) {
            if (value) api.finalize(value);
            throw DbError{result};
        }
    }
    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;
    ~Statement() { if (value) api.finalize(value); }

    void Blob(int index, std::string_view bytes) {
        // SQLITE_TRANSIENT makes SQLite copy temporary buffers before returning.
        const auto copy = reinterpret_cast<void (*)(void*)>(static_cast<std::intptr_t>(-1));
        Check(api.bindBlob(value, index, bytes.data(), static_cast<int>(bytes.size()), copy));
    }
    template<std::size_t N> void Blob(int index, const std::array<unsigned char, N>& bytes) {
        Blob(index, {reinterpret_cast<const char*>(bytes.data()), N});
    }
    void Integer(int index, std::uint64_t number) {
        Require(number <= MaxId);
        Check(api.bindInt(value, index, static_cast<std::int64_t>(number)));
    }
    bool Next() {
        const int result = api.step(value);
        if (result == 100) return true; // SQLITE_ROW
        if (result == 101) return false; // SQLITE_DONE
        throw DbError{result};
    }
    void Run() { RequireValue(!Next()); }
    std::uint64_t Number(int column) {
        const auto number = api.columnInt(value, column);
        Require(api.columnType(value, column) == 1 && number >= 0 && static_cast<std::uint64_t>(number) <= MaxId);
        return static_cast<std::uint64_t>(number);
    }
    std::string Bytes(int column, std::size_t max) {
        const int size = api.columnBytes(value, column);
        const auto data = static_cast<const char*>(api.columnBlob(value, column));
        Require(api.columnType(value, column) == 4 && size > 0 && static_cast<std::size_t>(size) <= max && data);
        return {data, static_cast<std::size_t>(size)};
    }
    template<std::size_t N> std::array<unsigned char, N> Id(int column) {
        const auto bytes = Bytes(column, N);
        Require(bytes.size() == N);
        std::array<unsigned char, N> id{};
        std::memcpy(id.data(), bytes.data(), N);
        return id;
    }
    static std::uint64_t Scalar(Api& api, sqlite3* db, const char* sql) {
        Statement query(api, db, sql);
        Require(query.Next());
        return query.Number(0);
    }
};
} // namespace stonks::sqlite
