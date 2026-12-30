// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (c) 2026 PBCNX
#include "EwbsZOrder.h"

namespace tvtc {

bool IsWindowAbove(HWND above, HWND below) {
    if (above == nullptr || below == nullptr || above == below) return false;
    for (HWND window = GetTopWindow(nullptr); window != nullptr; window = GetWindow(window, GW_HWNDNEXT)) {
        if (window == above) return true;
        if (window == below) return false;
    }
    return false;
}

void PlaceWindowDirectlyAbove(HWND window, HWND reference) {
    if (window == nullptr || reference == nullptr || window == reference || IsWindowAbove(window, reference)) return;
    // hWndInsertAfter is the window that precedes ours in Z order (the window above).
    HWND preceding = GetWindow(reference, GW_HWNDPREV);
    SetWindowPos(window, preceding != nullptr ? preceding : HWND_TOP, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
}

}
