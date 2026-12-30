#pragma once
#include <cstdint>

namespace matrix {
// Recheck at execution time too: an alarm can arrive after a restart was queued.
inline bool restartDue(uint32_t now, uint32_t scheduled, bool alarmActive) {
  return scheduled != 0 && !alarmActive && static_cast<int32_t>(now - scheduled) >= 0;
}
}
