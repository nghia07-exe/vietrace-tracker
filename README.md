# VietRace365 Running Tracker

Hệ thống theo dõi mục tiêu chạy bộ tích hợp trích xuất tự động từ ảnh chụp màn hình **VietRace365**, xây dựng theo kiến trúc **Hybrid C++17 OOP + Raw TCP Networking + Python Gemini OCR Worker + Vanilla Web Dashboard**.

---

## 1. Tính năng nổi bật

- **Đo chạy bộ GPS trực tiếp đa thiết bị (thay thế hoàn toàn VietRace365):**
  - **Chạy GPS trên Web PWA thống nhất (Android / iOS / Desktop):** Mở trực tiếp bản Web dùng chung tại **https://nghia07-exe.github.io/vietrace-tracker/** (HTTPS sẵn cho GPS điện thoại, không cần mở máy tính) hoặc chạy cục bộ qua C++ Server. Tab **🏃 Chạy GPS** tích hợp bản đồ **OpenStreetMap + Leaflet** với chấm xanh trực tiếp, nút **🎯 Định vị tôi**, bấm giờ từng giây, lọc nhiễu GPS đa tầng (chặn sai số `> 65m`, rung lắc khi đứng yên, tốc độ bất thường `> 41.4 km/h`), hàng đợi offline `localStorage` và cài ra màn hình chính như app (`manifest.json` + `sw.js`).
  - **Chạy tắt màn hình trên Android & iOS:**
    - Hỗ trợ sẵn Webhook cho **OwnTracks** (iOS & Android) và **GPSLogger** (Android) gửi toạ độ chạy nền khi khoá máy bỏ túi về server qua HTTPS Tunnel (`.\scripts\tunnel.ps1`).
  - **Bằng chứng tuyến đường & GPX 1.1:** Xem lại bản đồ đường chạy, chỉ số leo cao, splits từng km (`🗺️ Xem bản đồ`), nhập/xuất chuẩn `.gpx`.
- **Cấu hình mục tiêu linh hoạt theo thời gian thực:**
  - Không khoá cứng ở `14 ngày / 28 km` — tuỳ chọn tự do **số ngày (`1 – 366` ngày)**, **mục tiêu tổng km (`0.1 – 10.000` km)** và **ngày bắt đầu** ngay trên giao diện Web hoặc CLI.
  - Hỗ trợ 2 chế độ tính tiến độ:
    1. **`fixed_cycle`** *(Theo ngày bắt đầu)*: Chia chu kỳ lặp liên tiếp mỗi `N` ngày kể từ mốc `cycle_start_date` (hỗ trợ lật xem chu kỳ trước/sau).
    2. **`rolling`** *(Cửa sổ trượt)*: Luôn tính trong `N` ngày gần nhất tính tới ngày thực tế hôm nay.
  - Đồng hồ thời gian thực cập nhật từng giây (`Thứ ..., DD/MM/YYYY · HH:MM:SS`), toàn bộ ngày tháng hiển thị theo chuẩn tiếng Việt **`DD/MM/YYYY`**, tự động đánh dấu cột **Hôm nay** trên biểu đồ và tự chuyển ngày khi qua nửa đêm.
- **Biểu đồ đa góc nhìn (Ngày / Tuần / Tháng) & Lướt qua các kỳ:**
  - **Ngày:** Cột phân bổ km theo **giờ trong ngày** (`00h`–`23h`) và tỷ lệ hoàn thành mục tiêu ngày.
  - **Tuần:** Cột từng ngày (`T2` → `CN`) kèm đường mục tiêu ngày và lướt qua tuần trước/sau.
  - **Tháng:** Lưới lịch 7 cột với **vòng tròn % hoàn thành** cho từng ngày: chưa đạt (không màu/nền xám nhạt), đạt `≤100%` (**xanh lá**), phần vượt `>100%` (**đỏ**), phần vượt `>200%` (**xanh biển**); bấm vào bất kỳ ngày nào để xem chi tiết theo giờ.
- **Trích xuất ảnh chụp màn hình tự động (Human-in-the-loop) & Chặt ngày hôm nay:**
  - Kéo thả ảnh chụp màn hình VietRace365 → C++ Server gửi nhị phân qua Raw TCP Socket sang Python Worker → Gemini Flash đọc đúng định dạng ngày Việt Nam `DD/MM/YYYY` & số km → hiển thị khung xác nhận.
  - **Chỉ chấp nhận ảnh chụp của ngày hôm nay:** Ảnh có ngày cũ hơn hoặc khác hôm nay bị cảnh báo đỏ và chặn lưu ở cả giao diện lẫn C++ Backend (`400 Bad Request`). Nhập thủ công hỗ trợ nhập bù ngày quá khứ nhưng chặn ngày tương lai.
- **Lưu trữ & Xoá vĩnh viễn ảnh bằng chứng (Evidence Store):**
  - Mọi ảnh sau khi xác nhận lưu được lưu lâu dài tại `data/uploads/<sha256>.png|jpg|webp`, có thể bấm **🖼️ Xem ảnh** trực tiếp trong bảng lịch sử để kiểm chứng/đối chiếu.
  - Bấm **Xoá** sẽ xoá vĩnh viễn cả bản ghi SQLite lẫn tệp ảnh gốc trên ổ đĩa (nếu huỷ lúc xem trước thì ảnh tạm trong `data/uploads/pending/` cũng bị dọn ngay).
- **Cộng dồn nhiều ảnh trong cùng một ngày & Chặn ngày tương lai:**
  - Nếu một ngày chạy nhiều buổi hoặc tải nhiều ảnh chụp màn hình khác nhau, hệ thống tự động **cộng dồn tổng km** vào biểu đồ ngày và hiển thị nhãn `Tổng ngày: X.XX km (N buổi)` trong lịch sử (chỉ chặn đúng 1 ảnh tải trùng 2 lần bằng SHA-256).
  - Ngày chạy chỉ cho phép đến tối đa hôm nay (chặn chọn/lưu ngày trong tương lai ở cả giao diện Web lẫn API backend).
- **Trọng tâm C++ OOP & Mạng máy tính:**
  - **OOP:** SRP, Dependency Inversion, Strategy Pattern (`IChallengeRule` → `BiWeeklyGoalRule`, `FlexibleCycleRule`), Repository Pattern (`IRunRepository` → `CsvRunRepository`, `SqliteRunRepository`), quản lý tài nguyên an toàn bằng **RAII** (`TcpSocket`, `WinsockGuard`, `SqliteStmt`).
  - **Networking:** Tự xây dựng HTTP/1.1 Server đa luồng (`std::thread`) trực tiếp trên **Winsock2 / POSIX Raw TCP Socket** (không dùng thư viện Web Framework), tự xử lý TCP stream framing theo `Content-Length` và giao thức nhị phân 4-byte big-endian nội bộ giữa C++ ↔ Python.

---

## 2. Kiến trúc hệ thống

```text
+---------------------------+      HTTP/1.1 (Raw TCP :8080)      +-----------------------------+
|       Web Frontend        | <--------------------------------> |       C++ Core Server       |
| (HTML/CSS/JS + Chart.js)  |   Static UI / Upload ảnh / JSON    | (OOP + Winsock2 + SQLite3)  |
+---------------------------+                                    +--------------+--------------+
                                                                                |
                                                                     Custom Binary TCP (:9001)
                                                                   [4-byte BE length][payload]
                                                                                |
                                                                                v
                                                                 +-----------------------------+
                                                                 |      Python OCR Worker      |
                                                                 |  (ocr_worker.py + Gemini)   |
                                                                 +--------------+--------------+
                                                                                |
                                                                              HTTPS
                                                                                v
                                                                 +-----------------------------+
                                                                 |      Gemini Flash API       |
                                                                 +-----------------------------+
```

---

## 3. Yêu cầu môi trường & Cài đặt

### Công cụ cần có
1. **C++ Compiler & Make (Windows MSYS2 MinGW64):**
   - `g++` hỗ trợ C++17 (`C:\msys64\mingw64\bin\g++.exe`)
   - `mingw32-make`
   - Thư viện `sqlite3` có sẵn trong MinGW64 (`-lsqlite3 -lws2_32`)
   - *(Nếu thiếu SQLite trên MSYS2, cài bằng: `pacman -S mingw-w64-x86_64-sqlite3`)*
2. **Python 3.10+** (cho `worker/ocr_worker.py` và script kiểm thử).

### Cài đặt thư viện Python & Gemini API Key
> **Lưu ý:** Nếu chưa có API Key, bạn vẫn chạy thử được **100% tính năng** bằng chế độ giả lập `.\scripts\run.ps1 -Mock`.
> Nếu dùng bản Web trên **GitHub Pages** (không cần bật PC), chỉ cần vào **⚙️ Tuỳ chỉnh** → dán **Gemini API Key** 1 lần duy nhất (lưu cục bộ trong `localStorage` trình duyệt, không đẩy lên GitHub).

Để dùng tính năng đọc ảnh thật qua **Gemini Flash**:
1. Lấy API Key miễn phí tại **Google AI Studio** (https://aistudio.google.com/apikey).
2. Cài đặt SDK `google-genai` (khuyên dùng môi trường ảo `.venv`):
   ```powershell
   python -m venv .venv
   .\.venv\Scripts\Activate.ps1
   pip install -r worker/requirements.txt
   ```
3. Đặt biến môi trường `GEMINI_API_KEY` trên PowerShell trước khi chạy (mặc định dùng model `gemini-3.5-flash-lite`, có thể đổi bằng `$env:GEMINI_MODEL` hoặc `-Model`):
   ```powershell
   $env:GEMINI_API_KEY = "AIzaSy..."
   ```

---

## 4. Hướng dẫn Build & Chạy ứng dụng

### Cách 1: Dùng trực tiếp qua GitHub Pages (Không cần bật máy tính)
- Mở **https://nghia07-exe.github.io/vietrace-tracker/** trên điện thoại (Android/iOS) hoặc máy tính.
- Bấm **Thêm vào Màn hình chính** để cài thành ứng dụng PWA (đo GPS trực tiếp, lưu lịch sử cục bộ, hỗ trợ đọc ảnh Gemini Flash bằng API Key nhập 1 lần trong **⚙️ Tuỳ chỉnh**).

### Cách 2: Khởi chạy C++ Server cục bộ bằng 1 lệnh (`scripts/run.ps1`)
Script `scripts/run.ps1` **luôn tự động biên dịch lại** `vietrace_server.exe` để đảm bảo bản chạy là mới nhất, bật ngầm Python OCR Worker và chạy C++ HTTP Server trên `0.0.0.0`:

```powershell
# Chạy với Gemini Flash OCR thật (cần đặt $env:GEMINI_API_KEY trước)
.\scripts\run.ps1

# Hoặc chạy ở chế độ Mock OCR (offline, không cần API key)
.\scripts\run.ps1 -Mock

# Đổi cổng tuỳ ý (mặc định Web: 8080, OCR Worker: 9001)
.\scripts\run.ps1 -Port 8080 -OcrPort 9001
```
- Trên máy tính mở: **http://127.0.0.1:8080**
- Để truy cập C++ Server từ điện thoại qua mạng 4G: chạy thêm `.\scripts\tunnel.ps1` rồi mở link `https://....trycloudflare.com`.

---

### Cách 3: Build thủ công bằng `mingw32-make` & chạy riêng từng thành phần

```powershell
# Build cả CLI và HTTP Server (ra thư mục build/)
mingw32-make all

# Xoá thư mục build/ để build sạch lại từ đầu
mingw32-make clean
```

Chạy riêng ở 2 cửa sổ terminal:
```powershell
# Terminal 1 — Python OCR Worker
python worker/ocr_worker.py --port 9001          # thêm --mock nếu chạy offline

# Terminal 2 — C++ HTTP Server
.\build\vietrace_server.exe --port 8080 --ocr-port 9001
```

---

### Cách 4: Sử dụng công cụ dòng lệnh (CLI)

```powershell
# Xem hoặc cập nhật cấu hình mục tiêu linh hoạt
.\build\vietrace_cli.exe config
.\build\vietrace_cli.exe config --mode fixed_cycle --anchor 2026-12-12 --days 30 --target 60

# Thêm buổi chạy thủ công
.\build\vietrace_cli.exe add 2026-12-12 4.25

# Trích xuất thử 1 file ảnh qua TCP OCR Worker
.\build\vietrace_cli.exe extract path\to\screenshot.png

# Xem bảng thống kê tiến độ tính tới hôm nay (hoặc một ngày cụ thể)
.\build\vietrace_cli.exe stats
.\build\vietrace_cli.exe stats 2026-12-15

# Liệt kê lịch sử & xoá bản ghi theo ID
.\build\vietrace_cli.exe list
.\build\vietrace_cli.exe delete 1
```

---

## 5. Cấu hình (`config.json`)

Tệp [config.json](file:///c:/Users/Admin/NGHIACAO/IMPORTANT/HCMUS/TLDC/vietrace_tracker/config.json) lưu cấu hình mặc định và **tự động được cập nhật** mỗi khi bạn bấm **Lưu mục tiêu** trên giao diện Web hoặc chạy lệnh `vietrace_cli config`:

```json
{
  "mode": "fixed_cycle",
  "cycle_start_date": "2026-12-01",
  "target_km": 28.0,
  "cycle_days": 14,
  "server_host": "127.0.0.1",
  "server_port": 8080,
  "ocr_host": "127.0.0.1",
  "ocr_port": 9001,
  "db_path": "data/runs.db",
  "csv_path": "data/runs.csv"
}
```

| Trường | Ý nghĩa |
| :--- | :--- |
| `mode` | `"fixed_cycle"` (chu kỳ lặp mỗi `cycle_days` ngày từ `cycle_start_date`) hoặc `"rolling"` (`cycle_days` ngày gần nhất tính tới hôm nay) |
| `cycle_start_date` | Ngày mốc bắt đầu chu kỳ (`YYYY-MM-DD`) |
| `cycle_days` | Số ngày của một chu kỳ (`1` – `366`) |
| `target_km` | Mục tiêu tổng số km cần đạt trong chu kỳ (`0.1` – `10000`) |
| `server_host` / `server_port` | Địa chỉ và cổng lắng nghe của C++ HTTP Server |
| `ocr_host` / `ocr_port` | Địa chỉ và cổng lắng nghe TCP của Python OCR Worker |
| `db_path` | Đường dẫn tệp cơ sở dữ liệu SQLite |
| `uploads_dir` | Thư mục lưu ảnh bằng chứng vĩnh viễn (`data/uploads`) |

---

## 6. Tài liệu đặc tả REST API & Giao thức TCP

Tất cả phản hồi từ C++ HTTP Server đều có định dạng `application/json; charset=utf-8` và bật sẵn CORS (`Access-Control-Allow-Origin: *`).

### 6.1. `GET /api/config`
Lấy cấu hình mục tiêu hiện tại cùng thời gian thực của server.
- **Response `200 OK`:**
  ```json
  {
    "mode": "fixed_cycle",
    "cycle_start_date": "2026-12-01",
    "cycle_days": 14,
    "target_km": 28.0,
    "daily_target_km": 2.0,
    "server_today": "2026-12-12",
    "server_time_iso": "2026-12-12T08:45:00"
  }
  ```

### 6.2. `POST /api/config`
Cập nhật nóng cấu hình mục tiêu (lưu vào `config.json` và trả kèm thống kê mới).
- **Request Body:**
  ```json
  {
    "mode": "fixed_cycle",
    "cycle_start_date": "2026-12-12",
    "cycle_days": 21,
    "target_km": 50.0
  }
  ```
- **Response `200 OK`:** `{ "config": { ... }, "stats": { ... } }`
- **Response `400 Bad Request`:** Khi `cycle_days` ngoài `[1, 366]`, `target_km <= 0`, hoặc ngày sai định dạng.

### 6.3. `GET /api/stats`
Tính toán thống kê tiến độ cho chu kỳ.
- **Query Params (tuỳ chọn):**
  - `cycle_date=YYYY-MM-DD`: Chọn chu kỳ chứa ngày này (mặc định là hôm nay).
  - `date=YYYY-MM-DD`: Ngày tham chiếu để tính `days_passed` / `days_left` và chỉ số dư/nợ km (mặc định là ngày thực tế hôm nay trên server).
- **Response `200 OK`:**
  ```json
  {
    "mode": "fixed_cycle",
    "anchor_date": "2026-12-01",
    "cycle_start": "2026-12-01",
    "cycle_end": "2026-12-14",
    "reference_date": "2026-12-12",
    "server_today": "2026-12-12",
    "target_km": 28.0,
    "cycle_days": 14,
    "daily_target_km": 2.0,
    "days_passed": 12,
    "days_left": 2,
    "total_km": 25.5,
    "progress_percent": 91.07,
    "expected_km_so_far": 24.0,
    "delta_km": 1.5,
    "required_daily_pace": 1.25,
    "is_completed": false,
    "daily_totals": [
      { "date": "2026-12-01", "distance_km": 3.0 }
    ]
  }
  ```

### 6.4. `GET /api/runs`
Lấy danh sách các buổi chạy (kèm `has_image` và `image_url` để xem lại ảnh bằng chứng).
- **Query Params (tuỳ chọn):**
  - `cycle_date=YYYY-MM-DD` (hoặc `date=YYYY-MM-DD`): Lọc theo chu kỳ chứa ngày này.
  - `from=YYYY-MM-DD&to=YYYY-MM-DD`: Lọc theo khoảng ngày bất kỳ.
- **Response `200 OK`:** `{ "runs": [ { "id": 1, "run_date": "2026-12-12", "distance_km": 4.5, "image_hash": "...", "has_image": true, "image_url": "/api/runs/1/image", "created_at": "..." } ] }`

### 6.5. `POST /api/extract` & `DELETE /api/extract/{hash}`
Gửi ảnh chụp màn hình lên C++ Server để băm SHA-256, kiểm tra trùng lặp, lưu tạm vào `uploads/pending/` và trích xuất ngày + km qua Python OCR Worker (**chưa lưu vào DB**).
- **Headers:** `Content-Type: image/png` (hoặc `image/jpeg`, `application/octet-stream`)
- **Body:** Toàn bộ raw binary bytes của tệp ảnh (tối đa 20 MB).
- **Response `200 OK`:**
  ```json
  {
    "run_date": "2026-12-12",
    "distance_km": 4.52,
    "image_hash": "a3f1...",
    "is_duplicate": false
  }
  ```
- Nếu người dùng bấm **Huỷ**, Frontend gọi `DELETE /api/extract/{hash}` để xoá ngay tệp tạm.

### 6.6. `POST /api/runs`
Xác nhận và lưu buổi chạy vào SQLite (đồng thời chuyển ảnh tạm thành ảnh bằng chứng vĩnh viễn tại `data/uploads/`). Nhiều buổi/ảnh khác nhau cùng một ngày sẽ tự động cộng dồn vào thống kê ngày đó.
- **Request Body:**
  ```json
  {
    "run_date": "2026-12-12",
    "distance_km": 4.52,
    "image_hash": "a3f1..."
  }
  ```
  *(Bỏ trống `image_hash` đối với buổi chạy nhập thủ công).*
- **Response `201 Created`:** `{ "run": { ... }, "stats": { ... } }`
- **Response `400 Bad Request`:** Khi `run_date` nằm trong tương lai (`> hôm nay`) hoặc `distance_km` không hợp lệ.
- **Response `409 Conflict`:** Khi `image_hash` đã tồn tại trong cơ sở dữ liệu.

### 6.7. `GET /api/runs/{id}/image` & `DELETE /api/runs/{id}`
- `GET /api/runs/{id}/image`: Trả về tệp ảnh bằng chứng gốc (`image/png`, `image/jpeg`, `image/webp`) để hiển thị đối chiếu.
- `DELETE /api/runs/{id}`: Xoá **vĩnh viễn** bản ghi trong SQLite và xoá luôn tệp ảnh bằng chứng trên ổ đĩa (`{ "deleted": true, "id": 1, "image_deleted": true }`).
- **Response `404 Not Found`:** Không tìm thấy bản ghi hoặc ảnh.

### 6.8. API Theo dõi GPS trực tiếp, GPX & Webhook tắt màn hình (Android / iOS)
- `POST /api/gps/sessions`: Bắt đầu phiên chạy GPS mới (`{"source": "web_gps" | "mobile_app"}`).
- `GET /api/gps/sessions/active`: Lấy phiên đang chạy/tạm dừng kèm danh sách toạ độ & splits theo thời gian thực.
- `POST /api/gps/sessions/{id}/points`: Đẩy 1 điểm hoặc mảng `{"points": [...]}` lên server (tự động lọc nhiễu Haversine).
- `POST /api/gps/sessions/{id}/pause` & `POST /api/gps/sessions/{id}/resume`: Tạm dừng / tiếp tục buổi chạy.
- `POST /api/gps/sessions/{id}/finish`: Kết thúc buổi chạy, tạo bản ghi `runs` và gắn liên kết bằng chứng tuyến đường.
- `DELETE /api/gps/sessions/{id}`: Huỷ phiên đang chạy.
- `GET /api/gps/sessions/{id}` & `GET /api/gps/sessions/{id}/gpx`: Xem chi tiết tuyến đường + splits từng km, hoặc tải file chuẩn `.gpx`.
- `POST /api/gps/import-gpx`: Nhập trực tiếp tệp `.gpx` từ đồng hồ GPS / Strava / app khác.
- `POST /api/gps/owntracks`: Webhook chuẩn **OwnTracks (iOS & Android)** để ghi GPS khi tắt màn hình.
- `GET` / `POST /api/gps/gpslogger`: Webhook chuẩn **GPSLogger (Android)** (`?lat=%LAT&lon=%LON&acc=%ACC&alt=%ALT&spd=%SPD&time=%TIME`).

### 6.9. Chạy ngoài mạng 4G bằng HTTPS Tunnel (`scripts/tunnel.ps1`)
Để điện thoại ngoài đường dùng **OwnTracks**, **GPSLogger** hoặc đồng bộ trực tiếp về C++ Server trên máy tính:
```powershell
# Cửa sổ 1: Chạy OCR Worker + C++ Server
.\scripts\run.ps1 -Mock

# Cửa sổ 2: Mở HTTPS Quick Tunnel miễn phí (tự cài cloudflared nếu chưa có)
.\scripts\tunnel.ps1
```
Mở đường dẫn `https://....trycloudflare.com` trên điện thoại Android/iOS và bấm **Thêm vào Màn hình chính**.

### 6.10. Giao thức nhị phân TCP nội bộ (C++ ↔ Python OCR Worker)
Giao tiếp trực tiếp trên TCP Socket không qua HTTP để tối giản overhead và minh hoạ kỹ thuật **TCP Stream Framing**:
```text
C++ -> Python : [4-byte uint32 big-endian: N][N bytes dữ liệu ảnh nhị phân]
Python -> C++ : [4-byte uint32 big-endian: M][M bytes chuỗi UTF-8 JSON]
```
JSON phản hồi từ Worker: `{"date": "YYYY-MM-DD", "distance_km": 4.52}` hoặc `{"error": "..."}`.

---

## 7. Chạy bộ Kiểm thử tự động (Unit & Integration Tests)

```powershell
# 1. Unit Tests lõi Domain, SHA-256, BiWeekly/Flexible Rule, CSV Repo
mingw32-make test-part1

# 2. Test truyền nhận TCP Framing 64KB + tích hợp Python OCR Worker (--mock)
mingw32-make test-part2
$w = Start-Process python -ArgumentList 'worker/ocr_worker.py','--mock','--port','19001' -PassThru -NoNewWindow
.\build\test_part2.exe --with-worker 19001
Stop-Process -Id $w.Id -Force

# 3. Unit Tests SQLite Repository (CRUD, UNIQUE image_hash, Persistence)
mingw32-make test-part3

# 4. Integration Tests HTTP/1.1 Server đa luồng & REST API
python tests/test_http_api.py http://127.0.0.1:8080

# 5. Unit & Integration Tests cho GPS Engine, Lọc nhiễu, GPX 1.1 & Webhooks
mingw32-make test-gps
python tests/test_gps_api.py http://127.0.0.1:8080
```

---

## 8. Cấu trúc thư mục dự án

```text
vietrace_tracker/
├── .github/workflows/pages.yml  # GitHub Actions tự động deploy web/ lên GitHub Pages
├── Makefile                     # Kịch bản build C++17 (CLI, Server, Tests)
├── README.md                    # Tài liệu hướng dẫn & đặc tả API
├── config.json                  # Cấu hình mục tiêu & cổng mạng
├── docs/
│   └── vietrace365_tracker.md   # Bản thiết kế kiến trúc gốc
├── scripts/
│   ├── run.ps1                  # Script khởi chạy nhanh Worker + Server
│   └── tunnel.ps1               # Script mở HTTPS Quick Tunnel (cloudflared)
├── third_party/nlohmann/        # Single-header JSON cho C++
├── include/
│   ├── domain/                  # Date, RunRecord, ChallengeStats
│   ├── core/                    # IChallengeRule, BiWeeklyGoalRule, FlexibleCycleRule,
│   │                            # IRunRepository, IImageExtractor, TrackerService
│   ├── gps/                     # GpsTypes, GpsTrackProcessor, GpxCodec,
│   │                            # IGpsRepository, GpsService
│   ├── storage/                 # CsvRunRepository, SqliteRunRepository,
│   │                            # SqliteGpsRepository, ImageStore
│   ├── net/                     # WinsockGuard, TcpSocket, SocketOcrClient,
│   │                            # HttpTypes, HttpParser, HttpServer
│   └── util/                    # Sha256
├── src/                         # Mã nguồn cài đặt C++ (.cpp), main_cli, main_server
├── worker/                      # ocr_worker.py & requirements.txt (Gemini Flash)
├── web/                         # Unified Web PWA (index.html, style.css, app.js,
│                                # manifest.json, sw.js, icon.svg)
├── tests/                       # test_part1..3.cpp, test_gps.cpp,
│                                # test_http_api.py, test_gps_api.py
└── data/                        # Dữ liệu SQLite / CSV / ảnh bằng chứng (gitignored)
```
