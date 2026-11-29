#pragma once
#include <stddef.h>
#include <stdint.h>
#include "core/probe.h"
#include "core/targets.h"

enum class RunState : uint8_t { IDLE, RUNNING, DONE };

struct HostResult {
  PortStatus portStatus = PortStatus::NA;
  bool       reply      = false;   // true jika minimal 1 dari N percobaan dibalas
  uint8_t    sent       = 0;
  uint8_t    received   = 0;
  uint16_t   rttMs      = 0;       // rata-rata RTT percobaan yang berhasil
  bool       simulated  = true;
};

class PingRunner {
 public:
  PingRunner(INetProbe& probe, const HostTarget* targets = TARGETS, size_t targetCount = TARGET_COUNT);

  void configure(INetProbe& probe, const HostTarget* targets, size_t targetCount);
  bool start();                 // false jika sedang RUNNING
  void update();                // panggil terus di loop()
  bool consumeDone();           // true satu kali setelah run selesai

  RunState          state() const         { return state_; }
  uint8_t           attemptsDone() const  { return attemptsDone_; }
  uint32_t          runId() const         { return runId_; }
  const HostResult* results() const       { return results_; }
  const HostTarget* targets() const       { return targets_; }
  size_t            targetCount() const   { return targetCount_; }
  uint32_t          msToNextAttempt() const;
  uint8_t           progressPct() const;

 private:
  void doAttempt();
  void finalize();

  INetProbe*        probe_;
  const HostTarget* targets_;
  size_t            targetCount_   = 0;
  RunState          state_         = RunState::IDLE;
  uint8_t           attemptsDone_  = 0;
  uint32_t          nextAttemptAt_ = 0;
  uint32_t          startedAt_     = 0;
  uint32_t          runId_         = 0;
  bool              doneFlag_      = false;
  HostResult        results_[MAX_TARGET_COUNT];
  uint32_t          rttSum_[MAX_TARGET_COUNT];
};