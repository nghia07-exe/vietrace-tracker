#pragma once

#include "gps/GpsTypes.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace vietrace {

class IGpsRepository {
public:
    virtual ~IGpsRepository() = default;

    virtual GpsSession createSession(const GpsSession& session) = 0;
    virtual std::optional<GpsSession> getSession(const std::string& sessionId) const = 0;
    virtual std::optional<GpsSession> getActiveSession() const = 0;
    virtual std::optional<GpsSession> getSessionByRunId(int64_t runId) const = 0;
    virtual void updateSession(const GpsSession& session) = 0;

    virtual void appendPoints(const std::string& sessionId,
                              const std::vector<GpsPoint>& points) = 0;
    virtual std::vector<GpsPoint> getPoints(const std::string& sessionId) const = 0;

    virtual bool deleteSession(const std::string& sessionId) = 0;
    virtual bool deleteSessionByRunId(int64_t runId) = 0;
};

} // namespace vietrace
