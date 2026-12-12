#pragma once

#include "gps/IGpsRepository.hpp"

#include <sqlite3.h>

#include <mutex>
#include <string>

namespace vietrace {

class SqliteGpsRepository : public IGpsRepository {
public:
    explicit SqliteGpsRepository(std::string dbPath);
    ~SqliteGpsRepository() override;

    SqliteGpsRepository(const SqliteGpsRepository&) = delete;
    SqliteGpsRepository& operator=(const SqliteGpsRepository&) = delete;

    GpsSession createSession(const GpsSession& session) override;
    std::optional<GpsSession> getSession(const std::string& sessionId) const override;
    std::optional<GpsSession> getActiveSession() const override;
    std::optional<GpsSession> getSessionByRunId(int64_t runId) const override;
    void updateSession(const GpsSession& session) override;

    void appendPoints(const std::string& sessionId,
                      const std::vector<GpsPoint>& points) override;
    std::vector<GpsPoint> getPoints(const std::string& sessionId) const override;

    bool deleteSession(const std::string& sessionId) override;
    bool deleteSessionByRunId(int64_t runId) override;

private:
    void initSchema();

    std::string dbPath_;
    sqlite3* db_ = nullptr;
    mutable std::mutex mutex_;
};

} // namespace vietrace
