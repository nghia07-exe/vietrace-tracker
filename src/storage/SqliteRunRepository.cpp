#include "storage/SqliteRunRepository.hpp"

#include "domain/Date.hpp"

#include <filesystem>
#include <stdexcept>

namespace vietrace {

namespace {

class SqliteStmt {
public:
    SqliteStmt(sqlite3* db, const char* sql) {
        int rc = sqlite3_prepare_v2(db, sql, -1, &stmt_, nullptr);
        if (rc != SQLITE_OK) {
            throw std::runtime_error(std::string("sqlite3_prepare_v2 failed: ") +
                                     sqlite3_errmsg(db));
        }
    }

    ~SqliteStmt() {
        if (stmt_) {
            sqlite3_finalize(stmt_);
        }
    }

    SqliteStmt(const SqliteStmt&) = delete;
    SqliteStmt& operator=(const SqliteStmt&) = delete;

    sqlite3_stmt* get() const { return stmt_; }

private:
    sqlite3_stmt* stmt_ = nullptr;
};

RunRecord readRow(sqlite3_stmt* stmt) {
    RunRecord rec;
    rec.id = sqlite3_column_int64(stmt, 0);
    const unsigned char* runDate = sqlite3_column_text(stmt, 1);
    rec.runDate = runDate ? reinterpret_cast<const char*>(runDate) : "";
    rec.distanceKm = sqlite3_column_double(stmt, 2);
    const unsigned char* imgHash = sqlite3_column_text(stmt, 3);
    rec.imageHash = imgHash ? reinterpret_cast<const char*>(imgHash) : "";
    const unsigned char* createdAt = sqlite3_column_text(stmt, 4);
    rec.createdAt = createdAt ? reinterpret_cast<const char*>(createdAt) : "";
    const unsigned char* imgPath = sqlite3_column_text(stmt, 5);
    rec.imagePath = imgPath ? reinterpret_cast<const char*>(imgPath) : "";
    return rec;
}

} // namespace

SqliteRunRepository::SqliteRunRepository(std::string dbPath) : dbPath_(std::move(dbPath)) {
    std::filesystem::path p(dbPath_);
    if (p.has_parent_path()) {
        std::filesystem::create_directories(p.parent_path());
    }

    int rc = sqlite3_open(dbPath_.c_str(), &db_);
    if (rc != SQLITE_OK) {
        std::string err = db_ ? sqlite3_errmsg(db_) : "unknown error";
        if (db_) {
            sqlite3_close(db_);
            db_ = nullptr;
        }
        throw std::runtime_error("Failed to open SQLite database '" + dbPath_ + "': " + err);
    }

    initSchema();
}

SqliteRunRepository::~SqliteRunRepository() {
    if (db_) {
        sqlite3_close(db_);
        db_ = nullptr;
    }
}

void SqliteRunRepository::initSchema() {
    const char* ddl =
        "CREATE TABLE IF NOT EXISTS runs ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  run_date TEXT NOT NULL,"
        "  distance_km REAL NOT NULL,"
        "  image_hash TEXT UNIQUE,"
        "  created_at TEXT NOT NULL,"
        "  image_path TEXT"
        ");"
        "CREATE INDEX IF NOT EXISTS idx_runs_date ON runs(run_date);";

    char* errMsg = nullptr;
    int rc = sqlite3_exec(db_, ddl, nullptr, nullptr, &errMsg);
    if (rc != SQLITE_OK) {
        std::string msg = errMsg ? errMsg : "unknown error";
        sqlite3_free(errMsg);
        throw std::runtime_error("Failed to initialize SQLite schema: " + msg);
    }

    // Auto-migrate existing DBs created before image_path column was added
    bool hasImagePath = false;
    {
        SqliteStmt pragmaStmt(db_, "PRAGMA table_info(runs);");
        while (sqlite3_step(pragmaStmt.get()) == SQLITE_ROW) {
            const unsigned char* colName = sqlite3_column_text(pragmaStmt.get(), 1);
            if (colName && std::string(reinterpret_cast<const char*>(colName)) == "image_path") {
                hasImagePath = true;
                break;
            }
        }
    }
    if (!hasImagePath) {
        rc = sqlite3_exec(db_, "ALTER TABLE runs ADD COLUMN image_path TEXT;", nullptr, nullptr, &errMsg);
        if (rc != SQLITE_OK) {
            std::string msg = errMsg ? errMsg : "unknown error";
            sqlite3_free(errMsg);
            throw std::runtime_error("Failed to migrate SQLite schema (add image_path): " + msg);
        }
    }
}

RunRecord SqliteRunRepository::save(const RunRecord& record) {
    std::lock_guard<std::mutex> lock(mutex_);

    RunRecord saved = record;
    if (saved.createdAt.empty()) {
        saved.createdAt = Date::currentTimestampIso();
    }

    const char* sql =
        "INSERT INTO runs (run_date, distance_km, image_hash, created_at, image_path) "
        "VALUES (?, ?, ?, ?, ?);";
    SqliteStmt stmt(db_, sql);

    sqlite3_bind_text(stmt.get(), 1, saved.runDate.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_double(stmt.get(), 2, saved.distanceKm);
    if (saved.imageHash.empty()) {
        sqlite3_bind_null(stmt.get(), 3);
    } else {
        sqlite3_bind_text(stmt.get(), 3, saved.imageHash.c_str(), -1, SQLITE_TRANSIENT);
    }
    sqlite3_bind_text(stmt.get(), 4, saved.createdAt.c_str(), -1, SQLITE_TRANSIENT);
    if (saved.imagePath.empty()) {
        sqlite3_bind_null(stmt.get(), 5);
    } else {
        sqlite3_bind_text(stmt.get(), 5, saved.imagePath.c_str(), -1, SQLITE_TRANSIENT);
    }

    int rc = sqlite3_step(stmt.get());
    if (rc != SQLITE_DONE) {
        throw std::runtime_error(std::string("SQLite insert failed: ") + sqlite3_errmsg(db_));
    }

    saved.id = sqlite3_last_insert_rowid(db_);
    return saved;
}

std::optional<RunRecord> SqliteRunRepository::findById(int64_t id) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const char* sql =
        "SELECT id, run_date, distance_km, image_hash, created_at, image_path "
        "FROM runs WHERE id = ? LIMIT 1;";
    SqliteStmt stmt(db_, sql);
    sqlite3_bind_int64(stmt.get(), 1, id);
    if (sqlite3_step(stmt.get()) == SQLITE_ROW) {
        return readRow(stmt.get());
    }
    return std::nullopt;
}

std::vector<RunRecord> SqliteRunRepository::findByDateRange(const std::string& fromDate,
                                                            const std::string& toDate) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const char* sql =
        "SELECT id, run_date, distance_km, image_hash, created_at, image_path "
        "FROM runs WHERE run_date >= ? AND run_date <= ? "
        "ORDER BY run_date ASC, id ASC;";
    SqliteStmt stmt(db_, sql);
    sqlite3_bind_text(stmt.get(), 1, fromDate.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt.get(), 2, toDate.c_str(), -1, SQLITE_TRANSIENT);

    std::vector<RunRecord> results;
    while (sqlite3_step(stmt.get()) == SQLITE_ROW) {
        results.push_back(readRow(stmt.get()));
    }
    return results;
}

std::vector<RunRecord> SqliteRunRepository::findAll() const {
    std::lock_guard<std::mutex> lock(mutex_);
    const char* sql =
        "SELECT id, run_date, distance_km, image_hash, created_at, image_path "
        "FROM runs ORDER BY run_date ASC, id ASC;";
    SqliteStmt stmt(db_, sql);

    std::vector<RunRecord> results;
    while (sqlite3_step(stmt.get()) == SQLITE_ROW) {
        results.push_back(readRow(stmt.get()));
    }
    return results;
}

bool SqliteRunRepository::existsByImageHash(const std::string& imageHash) const {
    if (imageHash.empty()) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    const char* sql = "SELECT 1 FROM runs WHERE image_hash = ? LIMIT 1;";
    SqliteStmt stmt(db_, sql);
    sqlite3_bind_text(stmt.get(), 1, imageHash.c_str(), -1, SQLITE_TRANSIENT);
    return sqlite3_step(stmt.get()) == SQLITE_ROW;
}

bool SqliteRunRepository::deleteById(int64_t id) {
    std::lock_guard<std::mutex> lock(mutex_);
    const char* sql = "DELETE FROM runs WHERE id = ?;";
    SqliteStmt stmt(db_, sql);
    sqlite3_bind_int64(stmt.get(), 1, id);

    int rc = sqlite3_step(stmt.get());
    if (rc != SQLITE_DONE) {
        throw std::runtime_error(std::string("SQLite delete failed: ") + sqlite3_errmsg(db_));
    }
    return sqlite3_changes(db_) > 0;
}

} // namespace vietrace
