// El registro de Dolphin, sin el resto del emulador.
#include <cstdio>
#include "Common/Logging/Log.h"
namespace Common::Log {
void GenericLogFmtImpl(LogLevel nivel, LogType, const char *, int, fmt::string_view formato, const fmt::format_args &valores) {
  if (nivel <= LogLevel::LWARNING) fprintf(stderr, "disco: %s\n", fmt::vformat(formato, valores).c_str());
}
}
