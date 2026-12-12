#pragma once

#include "domain/RunRecord.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace vietrace {

class IRunRepository {
public:
    virtual ~IRunRepository() = default;

    virtual RunRecord save(const RunRecord& record) = 0;
    virtual std::optional<RunRecord> findById(int64_t id) const = 0;
    virtual std::vector<RunRecord> findByDateRange(const std::string& fromDate,
                                                   const std::string& toDate) const = 0;
    virtual std::vector<RunRecord> findAll() const = 0;
    virtual bool existsByImageHash(const std::string& imageHash) const = 0;
    virtual bool deleteById(int64_t id) = 0;
};

} // namespace vietrace
