#pragma once

#include "core/IRunRepository.hpp"

#include <sqlite3.h>

#include <mutex>
#include <string>

namespace vietrace {

class SqliteRunRepository : public IRunRepository {
public:
    explicit SqliteRunRepository(std::string dbPath);
    ~SqliteRunRepository() override;

    SqliteRunRepository(const SqliteRunRepository&) = delete;
    SqliteRunRepository& operator=(const SqliteRunRepository&) = delete;

    RunRecord save(const RunRecord& record) override;
    std::optional<RunRecord> findById(int64_t id) const override;
    std::vector<RunRecord> findByDateRange(const std::string& fromDate,
                                           const std::string& toDate) const override;
    std::vector<RunRecord> findAll() const override;
    bool existsByImageHash(const std::string& imageHash) const override;
    bool deleteById(int64_t id) override;

private:
    void initSchema();

    std::string dbPath_;
    sqlite3* db_ = nullptr;
    mutable std::mutex mutex_;
};

} // namespace vietrace
