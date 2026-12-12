#!/usr/bin/env python3
"""Automated integration test for Multi-Device GPS & GPX HTTP Endpoints."""

import datetime
import json
import sys
import urllib.error
import urllib.request

BASE_URL = sys.argv[1] if len(sys.argv) > 1 else "http://127.0.0.1:18088"


def request_raw(method: str, path: str, data=None, content_type="application/json"):
    url = BASE_URL + path
    body = None
    headers = {}
    if isinstance(data, (dict, list)):
        body = json.dumps(data).encode("utf-8")
        headers["Content-Type"] = content_type
    elif isinstance(data, str):
        body = data.encode("utf-8")
        headers["Content-Type"] = content_type
    elif isinstance(data, (bytes, bytearray)):
        body = bytes(data)
        headers["Content-Type"] = content_type

    req = urllib.request.Request(url, data=body, headers=headers, method=method)
    try:
        with urllib.request.urlopen(req, timeout=10) as resp:
            return resp.status, resp.read()
    except urllib.error.HTTPError as err:
        return err.code, err.read()


def request_json(method: str, path: str, data=None, content_type="application/json"):
    status, raw = request_raw(method, path, data=data, content_type=content_type)
    text = raw.decode("utf-8") if raw else ""
    return status, json.loads(text) if text else {}


def main() -> None:
    passed = 0

    def check(cond: bool, msg: str):
        nonlocal passed
        if not cond:
            print(f"[FAIL] {msg}")
            sys.exit(1)
        print(f"[PASS] {msg}")
        passed += 1

    today_iso = datetime.date.today().isoformat()
    base_ts = int(datetime.datetime.combine(datetime.date.today(), datetime.time(7, 0)).timestamp() * 1000)

    # 1. Initially no active GPS session
    status, active = request_json("GET", "/api/gps/sessions/active")
    check(status == 200 and active["active"] is False, "GET /api/gps/sessions/active is false initially")

    # 2. Start web GPS session
    status, started = request_json("POST", "/api/gps/sessions", data={"source": "web_gps"})
    check(status == 201 and started["session"]["status"] == "active", "POST /api/gps/sessions creates active session")
    sess_id = started["session"]["id"]

    # 3. Upload batch of points (~1.11 km + 1 noisy teleport + 1 low-accuracy point)
    pts = []
    for i in range(11):
        pts.append({
            "lat": 10.7700 + i * 0.001,
            "lon": 106.7000,
            "altitude_m": 10.0 + i,
            "accuracy_m": 6.0,
            "timestamp_ms": base_ts + i * 35000,
        })
    # Inject 2 noisy points that must be filtered out
    pts.append({"lat": 10.9999, "lon": 106.9999, "accuracy_m": 5.0, "timestamp_ms": base_ts + 351000})
    pts.append({"lat": 10.7900, "lon": 106.7000, "accuracy_m": 90.0, "timestamp_ms": base_ts + 360000})

    status, updated = request_json("POST", f"/api/gps/sessions/{sess_id}/points", data={"points": pts})
    check(status == 200 and updated["session"]["accepted_points"] == 11,
          "POST /points accepts 11 valid points")
    check(updated["session"]["filtered_points"] == 2,
          "POST /points filters out teleport & low-accuracy noise")
    check(1.05 <= updated["session"]["distance_km"] <= 1.20,
          f"Haversine distance computed accurately ({updated['session']['distance_km']} km)")
    check(len(updated["splits"]) == 1 and updated["splits"][0]["km"] == 1,
          "Km 1 split computed on live session")

    # 4. Active polling returns session + points
    status, active2 = request_json("GET", "/api/gps/sessions/active")
    check(status == 200 and active2["active"] is True and len(active2["points"]) == 11,
          "GET /api/gps/sessions/active streams live points")

    # 5. Pause & Resume
    status, paused = request_json("POST", f"/api/gps/sessions/{sess_id}/pause")
    check(status == 200 and paused["session"]["status"] == "paused", "POST /pause sets paused")
    status, resumed = request_json("POST", f"/api/gps/sessions/{sess_id}/resume")
    check(status == 200 and resumed["session"]["status"] == "active", "POST /resume sets active")

    # 6. Finish GPS session -> creates RunRecord + updates stats
    status, finished = request_json("POST", f"/api/gps/sessions/{sess_id}/finish")
    check(status == 201 and finished["run"]["has_gps"] is True and finished["run"]["gps_session_id"] == sess_id,
          "POST /finish saves linked RunRecord with has_gps=true")
    run_id = finished["run"]["id"]

    # 7. Export GPX & Re-import GPX
    status, gpx_bytes = request_raw("GET", f"/api/gps/sessions/{sess_id}/gpx")
    gpx_xml = gpx_bytes.decode("utf-8")
    check(status == 200 and "<gpx version=\"1.1\"" in gpx_xml and "<trkpt" in gpx_xml,
          "GET /gpx exports valid GPX 1.1 XML")

    status, imported = request_json("POST", "/api/gps/import-gpx", data=gpx_xml, content_type="application/gpx+xml")
    check(status == 201 and imported["session"]["source"] == "gpx_import",
          "POST /api/gps/import-gpx imports GPX and creates RunRecord")
    imported_run_id = imported["run"]["id"]

    # 8. Delete Run cascades to GPS session
    status, del_res = request_json("DELETE", f"/api/runs/{run_id}")
    check(status == 200 and del_res["deleted"] is True and del_res["gps_deleted"] is True,
          "DELETE /api/runs/{id} cascades deletion to GPS session")
    status, _ = request_json("GET", f"/api/gps/sessions/{sess_id}")
    check(status == 404, "Deleted GPS session returns 404")
    request_json("DELETE", f"/api/runs/{imported_run_id}")

    # 9. OwnTracks iOS/Android locked-screen webhook
    tst = int(base_ts / 1000)
    status, ot_resp = request_json(
        "POST",
        "/api/gps/owntracks",
        data={"_type": "location", "lat": 10.7710, "lon": 106.7010, "acc": 8, "alt": 12, "vel": 10, "tst": tst},
    )
    check(status == 200 and ot_resp == [], "POST /api/gps/owntracks returns 200 []")
    status, ot_active = request_json("GET", "/api/gps/sessions/active")
    check(status == 200 and ot_active["active"] is True and ot_active["session"]["source"] == "owntracks",
          "OwnTracks webhook auto-started live GPS session")
    ot_sess_id = ot_active["session"]["id"]

    # 10. GPSLogger Android locked-screen webhook (appends point to active session)
    status, gl_resp = request_json(
        "GET",
        f"/api/gps/gpslogger?lat=10.7740&lon=106.7010&acc=6&alt=14&spd=3.1&time={today_iso}T07:02:00Z",
    )
    check(status == 200 and gl_resp["ok"] is True and gl_resp["distance_km"] > 0.25,
          "GET /api/gps/gpslogger appends coordinate and updates distance_km")

    # Discard webhook test session cleanly
    status, disc = request_json("DELETE", f"/api/gps/sessions/{ot_sess_id}")
    check(status == 200 and disc["discarded"] is True, "DELETE /api/gps/sessions/{id} discards active session")

    print(f"\nGPS API Integration Summary: {passed}/{passed} checks passed.")


if __name__ == "__main__":
    main()
