#pragma once
#include "core/probe.h"

// Probe jaringan sungguhan lewat modul Ethernet W5500:
// - ICMP Echo Request/Reply via socket IPRAW W5500
// - SNMPv2c GET/GETNEXT ifOperStatus via UDP port 161 (N/A jika tidak merespons)
class W5500Probe : public INetProbe {
 public:
  W5500Probe(const HostTarget* targets = REALTARGETS, size_t count = REAL_TARGET_COUNT);

  void setTargets(const HostTarget* targets, size_t count);
  bool pingOnce(size_t idx, uint16_t& rttMs) override;
  PortStatus readPortStatus(size_t idx) override;
  bool isSimulated(size_t) const override { return false; }

 private:
  const HostTarget* targets_;
  size_t            count_ = 0;
  uint16_t          seq_   = 0;
  uint16_t          reqId_ = 100;
};
