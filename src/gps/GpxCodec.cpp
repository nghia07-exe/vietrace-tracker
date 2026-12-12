#include "gps/GpxCodec.hpp"

#include "gps/GpsTrackProcessor.hpp"

#include <iomanip>
#include <regex>
#include <sstream>
#include <stdexcept>

namespace vietrace {

std::string GpxCodec::toGpxXml(const GpsSession& session,
                               const std::vector<GpsPoint>& points) {
    std::ostringstream out;
    out << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        << "<gpx version=\"1.1\" creator=\"VietRace365 Tracker\" "
        << "xmlns=\"http://www.topografix.com/GPX/1/1\">\n"
        << "  <metadata>\n"
        << "    <name>VietRace365 Run " << session.id << "</name>\n"
        << "    <time>" << session.startedAt << "</time>\n"
        << "  </metadata>\n"
        << "  <trk>\n"
        << "    <name>Run " << session.id << " (" << std::fixed << std::setprecision(2)
        << session.distanceKm << " km)</name>\n"
        << "    <trkseg>\n";

    out << std::fixed << std::setprecision(7);
    for (const auto& pt : points) {
        if (!pt.accepted) continue;
        out << "      <trkpt lat=\"" << pt.lat << "\" lon=\"" << pt.lon << "\">\n";
        if (pt.hasAltitude) {
            out << "        <ele>" << std::setprecision(2) << pt.altitudeM << "</ele>\n"
                << std::setprecision(7);
        }
        if (!pt.recordedAt.empty()) {
            out << "        <time>" << pt.recordedAt << "</time>\n";
        } else if (pt.timestampMs > 0) {
            out << "        <time>" << GpsTrackProcessor::epochMsToIso(pt.timestampMs) << "</time>\n";
        }
        out << "      </trkpt>\n";
    }

    out << "    </trkseg>\n"
        << "  </trk>\n"
        << "</gpx>\n";
    return out.str();
}

std::vector<GpsPoint> GpxCodec::parseGpxXml(const std::string& gpxXml) {
    if (gpxXml.empty()) {
        throw std::invalid_argument("GPX XML content is empty");
    }

    std::vector<GpsPoint> points;

    static const std::regex trkptRe(
        R"(<trkpt\b([^>]*?)(?:/>|>([\s\S]*?)</trkpt>))",
        std::regex::icase);
    static const std::regex latRe(R"(lat\s*=\s*["']([^"']+)["'])", std::regex::icase);
    static const std::regex lonRe(R"(lon\s*=\s*["']([^"']+)["'])", std::regex::icase);
    static const std::regex eleRe(R"(<ele>\s*([^<\s]+)\s*</ele>)", std::regex::icase);
    static const std::regex timeRe(R"(<time>\s*([^<\s]+)\s*</time>)", std::regex::icase);

    auto begin = std::sregex_iterator(gpxXml.begin(), gpxXml.end(), trkptRe);
    auto end = std::sregex_iterator();

    int seq = 0;
    for (auto it = begin; it != end; ++it) {
        std::string attrs = (*it)[1].str();
        std::string inner = (*it)[2].str();

        std::smatch latM, lonM;
        if (!std::regex_search(attrs, latM, latRe) || !std::regex_search(attrs, lonM, lonRe)) {
            continue;
        }

        GpsPoint pt;
        pt.seq = ++seq;
        try {
            pt.lat = std::stod(latM[1].str());
            pt.lon = std::stod(lonM[1].str());
        } catch (...) {
            continue;
        }

        std::smatch eleM;
        if (!inner.empty() && std::regex_search(inner, eleM, eleRe)) {
            try {
                pt.altitudeM = std::stod(eleM[1].str());
                pt.hasAltitude = true;
            } catch (...) {}
        }

        std::smatch timeM;
        if (!inner.empty() && std::regex_search(inner, timeM, timeRe)) {
            pt.recordedAt = timeM[1].str();
            pt.timestampMs = GpsTrackProcessor::parseTimestampMs(pt.recordedAt);
        }

        points.push_back(std::move(pt));
    }

    if (points.empty()) {
        throw std::invalid_argument("No valid <trkpt> coordinates found in GPX file");
    }
    return points;
}

} // namespace vietrace
