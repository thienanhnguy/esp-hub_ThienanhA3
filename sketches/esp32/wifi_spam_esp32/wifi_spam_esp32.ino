/*
  ESP32 / ESP32-C3 - Phát hàng trăm WiFi cùng tên (đuôi vô hình khác nhau)
  + trang web cài đặt tên.

  Cách dùng:
1. Cấp nguồn -> ESP32 phát WiFi "Cai-Dat-Spam" (pass: 12345678)
2. Kết nối vào đó, mở trình duyệt vào http://192.168.4.1
3. Nhập mỗi dòng 1 tên, chọn số bản sao mỗi tên -> "Lưu và phát"
4. Tên KHÔNG được lưu: mỗi lần bật lại phải vào cài đặt nhập lại.

  Mỗi bản có đuôi vô hình khác nhau (khoảng trắng thường / khoảng trắng đặc biệt)
  nên trên điện thoại nhìn giống hệt nhau nhưng vẫn là các WiFi riêng biệt.

  Board:
- ESP32 DevKit thường (WROOM-32): chọn "ESP32 Dev Module"
- ESP32-C3: chọn "ESP32C3 Dev Module"
  Code này không dùng Serial nên không cần chỉnh thêm gì.
*/

#include <WiFi.h>
#include <WebServer.h>
#include "esp_wifi.h"

// ====== Cấu hình ======
const char*   CONFIG_SSID  = "Cai-Dat-Spam";   // WiFi để vào cài đặt
const char*   CONFIG_PASS  = "12345678";       // >= 8 ký tự (để "" nếu muốn WiFi mở)
const uint8_t WIFI_CHANNEL = 1;                // kênh 2.4GHz
const int     MAX_NAMES    = 20;               // số tên gốc tối đa
const int     MAX_TOTAL    = 300;              // tổng số WiFi phát ra tối đa
// =======================

WebServer server(80);
String    names[MAX_NAMES];
int       nameCount  = 0;
int       copies     = 1;     // số bản sao mỗi tên (đang dùng)
int       reqCopies  = 100;   // số bản sao người dùng nhập
int       copyBits   = 0;     // số ký tự đuôi vô hình
bool      lockIcon   = true;  // hiện ổ khóa
bool      dirty      = false; // báo loop dừng vòng hiện tại khi có thay đổi
uint16_t  seqNum     = 0;

// Cắt về tối đa maxBytes byte (không cắt giữa ký tự UTF-8)
String trimTo(String s, int maxBytes) {
  s.trim();
  if ((int)s.length() > maxBytes) {
    int cut = maxBytes;
    while (cut > 0 && (((uint8_t)s[cut]) & 0xC0) == 0x80) cut--;
    s = s.substring(0, cut);
  }
  return s;
}

void parseNames(const String& text, int maxBytes) {
  nameCount = 0;
  int start = 0;
  while (start <= (int)text.length() && nameCount < MAX_NAMES) {
    int nl = text.indexOf('\n', start);
    if (nl < 0) nl = text.length();
    String line = trimTo(text.substring(start, nl), maxBytes);
    if (line.length() > 0) names[nameCount++] = line;
    start = nl + 1;
  }
}

String htmlEscape(const String& s) {
  String o;
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '&') o += "&amp;";
    else if (c == '<') o += "&lt;";
    else if (c == '>') o += "&gt;";
    else o += c;
  }
  return o;
}

// Tạo tên bản thứ k: tên gốc + đuôi vô hình (mã nhị phân của k)
//   bit 0 -> khoảng trắng thường, bit 1 -> khoảng trắng đặc biệt (NBSP)
String makeSsid(const String& base, int k) {
  if (copyBits == 0) return base;
  String s = base;
  for (int b = copyBits - 1; b >= 0; b--) {
    s += ((k >> b) & 1) ? "\xC2\xA0" : " ";
  }
  return s;
}

void handleRoot() {
  String cur;
  for (int i = 0; i < nameCount; i++) {
    cur += htmlEscape(names[i]);
    cur += "\n";
  }
  String h = F("<!DOCTYPE html><html><head><meta charset='utf-8'>"
               "<meta name='viewport' content='width=device-width,initial-scale=1'>"
               "<title>WiFi Spam</title><style>"
               "body{font-family:sans-serif;max-width:480px;margin:20px auto;padding:0 16px}"
               "textarea,input[type=number]{width:100%;font-size:16px;box-sizing:border-box;padding:6px}"
               "textarea{height:200px}"
               "button{width:100%;padding:14px;font-size:18px;margin-top:12px;"
               "background:#e91e63;color:#fff;border:0;border-radius:8px}"
               "label{display:block;margin-top:12px}"
               "</style></head><body><h2>Tên WiFi cần phát</h2>"
               "<p>Mỗi dòng 1 tên (tối đa 20 tên). Nhiều bản sao thì tên dài sẽ bị cắt bớt, nên để tên ngắn.</p>"
               "<form method='POST' action='/save'><textarea name='list'>");
  h += cur;
  h += F("</textarea><label>Số bản sao mỗi tên (tổng tối đa 300)</label>"
         "<input type='number' name='copies' min='1' max='300' value='");
  h += String(reqCopies);
  h += F("'><label><input type='checkbox' name='lock' value='1'");
  if (lockIcon) h += F(" checked");
  h += F("> Hiện biểu tượng ổ khóa</label>"
         "<button type='submit'>Lưu và phát</button></form></body></html>");
  server.send(200, "text/html; charset=utf-8", h);
}

void handleSave() {
  if (server.hasArg("list")) {
    reqCopies = constrain(server.arg("copies").toInt(), 1, MAX_TOTAL);
    lockIcon  = server.hasArg("lock");
    parseNames(server.arg("list"), 32);
    copies = reqCopies;
    if (nameCount > 0 && copies * nameCount > MAX_TOTAL) copies = MAX_TOTAL / nameCount;
    if (copies < 1) copies = 1;
    copyBits = 0;
    while ((1 << copyBits) < copies) copyBits++;
    // chừa chỗ cho đuôi vô hình (tối đa 2 byte mỗi ký tự)
    for (int i = 0; i < nameCount; i++) names[i] = trimTo(names[i], 32 - 2 * copyBits);
    dirty = true;
  }
  server.sendHeader("Location", "/");
  server.send(303);
}

// Tạo và gửi 1 gói beacon cho 1 tên WiFi
void sendBeacon(const String& ssid) {
  uint8_t pkt[128] = {
    0x80, 0x00,                          // frame control: beacon
    0x00, 0x00,                          // duration
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff,  // dest: broadcast
    0, 0, 0, 0, 0, 0,                    // source MAC (idx 10)
    0, 0, 0, 0, 0, 0,                    // BSSID      (idx 16)
    0x00, 0x00,                          // sequence   (idx 22)
    0, 0, 0, 0, 0, 0, 0, 0,              // timestamp  (idx 24)
    0x64, 0x00,                          // beacon interval
    0x21, 0x04                           // capability (idx 34)
  };
  if (lockIcon) pkt[34] = 0x31;          // bật bit "privacy" -> hiện ổ khóa

  // MAC cố định theo tên đầy đủ -> mỗi bản là 1 WiFi riêng
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < ssid.length(); i++) {
    h ^= (uint8_t)ssid[i];
    h *= 16777619u;
  }
  uint8_t mac[6] = {0x02, (uint8_t)(h >> 24), (uint8_t)(h >> 16),
                    (uint8_t)(h >> 8), (uint8_t)h, (uint8_t)ssid.length()};
  memcpy(&pkt[10], mac, 6);
  memcpy(&pkt[16], mac, 6);

  uint16_t seq = (seqNum++ & 0x0FFF) << 4;
  pkt[22] = seq & 0xFF;
  pkt[23] = seq >> 8;

  int n = 36;
  int len = ssid.length();
  pkt[n++] = 0x00;                       // tag SSID
  pkt[n++] = len;
  memcpy(&pkt[n], ssid.c_str(), len);
  n += len;

  static const uint8_t rates[] = {0x01, 0x08, 0x82, 0x84, 0x8b, 0x96, 0x24, 0x30, 0x48, 0x6c};
  memcpy(&pkt[n], rates, sizeof(rates));
  n += sizeof(rates);

  pkt[n++] = 0x03;                       // tag DS (kênh)
  pkt[n++] = 0x01;
  pkt[n++] = WIFI_CHANNEL;

  esp_wifi_80211_tx(WIFI_IF_AP, pkt, n, false);
}

void setup() {
  WiFi.mode(WIFI_AP);
  WiFi.softAP(CONFIG_SSID, CONFIG_PASS, WIFI_CHANNEL);
#if CONFIG_IDF_TARGET_ESP32C3
  WiFi.setTxPower(WIFI_POWER_8_5dBm);    // nhiều board C3 mini cần dòng này để kết nối ổn định
#endif

  server.on("/", handleRoot);
  server.on("/save", HTTP_POST, handleSave);
  server.onNotFound(handleRoot);
  server.begin();
}

void loop() {
  server.handleClient();
  if (nameCount == 0) return;            // chưa nhập tên -> chưa spam

  dirty = false;
  int sent = 0;
  for (int i = 0; i < nameCount && !dirty; i++) {
    for (int k = 0; k < copies && !dirty; k++) {
      sendBeacon(makeSsid(names[i], k));
      delay(1);
      if (++sent % 10 == 0) server.handleClient();
    }
  }
}
