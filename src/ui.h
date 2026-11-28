#pragma once
#include <windows.h>

// Starts the window thread (hidden until the hotkey is pressed).
void UiStart(unsigned hotkey);
bool IsUiWindow(HWND hwnd);
