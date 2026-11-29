#include "log.h"

#include <windows.h>

#include <cstdarg>
#include <cstdio>
#include <mutex>

// The log never grows past kMaxBytes: it is then moved to CS2FreeParty.old.log (replacing the
// previous one) and a fresh file starts. At startup the previous session's log becomes the
// .old.log too (useful after a crash). So the two files stay under ~2 x kMaxBytes in total.
static constexpr long kMaxBytes = 2 * 1024 * 1024;

static std::mutex g_logMutex;
static FILE* g_log = nullptr;
static std::wstring g_path, g_oldPath;

static std::wstring OldPath(const std::wstring& path) {
  size_t dot = path.find_last_of(L'.');
  return (dot == std::wstring::npos ? path : path.substr(0, dot)) + L".old.log";
}

// Caller holds the lock.
static void Rotate() {
  if (g_log) fclose(g_log);
  MoveFileExW(g_path.c_str(), g_oldPath.c_str(), MOVEFILE_REPLACE_EXISTING);
  g_log = _wfopen(g_path.c_str(), L"w");
}

void LogInit(const std::wstring& path) {
  std::lock_guard<std::mutex> lock(g_logMutex);
  if (g_log) return;
  g_path = path;
  g_oldPath = OldPath(path);
  Rotate();
}

void Log(const char* fmt, ...) {
  std::lock_guard<std::mutex> lock(g_logMutex);
  if (!g_log) return;
  if (ftell(g_log) > kMaxBytes) {
    Rotate();
    if (!g_log) return;
    fputs("(previous lines: CS2FreeParty.old.log)\n", g_log);
  }
  SYSTEMTIME t;
  GetLocalTime(&t);
  fprintf(g_log, "[%02d:%02d:%02d.%03d] ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
  va_list ap;
  va_start(ap, fmt);
  vfprintf(g_log, fmt, ap);
  va_end(ap);
  fputc('\n', g_log);
  fflush(g_log);
}
