#include "net_diag.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <lwip/sockets.h>
#include <lwip/netdb.h>
#include <lwip/icmp.h>
#include <lwip/inet.h>
#include <lwip/inet_chksum.h>
#include <string.h>

NetDiag netDiag;

void NetDiag::begin(const RobotConfig* cfg) {
  _cfg = cfg;
  memset(&_st, 0, sizeof(_st));
  strlcpy(_st.speedStatus, "Idle", sizeof(_st.speedStatus));
  if (_cfg && _cfg->pingTarget[0]) {
    strlcpy(_st.pingIp, _cfg->pingTarget, sizeof(_st.pingIp));
  }
}

void NetDiag::startPingTask() {
  if (_taskStarted) return;
  _taskStarted = true;
  xTaskCreatePinnedToCore(taskEntry, "netdiag", 6144, this, 1, nullptr, 0);
}

void NetDiag::requestPingNow() { _pingNowReq = true; }
void NetDiag::requestSpeedTest() { _speedReq = true; }

void NetDiag::pushPingSample(float ms) {
  _st.pingHist[_st.pingHistPos] = ms;
  _st.pingHistPos = (_st.pingHistPos + 1) % DIAG_HIST_CAP;
  if (_st.pingHistCount < DIAG_HIST_CAP) _st.pingHistCount++;
}

void NetDiag::pushSpeedSample(float dl, float ul) {
  _st.dlHist[_st.spdHistPos] = dl;
  _st.ulHist[_st.spdHistPos] = ul;
  _st.spdHistPos = (_st.spdHistPos + 1) % DIAG_HIST_CAP;
  if (_st.spdHistCount < DIAG_HIST_CAP) _st.spdHistCount++;
}

void NetDiag::setLanSpeedResult(float downMbps, float upMbps) {
  portENTER_CRITICAL(&_mux);
  if (downMbps >= 0.0f) _st.downMbps = downMbps;
  if (upMbps >= 0.0f)   _st.upMbps   = upMbps;
  if (downMbps > 0.0f || upMbps > 0.0f) {
    pushSpeedSample(_st.downMbps, _st.upMbps);
  }
  _st.lastSpeedMs = millis();
  strlcpy(_st.speedStatus, "LAN Done", sizeof(_st.speedStatus));
  portEXIT_CRITICAL(&_mux);
}

void NetDiag::resetStats() {
  portENTER_CRITICAL(&_mux);
  _st.pingSent = 0;
  _st.pingRecv = 0;
  _st.lossPct  = 0;
  _st.lastPingMs = 0;
  _st.avgPingMs  = 0;
  _st.minPingMs  = 0;
  _st.maxPingMs  = 0;
  _st.pingOk     = false;
  _st.pingHistCount = 0;
  _st.pingHistPos   = 0;
  portEXIT_CRITICAL(&_mux);
}

void NetDiag::getState(NetDiagState& out) const {
  portENTER_CRITICAL((portMUX_TYPE*)&_mux);
  out = _st;
  portEXIT_CRITICAL((portMUX_TYPE*)&_mux);
}

String NetDiag::getHistoryJson() const {
  NetDiagState copy;
  getState(copy);
  String s;
  s.reserve(480);
  s += "{\"ping\":[";
  for (uint8_t i = 0; i < copy.pingHistCount; i++) {
    uint8_t idx = (copy.pingHistPos + DIAG_HIST_CAP - copy.pingHistCount + i) % DIAG_HIST_CAP;
    if (i > 0) s += ",";
    s += String(copy.pingHist[idx], 1);
  }
  s += "],\"dl\":[";
  for (uint8_t i = 0; i < copy.spdHistCount; i++) {
    uint8_t idx = (copy.spdHistPos + DIAG_HIST_CAP - copy.spdHistCount + i) % DIAG_HIST_CAP;
    if (i > 0) s += ",";
    s += String(copy.dlHist[idx], 2);
  }
  s += "],\"ul\":[";
  for (uint8_t i = 0; i < copy.spdHistCount; i++) {
    uint8_t idx = (copy.spdHistPos + DIAG_HIST_CAP - copy.spdHistCount + i) % DIAG_HIST_CAP;
    if (i > 0) s += ",";
    s += String(copy.ulHist[idx], 2);
  }
  s += "]}";
  return s;
}

bool NetDiag::icmpPingOnce(const char* host, uint32_t timeoutMs, float& outRttMs, char* outIp, size_t ipLen) {
  outRttMs = 0.0f;
  if (!host || !host[0] || WiFi.status() != WL_CONNECTED) return false;

  struct sockaddr_in dest = {};
  dest.sin_family = AF_INET;

  // Fast path: numeric IP skips DNS completely so pings never stall or disturb Wi-Fi
  if (inet_pton(AF_INET, host, &dest.sin_addr) != 1) {
    struct addrinfo hints = {};
    hints.ai_family = AF_INET;
    struct addrinfo* res = nullptr;
    if (getaddrinfo(host, nullptr, &hints, &res) != 0 || !res) {
      return false;
    }
    dest = *(struct sockaddr_in*)res->ai_addr;
    freeaddrinfo(res);
  }
  if (outIp && ipLen > 0) {
    inet_ntop(AF_INET, &dest.sin_addr, outIp, ipLen);
  }

  int sock = socket(AF_INET, SOCK_RAW, IPPROTO_ICMP);
  if (sock < 0) return false;

  struct timeval tv;
  tv.tv_sec  = timeoutMs / 1000UL;
  tv.tv_usec = (timeoutMs % 1000UL) * 1000UL;
  setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

  static uint16_t s_seq = 1;
  uint16_t myId  = 0x4E42;
  uint16_t mySeq = s_seq++;

  uint8_t pkt[40];
  memset(pkt, 0, sizeof(pkt));
  struct icmp_echo_hdr* hdr = (struct icmp_echo_hdr*)pkt;
  ICMPH_TYPE_SET(hdr, ICMP_ECHO);
  ICMPH_CODE_SET(hdr, 0);
  hdr->id     = htons(myId);
  hdr->seqno  = htons(mySeq);
  for (size_t i = 8; i < sizeof(pkt); i++) pkt[i] = (uint8_t)(i & 0xFF);
  hdr->chksum = 0;
  hdr->chksum = inet_chksum(pkt, sizeof(pkt));

  int64_t t0 = esp_timer_get_time();
  int sent = sendto(sock, pkt, sizeof(pkt), 0, (struct sockaddr*)&dest, sizeof(dest));
  if (sent <= 0) {
    close(sock);
    return false;
  }

  uint8_t rx[96];
  struct sockaddr_in from;
  socklen_t fromLen = sizeof(from);
  bool ok = false;

  while (true) {
    int n = recvfrom(sock, rx, sizeof(rx), 0, (struct sockaddr*)&from, &fromLen);
    if (n <= 0) break;
    int64_t t1 = esp_timer_get_time();
    if (n < 28) continue;
    int ipHdrLen = (rx[0] & 0x0F) * 4;
    if (n < ipHdrLen + (int)sizeof(struct icmp_echo_hdr)) continue;
    struct icmp_echo_hdr* rh = (struct icmp_echo_hdr*)(rx + ipHdrLen);
    if (ICMPH_TYPE(rh) == ICMP_ER && ntohs(rh->id) == myId && ntohs(rh->seqno) == mySeq) {
      outRttMs = (float)(t1 - t0) / 1000.0f;
      ok = true;
      break;
    }
    if ((t1 - t0) > (int64_t)timeoutMs * 1000LL) break;
  }

  close(sock);
  return ok;
}

void NetDiag::doPing() {
  if (!_cfg || _paused || WiFi.status() != WL_CONNECTED) return;
  // Always auto-ping the connected network's gateway IP (zero manual IP config needed)
  IPAddress gw = WiFi.gatewayIP();
  char target[48];
  if (gw[0] != 0) strlcpy(target, gw.toString().c_str(), sizeof(target));
  else strlcpy(target, DEFAULT_PING_TARGET, sizeof(target));

  if (strcmp(target, _st.pingIp) != 0) {
    resetStats();
    portENTER_CRITICAL(&_mux);
    strlcpy(_st.pingIp, target, sizeof(_st.pingIp));
    portEXIT_CRITICAL(&_mux);
  }

  float rtt = 0;
  char resolved[48] = {0};
  bool ok = icmpPingOnce(target, 900, rtt, resolved, sizeof(resolved));

  portENTER_CRITICAL(&_mux);
  _st.pingSent++;
  if (ok) {
    _st.pingRecv++;
    _st.pingOk = true;
    _st.lastPingMs = rtt;
    if (_st.pingRecv == 1) {
      _st.avgPingMs = rtt;
      _st.minPingMs = rtt;
      _st.maxPingMs = rtt;
    } else {
      _st.avgPingMs = _st.avgPingMs * 0.8f + rtt * 0.2f;
      if (rtt < _st.minPingMs) _st.minPingMs = rtt;
      if (rtt > _st.maxPingMs) _st.maxPingMs = rtt;
    }
    pushPingSample(rtt);
  } else {
    _st.pingOk = false;
    pushPingSample(-1.0f); // -1 marks packet drop cleanly on graph
  }
  _st.lossPct = (_st.pingSent > 0)
    ? (uint8_t)(((_st.pingSent - _st.pingRecv) * 100UL) / _st.pingSent)
    : 0;
  portEXIT_CRITICAL(&_mux);
}

void NetDiag::doWanSpeedTest() {
  if (!_cfg || _paused || WiFi.status() != WL_CONNECTED) return;
  portENTER_CRITICAL(&_mux);
  _st.speedRunning = true;
  strlcpy(_st.speedStatus, "Testing DL...", sizeof(_st.speedStatus));
  portEXIT_CRITICAL(&_mux);

  float downMbps = 0.0f;
  float upMbps   = 0.0f;
  const char* url = (_cfg->speedUrl[0]) ? _cfg->speedUrl : DEFAULT_SPEED_URL;
  HTTPClient http;
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setConnectTimeout(4000);
  http.setTimeout(7000);
  if (http.begin(url)) {
    int code = http.GET();
    if (code == HTTP_CODE_OK) {
      WiFiClient* stream = http.getStreamPtr();
      uint8_t buf[2048];
      uint32_t totalBytes = 0;
      uint32_t t0 = millis();
      uint32_t deadline = t0 + 5500;
      while (!timeReached((uint32_t)millis(), deadline) && http.connected() && !_paused) {
        int avail = stream->available();
        if (avail > 0) {
          int toRead = avail > (int)sizeof(buf) ? (int)sizeof(buf) : avail;
          int r = stream->readBytes(buf, toRead);
          if (r > 0) totalBytes += (uint32_t)r;
        } else {
          if (totalBytes >= 131072UL && (elapsedMs((uint32_t)millis(), t0) > 700)) break;
          delay(2);
        }
        if (totalBytes >= 262144UL) break;
      }
      uint32_t dt = elapsedMs((uint32_t)millis(), t0);
      if (dt > 0 && totalBytes > 0) {
        downMbps = ((float)totalBytes * 8.0f) / ((float)dt * 1000.0f);
      }
    }
    http.end();
  }

  portENTER_CRITICAL(&_mux);
  if (downMbps > 0.0f) _st.downMbps = downMbps;
  strlcpy(_st.speedStatus, "Testing UL...", sizeof(_st.speedStatus));
  portEXIT_CRITICAL(&_mux);

  if (!_paused && WiFi.status() == WL_CONNECTED) {
    WiFiClient uc;
    uc.setNoDelay(true);
    if (uc.connect("speed.cloudflare.com", 80, 4000)) {
      const size_t totalUp = 65536UL;
      uint8_t chunk[2048];
      memset(chunk, 0x55, sizeof(chunk));
      uc.printf("POST /__up HTTP/1.1\r\nHost: speed.cloudflare.com\r\nContent-Type: application/octet-stream\r\nContent-Length: %u\r\nConnection: close\r\n\r\n", (unsigned)totalUp);
      uint32_t t0 = millis();
      size_t sent = 0;
      while (sent < totalUp && uc.connected() && !_paused) {
        size_t n = (totalUp - sent > sizeof(chunk)) ? sizeof(chunk) : (totalUp - sent);
        size_t w = uc.write(chunk, n);
        if (w == 0) break;
        sent += w;
      }
      uc.flush();
      uint32_t dt = elapsedMs((uint32_t)millis(), t0);
      unsigned long dlWait = millis() + 1200;
      while (!timeReached((uint32_t)millis(), (uint32_t)dlWait) && !uc.available() && uc.connected()) delay(5);
      uc.stop();
      if (dt > 0 && sent > 0) {
        upMbps = ((float)sent * 8.0f) / ((float)dt * 1000.0f);
      }
    }
  }

  portENTER_CRITICAL(&_mux);
  if (downMbps > 0.0f) _st.downMbps = downMbps;
  if (upMbps   > 0.0f) _st.upMbps   = upMbps;
  if (downMbps > 0.0f || upMbps > 0.0f) pushSpeedSample(_st.downMbps, _st.upMbps);
  _st.speedRunning = false;
  _st.lastSpeedMs = millis();
  strlcpy(_st.speedStatus, (downMbps > 0 || upMbps > 0) ? "Done" : "Failed", sizeof(_st.speedStatus));
  portEXIT_CRITICAL(&_mux);
}

void NetDiag::taskEntry(void* arg) {
  ((NetDiag*)arg)->runLoop();
}

void NetDiag::runLoop() {
  unsigned long lastPingMs = 0;
  for (;;) {
    unsigned long now = millis();
    if (!_paused) {
      if (_speedReq) {
        _speedReq = false;
        doWanSpeedTest();
      }
      uint32_t intervalMs = (_cfg ? (uint32_t)clampI(_cfg->pingIntervalSec, 2, 60) : 5UL) * 1000UL;
      if (_pingNowReq || (WiFi.status() == WL_CONNECTED && (elapsedMs((uint32_t)now, (uint32_t)lastPingMs) >= intervalMs))) {
        _pingNowReq = false;
        lastPingMs = now;
        doPing();
      }
    }
    vTaskDelay(pdMS_TO_TICKS(100));
  }
}
