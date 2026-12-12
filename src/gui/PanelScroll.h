#pragma once
// ============================================================
// PanelScroll.h - the control panel's scroll after a resize
// ============================================================
//
// 2026-12-12, 05:28, REPORT "problem with the entire left panel after
// scrolling": the screenshots show the control panel with NOTES at the
// top, a blank band and RECORD, and every section above NOTES gone, while
// the live view had been moved to its own full-screen window.
//
// The panel scrolls by moving its child controls (ScrollWindowEx with
// SW_SCROLLCHILDREN) and remembers how far in m_scrollY. A resize (the
// main window, a saved layout, a screen swap) sets a new range and page
// with SetScrollInfo, and Windows clamps the position to fit: to 0 when
// the content no longer needs a bar, which is then hidden. The children
// were never moved back and m_scrollY kept the old figure, so the top of
// the panel stayed scrolled off with no bar to bring it back. (A reading
// from the screenshots and the code, not reproduced at the scope.)
//
// Now every range change reads back where the bar is and moves the
// children by the difference.

namespace raduk::gui {

// Where the panel's scroll must be after the content height totalH (the
// scroll range's nMax) and the visible height pageH: the old position,
// pulled back inside the range, or 0 when nothing needs to scroll.
inline int ScrollPosAfterResize(int scrollY, int totalH, int pageH) {
    if (pageH < 1 || totalH <= pageH) return 0;
    const int hi = totalH - pageH + 1;   // as the WM_VSCROLL handler clamps
    if (scrollY < 0) return 0;
    return scrollY > hi ? hi : scrollY;
}

} // namespace raduk::gui
