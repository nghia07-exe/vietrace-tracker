# VietRace365 Mobile App (Android & iOS — Background GPS)

Thư mục này đóng gói trực tiếp giao diện `web/` thành **ứng dụng di động native** bằng **Capacitor 6** kèm plugin `@capacitor-community/background-geolocation` — cho phép **tắt màn hình điện thoại vẫn đo GPS liên tục** (Foreground Service trên Android, Background Location Updates trên iOS).

## 1. Cài đặt phụ thuộc
```powershell
cd mobile
npm install
```

## 2. Trỏ địa chỉ C++ Server
Mở app qua `.\tunnel.ps1` (HTTPS Cloudflare Tunnel) hoặc đặt URL server nội bộ trong `capacitor.config.json` khi build.

## 3. Build Android (.APK)
Yêu cầu đã cài Android Studio & JDK 17:
```powershell
npx cap add android
npx cap sync android
npx cap open android
```
Trong `android/app/src/main/AndroidManifest.xml`, thêm các quyền vị trí nền:
```xml
<uses-permission android:name="android.permission.ACCESS_COARSE_LOCATION" />
<uses-permission android:name="android.permission.ACCESS_FINE_LOCATION" />
<uses-permission android:name="android.permission.ACCESS_BACKGROUND_LOCATION" />
<uses-permission android:name="android.permission.FOREGROUND_SERVICE" />
<uses-permission android:name="android.permission.FOREGROUND_SERVICE_LOCATION" />
```

## 4. Build iOS (macOS + Xcode)
```bash
npx cap add ios
npx cap sync ios
npx cap open ios
```
Trong Xcode: bật **Signing & Capabilities → Background Modes → Location updates**, và thêm `NSLocationWhenInUseUsageDescription` + `NSLocationAlwaysAndWhenInUseUsageDescription` vào `Info.plist`.
