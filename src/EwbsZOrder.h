// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (c) 2026 PBCNX
#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace tvtc {

bool IsWindowAbove(HWND above, HWND below);
void PlaceWindowDirectlyAbove(HWND window, HWND reference);

}
