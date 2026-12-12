# Kế hoạch Dự án: VietRace365 Running Tracker (Hybrid C++ OOP & Networking)

## 1. Mục tiêu dự án

### Mục tiêu sử dụng (Functional)
* **Tự động hoá nhập liệu:** Tải lên ảnh chụp màn hình từ ứng dụng **VietRace365** để tự động trích xuất ngày chạy và số km.
* **Theo dõi mục tiêu chu kỳ 2 tuần:** Tích luỹ đủ **28 km / 14 ngày** (trung bình `2 km/ngày`).
* **Thống kê trực quan:** Hiển thị tiến độ hoàn thành, trạng thái dư/nợ km và mục tiêu bù cho những ngày còn lại trên giao diện Web (PWA).

### Mục tiêu học tập (Technical)
* **OOP (C++):** Áp dụng thực tế các nguyên lý thiết kế sạch (SRP, Dependency Inversion, Composition over Inheritance, Strategy Pattern) và quản lý tài nguyên an toàn bằng **RAII**.
* **Mạng máy tính:** Tự xây dựng HTTP Server mini trên nền **Raw TCP Socket**, hiểu rõ cơ chế phân tích gói tin HTTP, truyền nhận dữ liệu nhị phân (TCP Framing), giao tiếp giữa các tiến trình qua mạng (IPC/Socket) và xử lý đa luồng.

---

## 2. Kiến trúc tổng quan (Hybrid Architecture)

Thay vì ép C++ gánh cả phần gọi HTTPS/OpenSSL tới API AI và dựng giao diện, hệ thống được tách thành **3 khối độc lập** giao tiếp qua mạng nội bộ:

```text
+-----------------------+        HTTP (Raw TCP)        +-------------------------+
|     Web Frontend      | <--------------------------> |     C++ Core Server     |
|  (HTML/JS hoặc React) |   Upload ảnh / Lấy JSON      |  (OOP + Custom HTTP)    |
+-----------------------+                              +------------+------------+
                                                                    |
                                                          TCP Socket nội bộ
                                                         (Gửi ảnh / Nhận JSON)
                                                                    |
                                                                    v
                                                       +-------------------------+
                                                       |   Python OCR Worker     |
                                                       |  (~30 dòng, gọi Gemini) |
                                                       +------------+------------+
                                                                    |
                                                                  HTTPS
                                                                    v
                                                       +-------------------------+
                                                       |   Gemini Flash API      |
                                                       +-------------------------+
```

**Luồng xử lý chính:**
1. Người dùng chọn ảnh chụp màn hình VietRace365 trên Web Frontend và bấm tải lên.
2. **C++ Core Server** nhận HTTP Request qua TCP Socket, bóc tách dữ liệu ảnh.
3. C++ Server đóng vai trò **TCP Client**, gửi ảnh sang **Python OCR Worker** qua Socket nội bộ.
4. Python Worker gọi **Gemini Flash API** để đọc ảnh và trả về chuỗi JSON gọn gàng (`{"date": "YYYY-MM-DD", "distance_km": 2.45}`).
5. C++ Server trả kết quả đọc được về Web để người dùng xác nhận/sửa nhanh (**Human-in-the-loop**).
6. Khi người dùng bấm **Lưu**, C++ Server chạy logic OOP để kiểm tra trùng lặp, lưu vào Database (SQLite/CSV), tính toán lại thống kê 28km và trả về cho Web vẽ biểu đồ.

---

## 3. Công cụ trích xuất dữ liệu từ ảnh

| Phương án | Công cụ | Ghi chú |
| :--- | :--- | :--- |
| **Vision LLM API** *(Khuyên dùng)* | Gemini Flash API / GPT-4o-mini | Hiểu ngữ cảnh tốt, trả thẳng về JSON chuẩn, không bị hỏng khi app đổi giao diện. Gói miễn phí dư sức dùng cho 1–2 ảnh/ngày. |
| **OCR truyền thống** | Tesseract / PaddleOCR | Chạy offline nhưng chỉ trả về chữ thô; phải tự viết Regex lọc số km giữa hàng loạt con số khác (pace, nhịp tim, thời gian). |

> **Lưu ý mở rộng:** Nếu tài khoản VietRace365 của bạn đồng bộ từ Strava, sau này có thể bổ sung thêm một nguồn dữ liệu gọi thẳng **Strava API** để tự động hoá 100%.

---

## 4. Trọng tâm Mạng máy tính (C++ Network Layer)

Không dùng thư viện Web Framework có sẵn (như Crow, Drogon) cho phần cốt lõi mà tự xây dựng bằng **POSIX Socket (Linux/macOS)** hoặc **Winsock (Windows)**:

1. **Custom HTTP Server:**
   * Lắng nghe kết nối TCP (`socket`, `bind`, `listen`, `accept`).
   * Đọc luồng byte (byte stream) và tự parse:
     * **Request Line:** `METHOD /path HTTP/1.1` (VD: `GET /api/stats`, `POST /api/upload`).
     * **Headers:** Đặc biệt là `Content-Length` và `Content-Type`.
     * **Body:** Tách phần thân dữ liệu sau chuỗi `\r\n\r\n`.
   * Tự đóng gói **HTTP Response** hợp lệ (`HTTP/1.1 200 OK`, `Content-Type: application/json`, `Access-Control-Allow-Origin: *`, `Content-Length`).
2. **Xử lý TCP Framing & Dữ liệu nhị phân:**
   * TCP truyền theo luồng (stream), không đảm bảo 1 lần `recv()` sẽ nhận đủ cả file ảnh. Cần viết vòng lặp đọc đủ đúng số byte quy định trong `Content-Length`.
3. **Giao tiếp nội bộ C++ <-> Python (Custom Protocol):**
   * Thiết kế một giao thức siêu gọn trên TCP: gửi 4 byte đầu (big-endian) báo kích thước file ảnh, theo sau là toàn bộ byte ảnh. Python đọc đúng từng đó byte, xử lý xong gửi lại 4 byte độ dài JSON + chuỗi JSON.
4. **Đa luồng (Concurrency):**
   * Trình duyệt thường mở nhiều kết nối song song. Sử dụng `std::thread` (hoặc Thread Pool / `poll` / `epoll`) để xử lý nhiều request cùng lúc mà không bị treo server.

---

## 5. Trọng tâm OOP (C++ Core Architecture)

Áp dụng **SRP (Single Responsibility Principle)**, **Dependency Inversion** và **Composition over Inheritance**.

### Các Interface & Class cốt lõi

1. **Domain Model (`RunRecord`):**
   * Chứa dữ liệu thuần của một buổi chạy: `id`, `run_date`, `distance_km`, `image_hash`, `created_at`.
2. **Luật tính mục tiêu (`IChallengeRule` — Strategy Pattern):**
   * Interface định nghĩa hàm tính toán tiến độ từ danh sách `RunRecord`.
   * Lớp cài đặt cụ thể: `BiWeeklyGoalRule` (28 km / 14 ngày).
   * *Lợi ích:* Sau này muốn thêm thử thách mới (VD: `Monthly50KmRule`, `DailyStreakRule`), chỉ cần tạo class mới kế thừa `IChallengeRule` mà không sửa code thống kê cũ.
3. **Lưu trữ dữ liệu (`IRunRepository` — Repository Pattern):**
   * Interface định nghĩa: `save()`, `findByDateRange()`, `existsByImageHash()`.
   * Lớp cài đặt: Ban đầu làm `CsvRunRepository` cho nhanh, sau nâng cấp lên `SqliteRunRepository` mà không ảnh hưởng logic nghiệp vụ.
4. **Trích xuất ảnh (`IImageExtractor`):**
   * Interface định nghĩa: `extract(const std::vector<uint8_t>& imageBytes)`.
   * Lớp cài đặt thật: `SocketOcrClient` (gửi qua TCP tới Python Worker).
   * Lớp giả lập để test: `MockImageExtractor` (trả về số km cố định để viết Unit Test không cần mạng hay tốn quota API).
5. **Quản lý tài nguyên bằng RAII:**
   * Viết class `TcpSocket` bọc lấy socket file descriptor (`int fd` / `SOCKET`). Tự động đóng kết nối (`close()` / `closesocket()`) trong Destructor để đảm bảo không bao giờ rò rỉ tài nguyên (resource leak).

---

## 6. Cấu trúc dữ liệu & Logic thống kê

### Bảng dữ liệu tối thiểu (`runs`)
| Trường | Kiểu dữ liệu | Mô tả |
| :--- | :--- | :--- |
| `id` | INTEGER (PK) | Mã định danh tự tăng |
| `run_date` | TEXT (`YYYY-MM-DD`) | Ngày thực hiện buổi chạy |
| `distance_km` | REAL | Quãng đường chạy được (km) |
| `image_hash` | TEXT (UNIQUE) | Mã băm (SHA-256) của ảnh để chống tải trùng 1 ảnh 2 lần |
| `created_at` | TEXT | Thời điểm lưu bản ghi |

### Các chỉ số thống kê trong chu kỳ 14 ngày (Mục tiêu 28 km)
Giả sử $D_{\text{total}}$ là tổng km đã chạy trong chu kỳ, $N_{\text{passed}}$ là số ngày đã trôi qua ($1 \le N_{\text{passed}} \le 14$), và $N_{\text{left}} = 14 - N_{\text{passed}}$ là số ngày còn lại:

* **Phần trăm hoàn thành:**
  $$\text{Progress (\%)} = \frac{D_{\text{total}}}{28} \times 100$$
* **Lệch chuẩn (Dư / Nợ km):**
  $$\text{Delta} = D_{\text{total}} - (N_{\text{passed}} \times 2)$$
  *(Số dương là đang chạy dư, số âm là đang "nợ" chỉ tiêu).*
* **Mục tiêu bù mỗi ngày còn lại (khi $N_{\text{left}} > 0$ và $D_{\text{total}} < 28$):**
  $$\text{Required Daily Pace} = \frac{28 - D_{\text{total}}}{N_{\text{left}}}$$

---

## 7. Tech Stack tóm tắt

* **Core Backend:** C++17/20 (Standard Library, POSIX/Winsock, `nlohmann/json` để parse JSON, `sqlite3`).
* **OCR Worker:** Python 3 (`google-genai` SDK, `socket` chuẩn).
* **Frontend:** HTML/CSS/JS thuần hoặc React + Tailwind CSS + Chart.js / Recharts.
* **Build tool:** CMake.

---

## 8. Lộ trình triển khai từng bước (Milestones)

Để tránh bị ngợp khi làm cùng lúc nhiều thứ, nên chia dự án thành 4 giai đoạn rõ ràng:

* **Giai đoạn 1 — Lõi OOP & CLI (Tuần 1):**
  * Viết các class `RunRecord`, `IChallengeRule` (`BiWeeklyGoalRule`), `CsvRunRepository`, `MockImageExtractor`.
  * Chạy thử bằng giao diện dòng lệnh (CLI): nhập tay ngày và km, in ra bảng thống kê 28km và viết Unit Test kiểm tra logic dư/nợ km.
* **Giai đoạn 2 — Tích hợp OCR qua TCP Socket (Tuần 2):**
  * Viết file `ocr_worker.py` (~30 dòng) lắng nghe TCP Socket, nhận ảnh và gọi Gemini API.
  * Viết class `SocketOcrClient` (áp dụng RAII) trong C++ để gửi file ảnh từ ổ cứng sang Python và nhận lại JSON.
* **Giai đoạn 3 — Tự viết HTTP Server C++ (Tuần 3):**
  * Xây dựng lớp `HttpServer` bằng Raw TCP Socket, hỗ trợ đa luồng.
  * Tạo 3 endpoint cơ bản: `GET /api/stats`, `POST /api/extract` (đọc ảnh, chưa lưu), `POST /api/runs` (xác nhận lưu).
  * Nâng cấp `CsvRunRepository` lên `SqliteRunRepository`.
* **Giai đoạn 4 — Giao diện Web & Tối ưu nhập liệu (Tuần 4):**
  * Dựng trang Web hiển thị thanh tiến độ 28km, biểu đồ cột theo ngày, form tải ảnh và form xác nhận nhanh.
  * *(Tuỳ chọn nâng cao)* Tạo **Telegram Bot** hoặc **iOS Shortcut** để bấm *Share* thẳng ảnh chụp màn hình từ điện thoại gửi về API mà không cần mở trình duyệt.