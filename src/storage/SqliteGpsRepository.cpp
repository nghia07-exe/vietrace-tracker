#include "storage/SqliteGpsRepository.hpp"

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

std::string colText(sqlite3_stmt* stmt, int idx) {
    const unsigned char* txt = sqlite3_column_text(stmt, idx);
    return txt ? reinterpret_cast<const char*>(txt) : "";
}

GpsSession readSessionRow(sqlite3_stmt* stmt) {
    GpsSession s;
    s.id = colText(stmt, 0);
    s.status = colText(stmt, 1);
    s.source = colText(stmt, 2);
    s.startedAt = colText(stmt, 3);
    s.endedAt = colText(stmt, 4);
    s.distanceKm = sqlite3_column_double(stmt, 5);
    s.movingSeconds = sqlite3_column_double(stmt, 6);
    s.elapsedSeconds = sqlite3_column_double(stmt, 7);
    s.avgPaceSecPerKm = sqlite3_column_double(stmt, 8);
    s.elevationGainM = sqlite3_column_double(stmt, 9);
    s.maxSpeedMps = sqlite3_column_double(stmt, 10);
    s.acceptedPoints = sqlite3_column_int(stmt, 11);
    s.filteredPoints = sqlite3_column_int(stmt, 12);
    s.runId = (sqlite3_column_type(stmt, 13) == SQLITE_NULL) ? 0 : sqlite3_column_int64(stmt, 13);
    return s;
}

GpsPoint readPointRow(sqlite3_stmt* stmt) {
    GpsPoint p;
    p.id = sqlite3_column_int64(stmt, 0);
    p.sessionId = colText(stmt, 1);
    p.seq = sqlite3_column_int(stmt, 2);
    p.lat = sqlite3_column_double(stmt, 3);
    p.lon = sqlite3_column_double(stmt, 4);
    if (sqlite3_column_type(stmt, 5) == SQLITE_NULL) {
        p.hasAltitude = false;
        p.altitudeM = 0.0;
    } else {
        p.hasAltitude = true;
        p.altitudeM = sqlite3_column_double(stmt, 5);
    }
    p.accuracyM = sqlite3_column_double(stmt, 6);
    p.speedMps = sqlite3_column_double(stmt, 7);
    p.recordedAt = colText(stmt, 8);
    p.timestampMs = sqlite3_column_int64(stmt, 9);
    p.accepted = sqlite3_column_int(stmt, 10) != 0;
    p.rejectReason = colText(stmt, 11);
    return p;
}

} // namespace

SqliteGpsRepository::SqliteGpsRepository(std::string dbPath) : dbPath_(std::move(dbPath)) {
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
        throw std::runtime_error("Failed to open SQLite GPS DB '" + dbPath_ + "': " + err);
    }

    initSchema();
}

SqliteGpsRepository::~SqliteGpsRepository() {
    if (db_) {
        sqlite3_close(db_);
        db_ = nullptr;
    }
}

void SqliteGpsRepository::initSchema() {
    const char* ddl =
        "PRAGMA busy_timeout = 5000;"
        "CREATE TABLE IF NOT EXISTS gps_sessions ("
        "  id TEXT PRIMARY KEY,"
        "  status TEXT NOT NULL,"
        "  source TEXT NOT NULL,"
        "  started_at TEXT NOT NULL,"
        "  ended_at TEXT,"
        "  distance_km REAL NOT NULL DEFAULT 0.0,"
        "  moving_seconds REAL NOT NULL DEFAULT 0.0,"
        "  elapsed_seconds REAL NOT NULL DEFAULT 0.0,"
        "  avg_pace_sec_per_km REAL NOT NULL DEFAULT 0.0,"
        "  elevation_gain_m REAL NOT NULL DEFAULT 0.0,"
        "  max_speed_mps REAL NOT NULL DEFAULT 0.0,"
        "  accepted_points INTEGER NOT NULL DEFAULT 0,"
        "  filtered_points INTEGER NOT NULL DEFAULT 0,"
        "  run_id INTEGER"
        ");"
        "CREATE INDEX IF NOT EXISTS idx_gps_sessions_status ON gps_sessions(status);"
        "CREATE INDEX IF NOT EXISTS idx_gps_sessions_run_id ON gps_sessions(run_id);"
        "CREATE TABLE IF NOT EXISTS gps_points ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  session_id TEXT NOT NULL,"
        "  seq INTEGER NOT NULL,"
        "  lat REAL NOT NULL,"
        "  lon REAL NOT NULL,"
        "  altitude_m REAL,"
        "  accuracy_m REAL NOT NULL DEFAULT 0.0,"
        "  speed_mps REAL NOT NULL DEFAULT -1.0,"
        "  recorded_at TEXT NOT NULL,"
        "  timestamp_ms INTEGER NOT NULL DEFAULT 0,"
        "  accepted INTEGER NOT NULL DEFAULT 1,"
        "  reject_reason TEXT"
        ");"
        "CREATE INDEX IF NOT EXISTS idx_gps_points_session ON gps_points(session_id, seq, id);";

    char* errMsg = nullptr;
    int rc = sqlite3_exec(db_, ddl, nullptr, nullptr, &errMsg);
    if (rc != SQLITE_OK) {
        std::string msg = errMsg ? errMsg : "unknown error";
        sqlite3_free(errMsg);
        throw std::runtime_error("Failed to initialize GPS SQLite schema: " + msg);
    }
}

GpsSession SqliteGpsRepository::createSession(const GpsSession& session) {
    std::lock_guard<std::mutex> lock(mutex_);
    const char* sql =
        "INSERT INTO gps_sessions ("
        "  id, status, source, started_at, ended_at, distance_km, moving_seconds,"
        "  elapsed_seconds, avg_pace_sec_per_km, elevation_gain_m, max_speed_mps,"
        "  accepted_points, filtered_points, run_id"
        ") VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?);";

    SqliteStmt stmt(db_, sql);
    sqlite3_bind_text(stmt.get(), 1, session.id.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt.get(), 2, session.status.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt.get(), 3, session.source.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt.get(), 4, session.startedAt.c_str(), -1, SQLITE_TRANSIENT);
    if (session.endedAt.empty()) {
        sqlite3_bind_null(stmt.get(), 5);
    } else {
        sqlite3_bind_text(stmt.get(), 5, session.endedAt.c_str(), -1, SQLITE_TRANSIENT);
    }
    sqlite3_bind_double(stmt.get(), 6, session.distanceKm);
    sqlite3_bind_double(stmt.get(), 7, session.movingSeconds);
    sqlite3_bind_double(stmt.get(), 8, session.elapsedSeconds);
    sqlite3_bind_double(stmt.get(), 9, session.avgPaceSecPerKm);
    sqlite3_bind_double(stmt.get(), 10, session.elevationGainM);
    sqlite3_bind_double(stmt.get(), 11, session.maxSpeedMps);
    sqlite3_bind_int(stmt.get(), 12, session.acceptedPoints);
    sqlite3_bind_int(stmt.get(), 13, session.filteredPoints);
    if (session.runId <= 0) {
        sqlite3_bind_null(stmt.get(), 14);
    } else {
        sqlite3_bind_int64(stmt.get(), 14, session.runId);
    }

    if (sqlite3_step(stmt.get()) != SQLITE_DONE) {
        throw std::runtime_error(std::string("Failed to create GPS session: ") + sqlite3_errmsg(db_));
    }
    return session;
}

std::optional<GpsSession> SqliteGpsRepository::getSession(const std::string& sessionId) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const char* sql =
        "SELECT id, status, source, started_at, ended_at, distance_km, moving_seconds,"
        "  elapsed_seconds, avg_pace_sec_per_km, elevation_gain_m, max_speed_mps,"
        "  accepted_points, filtered_points, run_id "
        "FROM gps_sessions WHERE id = ? LIMIT 1;";
    SqliteStmt stmt(db_, sql);
    sqlite3_bind_text(stmt.get(), 1, sessionId.c_str(), -1, SQLITE_TRANSIENT);
    if (sqlite3_step(stmt.get()) == SQLITE_ROW) {
        return readSessionRow(stmt.get());
    }
    return std::nullopt;
}

std::optional<GpsSession> SqliteGpsRepository::getActiveSession() const {
    std::lock_guard<std::mutex> lock(mutex_);
    const char* sql =
        "SELECT id, status, source, started_at, ended_at, distance_km, moving_seconds,"
        "  elapsed_seconds, avg_pace_sec_per_km, elevation_gain_m, max_speed_mps,"
        "  accepted_points, filtered_points, run_id "
        "FROM gps_sessions WHERE status IN ('active', 'paused') "
        "ORDER BY started_at DESC LIMIT 1;";
    SqliteStmt stmt(db_, sql);
    if (sqlite3_step(stmt.get()) == SQLITE_ROW) {
        return readSessionRow(stmt.get());
    }
    return std::nullopt;
}

std::optional<GpsSession> SqliteGpsRepository::getSessionByRunId(int64_t runId) const {
    if (runId <= 0) return std::nullopt;
    std::lock_guard<std::mutex> lock(mutex_);
    const char* sql =
        "SELECT id, status, source, started_at, ended_at, distance_km, moving_seconds,"
        "  elapsed_seconds, avg_pace_sec_per_km, elevation_gain_m, max_speed_mps,"
        "  accepted_points, filtered_points, run_id "
        "FROM gps_sessions WHERE run_id = ? LIMIT 1;";
    SqliteStmt stmt(db_, sql);
    sqlite3_bind_int64(stmt.get(), 1, runId);
    if (sqlite3_step(stmt.get()) == SQLITE_ROW) {
        return readSessionRow(stmt.get());
    }
    return std::nullopt;
}

void SqliteGpsRepository::updateSession(const GpsSession& session) {
    std::lock_guard<std::mutex> lock(mutex_);
    const char* sql =
        "UPDATE gps_sessions SET status = ?, ended_at = ?, distance_km = ?,"
        "  moving_seconds = ?, elapsed_seconds = ?, avg_pace_sec_per_km = ?,"
        "  elevation_gain_m = ?, max_speed_mps = ?, accepted_points = ?,"
        "  filtered_points = ?, run_id = ? "
        "WHERE id = ?;";
    SqliteStmt stmt(db_, sql);
    sqlite3_bind_text(stmt.get(), 1, session.status.c_str(), -1, SQLITE_TRANSIENT);
    if (session.endedAt.empty()) {
        sqlite3_bind_null(stmt.get(), 2);
    } else {
        sqlite3_bind_text(stmt.get(), 2, session.endedAt.c_str(), -1, SQLITE_TRANSIENT);
    }
    sqlite3_bind_double(stmt.get(), 3, session.distanceKm);
    sqlite3_bind_double(stmt.get(), 4, session.movingSeconds);
    sqlite3_bind_double(stmt.get(), 5, session.elapsedSeconds);
    sqlite3_bind_double(stmt.get(), 6, session.avgPaceSecPerKm);
    sqlite3_bind_double(stmt.get(), 7, session.elevationGainM);
    sqlite3_bind_double(stmt.get(), 8, session.maxSpeedMps);
    sqlite3_bind_int(stmt.get(), 9, session.acceptedPoints);
    sqlite3_bind_int(stmt.get(), 10, session.filteredPoints);
    if (session.runId <= 0) {
        sqlite3_bind_null(stmt.get(), 11);
    } else {
        sqlite3_bind_int64(stmt.get(), 11, session.runId);
    }
    sqlite3_bind_text(stmt.get(), 12, session.id.c_str(), -1, SQLITE_TRANSIENT);

    if (sqlite3_step(stmt.get()) != SQLITE_DONE) {
        throw std::runtime_error(std::string("Failed to update GPS session: ") + sqlite3_errmsg(db_));
    }
}

void SqliteGpsRepository::appendPoints(const std::string& sessionId,
                                       const std::vector<GpsPoint>& points) {
    if (points.empty()) return;
    std::lock_guard<std::mutex> lock(mutex_);

    char* errMsg = nullptr;
    if (sqlite3_exec(db_, "BEGIN TRANSACTION;", nullptr, nullptr, &errMsg) != SQLITE_OK) {
        std::string msg = errMsg ? errMsg : "unknown";
        sqlite3_free(errMsg);
        throw std::runtime_error("Failed to begin SQLite transaction: " + msg);
    }

    try {
        int nextSeq = 1;
        {
            SqliteStmt maxStmt(db_, "SELECT COALESCE(MAX(seq), 0) FROM gps_points WHERE session_id = ?;");
            sqlite3_bind_text(maxStmt.get(), 1, sessionId.c_str(), -1, SQLITE_TRANSIENT);
            if (sqlite3_step(maxStmt.get()) == SQLITE_ROW) {
                nextSeq = sqlite3_column_int(maxStmt.get(), 0) + 1;
            }
        }

        const char* sql =
            "INSERT INTO gps_points ("
            "  session_id, seq, lat, lon, altitude_m, accuracy_m, speed_mps,"
            "  recorded_at, timestamp_ms, accepted, reject_reason"
            ") VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?);";
        SqliteStmt stmt(db_, sql);

        for (const auto& pt : points) {
            sqlite3_reset(stmt.get());
            sqlite3_clear_bindings(stmt.get());

            int seq = (pt.seq > 0) ? pt.seq : nextSeq;
            if (seq >= nextSeq) nextSeq = seq + 1;

            sqlite3_bind_text(stmt.get(), 1, sessionId.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_int(stmt.get(), 2, seq);
            sqlite3_bind_double(stmt.get(), 3, pt.lat);
            sqlite3_bind_double(stmt.get(), 4, pt.lon);
            if (pt.hasAltitude) {
                sqlite3_bind_double(stmt.get(), 5, pt.altitudeM);
            } else {
                sqlite3_bind_null(stmt.get(), 5);
            }
            sqlite3_bind_double(stmt.get(), 6, pt.accuracyM);
            sqlite3_bind_double(stmt.get(), 7, pt.speedMps);
            sqlite3_bind_text(stmt.get(), 8, pt.recordedAt.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_int64(stmt.get(), 9, pt.timestampMs);
            sqlite3_bind_int(stmt.get(), 10, pt.accepted ? 1 : 0);
            if (pt.rejectReason.empty()) {
                sqlite3_bind_null(stmt.get(), 11);
            } else {
                sqlite3_bind_text(stmt.get(), 11, pt.rejectReason.c_str(), -1, SQLITE_TRANSIENT);
            }

            if (sqlite3_step(stmt.get()) != SQLITE_DONE) {
                throw std::runtime_error(std::string("Failed to insert GPS point: ") +
                                         sqlite3_errmsg(db_));
            }
        }

        if (sqlite3_exec(db_, "COMMIT;", nullptr, nullptr, &errMsg) != SQLITE_OK) {
            std::string msg = errMsg ? errMsg : "unknown";
            sqlite3_free(errMsg);
            throw std::runtime_error("Failed to commit SQLite transaction: " + msg);
        }
    } catch (...) {
        sqlite3_exec(db_, "ROLLBACK;", nullptr, nullptr, nullptr);
        throw;
    }
}

std::vector<GpsPoint> SqliteGpsRepository::getPoints(const std::string& sessionId) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const char* sql =
        "SELECT id, session_id, seq, lat, lon, altitude_m, accuracy_m, speed_mps,"
        "  recorded_at, timestamp_ms, accepted, reject_reason "
        "FROM gps_points WHERE session_id = ? ORDER BY seq ASC, id ASC;";
    SqliteStmt stmt(db_, sql);
    sqlite3_bind_text(stmt.get(), 1, sessionId.c_str(), -1, SQLITE_TRANSIENT);

    std::vector<GpsPoint> points;
    while (sqlite3_step(stmt.get()) == SQLITE_ROW) {
        points.push_back(readPointRow(stmt.get()));
    }
    return points;
}

bool SqliteGpsRepository::deleteSession(const std::string& sessionId) {
    std::lock_guard<std::mutex> lock(mutex_);
    {
        SqliteStmt delPts(db_, "DELETE FROM gps_points WHERE session_id = ?;");
        sqlite3_bind_text(delPts.get(), 1, sessionId.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_step(delPts.get());
    }
    SqliteStmt delSess(db_, "DELETE FROM gps_sessions WHERE id = ?;");
    sqlite3_bind_text(delSess.get(), 1, sessionId.c_str(), -1, SQLITE_TRANSIENT);
    if (sqlite3_step(delSess.get()) != SQLITE_DONE) {
        throw std::runtime_error(std::string("Failed to delete GPS session: ") + sqlite3_errmsg(db_));
    }
    return sqlite3_changes(db_) > 0;
}

bool SqliteGpsRepository::deleteSessionByRunId(int64_t runId) {
    if (runId <= 0) return false;
    auto session = getSessionByRunId(runId);
    if (!session) return false;
    return deleteSession(session->id);
}

} // namespace vietrace
