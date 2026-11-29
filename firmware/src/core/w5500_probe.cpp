#include "core/w5500_probe.h"
#include <Arduino.h>
#include <Ethernet.h>
#include <utility/w5100.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include "app_config.h"

namespace {

constexpr uint16_t ICMP_ID = 0x4C57;  // "LW"

uint16_t icmpChecksum(const uint8_t* data, size_t len) {
  uint32_t sum = 0;
  size_t i = 0;
  while (i + 1 < len) {
    sum += ((uint16_t)data[i] << 8) | data[i + 1];
    i += 2;
  }
  if (i < len) {
    sum += (uint16_t)data[i] << 8;
  }
  while (sum >> 16) {
    sum = (sum & 0xFFFF) + (sum >> 16);
  }
  return (uint16_t)(~sum);
}

void w5500WriteTx(SOCKET s, uint16_t dstPtr, const uint8_t* buf, uint16_t len) {
  uint16_t offset = dstPtr & W5100.SMASK;
  uint16_t dstAddr = W5100.SBASE(s) + offset;
  if (W5100.hasOffsetAddressMapping() || offset + len <= W5100.SSIZE) {
    W5100.write(dstAddr, buf, len);
  } else {
    uint16_t first = W5100.SSIZE - offset;
    W5100.write(dstAddr, buf, first);
    W5100.write(W5100.SBASE(s), buf + first, len - first);
  }
}

void w5500ReadRx(SOCKET s, uint16_t srcPtr, uint8_t* dst, uint16_t len) {
  uint16_t offset = srcPtr & W5100.SMASK;
  uint16_t srcAddr = W5100.RBASE(s) + offset;
  if (W5100.hasOffsetAddressMapping() || offset + len <= W5100.SSIZE) {
    W5100.read(srcAddr, dst, len);
  } else {
    uint16_t first = W5100.SSIZE - offset;
    W5100.read(srcAddr, dst, first);
    W5100.read(W5100.RBASE(s), dst + first, len - first);
  }
}

uint16_t w5500StableRxSize(SOCKET s) {
  uint16_t prev = W5100.readSnRX_RSR(s);
  while (true) {
    uint16_t cur = W5100.readSnRX_RSR(s);
    if (cur == prev) return cur;
    prev = cur;
  }
}

SOCKET acquireRawSocket() {
  if (!W5100.getChip()) return MAX_SOCK_NUM;
  uint8_t maxSock = (W5100.getChip() == 51 && MAX_SOCK_NUM > 4) ? 4 : MAX_SOCK_NUM;
  for (int i = (int)maxSock - 1; i >= 0; i--) {
    if (W5100.readSnSR((SOCKET)i) == SnSR::CLOSED) {
      return (SOCKET)i;
    }
  }
  SOCKET fallback = (SOCKET)(maxSock - 1);
  W5100.execCmdSn(fallback, Sock_CLOSE);
  return fallback;
}

// ---------- Helper SNMP (ASN.1 BER) ----------

bool readBerLength(const uint8_t* buf, size_t total, size_t& pos, size_t& outLen) {
  if (pos >= total) return false;
  uint8_t b = buf[pos++];
  if ((b & 0x80) == 0) {
    outLen = b;
    return pos + outLen <= total;
  }
  uint8_t numBytes = b & 0x7F;
  if (numBytes == 0 || numBytes > 2 || pos + numBytes > total) return false;
  outLen = 0;
  for (uint8_t i = 0; i < numBytes; i++) {
    outLen = (outLen << 8) | buf[pos++];
  }
  return pos + outLen <= total;
}

size_t encodeSubId(uint32_t val, uint8_t* out) {
  uint8_t tmp[5];
  size_t n = 0;
  tmp[n++] = (uint8_t)(val & 0x7F);
  val >>= 7;
  while (val > 0) {
    tmp[n++] = (uint8_t)((val & 0x7F) | 0x80);
    val >>= 7;
  }
  for (size_t i = 0; i < n; i++) {
    out[i] = tmp[n - 1 - i];
  }
  return n;
}

size_t buildSnmpRequest(uint8_t pduType, uint16_t reqId, const char* community,
                        const uint8_t* oid, size_t oidLen, uint8_t* out, size_t maxOut) {
  size_t commLen = strlen(community);
  size_t vbLen = 2 + oidLen + 2;             // OID TLV + NULL TLV (05 00)
  size_t vbListLen = 2 + vbLen;              // VarBind SEQUENCE
  size_t pduLen = 4 + 3 + 3 + 2 + vbListLen; // ReqId(4) + Err(3) + ErrIdx(3) + VBList
  size_t msgLen = 3 + 2 + commLen + 2 + pduLen;
  if (2 + msgLen > maxOut || msgLen > 127 || pduLen > 127) return 0;

  size_t p = 0;
  out[p++] = 0x30;
  out[p++] = (uint8_t)msgLen;

  // Version = 1 (SNMPv2c)
  out[p++] = 0x02; out[p++] = 0x01; out[p++] = 0x01;

  // Community
  out[p++] = 0x04; out[p++] = (uint8_t)commLen;
  memcpy(out + p, community, commLen);
  p += commLen;

  // PDU (0xA0 = GetRequest, 0xA1 = GetNextRequest)
  out[p++] = pduType;
  out[p++] = (uint8_t)pduLen;

  // Request-ID (2-byte positive integer)
  uint16_t safeId = reqId & 0x7FFF;
  if (safeId == 0) safeId = 1;
  out[p++] = 0x02; out[p++] = 0x02;
  out[p++] = (uint8_t)(safeId >> 8);
  out[p++] = (uint8_t)(safeId & 0xFF);

  // Error-Status = 0, Error-Index = 0
  out[p++] = 0x02; out[p++] = 0x01; out[p++] = 0x00;
  out[p++] = 0x02; out[p++] = 0x01; out[p++] = 0x00;

  // VarBindList -> VarBind -> OID + NULL
  out[p++] = 0x30; out[p++] = (uint8_t)vbListLen;
  out[p++] = 0x30; out[p++] = (uint8_t)vbLen;
  out[p++] = 0x06; out[p++] = (uint8_t)oidLen;
  memcpy(out + p, oid, oidLen);
  p += oidLen;
  out[p++] = 0x05; out[p++] = 0x00;
  return p;
}

struct SnmpVarResult {
  uint8_t oid[24];
  size_t  oidLen = 0;
  uint8_t valTag = 0;
  uint8_t val[32];
  size_t  valLen = 0;
};

bool snmpTransact(EthernetUDP& udp, const IPAddress& ip, uint8_t pduType, uint16_t reqId,
                  const uint8_t* oid, size_t oidLen, SnmpVarResult& outRes) {
  uint8_t tx[96];
  size_t txLen = buildSnmpRequest(pduType, reqId, SNMP_COMMUNITY, oid, oidLen, tx, sizeof(tx));
  if (txLen == 0) return false;

  if (!udp.beginPacket(ip, 161)) return false;
  udp.write(tx, txLen);
  if (!udp.endPacket()) return false;

  uint32_t t0 = millis();
  uint8_t rx[192];
  int pktSize = 0;
  while ((uint32_t)(millis() - t0) < SNMP_TIMEOUT_MS) {
    pktSize = udp.parsePacket();
    if (pktSize > 0) break;
    delay(1);
  }
  if (pktSize <= 0) return false;

  int n = udp.read(rx, sizeof(rx));
  if (n <= 0) return false;
  size_t total = (size_t)n;
  size_t pos = 0, len = 0;

  // SEQUENCE luar
  if (pos >= total || rx[pos++] != 0x30 || !readBerLength(rx, total, pos, len)) return false;
  // Version (INTEGER)
  if (pos >= total || rx[pos++] != 0x02 || !readBerLength(rx, total, pos, len)) return false;
  pos += len;
  // Community (OCTET STRING)
  if (pos >= total || rx[pos++] != 0x04 || !readBerLength(rx, total, pos, len)) return false;
  pos += len;
  // GetResponse-PDU (0xA2)
  if (pos >= total || rx[pos++] != 0xA2 || !readBerLength(rx, total, pos, len)) return false;

  // Request-ID
  if (pos >= total || rx[pos++] != 0x02 || !readBerLength(rx, total, pos, len)) return false;
  uint32_t respId = 0;
  for (size_t i = 0; i < len; i++) respId = (respId << 8) | rx[pos++];
  uint16_t expectedId = (reqId & 0x7FFF) ? (reqId & 0x7FFF) : 1;
  if ((uint16_t)respId != expectedId) return false;

  // Error-Status (harus 0)
  if (pos >= total || rx[pos++] != 0x02 || !readBerLength(rx, total, pos, len) || len == 0) return false;
  if (rx[pos] != 0) return false;
  pos += len;

  // Error-Index
  if (pos >= total || rx[pos++] != 0x02 || !readBerLength(rx, total, pos, len)) return false;
  pos += len;

  // VarBindList -> VarBind
  if (pos >= total || rx[pos++] != 0x30 || !readBerLength(rx, total, pos, len)) return false;
  if (pos >= total || rx[pos++] != 0x30 || !readBerLength(rx, total, pos, len)) return false;

  // OID
  if (pos >= total || rx[pos++] != 0x06 || !readBerLength(rx, total, pos, len)) return false;
  if (len > sizeof(outRes.oid)) return false;
  memcpy(outRes.oid, rx + pos, len);
  outRes.oidLen = len;
  pos += len;

  // Value
  if (pos >= total) return false;
  outRes.valTag = rx[pos++];
  if (!readBerLength(rx, total, pos, len)) return false;
  size_t copyLen = len > sizeof(outRes.val) - 1 ? sizeof(outRes.val) - 1 : len;
  memcpy(outRes.val, rx + pos, copyLen);
  outRes.val[copyLen] = '\0';
  outRes.valLen = copyLen;
  return true;
}

bool startsWithIgnoreCase(const char* s, const char* prefix) {
  while (*prefix) {
    if (tolower((unsigned char)*s) != tolower((unsigned char)*prefix)) return false;
    s++;
    prefix++;
  }
  return true;
}

bool portNameMatches(const char* targetPort, const char* ifName) {
  if (!targetPort || !ifName) return false;
  if (strcasecmp(targetPort, ifName) == 0) return true;

  // Cocokkan singkatan Cisco (misal "Gi0/0" <-> "GigabitEthernet0/0", "Fa0/1" <-> "FastEthernet0/1")
  if (startsWithIgnoreCase(targetPort, "Gi") && startsWithIgnoreCase(ifName, "GigabitEthernet")) {
    return strcasecmp(targetPort + 2, ifName + 15) == 0;
  }
  if (startsWithIgnoreCase(targetPort, "Fa") && startsWithIgnoreCase(ifName, "FastEthernet")) {
    return strcasecmp(targetPort + 2, ifName + 12) == 0;
  }
  if (startsWithIgnoreCase(targetPort, "Te") && startsWithIgnoreCase(ifName, "TenGigabitEthernet")) {
    return strcasecmp(targetPort + 2, ifName + 18) == 0;
  }
  return false;
}

uint32_t decodeLastSubId(const uint8_t* oid, size_t oidLen, size_t prefixLen) {
  if (oidLen <= prefixLen) return 0;
  uint32_t val = 0;
  for (size_t i = prefixLen; i < oidLen; i++) {
    val = (val << 7) | (oid[i] & 0x7F);
    if ((oid[i] & 0x80) == 0) return val;
  }
  return 0;
}

uint32_t guessIfIndexFromPort(const char* port) {
  if (!port || port[0] == '\0') return 1;
  const char* slash = strrchr(port, '/');
  if (slash && isdigit((unsigned char)slash[1])) {
    long sub = strtol(slash + 1, nullptr, 10);
    if (startsWithIgnoreCase(port, "Gi")) return (uint32_t)(sub + 1);
    return sub > 0 ? (uint32_t)sub : 1;
  }
  for (const char* p = port; *p; p++) {
    if (isdigit((unsigned char)*p)) {
      long v = strtol(p, nullptr, 10);
      return v > 0 ? (uint32_t)v : 1;
    }
  }
  return 1;
}

}  // namespace

W5500Probe::W5500Probe(const HostTarget* targets, size_t count) {
  setTargets(targets, count);
}

void W5500Probe::setTargets(const HostTarget* targets, size_t count) {
  targets_ = targets;
  count_ = countValidTargets(targets, count);
}

bool W5500Probe::pingOnce(size_t idx, uint16_t& rttMs) {
  if (!targets_ || idx >= count_ || !targets_[idx].ip) return false;
  if (Ethernet.hardwareStatus() == EthernetNoHardware || Ethernet.linkStatus() == LinkOFF) {
    return false;
  }

  IPAddress targetIp;
  if (!targetIp.fromString(targets_[idx].ip)) return false;

  SPI.beginTransaction(SPI_ETHERNET_SETTINGS);
  SOCKET s = acquireRawSocket();
  if (s >= MAX_SOCK_NUM) {
    SPI.endTransaction();
    return false;
  }

  // Set timeout ARP W5500 agar host tidak aktif tidak menahan terlalu lama (4 x 200ms = 800ms)
  W5100.setRetransmissionTime(2000);
  W5100.setRetransmissionCount(3);

  // Buka socket dalam mode IPRAW protokol ICMP (0x01)
  W5100.execCmdSn(s, Sock_CLOSE);
  W5100.writeSnIR(s, 0xFF);
  W5100.writeSnPROTO(s, IPPROTO::ICMP);
  W5100.writeSnMR(s, SnMR::IPRAW);
  W5100.execCmdSn(s, Sock_OPEN);

  uint32_t openStart = millis();
  while (W5100.readSnSR(s) != SnSR::IPRAW) {
    if ((uint32_t)(millis() - openStart) > 20) {
      W5100.execCmdSn(s, Sock_CLOSE);
      SPI.endTransaction();
      return false;
    }
  }

  // Susun paket ICMP Echo Request (8 byte header + 32 byte payload)
  uint16_t curSeq = ++seq_;
  uint8_t pkt[40];
  pkt[0] = 8;  // Type: Echo Request
  pkt[1] = 0;  // Code: 0
  pkt[2] = 0;
  pkt[3] = 0;
  pkt[4] = (uint8_t)(ICMP_ID >> 8);
  pkt[5] = (uint8_t)(ICMP_ID & 0xFF);
  pkt[6] = (uint8_t)(curSeq >> 8);
  pkt[7] = (uint8_t)(curSeq & 0xFF);
  for (size_t i = 8; i < sizeof(pkt); i++) {
    pkt[i] = (uint8_t)('a' + ((i - 8) % 23));
  }
  uint16_t csum = icmpChecksum(pkt, sizeof(pkt));
  pkt[2] = (uint8_t)(csum >> 8);
  pkt[3] = (uint8_t)(csum & 0xFF);

  uint8_t dip[4] = {targetIp[0], targetIp[1], targetIp[2], targetIp[3]};
  W5100.writeSnDIPR(s, dip);

  uint32_t t0Ms = millis();
  uint32_t t0Us = micros();

  uint16_t txWr = W5100.readSnTX_WR(s);
  w5500WriteTx(s, txWr, pkt, sizeof(pkt));
  W5100.writeSnTX_WR(s, txWr + sizeof(pkt));
  W5100.writeSnIR(s, SnIR::SEND_OK | SnIR::TIMEOUT);
  W5100.execCmdSn(s, Sock_SEND);

  // Tunggu pengiriman (termasuk ARP) selesai
  while ((W5100.readSnIR(s) & SnIR::SEND_OK) != SnIR::SEND_OK) {
    if ((W5100.readSnIR(s) & SnIR::TIMEOUT) || (uint32_t)(millis() - t0Ms) >= PING_TIMEOUT_MS) {
      W5100.writeSnIR(s, 0xFF);
      W5100.execCmdSn(s, Sock_CLOSE);
      SPI.endTransaction();
      return false;
    }
    SPI.endTransaction();
    delayMicroseconds(200);
    yield();
    SPI.beginTransaction(SPI_ETHERNET_SETTINGS);
  }
  W5100.writeSnIR(s, SnIR::SEND_OK);
  SPI.endTransaction();

  // Tunggu ICMP Echo Reply di RX buffer IPRAW (6 byte PACKET-INFO header + ICMP payload)
  while ((uint32_t)(millis() - t0Ms) < PING_TIMEOUT_MS) {
    SPI.beginTransaction(SPI_ETHERNET_SETTINGS);
    uint16_t rsr = w5500StableRxSize(s);
    if (rsr >= 6) {
      uint16_t rxRd = W5100.readSnRX_RD(s);
      uint8_t hdr[6];
      w5500ReadRx(s, rxRd, hdr, 6);
      uint16_t dataLen = ((uint16_t)hdr[4] << 8) | hdr[5];

      uint8_t rxIcmp[16];
      uint16_t readLen = dataLen < sizeof(rxIcmp) ? dataLen : sizeof(rxIcmp);
      if (readLen > 0) {
        w5500ReadRx(s, (uint16_t)(rxRd + 6), rxIcmp, readLen);
      }

      // Majukan pointer RX untuk mengonsumsi paket ini sepenuhnya
      W5100.writeSnRX_RD(s, (uint16_t)(rxRd + 6 + dataLen));
      W5100.execCmdSn(s, Sock_RECV);

      bool fromTarget = (hdr[0] == dip[0] && hdr[1] == dip[1] &&
                         hdr[2] == dip[2] && hdr[3] == dip[3]);
      bool isEchoReply = (readLen >= 8 && rxIcmp[0] == 0 && rxIcmp[1] == 0);
      uint16_t rxId = readLen >= 8 ? (((uint16_t)rxIcmp[4] << 8) | rxIcmp[5]) : 0;
      uint16_t rxSeq = readLen >= 8 ? (((uint16_t)rxIcmp[6] << 8) | rxIcmp[7]) : 0;

      if (fromTarget && isEchoReply && rxId == ICMP_ID && rxSeq == curSeq) {
        uint32_t elapsedUs = micros() - t0Us;
        uint32_t ms = (elapsedUs + 500) / 1000;
        if (ms == 0) ms = 1;
        rttMs = ms > 65535 ? 65535 : (uint16_t)ms;
        W5100.execCmdSn(s, Sock_CLOSE);
        SPI.endTransaction();
        return true;
      }
    }
    SPI.endTransaction();
    delay(1);
  }

  SPI.beginTransaction(SPI_ETHERNET_SETTINGS);
  W5100.execCmdSn(s, Sock_CLOSE);
  SPI.endTransaction();
  return false;
}

PortStatus W5500Probe::readPortStatus(size_t idx) {
  if (!targets_ || idx >= count_ || !targets_[idx].ip) return PortStatus::NA;
  if (Ethernet.hardwareStatus() == EthernetNoHardware || Ethernet.linkStatus() == LinkOFF) {
    return PortStatus::NA;
  }

  IPAddress targetIp;
  if (!targetIp.fromString(targets_[idx].ip)) return PortStatus::NA;

  EthernetUDP udp;
  if (!udp.begin(0)) return PortStatus::NA;

  // OID dasar: ifName = 1.3.6.1.2.1.31.1.1.1.1, ifOperStatus = 1.3.6.1.2.1.2.2.1.8
  static const uint8_t OID_IFNAME_PREFIX[] = {0x2B, 0x06, 0x01, 0x02, 0x01, 0x1F, 0x01, 0x01, 0x01, 0x01};
  static const uint8_t OID_IFOPER_PREFIX[] = {0x2B, 0x06, 0x01, 0x02, 0x01, 0x02, 0x02, 0x01, 0x08};

  uint32_t matchedIfIndex = 0;
  uint8_t curOid[24];
  size_t curOidLen = sizeof(OID_IFNAME_PREFIX);
  memcpy(curOid, OID_IFNAME_PREFIX, curOidLen);

  // 1) Coba cari ifIndex berdasarkan nama port lewat SNMP GetNext pada ifName.
  //    Jika paket pertama timeout, perangkat memang tidak merespons SNMP -> langsung N/A.
  SnmpVarResult res;
  if (!snmpTransact(udp, targetIp, 0xA1, ++reqId_, curOid, curOidLen, res)) {
    udp.stop();
    return PortStatus::NA;
  }

  for (uint8_t step = 0; step < 24; step++) {
    if (res.oidLen <= sizeof(OID_IFNAME_PREFIX) ||
        memcmp(res.oid, OID_IFNAME_PREFIX, sizeof(OID_IFNAME_PREFIX)) != 0 ||
        res.valTag != 0x04) {
      break;
    }
    if (portNameMatches(targets_[idx].port, (const char*)res.val)) {
      matchedIfIndex = decodeLastSubId(res.oid, res.oidLen, sizeof(OID_IFNAME_PREFIX));
      break;
    }
    memcpy(curOid, res.oid, res.oidLen);
    curOidLen = res.oidLen;
    if (!snmpTransact(udp, targetIp, 0xA1, ++reqId_, curOid, curOidLen, res)) {
      break;
    }
  }

  if (matchedIfIndex == 0) {
    matchedIfIndex = guessIfIndexFromPort(targets_[idx].port);
  }

  // 2) Query GetRequest ifOperStatus.<ifIndex>
  uint8_t operOid[16];
  size_t operLen = sizeof(OID_IFOPER_PREFIX);
  memcpy(operOid, OID_IFOPER_PREFIX, operLen);
  operLen += encodeSubId(matchedIfIndex, operOid + operLen);

  PortStatus status = PortStatus::NA;
  if (snmpTransact(udp, targetIp, 0xA0, ++reqId_, operOid, operLen, res) &&
      res.valTag == 0x02 && res.valLen >= 1) {
    uint8_t operVal = res.val[res.valLen - 1];
    if (operVal == 1) {
      status = PortStatus::UP;
    } else if (operVal == 2 || operVal == 6 || operVal == 7) {
      status = PortStatus::DOWN;
    }
  }

  udp.stop();
  return status;
}
