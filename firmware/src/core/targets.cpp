#include "core/targets.h"

const HostTarget TARGETS[TARGET_COUNT] = {
  // name       port     ip               sameSubnet
  {"Router 1", "Gi0/0", "192.168.88.1",  true },
  {"Switch 1", "Fa0/1", "192.168.88.2",  true },
  {"PC-Lab1",  "Fa0/2", "192.168.88.10", true },
  {"PC-Lab2",  "Fa0/3", "192.168.88.11", true },
  {"AP-1",     "Fa0/4", "192.168.88.20", true },
  {"Router 2", "Gi0/0", "10.0.1.1",      false},
  {"Router 2", "Gi0/1", "10.0.2.1",      false},
  {"Switch 2", "Fa0/1", "10.0.1.2",      false},
  {"Switch 2", "Fa0/2", "10.0.1.3",      false},
  {"Srv-DB",   "Gi0/2", "10.0.2.10",     false},
  {"Srv-Web",  "Gi0/3", "10.0.2.11",     false},
  {"CCTV-1",   "Fa0/5", "10.0.3.20",     false},
};

const HostTarget REALTARGETS[] = {
  // name       port     ip               sameSubnet
  {"Router 1", "Gi0/0", "1.1.1.1",  true },
  {"Router 2", "Gi0/1", "8.8.8.8",  true },
  {"Router 3", "Gi0/1", "192.168.137.2",  true },
};

const size_t REAL_TARGET_COUNT = sizeof(REALTARGETS) / sizeof(REALTARGETS[0]);

size_t countValidTargets(const HostTarget* list, size_t maxCount) {
  if (!list) return 0;
  size_t n = 0;
  for (size_t i = 0; i < maxCount; i++) {
    if (!list[i].name || !list[i].ip || list[i].name[0] == '\0' || list[i].ip[0] == '\0') {
      break;
    }
    n++;
  }
  return n;
}
