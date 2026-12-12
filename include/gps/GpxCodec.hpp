#pragma once

#include "gps/GpsTypes.hpp"

#include <string>
#include <vector>

namespace vietrace {

class GpxCodec {
public:
    static std::string toGpxXml(const GpsSession& session,
                                const std::vector<GpsPoint>& points);

    static std::vector<GpsPoint> parseGpxXml(const std::string& gpxXml);
};

} // namespace vietrace
