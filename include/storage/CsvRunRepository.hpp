#pragma once

#include "core/IRunRepository.hpp"

#include <mutex>
#include <string>

namespace vietrace {

class CsvRunRepository : public IRunRepository {
public:
    explicit CsvRunRepository(std::string filePath);

    RunRecord save(const RunRecord& record) override;
    std::optional<RunRecord> findById(int64_t id) const override;
    std::vector<RunRecord> findByDateRange(const std::string& fromDate,
                                           const std::string& toDate) const override;
    std::vector<RunRecord> findAll() const override;
    bool existsByImageHash(const std::string& imageHash) const override;
    bool deleteById(int64_t id) override;

private:
    std::vector<RunRecord> loadAllUnlocked() const;
    void writeAllUnlocked(const std::vector<RunRecord>& records) const;

    std::string filePath_;
    mutable std::mutex mutex_;
};

} // namespace vietrace
