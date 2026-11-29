// Entry point. The game imports XINPUT9_1_0.dll; this DLL takes its place in bin\Win32,
// forwards the XInput calls to the real system DLL, and starts the mod.
#include <windows.h>

#include <string>

#include "core.h"
#include "log.h"

// ASCII marker: install/uninstall.bat use it to recognise this DLL and never touch another mod's.
extern "C" __attribute__((used)) const char kCs2FreePartyMarker[] = "CS2FreeParty-mod-marker";

namespace {

HMODULE g_real = nullptr;
INIT_ONCE g_once = INIT_ONCE_STATIC_INIT;

using GetStateFn = DWORD(WINAPI*)(DWORD, void*);
using SetStateFn = DWORD(WINAPI*)(DWORD, void*);
using GetCapsFn = DWORD(WINAPI*)(DWORD, DWORD, void*);
GetStateFn g_getState = nullptr;
SetStateFn g_setState = nullptr;
GetCapsFn g_getCaps = nullptr;

BOOL CALLBACK LoadReal(PINIT_ONCE, PVOID, PVOID*) {
  wchar_t path[MAX_PATH];
  GetSystemDirectoryW(path, MAX_PATH);
  wcscat_s(path, L"\\xinput9_1_0.dll");
  g_real = LoadLibraryW(path);
  if (g_real) {
    g_getState = reinterpret_cast<GetStateFn>(GetProcAddress(g_real, "XInputGetState"));
    g_setState = reinterpret_cast<SetStateFn>(GetProcAddress(g_real, "XInputSetState"));
    g_getCaps = reinterpret_cast<GetCapsFn>(GetProcAddress(g_real, "XInputGetCapabilities"));
  }
  return TRUE;
}

void EnsureReal() { InitOnceExecuteOnce(&g_once, LoadReal, nullptr, nullptr); }

HMODULE g_self = nullptr;

std::wstring ModuleDir(HMODULE self) {
  wchar_t path[MAX_PATH];
  GetModuleFileNameW(self, path, MAX_PATH);
  std::wstring s = path;
  return s.substr(0, s.find_last_of(L'\\') + 1);
}

// Real start-up, on its own thread: DllMain runs under the Windows loader lock and only
// starts this (log file, settings, crash marker, version check... all happen here).
DWORD WINAPI StartThread(LPVOID) {
  std::wstring dir = ModuleDir(g_self);
  LogInit(dir + L"CS2FreeParty.log");
  Log("CS2 Free Party loaded");
  CoreStart(g_self, dir + L"CS2FreeParty.ini");
  return 0;
}

}  // namespace

extern "C" {

__declspec(dllexport) DWORD WINAPI XInputGetState(DWORD user, void* state) {
  EnsureReal();
  return g_getState ? g_getState(user, state) : ERROR_DEVICE_NOT_CONNECTED;
}

__declspec(dllexport) DWORD WINAPI XInputSetState(DWORD user, void* vibration) {
  EnsureReal();
  return g_setState ? g_setState(user, vibration) : ERROR_DEVICE_NOT_CONNECTED;
}

__declspec(dllexport) DWORD WINAPI XInputGetCapabilities(DWORD user, DWORD flags, void* caps) {
  EnsureReal();
  return g_getCaps ? g_getCaps(user, flags, caps) : ERROR_DEVICE_NOT_CONNECTED;
}

}  // extern "C"

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID) {
  if (reason == DLL_PROCESS_ATTACH) {
    DisableThreadLibraryCalls(self);
    g_self = self;
    if (HANDLE t = CreateThread(nullptr, 0, StartThread, nullptr, 0, nullptr)) CloseHandle(t);
  } else if (reason == DLL_PROCESS_DETACH) {
    CoreShutdown();  // just a file deletion (or not, after a crash)
  }
  return TRUE;
}
