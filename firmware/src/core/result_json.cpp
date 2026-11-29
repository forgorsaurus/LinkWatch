#include "core/result_json.h"

String resultsToJson(const PingRunner& runner, uint32_t uptimeSec) {
  const HostResult* res = runner.results();
  const HostTarget* targets = runner.targets();
  const size_t count = runner.targetCount();
  String s;
  s.reserve(170 * count + 80);
  s += "{\"runId\":\"r";     s += (unsigned)runner.runId();
  s += "\",\"uptimeSec\":";  s += (unsigned)uptimeSec;
  s += ",\"results\":[";
  for (size_t i = 0; i < count; i++) {
    const HostTarget& t = targets[i];
    const HostResult& r = res[i];
    if (i) s += ',';
    s += "{\"device\":\"";   s += (t.name ? t.name : "");
    s += "\",\"port\":\"";   s += (t.port ? t.port : "");
    s += "\",\"ip\":\"";     s += (t.ip ? t.ip : "");
    s += "\",\"portStatus\":\""; s += portStatusText(r.portStatus);
    s += "\",\"ping\":{\"reply\":"; s += r.reply ? "true" : "false";
    s += ",\"rttMs\":";      s += (unsigned)r.rttMs;
    s += ",\"sent\":";       s += (unsigned)r.sent;
    s += ",\"received\":";   s += (unsigned)r.received;
    s += "},\"simulated\":"; s += r.simulated ? "true" : "false";
    s += '}';
  }
  s += "]}";
  return s;
}
