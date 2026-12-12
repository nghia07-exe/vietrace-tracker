#!/usr/bin/env python3
"""
VietRace365 Python OCR Worker (TCP Socket + Gemini Flash API).

Binary TCP Framing Protocol:
  Request  (C++ -> Python): [4-byte uint32 big-endian length][raw image bytes]
  Response (Python -> C++): [4-byte uint32 big-endian length][UTF-8 JSON bytes]
"""

import argparse
import datetime
import json
import os
import re
import socketserver
import struct
import sys

PROMPT = (
    "You are extracting running workout data from a VietRace365 mobile app screenshot.\n"
    "IMPORTANT: VietRace365 displays dates in Vietnamese format DD/MM or DD/MM/YYYY "
    "(day first, then month — for example '12/12' is day=12, month=12; '12/10' is day=12, month=10; do NOT swap day and month).\n"
    "Often the screenshot ONLY shows day/month without a year. NEVER guess or invent a year from training data (like 2024).\n"
    "Return ONLY a valid JSON object with these keys:\n"
    '  - "day": integer (1..31)\n'
    '  - "month": integer (1..12)\n'
    '  - "year": 4-digit integer ONLY if a 4-digit year is explicitly visible on the screenshot; otherwise MUST be null\n'
    '  - "distance_km": number (total distance in kilometers, e.g. 3.45)\n'
    "Do not wrap the JSON in markdown fences or add any explanation."
)


def resolve_run_date(day: int, month: int, year, today: datetime.date | None = None) -> str:
    today = today or datetime.date.today()

    if year is not None and str(year).strip() != "":
        explicit_year = int(year)
        if 1900 <= explicit_year <= 9999:
            return datetime.date(explicit_year, month, day).isoformat()

    try:
        candidate = datetime.date(today.year, month, day)
        if candidate <= today:
            return candidate.isoformat()
        return datetime.date(today.year - 1, month, day).isoformat()
    except ValueError:
        # Handle Feb 29 when today.year (or today.year - 1) is not a leap year
        for offset in range(1, 9):
            try:
                candidate = datetime.date(today.year - offset, month, day)
                if candidate <= today:
                    return candidate.isoformat()
            except ValueError:
                continue
        raise ValueError(f"Invalid day/month extracted: {day}/{month}")


def recv_exact(sock, n: int) -> bytes:
    buf = bytearray()
    while len(buf) < n:
        chunk = sock.recv(n - len(buf))
        if not chunk:
            raise ConnectionError("Client disconnected before sending full frame")
        buf.extend(chunk)
    return bytes(buf)


def detect_mime_type(image_bytes: bytes) -> str:
    if image_bytes.startswith(b"\x89PNG\r\n\x1a\n"):
        return "image/png"
    if image_bytes.startswith(b"\xff\xd8\xff"):
        return "image/jpeg"
    if image_bytes.startswith(b"RIFF") and image_bytes[8:12] == b"WEBP":
        return "image/webp"
    return "image/png"


def extract_with_gemini(image_bytes: bytes, model_name: str) -> dict:
    api_key = os.environ.get("GEMINI_API_KEY", "").strip()
    if not api_key:
        raise RuntimeError("GEMINI_API_KEY environment variable is not set")

    from google import genai
    from google.genai import types

    client = genai.Client(api_key=api_key)
    mime = detect_mime_type(image_bytes)
    response = client.models.generate_content(
        model=model_name,
        contents=[
            types.Part.from_bytes(data=image_bytes, mime_type=mime),
            PROMPT,
        ],
        config=types.GenerateContentConfig(
            response_mime_type="application/json",
            temperature=0.0,
        ),
    )

    text = (response.text or "").strip()
    # Strip accidental markdown fences if any
    match = re.search(r"\{.*\}", text, re.DOTALL)
    if not match:
        raise ValueError(f"Model did not return JSON: {text}")
    data = json.loads(match.group(0))

    if "day" in data and "month" in data and data["day"] is not None and data["month"] is not None:
        run_date = resolve_run_date(int(data["day"]), int(data["month"]), data.get("year"))
    else:
        run_date = str(data.get("date", "")).strip()
    distance_km = float(data.get("distance_km", 0.0))
    return {"date": run_date, "distance_km": round(distance_km, 3)}


def extract_mock(image_bytes: bytes) -> dict:
    # Deterministic mock response for offline development & automated tests
    today_str = datetime.date.today().isoformat()
    # Derive a predictable distance between 2.00 and 7.00 km from image size
    km = round(2.0 + (len(image_bytes) % 500) / 100.0, 2)
    return {"date": today_str, "distance_km": km, "mock": True}


class OcrRequestHandler(socketserver.BaseRequestHandler):
    def handle(self) -> None:
        try:
            header = recv_exact(self.request, 4)
            (payload_len,) = struct.unpack("!I", header)
            if payload_len == 0 or payload_len > 25 * 1024 * 1024:
                raise ValueError(f"Invalid image payload size: {payload_len}")

            image_bytes = recv_exact(self.request, payload_len)
            if self.server.mock_mode:
                result = extract_mock(image_bytes)
            else:
                result = extract_with_gemini(image_bytes, self.server.model_name)
        except Exception as exc:
            result = {"error": str(exc)}

        resp_bytes = json.dumps(result, ensure_ascii=False).encode("utf-8")
        frame = struct.pack("!I", len(resp_bytes)) + resp_bytes
        self.request.sendall(frame)


class ThreadedTcpServer(socketserver.ThreadingMixIn, socketserver.TCPServer):
    allow_reuse_address = True
    daemon_threads = True


def main() -> None:
    parser = argparse.ArgumentParser(description="VietRace365 TCP OCR Worker")
    parser.add_argument("--host", default="127.0.0.1", help="Bind host")
    parser.add_argument("--port", type=int, default=9001, help="Bind port")
    parser.add_argument(
        "--model",
        default=os.environ.get("GEMINI_MODEL", "gemini-3.5-flash-lite"),
        help="Gemini model name (default: GEMINI_MODEL env or gemini-3.5-flash-lite)",
    )
    parser.add_argument("--mock", action="store_true", help="Run in offline mock mode")
    args = parser.parse_args()

    server = ThreadedTcpServer((args.host, args.port), OcrRequestHandler)
    server.mock_mode = args.mock
    server.model_name = args.model

    mode_label = "MOCK" if args.mock else f"GEMINI ({args.model})"
    print(f"[ocr_worker] Listening on {args.host}:{args.port} [{mode_label}]", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\n[ocr_worker] Shutting down...", flush=True)
    finally:
        server.server_close()


if __name__ == "__main__":
    main()
