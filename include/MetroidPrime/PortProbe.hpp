#ifndef _PORTPROBE
#define _PORTPROBE

// AI-GENERATED: written by an AI assistant (Claude) as part of the temporary debugging probes. It is
// not part of the port's own code. Delete it with the probes.

// Shared on/off switch for every temporary probe. A probe named "cam" is on when MP2_PROBE is
// "all" or lists it (comma separated, e.g. MP2_PROBE=wj). The older per-probe variable
// (MP2_CAMPROBE) still works. The `camprobe` launcher script sets MP2_PROBE=all.

#include <cstdlib>
#include <cstring>

namespace PortProbe {
inline bool Enabled(const char* name, const char* legacyVar = nullptr) {
  if (legacyVar != nullptr && std::getenv(legacyVar) != nullptr) {
    return true;
  }
  const char* list = std::getenv("MP2_PROBE");
  if (list == nullptr) {
    return false;
  }
  const std::size_t nameLen = std::strlen(name);
  while (*list != '\0') {
    const char* end = std::strchr(list, ',');
    const std::size_t len = end != nullptr ? static_cast< std::size_t >(end - list)
                                           : std::strlen(list);
    if ((len == 3 && std::strncmp(list, "all", 3) == 0) ||
        (len == nameLen && std::strncmp(list, name, len) == 0)) {
      return true;
    }
    if (end == nullptr) {
      break;
    }
    list = end + 1;
  }
  return false;
}
} // namespace PortProbe

#endif // _PORTPROBE
