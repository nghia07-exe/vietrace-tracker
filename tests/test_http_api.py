#!/usr/bin/env python3
"""Automated integration test for Part 4 C++ Custom HTTP/1.1 Server."""

import concurrent.futures
import json
import os
import sys
import urllib.error
import urllib.request

BASE_URL = sys.argv[1] if len(sys.argv) > 1 else "http://127.0.0.1:18080"
UPLOADS_DIR = sys.argv[2] if len(sys.argv) > 2 else ""


def request_raw(method: str, path: str, data=None, content_type="application/json"):
    url = BASE_URL + path
    body = None
    headers = {}
    if isinstance(data, (dict, list)):
        body = json.dumps(data).encode("utf-8")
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

    # 1. Initial stats
    status, stats = request_json("GET", "/api/stats?date=2026-12-05")
    check(status == 200 and stats["total_km"] == 0.0, "GET /api/stats returns 200 & 0.0 km initially")
    check(stats["cycle_start"] == "2026-12-01" and stats["cycle_end"] == "2026-12-14", "Cycle window matches anchor")

    # 2. Binary image upload to /api/extract (150 KB binary image to verify multi-chunk TCP framing)
    fake_image = b"\x89PNG\r\n\x1a\n" + bytes([i % 256 for i in range(150_000)])
    status, extracted = request_json("POST", "/api/extract", data=fake_image, content_type="image/png")
    check(status == 200 and not extracted["is_duplicate"], "POST /api/extract handles 150KB binary payload")
    check(extracted.get("is_today") is True and "server_today" in extracted,
          "POST /api/extract includes is_today and server_today")
    check(len(extracted["image_hash"]) == 64, "POST /api/extract returns 64-char SHA-256 hash")
    today_iso = extracted["server_today"]

    # 3. Save extracted run via POST /api/runs (must be today for OCR screenshots)
    status, created = request_json(
        "POST",
        "/api/runs",
        data={
            "run_date": today_iso,
            "distance_km": 6.5,
            "image_hash": extracted["image_hash"],
        },
    )
    check(status == 201 and created["run"]["id"] == 1, "POST /api/runs saves run with 201 Created")
    check(created["run"]["has_image"] is True and created["run"]["image_url"] == "/api/runs/1/image",
          "POST /api/runs attaches evidence image_url")
    check(abs(created["stats"]["total_km"] - 6.5) < 1e-6, "POST /api/runs returns updated stats")

    # 3b. Evidence image retrieval returns exact uploaded bytes
    status, img_bytes = request_raw("GET", "/api/runs/1/image")
    check(status == 200 and img_bytes == fake_image, "GET /api/runs/1/image serves exact evidence PNG bytes")
    if UPLOADS_DIR:
        saved_file = os.path.join(UPLOADS_DIR, extracted["image_hash"] + ".png")
        check(os.path.isfile(saved_file), "Evidence PNG file exists on disk in uploads dir")

    # 3c. Multiple distinct screenshots on the SAME day (today) accumulate cleanly
    fake_image_2 = b"\x89PNG\r\n\x1a\n" + bytes([(i * 7 + 3) % 256 for i in range(12_000)])
    status, extracted_b = request_json("POST", "/api/extract", data=fake_image_2, content_type="image/png")
    check(status == 200 and not extracted_b["is_duplicate"], "Second distinct image extracts cleanly")
    status, created_b = request_json(
        "POST",
        "/api/runs",
        data={
            "run_date": today_iso,
            "distance_km": 3.5,
            "image_hash": extracted_b["image_hash"],
        },
    )
    check(status == 201 and abs(created_b["stats"]["total_km"] - 10.0) < 1e-6,
          "Same-day second screenshot accumulates total_km (6.5 + 3.5 = 10.0)")
    today_bucket = [d for d in created_b["stats"]["daily_totals"] if d["date"] == today_iso]
    check(len(today_bucket) == 1 and abs(today_bucket[0]["distance_km"] - 10.0) < 1e-6,
          "daily_totals aggregates multiple screenshots on today")

    # 3d. Reject past-date OCR screenshot (e.g. 2026-10-12) AND future run_date
    status, past_ocr_err = request_json(
        "POST",
        "/api/runs",
        data={"run_date": "2026-10-12", "distance_km": 4.0, "image_hash": "a" * 64},
    )
    check(status == 400 and "today" in past_ocr_err.get("error", "").lower(),
          "POST /api/runs rejects non-today OCR screenshot with 400 Bad Request")

    status, future_err = request_json(
        "POST",
        "/api/runs",
        data={"run_date": "2099-01-01", "distance_km": 4.0},
    )
    check(status == 400 and "future" in future_err.get("error", "").lower(),
          "POST /api/runs rejects future dates with 400 Bad Request")

    # 4. Re-extracting same image flags is_duplicate = True
    status, extracted2 = request_json("POST", "/api/extract", data=fake_image, content_type="image/png")
    check(status == 200 and extracted2["is_duplicate"] is True, "Re-extract flags is_duplicate=true")

    # 5. Saving duplicate image_hash returns 409 Conflict
    status, conflict = request_json(
        "POST",
        "/api/runs",
        data={
            "run_date": today_iso,
            "distance_km": 6.5,
            "image_hash": extracted["image_hash"],
        },
    )
    check(status == 409 and "error" in conflict, "Duplicate image_hash returns 409 Conflict")

    # 6. List runs in cycle (should now have 2 runs from today)
    status, listed = request_json("GET", f"/api/runs?date={today_iso}")
    check(status == 200 and len(listed["runs"]) == 2, "GET /api/runs returns 2 saved runs")

    # 7. Concurrency test: 8 parallel GET /api/stats requests
    def fetch_stats(_):
        return request_json("GET", f"/api/stats?date={today_iso}")

    with concurrent.futures.ThreadPoolExecutor(max_workers=8) as pool:
        results = list(pool.map(fetch_stats, range(8)))
    check(all(st == 200 and abs(body["total_km"] - 10.0) < 1e-6 for st, body in results),
          "8 concurrent HTTP requests handled cleanly by multithreaded server")

    # 8. Permanent delete run #1 -> deletes DB row + evidence image file
    status, deleted = request_json("DELETE", "/api/runs/1")
    check(status == 200 and deleted["deleted"] is True and deleted["image_deleted"] is True,
          "DELETE /api/runs/1 permanently deletes row and image file")
    status, _ = request_raw("GET", "/api/runs/1/image")
    check(status == 404, "GET /api/runs/1/image returns 404 after permanent deletion")
    if UPLOADS_DIR:
        saved_file = os.path.join(UPLOADS_DIR, extracted["image_hash"] + ".png")
        check(not os.path.exists(saved_file), "Evidence PNG file permanently removed from disk")
    status, _ = request_json("DELETE", "/api/runs/1")
    check(status == 404, "Second DELETE /api/runs/1 returns 404 Not Found")
    request_json("DELETE", "/api/runs/2")

    # 9. Flexible goal configuration API (GET & POST /api/config)
    status, cfg = request_json("GET", "/api/config")
    check(status == 200 and cfg["cycle_days"] == 14 and cfg["target_km"] == 28.0,
          "GET /api/config returns initial goal configuration")

    status, updated = request_json(
        "POST",
        "/api/config",
        data={
            "mode": "fixed_cycle",
            "cycle_start_date": "2026-12-10",
            "cycle_days": 21,
            "target_km": 42.0,
        },
    )
    check(status == 200 and updated["config"]["cycle_days"] == 21 and updated["config"]["target_km"] == 42.0,
          "POST /api/config updates flexible cycle to 21 days / 42 km")

    status, stats21 = request_json("GET", "/api/stats?cycle_date=2026-12-12&date=2026-12-12")
    check(
        status == 200
        and stats21["cycle_days"] == 21
        and stats21["target_km"] == 42.0
        and len(stats21["daily_totals"]) == 21
        and stats21["days_passed"] == 3,
        "GET /api/stats immediately reflects updated 21-day / 42 km goal",
    )

    # Rolling window mode via POST /api/config
    status, rolling = request_json(
        "POST",
        "/api/config",
        data={"mode": "rolling", "cycle_days": 7, "target_km": 17.5},
    )
    check(status == 200 and rolling["config"]["mode"] == "rolling",
          "POST /api/config switches to 7-day rolling window mode")

    print(f"\nPart 4 HTTP API Summary: {passed}/{passed} checks passed.")


if __name__ == "__main__":
    main()
