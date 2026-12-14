"""The progress window (progress.py writes what it shows): a window of the launcher's own, drawn with Windows' GDI
through ctypes (the release's embedded Python has no Tk), in a process of its own so that it lives on while X4 and the
launcher's rounds come and go.

    pythonw progresswin.py --file <progress-K.json> --owner <launcher pid>
    python progresswin.py --file <json> --shot out.png [--compact]       one picture of a state, no window (tests, docs)
    python progresswin.py --file <json> --offscreen --shots DIR          the real window, placed off every screen; a
                                                                         picture of it at every new state (simulation)

What it does: on top of every other window (never activated: it takes neither the keyboard nor the mouse focus from X4
or anything else; clicks reach it without making it the active window), in the middle of the screen X4 was on, at that
screen's scale. While X4's own window is up it shrinks to a banner at the top of that screen (X4's menu and load screen
stay usable); a first game's wait (not a restart) steps aside completely then (its page shows the same). It closes by
itself when the file says the game runs (done) or the wait ended (closed), when the player closes it (the x), when a
failure has been shown long enough (keep_s), and when the launcher is gone while X4 runs (it never covers a running game).
Standard library only: it must run from the release's python folder without the launcher's package.
"""
import argparse
import ctypes
from ctypes import wintypes as W
import json
import os
from pathlib import Path
import struct
import sys
import time
import zlib

POLL_MS = 100           # the animation's step; the file is read every READ_EVERY steps
READ_EVERY = 4
STALE_GONE_S = 10       # the file missing this long: the launcher removed it, nothing to show

# colours (0xRRGGBB)
BG = 0x10151B
PANEL = 0x18202A
BORDER = 0x2E3B4A
ACCENT = 0x2F9BE0
ACCENT_LIGHT = 0x7CC4F2
TEXT = 0xF2F5F8
DIM = 0xA9B4C0
FAINT = 0x5A6673
GOOD = 0x3ECF8E
WARN = 0xF0B429
BAD = 0xE5484D
BAD_BG = 0x3A1D21
BAR_BG = 0x26303B

WIDTH = 900             # logical pixels (96 dpi) of the large window
COMPACT_WIDTH = 1000
PAD = 34

PLAYER_STATES = {'you': ('this PC', ACCENT_LIGHT), 'away': ('restarting too', DIM), 'back': ('back', GOOD), 'in': ('in the game', GOOD), 'waiting': ('not back yet', WARN),
                 'loading': ('still loading', WARN)}


# ---- Win32 ----
user32 = gdi32 = kernel32 = None
LRESULT = ctypes.c_ssize_t
if sys.platform == 'win32':
    user32 = ctypes.WinDLL('user32', use_last_error=True)
    gdi32 = ctypes.WinDLL('gdi32')
    kernel32 = ctypes.WinDLL('kernel32')
    WNDPROC = ctypes.WINFUNCTYPE(LRESULT, W.HWND, W.UINT, W.WPARAM, W.LPARAM)
    ENUMPROC = ctypes.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)

    class WNDCLASSEXW(ctypes.Structure):
        _fields_ = [('cbSize', W.UINT), ('style', W.UINT), ('lpfnWndProc', WNDPROC), ('cbClsExtra', ctypes.c_int),
                    ('cbWndExtra', ctypes.c_int), ('hInstance', W.HINSTANCE), ('hIcon', W.HICON), ('hCursor', W.HANDLE),
                    ('hbrBackground', W.HBRUSH), ('lpszMenuName', W.LPCWSTR), ('lpszClassName', W.LPCWSTR),
                    ('hIconSm', W.HICON)]

    class PAINTSTRUCT(ctypes.Structure):
        _fields_ = [('hdc', W.HDC), ('fErase', W.BOOL), ('rcPaint', W.RECT), ('fRestore', W.BOOL),
                    ('fIncUpdate', W.BOOL), ('rgbReserved', ctypes.c_byte * 32)]

    class MONITORINFO(ctypes.Structure):
        _fields_ = [('cbSize', W.DWORD), ('rcMonitor', W.RECT), ('rcWork', W.RECT), ('dwFlags', W.DWORD)]

    class BITMAPINFOHEADER(ctypes.Structure):
        _fields_ = [('biSize', W.DWORD), ('biWidth', W.LONG), ('biHeight', W.LONG), ('biPlanes', W.WORD),
                    ('biBitCount', W.WORD), ('biCompression', W.DWORD), ('biSizeImage', W.DWORD),
                    ('biXPelsPerMeter', W.LONG), ('biYPelsPerMeter', W.LONG), ('biClrUsed', W.DWORD),
                    ('biClrImportant', W.DWORD)]

    user32.DefWindowProcW.argtypes = [W.HWND, W.UINT, W.WPARAM, W.LPARAM]
    user32.DefWindowProcW.restype = LRESULT
    user32.CreateWindowExW.argtypes = [W.DWORD, W.LPCWSTR, W.LPCWSTR, W.DWORD, ctypes.c_int, ctypes.c_int, ctypes.c_int,
                                       ctypes.c_int, W.HWND, W.HMENU, W.HINSTANCE, W.LPVOID]
    user32.CreateWindowExW.restype = W.HWND
    user32.RegisterClassExW.argtypes = [ctypes.POINTER(WNDCLASSEXW)]
    user32.RegisterClassExW.restype = W.ATOM
    user32.SetWindowPos.argtypes = [W.HWND, W.HWND, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, W.UINT]
    user32.ShowWindow.argtypes = [W.HWND, ctypes.c_int]
    user32.SetTimer.argtypes = [W.HWND, ctypes.c_size_t, W.UINT, W.LPVOID]
    user32.SetTimer.restype = ctypes.c_size_t
    user32.GetMessageW.argtypes = [ctypes.POINTER(W.MSG), W.HWND, W.UINT, W.UINT]
    user32.TranslateMessage.argtypes = [ctypes.POINTER(W.MSG)]
    user32.DispatchMessageW.argtypes = [ctypes.POINTER(W.MSG)]
    user32.DispatchMessageW.restype = LRESULT
    user32.BeginPaint.argtypes = [W.HWND, ctypes.POINTER(PAINTSTRUCT)]
    user32.BeginPaint.restype = W.HDC
    user32.EndPaint.argtypes = [W.HWND, ctypes.POINTER(PAINTSTRUCT)]
    user32.InvalidateRect.argtypes = [W.HWND, W.LPVOID, W.BOOL]
    user32.GetDC.argtypes = [W.HWND]
    user32.GetDC.restype = W.HDC
    user32.ReleaseDC.argtypes = [W.HWND, W.HDC]
    user32.DrawTextW.argtypes = [W.HDC, W.LPCWSTR, ctypes.c_int, ctypes.POINTER(W.RECT), W.UINT]
    user32.FillRect.argtypes = [W.HDC, ctypes.POINTER(W.RECT), W.HBRUSH]
    user32.EnumWindows.argtypes = [ENUMPROC, W.LPARAM]
    user32.GetWindowThreadProcessId.argtypes = [W.HWND, ctypes.POINTER(W.DWORD)]
    user32.IsWindowVisible.argtypes = [W.HWND]
    user32.IsIconic.argtypes = [W.HWND]
    user32.GetWindow.argtypes = [W.HWND, W.UINT]
    user32.GetWindow.restype = W.HWND
    user32.GetWindowRect.argtypes = [W.HWND, ctypes.POINTER(W.RECT)]
    user32.GetClassNameW.argtypes = [W.HWND, W.LPWSTR, ctypes.c_int]
    user32.GetWindowLongW.argtypes = [W.HWND, ctypes.c_int]
    user32.MonitorFromWindow.argtypes = [W.HWND, W.DWORD]
    user32.MonitorFromWindow.restype = W.HMONITOR
    user32.MonitorFromPoint.argtypes = [W.POINT, W.DWORD]
    user32.MonitorFromPoint.restype = W.HMONITOR
    user32.MonitorFromRect.argtypes = [ctypes.POINTER(W.RECT), W.DWORD]
    user32.MonitorFromRect.restype = W.HMONITOR
    user32.GetMonitorInfoW.argtypes = [W.HMONITOR, ctypes.POINTER(MONITORINFO)]
    user32.PrintWindow.argtypes = [W.HWND, W.HDC, W.UINT]
    user32.LoadCursorW.argtypes = [W.HINSTANCE, W.LPVOID]
    user32.LoadCursorW.restype = W.HANDLE
    user32.DestroyWindow.argtypes = [W.HWND]
    user32.PostQuitMessage.argtypes = [ctypes.c_int]
    gdi32.CreateCompatibleDC.argtypes = [W.HDC]
    gdi32.CreateCompatibleDC.restype = W.HDC
    gdi32.CreateDIBSection.argtypes = [W.HDC, W.LPVOID, W.UINT, ctypes.POINTER(ctypes.c_void_p), W.HANDLE, W.DWORD]
    gdi32.CreateDIBSection.restype = W.HBITMAP
    gdi32.SelectObject.argtypes = [W.HDC, W.HGDIOBJ]
    gdi32.SelectObject.restype = W.HGDIOBJ
    gdi32.DeleteObject.argtypes = [W.HGDIOBJ]
    gdi32.DeleteDC.argtypes = [W.HDC]
    gdi32.BitBlt.argtypes = [W.HDC, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, W.HDC, ctypes.c_int,
                             ctypes.c_int, W.DWORD]
    gdi32.CreateSolidBrush.argtypes = [W.COLORREF]
    gdi32.CreateSolidBrush.restype = W.HBRUSH
    gdi32.CreatePen.argtypes = [ctypes.c_int, ctypes.c_int, W.COLORREF]
    gdi32.CreatePen.restype = W.HPEN
    gdi32.CreateFontW.argtypes = [ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, W.DWORD, W.DWORD,
                                  W.DWORD, W.DWORD, W.DWORD, W.DWORD, W.DWORD, W.DWORD, W.LPCWSTR]
    gdi32.CreateFontW.restype = W.HFONT
    gdi32.SetTextColor.argtypes = [W.HDC, W.COLORREF]
    gdi32.SetBkMode.argtypes = [W.HDC, ctypes.c_int]
    gdi32.RoundRect.argtypes = [W.HDC, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int]
    gdi32.Ellipse.argtypes = [W.HDC, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int]
    gdi32.MoveToEx.argtypes = [W.HDC, ctypes.c_int, ctypes.c_int, W.LPVOID]
    gdi32.LineTo.argtypes = [W.HDC, ctypes.c_int, ctypes.c_int]
    gdi32.GetStockObject.argtypes = [ctypes.c_int]
    gdi32.GetStockObject.restype = W.HGDIOBJ
    kernel32.OpenProcess.argtypes = [W.DWORD, W.BOOL, W.DWORD]
    kernel32.OpenProcess.restype = W.HANDLE
    kernel32.GetExitCodeProcess.argtypes = [W.HANDLE, ctypes.POINTER(W.DWORD)]
    kernel32.CloseHandle.argtypes = [W.HANDLE]
    kernel32.GetModuleHandleW.argtypes = [W.LPCWSTR]
    kernel32.GetModuleHandleW.restype = W.HMODULE

WM_DESTROY, WM_PAINT, WM_ERASEBKGND, WM_TIMER = 0x0002, 0x000F, 0x0014, 0x0113
WM_MOUSEACTIVATE, WM_LBUTTONUP, WM_PRINTCLIENT, WM_NCHITTEST = 0x0021, 0x0202, 0x0318, 0x0084
MA_NOACTIVATE = 3
WS_POPUP = 0x80000000
WS_EX_TOPMOST, WS_EX_TOOLWINDOW, WS_EX_NOACTIVATE = 0x00000008, 0x00000080, 0x08000000
SWP_NOACTIVATE, SWP_SHOWWINDOW, SWP_NOMOVE, SWP_NOSIZE, SWP_NOZORDER = 0x0010, 0x0040, 0x0002, 0x0001, 0x0004
SW_HIDE, SW_SHOWNOACTIVATE = 0, 4
HWND_TOPMOST = -1
DT_LEFT, DT_RIGHT, DT_CENTER, DT_VCENTER = 0x0, 0x2, 0x1, 0x4
DT_WORDBREAK, DT_SINGLELINE, DT_CALCRECT, DT_NOPREFIX, DT_END_ELLIPSIS = 0x10, 0x20, 0x400, 0x800, 0x8000
SRCCOPY = 0x00CC0020
PW_RENDERFULLCONTENT = 2


def rgb(colour):
    """0xRRGGBB as a COLORREF (0x00BBGGRR)."""
    return ((colour & 0xFF) << 16) | (colour & 0xFF00) | ((colour >> 16) & 0xFF)


def mix(a, b, t):
    out = 0
    for shift in (16, 8, 0):
        x, y = (a >> shift) & 0xFF, (b >> shift) & 0xFF
        out |= int(round(x + (y - x) * t)) << shift
    return out


# ---- what a state says (pure: tests read it without a window) ----
def short_title(snap):
    if snap.get('failure'):
        return snap['failure'].get('title') or 'This did not work.'
    if snap.get('restart'):
        return 'Out of sync: the game is restarting for everyone'
    return snap.get('title') or 'X4 Online'


def status_line(snap):
    """'<time left> · <time so far>' (or the failure's word)."""
    if snap.get('state') == 'failed':
        return f"Stopped after {snap.get('elapsed', '')}" if snap.get('elapsed') else 'Stopped'
    parts = [snap.get('left') or '']
    if snap.get('elapsed'):
        parts.append(f"{snap['elapsed']} so far")
    return '  ·  '.join(part for part in parts if part)


def percent(fraction):
    return f'{int(max(0.0, min(1.0, float(fraction or 0.0))) * 100)} %'


def bad(snap):
    """Drawn as a failure (red): a failed wait that is not a calm word for the player (tone 'info')."""
    return snap.get('state') == 'failed' and (snap.get('failure') or {}).get('tone') != 'info'


def lost_launcher(snap):
    """The state when the launcher went away before the game was back."""
    out = dict(snap)
    out['state'] = 'failed'
    start = snap.get('kind') in ('launch', 'page')
    out['failure'] = {'title': 'X4 Online stopped before X4 was ready.' if start else
                      'X4 Online stopped before the game was back.',
                      'lines': ['The launcher is not running any more.'],
                      'help': list((snap.get('failure') or {}).get('help') or [
                          'Click the X4 Online icon again (on the desktop, or "X4 Online (play)" in the Start menu).'
                          if start else
                          'Open X4 Online again (Play in Steam, then Multiplayer) and choose "Continue a game".'])}
    out['steps'] = [dict(step, state='failed' if step.get('state') == 'now' else step.get('state')) for step in snap.get('steps') or ()]
    if start:
        out['keep_s'] = 0   # X4 Online's own start: nothing else says it, so it stays until the player closes it
    return out


# ---- drawing ----
class Canvas:
    """GDI drawing on one DC at a scale (logical pixels * scale)."""

    def __init__(self, hdc, scale):
        self.hdc = hdc
        self.scale = scale
        self.fonts = {}
        self.objects = []
        gdi32.SetBkMode(hdc, 1)   # TRANSPARENT

    def s(self, value):
        return int(round(value * self.scale))

    def font(self, size, bold=False):
        key = (size, bold)
        if key not in self.fonts:
            self.fonts[key] = gdi32.CreateFontW(-self.s(size), 0, 0, 0, 700 if bold else 400, 0, 0, 0, 1, 0, 0, 5, 0,
                                                'Segoe UI')
        return self.fonts[key]

    def brush(self, colour):
        handle = gdi32.CreateSolidBrush(rgb(colour))
        self.objects.append(handle)
        return handle

    def pen(self, colour, width=1):
        handle = gdi32.CreatePen(0, max(1, self.s(width)), rgb(colour))
        self.objects.append(handle)
        return handle

    def fill(self, x, y, w, h, colour):
        rect = W.RECT(self.s(x), self.s(y), self.s(x + w), self.s(y + h))
        user32.FillRect(self.hdc, ctypes.byref(rect), self.brush(colour))

    def round_rect(self, x, y, w, h, radius, colour, border=None):
        old_brush = gdi32.SelectObject(self.hdc, self.brush(colour))
        old_pen = gdi32.SelectObject(self.hdc, self.pen(border if border is not None else colour))
        gdi32.RoundRect(self.hdc, self.s(x), self.s(y), self.s(x + w), self.s(y + h), self.s(radius * 2), self.s(radius * 2))
        gdi32.SelectObject(self.hdc, old_brush)
        gdi32.SelectObject(self.hdc, old_pen)

    def circle(self, cx, cy, r, colour, ring=None, ring_width=2):
        old_brush = gdi32.SelectObject(self.hdc, self.brush(colour) if colour is not None else gdi32.GetStockObject(5))
        old_pen = gdi32.SelectObject(self.hdc, self.pen(ring if ring is not None else colour, ring_width))
        gdi32.Ellipse(self.hdc, self.s(cx - r), self.s(cy - r), self.s(cx + r), self.s(cy + r))
        gdi32.SelectObject(self.hdc, old_brush)
        gdi32.SelectObject(self.hdc, old_pen)

    def lines(self, points, colour, width=2):
        old_pen = gdi32.SelectObject(self.hdc, self.pen(colour, width))
        gdi32.MoveToEx(self.hdc, self.s(points[0][0]), self.s(points[0][1]), None)
        for x, y in points[1:]:
            gdi32.LineTo(self.hdc, self.s(x), self.s(y))
        gdi32.SelectObject(self.hdc, old_pen)

    def text(self, x, y, w, text, size, colour, bold=False, wrap=True, align=DT_LEFT, h=None):
        """Draws text in a box w wide from y; returns the height used (logical pixels)."""
        if not text:
            return 0
        old = gdi32.SelectObject(self.hdc, self.font(size, bold))
        gdi32.SetTextColor(self.hdc, rgb(colour))
        flags = DT_NOPREFIX | align | (DT_WORDBREAK if wrap else DT_SINGLELINE | DT_END_ELLIPSIS)
        rect = W.RECT(self.s(x), self.s(y), self.s(x + w), self.s(y + (h or 2000)))
        user32.DrawTextW(self.hdc, text, -1, ctypes.byref(rect), flags | DT_CALCRECT)
        height = rect.bottom - rect.top
        rect = W.RECT(self.s(x), self.s(y), self.s(x + w), self.s(y) + (self.s(h) if h else height))
        user32.DrawTextW(self.hdc, text, -1, ctypes.byref(rect), flags | (DT_VCENTER | DT_SINGLELINE if h and not wrap else 0))
        gdi32.SelectObject(self.hdc, old)
        return (h if h else height / self.scale)

    def close(self):
        for handle in list(self.fonts.values()) + self.objects:
            gdi32.DeleteObject(handle)
        self.fonts.clear()
        self.objects.clear()


def close_box(width, compact):
    """The x's rectangle (logical pixels): x, y, w, h."""
    return (width - 46, 10 if compact else 14, 34, 34)


def draw_close(c, width, compact, hover=False):
    x, y, w, h = close_box(width, compact)
    if hover:
        c.round_rect(x, y, w, h, 6, PANEL)
    m = 11
    c.lines([(x + m, y + m), (x + w - m, y + h - m)], DIM, 2)
    c.lines([(x + w - m, y + m), (x + m, y + h - m)], DIM, 2)


def draw_bar(c, x, y, w, h, fraction, anim, failed=False):
    c.round_rect(x, y, w, h, h / 2.0 if h < 20 else 8, BAR_BG)
    filled = max(0.0, min(1.0, fraction)) * w
    if filled >= 2:
        colour = BAD if failed else ACCENT
        c.round_rect(x, y, max(filled, h * 0.8), h, h / 2.0 if h < 20 else 8, colour)
        if not failed and filled > 40:   # a light band runs along the filled part: the launcher is at work
            band = 70.0
            pos = (anim * 9.0) % (filled + band) - band
            left, right = max(x + 2, x + pos), min(x + filled - 2, x + pos + band)
            steps = 10
            for i in range(steps):
                a = left + (right - left) * i / steps
                b = left + (right - left) * (i + 1) / steps
                if b > a:
                    t = 1.0 - abs((i + 0.5) / steps - 0.5) * 2.0
                    c.fill(a, y + 3, b - a + 0.5, h - 6, mix(colour, ACCENT_LIGHT, 0.55 * t))


def draw_marker(c, cx, cy, state, anim):
    r = 10
    if state == 'done':
        c.circle(cx, cy, r, GOOD)
        c.lines([(cx - 5, cy), (cx - 1.5, cy + 4), (cx + 5.5, cy - 4)], BG, 2.4)
    elif state == 'now':
        c.circle(cx, cy, r, BG, ACCENT, 2.4)
        pulse = 3.5 + 1.8 * abs(((anim % 20) / 10.0) - 1.0)
        c.circle(cx, cy, pulse, ACCENT)
    elif state == 'failed':
        c.circle(cx, cy, r, BAD)
        c.lines([(cx - 4.5, cy - 4.5), (cx + 4.5, cy + 4.5)], BG, 2.4)
        c.lines([(cx + 4.5, cy - 4.5), (cx - 4.5, cy + 4.5)], BG, 2.4)
    else:
        c.circle(cx, cy, r - 1, None, FAINT, 2)


def paint_large(c, snap, anim, shown_fraction, width=WIDTH):
    """The window in the middle of the screen; returns its height (logical pixels)."""
    failed = bad(snap)
    inner = width - 2 * PAD
    c.fill(0, 0, width, 5, BAD if failed else ACCENT)
    y = 22
    c.text(PAD, y, inner, 'X4 ONLINE', 13, ACCENT_LIGHT if not failed else BAD, bold=True, wrap=False)
    draw_close(c, width, False)
    y += 26
    title = snap.get('title') or 'X4 Online'
    y += c.text(PAD, y, inner - 30, title, 27, TEXT, bold=True)
    y += 8
    y += c.text(PAD, y, inner, snap.get('sub') or '', 16, DIM)
    if snap.get('starts'):
        y += 6
        y += c.text(PAD, y, inner, snap['starts'], 16, ACCENT_LIGHT, bold=True)
    if snap.get('state') == 'info':
        return paint_info(c, snap, y, width, inner)
    y += 22
    bar_w = inner - 74
    draw_bar(c, PAD, y, bar_w, 26, shown_fraction, anim, failed)
    c.text(PAD + bar_w + 10, y, 64, percent(shown_fraction), 17, TEXT, bold=True, wrap=False, align=DT_RIGHT, h=26)
    y += 26 + 16
    failure = snap.get('failure')
    if failure:
        y = paint_failure(c, PAD, y, inner, failure)
        if snap.get('state') == 'failed':
            y = paint_buttons(c, snap, y + 14, inner)
    else:
        y += c.text(PAD, y, inner, snap.get('step_label') or '', 21, TEXT, bold=True)
        if snap.get('detail'):
            y += 2
            y += c.text(PAD, y, inner, snap['detail'], 16, DIM)
        y += 8
        y += c.text(PAD, y, inner, status_line(snap), 16, TEXT)
        if snap.get('note'):
            y += 4
            y += c.text(PAD, y, inner, snap['note'], 16, WARN, bold=True)
    y += 20
    c.fill(PAD, y, inner, 1, BORDER)
    y += 16
    loads = snap.get('loads') if not failure else None
    left_w = inner * 0.52 if snap.get('players') and not loads else inner
    c.text(PAD, y, left_w, 'STEPS', 12, FAINT, bold=True, wrap=False)
    top = y + 24
    row = top
    for step in snap.get('steps') or ():
        state = step.get('state')
        draw_marker(c, PAD + 11, row + 12, state, anim)
        colour = TEXT if state in ('now', 'failed') else (DIM if state == 'done' else FAINT)
        c.text(PAD + 32, row, left_w - 36, step.get('label') or '', 17, colour, bold=state == 'now', wrap=False, h=24)
        row += 32
    players = snap.get('players') if not loads else ()
    prow = top
    if loads:
        row += 6
        c.text(PAD, row, inner, 'EVERY PLAYER\'S LOAD', 12, FAINT, bold=True, wrap=False)
        row = paint_loads(c, loads, PAD, row + 24, inner, 16)
    if players:
        px = PAD + left_w + 18
        pw = inner - left_w - 18
        c.text(px, y, pw, 'PLAYERS', 12, FAINT, bold=True, wrap=False)
        for player in players:
            word, colour = PLAYER_STATES.get(player.get('state'), (player.get('state') or '', DIM))
            c.circle(px + 7, prow + 12, 6, colour)
            c.text(px + 22, prow, pw - 22, player.get('name') or '', 17, TEXT, bold=bool(player.get('you')), wrap=False, h=24)
            c.text(px + 22, prow + 22, pw - 22, word, 14, colour, wrap=False, h=20)
            prow += 48
    y = max(row, prow) + 4
    return paint_details(c, snap, y, inner) + 18


CHOOSE_LABEL = 'Choose the X4 folder...'


def failure_buttons(snap):
    """The buttons under a failure (a way on, always): "Choose the X4 folder..." when X4 was not found, "Try again"
    (the installed X4 Online icon, as a click on it) for X4 Online's own start, and "Close". [(label, action)]."""
    failure = snap.get('failure') or {}
    if snap.get('state') != 'failed' or not failure:
        return []
    out = []
    if failure.get('choose'):
        out.append((CHOOSE_LABEL, 'choose'))
    if snap.get('again') and snap.get('kind') in ('launch', 'page') and failure.get('retry', True):
        out.append(('Try again', 'again'))
    out.append(('Close', 'close'))
    return out


def paint_buttons(c, snap, y, inner):
    """The failure's buttons in a row (the first one blue), their places kept in snap['_buttons'] for a click."""
    buttons = failure_buttons(snap)
    boxes = []
    x = PAD
    for i, (label, action) in enumerate(buttons):
        w = max(150, measure_line(c, label, 17, True) + 48)
        if x + w > PAD + inner and boxes:   # (never wider than the window: a second row)
            x = PAD
            y += BUTTON_H + 10
        primary = i == 0 and action != 'close'
        c.round_rect(x, y, w, BUTTON_H, 8, ACCENT if primary else PANEL, None if primary else BORDER)
        c.text(x, y, w, label, 17, 0xFFFFFF if primary else TEXT, bold=True, wrap=False, align=DT_CENTER, h=BUTTON_H)
        boxes.append((x, y, w, BUTTON_H, action))
        x += w + 12
    snap['_buttons'] = boxes
    return y + BUTTON_H if boxes else y


def details_text(snap):
    return f"Details for support: {snap['log']}" if snap.get('log') else ''


def paint_details(c, snap, y, inner):
    """The log's path in small print at the bottom (what a player sends with a problem report)."""
    text = details_text(snap)
    if not text:
        return y
    return y + 6 + c.text(PAD, y + 6, inner, text, 13, FAINT)


BUTTON_H = 44


def hit_button(snap, x, y, scale):
    """The action of the failure button at a click's place (physical pixels in the window), or None."""
    for bx, by, bw, bh, action in snap.get('_buttons') or ():
        if bx * scale <= x <= (bx + bw) * scale and by * scale <= y <= (by + bh) * scale:
            return action
    return None


def button_box(snap, width=WIDTH):
    """The button's rectangle (logical pixels: x, y, w, h), as paint_info placed it (None without a button)."""
    box = snap.get('_button_box')
    return tuple(box) if box else None


def paint_info(c, snap, y, width, inner):
    """A word for the player, not a wait (the installer's end): lines, then a button."""
    y += 18
    for line in snap.get('lines') or ():
        y += c.text(PAD, y, inner, line, 17, TEXT) + 8
    button = snap.get('button')
    if button:
        y += 10
        w = 300
        c.round_rect(PAD, y, w, BUTTON_H, 8, ACCENT)
        c.text(PAD, y, w, button.get('label') or 'OK', 18, 0xFFFFFF, bold=True, wrap=False, align=DT_CENTER, h=BUTTON_H)
        snap['_button_box'] = (PAD, y, w, BUTTON_H)
        if button.get('note'):
            c.text(PAD + w + 18, y, inner - w - 18, button['note'], 14, DIM, wrap=True)
        y += BUTTON_H
    y += 8
    return paint_details(c, snap, y, inner) + 22


def paint_failure(c, x, y, w, failure):
    lines = [line for line in failure.get('lines') or () if line]
    help_lines = [line for line in failure.get('help') or () if line]
    info = failure.get('tone') == 'info'
    # measure first (a dry run on the same canvas is cheap: draw the box, then the text over it)
    body = [(failure.get('title') or '', 20, TEXT, True)] + [(line, 16, DIM, False) for line in lines]
    if help_lines:
        body.append(('What you can do', 16, ACCENT_LIGHT if info else WARN, True))
        body.extend((line, 16, TEXT, False) for line in help_lines)
    height = 18 + sum(measure(c, w - 36, text, size, bold) + 6 for text, size, _, bold in body) + 12
    c.round_rect(x, y, w, height, 8, PANEL if info else BAD_BG, ACCENT if info else BAD)
    yy = y + 16
    for text, size, colour, bold in body:
        yy += c.text(x + 18, yy, w - 36, text, size, colour, bold=bold) + 6
    return y + height


def measure(c, w, text, size, bold=False):
    if not text:
        return 0
    old = gdi32.SelectObject(c.hdc, c.font(size, bold))
    rect = W.RECT(0, 0, c.s(w), 4000)
    user32.DrawTextW(c.hdc, text, -1, ctypes.byref(rect), DT_NOPREFIX | DT_WORDBREAK | DT_CALCRECT)
    gdi32.SelectObject(c.hdc, old)
    return (rect.bottom - rect.top) / c.scale


LOAD_STATES = {'ready': GOOD, 'loading': ACCENT_LIGHT, 'silent': BAD, 'unknown': FAINT}


def load_who(row):
    """'You (slot 2)', 'Anna (slot 1, host)'."""
    extra = f"slot {row.get('slot')}" + (', host' if row.get('host') else '')
    return f"{row.get('name') or 'Player'} ({extra})"


def paint_loads(c, loads, x, y, w, size=15):
    """Every player's load (loadview.view): the line naming whom everyone waits for, then one row per player: a tick per
    finished phase of the load, who, the phase, the time. Returns the y below it."""
    head = loads.get('head') or ''
    if head:
        warn = any(row.get('state') == 'silent' for row in loads.get('rows') or ())
        y += c.text(x, y, w, head, size + 1, WARN if warn else TEXT, bold=True)
        y += 6
    name_w, time_w = w * 0.30, w * 0.27
    ticks_w = 16 * 5 + 10
    for row in loads.get('rows') or ():
        state = row.get('state') or 'unknown'
        colour = LOAD_STATES.get(state, DIM)
        total, done = int(row.get('ticks') or 5), int(row.get('done') or 0)
        for i in range(total):
            cx = x + 7 + i * 16
            if i < done:
                c.circle(cx, y + 11, 5, GOOD if state != 'silent' else DIM)
            elif i == done and state == 'loading':
                c.circle(cx, y + 11, 5, None, colour, 2)
            else:
                c.circle(cx, y + 11, 5, None, FAINT, 1)
        tx = x + ticks_w
        c.text(tx, y, name_w, load_who(row), size, TEXT, bold=bool(row.get('you')), wrap=False, h=22)
        c.text(tx + name_w + 8, y, w - ticks_w - name_w - time_w - 16, row.get('label') or '', size, colour, wrap=False, h=22)
        c.text(x + w - time_w, y, time_w, row.get('time') or '', size - 1, WARN if state == 'silent' else DIM, wrap=False,
               align=DT_RIGHT, h=22)
        y += 26
    return y


def paint_compact(c, snap, anim, shown_fraction, width=COMPACT_WIDTH):
    """The banner at the top of X4's screen; returns its height."""
    failed = bad(snap)
    inner = width - 2 * 24
    c.fill(0, 0, 5, 400, BAD if failed else ACCENT)
    draw_close(c, width, True)
    y = 14
    y += c.text(24, y, inner - 50, short_title(snap), 20, TEXT, bold=True, wrap=False, h=30)
    y += 8
    loads = snap.get('loads') if not snap.get('failure') else None
    if loads:   # every player's load: no bar (X4 says nothing inside a pass), a tick per finished phase per player
        y = paint_loads(c, loads, 24, y, inner)
        if snap.get('note'):
            y += 4
            y += c.text(24, y, inner, snap['note'], 15, WARN, bold=True)
        return y + 12
    bar_w = inner - 64
    draw_bar(c, 24, y, bar_w, 14, shown_fraction, anim, failed)
    c.text(24 + bar_w + 8, y - 5, 56, percent(shown_fraction), 15, TEXT, bold=True, wrap=False, align=DT_RIGHT, h=24)
    y += 14 + 10
    failure = snap.get('failure')
    if failure:
        text = ' '.join([*(failure.get('lines') or ()), *(failure.get('help') or ())])
        y += c.text(24, y, inner, text, 15, DIM)
    else:
        step = snap.get('step_label') or ''
        detail = snap.get('detail') or ''
        right = status_line(snap)
        c.text(24 + inner - 330, y, 330, right, 15, DIM, wrap=False, align=DT_RIGHT, h=24)
        c.text(24, y, inner - 340, step + (f': {detail}' if detail else ''), 16, TEXT, bold=False, wrap=False, h=24)
        y += 26
        players = snap.get('players') or ()
        if players:
            x = 24
            for player in players:
                word, colour = PLAYER_STATES.get(player.get('state'), (player.get('state') or '', DIM))
                label = f"{player.get('name')}: {word}"
                c.circle(x + 6, y + 11, 5, colour)
                width_used = min(measure_line(c, label, 15), inner / max(1, len(players)) - 24)
                c.text(x + 18, y, width_used + 4, label, 15, TEXT, wrap=False, h=22)
                x += 18 + width_used + 24
            y += 24
        if snap.get('note'):
            y += c.text(24, y, inner, snap['note'], 15, WARN, bold=True)
    return y + 14


def measure_line(c, text, size, bold=False):
    old = gdi32.SelectObject(c.hdc, c.font(size, bold))
    rect = W.RECT(0, 0, 4000, 200)
    user32.DrawTextW(c.hdc, text, -1, ctypes.byref(rect), DT_NOPREFIX | DT_SINGLELINE | DT_CALCRECT)
    gdi32.SelectObject(c.hdc, old)
    return (rect.right - rect.left) / c.scale


class Surface:
    """A 32-bit top-down DIB with its own DC (drawing off screen; its pixels for a PNG)."""

    def __init__(self, width, height):
        self.width, self.height = width, height
        info = BITMAPINFOHEADER(ctypes.sizeof(BITMAPINFOHEADER), width, -height, 1, 32, 0, 0, 0, 0, 0, 0)
        self.bits = ctypes.c_void_p()
        self.dc = gdi32.CreateCompatibleDC(None)
        self.bitmap = gdi32.CreateDIBSection(self.dc, ctypes.byref(info), 0, ctypes.byref(self.bits), None, 0)
        if not self.bitmap:
            raise OSError('CreateDIBSection failed')
        self.old = gdi32.SelectObject(self.dc, self.bitmap)

    def pixels(self):
        return ctypes.string_at(self.bits, self.width * self.height * 4)

    def close(self):
        gdi32.SelectObject(self.dc, self.old)
        gdi32.DeleteObject(self.bitmap)
        gdi32.DeleteDC(self.dc)


def render(snap, scale=1.0, compact=False, anim=0, fraction=None):
    """The state drawn off screen: (width, height, BGRA bytes)."""
    width = COMPACT_WIDTH if compact else WIDTH
    fraction = snap.get('fraction', 0.0) if fraction is None else fraction
    probe = Surface(int(width * scale), int(1400 * scale))
    try:
        c = Canvas(probe.dc, scale)
        c.fill(0, 0, width, 1400, BG)
        height = (paint_compact if compact else paint_large)(c, snap, anim, fraction, width)
        c.close()
    finally:
        probe.close()
    surface = Surface(int(width * scale), int(height * scale))
    try:
        c = Canvas(surface.dc, scale)
        c.fill(0, 0, width, height, BG)
        (paint_compact if compact else paint_large)(c, snap, anim, fraction, width)
        c.fill(0, height - 1, width, 1, BORDER)
        c.close()
        return surface.width, surface.height, surface.pixels()
    finally:
        surface.close()


def write_png(path, width, height, bgra):
    """A PNG (RGB, 8 bit) of BGRA pixels, top row first: standard library only."""
    stride = width * 4
    raw = bytearray()
    for y in range(height):
        row = bgra[y * stride:(y + 1) * stride]
        out = bytearray(width * 3)
        out[0::3] = row[2::4]
        out[1::3] = row[1::4]
        out[2::3] = row[0::4]
        raw.append(0)
        raw += out

    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data) & 0xFFFFFFFF)
    png = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, 2, 0, 0, 0))
    png += chunk(b'IDAT', zlib.compress(bytes(raw), 6)) + chunk(b'IEND', b'')
    Path(path).parent.mkdir(parents=True, exist_ok=True)
    Path(path).write_bytes(png)


# ---- windows, screens, processes ----
def process_alive(pid):
    if not pid:
        return False
    handle = kernel32.OpenProcess(0x1000, False, int(pid))   # PROCESS_QUERY_LIMITED_INFORMATION
    if not handle:
        return False
    try:
        code = W.DWORD()
        return bool(kernel32.GetExitCodeProcess(handle, ctypes.byref(code))) and code.value == 259   # STILL_ACTIVE
    finally:
        kernel32.CloseHandle(handle)


def process_window(pid):
    """The visible top-level window (at least 320 x 200, not minimised) of process pid, or None."""
    if not pid or user32 is None:
        return None
    found = []

    def each(hwnd, _):
        owner = W.DWORD()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        if owner.value == int(pid) and user32.IsWindowVisible(hwnd) and not user32.IsIconic(hwnd) \
                and not user32.GetWindow(hwnd, 4):   # GW_OWNER: no tool windows of it
            rect = W.RECT()
            user32.GetWindowRect(hwnd, ctypes.byref(rect))
            if rect.right - rect.left >= 320 and rect.bottom - rect.top >= 200:
                found.append(hwnd)
                return False
        return True
    user32.EnumWindows(ENUMPROC(each), 0)
    return found[0] if found else None


def cloaked(hwnd):
    """Windows 10/11 keeps some windows 'visible' but cloaked (not drawn): they cover nothing."""
    value = ctypes.c_int(0)
    try:
        ctypes.WinDLL('dwmapi').DwmGetWindowAttribute(W.HWND(hwnd), 14, ctypes.byref(value), 4)   # DWMWA_CLOAKED
    except (OSError, AttributeError):
        return False
    return bool(value.value)


def covered(hwnd):
    """A visible window above hwnd in the z-order overlaps it, and it is no other progress window, or hwnd lost its
    topmost flag: then the window goes back on top. Several launchers on one PC (test pairs, a player's second
    session) each have a window of this class; each raising itself every update made them take turns on top
    (13 Dec: "the loading bars fight to get on top of the other window"). The first one shown stays under the next."""
    if not user32.GetWindowLongW(hwnd, -20) & WS_EX_TOPMOST:
        return True
    mine = W.RECT()
    if not user32.GetWindowRect(hwnd, ctypes.byref(mine)):
        return True
    name = ctypes.create_unicode_buffer(64)
    above = user32.GetWindow(hwnd, 3)   # GW_HWNDPREV: the next one above
    while above:
        if user32.IsWindowVisible(above) and not user32.IsIconic(above) and not cloaked(above):
            user32.GetClassNameW(above, name, 64)
            if name.value != 'X4OnlineProgress':
                r = W.RECT()
                user32.GetWindowRect(above, ctypes.byref(r))
                if r.left < mine.right and mine.left < r.right and r.top < mine.bottom and mine.top < r.bottom:
                    return True
        above = user32.GetWindow(above, 3)
    return False


def monitor_rects(hmonitor):
    info = MONITORINFO()
    info.cbSize = ctypes.sizeof(MONITORINFO)
    if not user32.GetMonitorInfoW(hmonitor, ctypes.byref(info)):
        return None
    m, w = info.rcMonitor, info.rcWork
    return [m.left, m.top, m.right, m.bottom], [w.left, w.top, w.right, w.bottom]


def window_monitor(pid):
    """The screen (its whole rectangle) process pid's window is on, or None (the launcher's hint for the window)."""
    hwnd = process_window(pid)
    if hwnd is None:
        return None
    rects = monitor_rects(user32.MonitorFromWindow(hwnd, 2))
    return rects[0] if rects else None


def monitor_of(rect):
    if rect:
        r = W.RECT(*[int(v) for v in rect])
        return user32.MonitorFromRect(ctypes.byref(r), 2)
    return user32.MonitorFromPoint(W.POINT(0, 0), 1)   # the primary one


def monitor_scale(hmonitor):
    try:
        shcore = ctypes.WinDLL('shcore')
        x, y = ctypes.c_uint(), ctypes.c_uint()
        if shcore.GetDpiForMonitor(W.HMONITOR(hmonitor), 0, ctypes.byref(x), ctypes.byref(y)) == 0 and x.value:
            return max(1.0, x.value / 96.0)
    except (OSError, AttributeError):
        pass
    return 1.0


def dpi_aware():
    try:
        user32.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4))   # per monitor v2
    except (OSError, AttributeError):
        try:
            ctypes.WinDLL('shcore').SetProcessDpiAwareness(2)
        except (OSError, AttributeError):
            pass


def mark_closed(file, snap):
    """The player closed the window: <file>.closed names the wait (progress.Feed opens no window again for it)."""
    try:
        Path(str(file) + '.closed').write_text(str((snap or {}).get('wait') or ''), encoding='utf-8')
    except OSError:
        pass


def keep_for(snap):
    """How long a failure or a word stays on screen (seconds; None: until the player closes it)."""
    keep = snap.get('keep_s')
    if keep is not None and not isinstance(keep, bool) and isinstance(keep, (int, float)) and keep <= 0:
        return None
    try:
        return float(keep or 900)
    except (TypeError, ValueError):
        return 900.0


def write_choice(file, folder):
    """The folder the player chose, for X4 Online's next start (launcher game.take_choice checks it and keeps it):
    <the window's folder>/game-choice.json. Only a folder name is written, nothing is started from it."""
    target = Path(file).with_name('game-choice.json')
    tmp = target.with_name(target.name + '.new')
    tmp.write_text(json.dumps({'folder': str(folder), 'at': round(time.time(), 1)}) + '\n', encoding='utf-8')
    os.replace(tmp, target)
    return target


BIF_RETURNONLYFSDIRS, BIF_NEWDIALOGSTYLE, BIF_NONEWFOLDERBUTTON = 0x0001, 0x0040, 0x0200
CHOOSE_TITLE = ('Choose the folder where X4: Foundations is installed: the folder that holds X4.exe '
                '(usually called "X4 Foundations").')


def choose_folder(owner=None):
    """Windows' folder dialog (owned by the window, so on top of it); the folder chosen, or None."""
    class BROWSEINFOW(ctypes.Structure):
        _fields_ = [('hwndOwner', W.HWND), ('pidlRoot', ctypes.c_void_p), ('pszDisplayName', W.LPWSTR),
                    ('lpszTitle', W.LPCWSTR), ('ulFlags', W.UINT), ('lpfn', ctypes.c_void_p), ('lParam', W.LPARAM),
                    ('iImage', ctypes.c_int)]
    shell32, ole32 = ctypes.WinDLL('shell32'), ctypes.WinDLL('ole32')
    shell32.SHBrowseForFolderW.argtypes = [ctypes.POINTER(BROWSEINFOW)]
    shell32.SHBrowseForFolderW.restype = ctypes.c_void_p
    shell32.SHGetPathFromIDListW.argtypes = [ctypes.c_void_p, W.LPWSTR]
    ole32.CoTaskMemFree.argtypes = [ctypes.c_void_p]
    ole32.OleInitialize(None)   # the new dialog style needs OLE on this thread
    name = ctypes.create_unicode_buffer(260)
    info = BROWSEINFOW(owner, None, ctypes.cast(name, W.LPWSTR), CHOOSE_TITLE,
                       BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE | BIF_NONEWFOLDERBUTTON, None, 0, 0)
    pidl = shell32.SHBrowseForFolderW(ctypes.byref(info))
    if not pidl:
        return None
    try:
        path = ctypes.create_unicode_buffer(1024)
        return path.value if shell32.SHGetPathFromIDListW(pidl, path) and path.value else None
    finally:
        ole32.CoTaskMemFree(pidl)


def press(snap, start=None):
    """The button of a word for the player: 'open' starts an installed shortcut (a .lnk) through Explorer, exactly as a
    click on that icon does (nothing else is ever started from the file's text). True when it was started."""
    target = str(((snap or {}).get('button') or {}).get('open') or '')
    if not target.lower().endswith('.lnk') or not Path(target).is_file():
        return False
    windows = os.environ.get('SystemRoot') or os.environ.get('windir') or 'C:\\Windows'
    try:
        import subprocess
        (start or subprocess.Popen)([str(Path(windows) / 'explorer.exe'), target])
    except OSError:
        return False
    return True


# ---- the window ----
class App:
    def __init__(self, file, owner, offscreen=False, shots=None, clock=time.time):
        self.file = Path(file)
        self.owner = int(owner or 0)
        self.offscreen = offscreen
        self.shots = Path(shots) if shots else None
        self.clock = clock
        self.snap = None
        self.mtime = None
        self.missing_since = None
        self.anim = 0
        self.shown = 0.0           # the bar as drawn: it eases towards the file's fraction, never back
        self.compact = False
        self.visible = False
        self.size = (0, 0)
        self.hwnd = None
        self.screen = None         # the last screen X4's window was on (whole rectangle)
        self.failed_at = None
        self.shot_stamp = None
        self.shot_count = 0
        self.exit_code = 3         # 0 only when the player closed it (the x): the launcher then leaves it closed
        self.proc = WNDPROC(self.wndproc)

    # the file
    def read(self):
        try:
            mtime = self.file.stat().st_mtime_ns
        except OSError:
            if self.missing_since is None:
                self.missing_since = self.clock()
            return
        self.missing_since = None
        if mtime == self.mtime:
            return
        try:
            snap = json.loads(self.file.read_text(encoding='utf-8'))
        except (OSError, ValueError):
            return
        self.mtime = mtime
        if isinstance(snap, dict):
            self.snap = snap

    def owner_alive(self, snap):
        """The process that started this window, or the one that writes the file now (the lobby after the icon's first
        stage), still runs. No owner known: alive."""
        owners = [pid for pid in (self.owner, snap.get('owner')) if pid]
        return not owners or any(process_alive(pid) for pid in owners)

    def decide(self):
        """(show, compact, quit) for the state now."""
        snap = self.snap
        if self.missing_since is not None and self.clock() - self.missing_since > STALE_GONE_S:
            return False, False, True
        if snap is None:
            return False, False, False
        if snap.get('state') in ('done', 'closed'):
            return False, False, True
        x4 = process_window(snap.get('x4_pid'))
        if x4 is not None:
            rects = monitor_rects(user32.MonitorFromWindow(x4, 2))
            if rects:
                self.screen = rects[0]
        if snap.get('state') == 'active' and not self.owner_alive(snap):
            if x4 is not None:
                return False, False, True   # the game may run: never over it
            self.snap = snap = lost_launcher(snap)
        if snap.get('state') in ('failed', 'info'):
            if self.failed_at is None:
                self.failed_at = self.clock()
            keep = keep_for(snap)
            if keep is not None and self.clock() - self.failed_at > keep:
                return False, False, True
            if snap.get('state') == 'info':   # a word for the player (the installer's end): large, whatever runs
                return True, False, False
        else:
            self.failed_at = None
        if not snap.get('show'):
            return False, False, False
        if x4 is not None and snap.get('hide_when_x4'):
            return False, False, False
        return True, x4 is not None, False

    def place(self, compact):
        snap = self.snap or {}
        rect = self.screen or snap.get('screen')
        hmon = monitor_of(rect)
        rects = monitor_rects(hmon)
        scale = monitor_scale(hmon)
        logical_w = COMPACT_WIDTH if compact else WIDTH
        logical_h = self.measure(compact, scale)
        w, h = int(logical_w * scale), int(logical_h * scale)
        if rects:
            (ml, mt, mr, mb), (wl, wt, wr, wb) = rects
        else:
            ml = mt = wl = wt = 0
            mr = wr = 1920
            mb = wb = 1080
        lane_shift = int((int(snap.get('lane') or 1) - 1) * 48 * scale)
        if compact:
            x, y = ml + (mr - ml - w) // 2, mt + int(18 * scale) + lane_shift
        else:
            x, y = wl + (wr - wl - w) // 2, wt + max(0, (wb - wt - h) // 2) + lane_shift
        if self.offscreen:
            x, y = -32000 + 10, -32000 + 10
        self.scale = scale
        return x, y, w, h

    def measure(self, compact, scale):
        probe = Surface(int((COMPACT_WIDTH if compact else WIDTH) * scale), int(1400 * scale))
        try:
            c = Canvas(probe.dc, scale)
            height = (paint_compact if compact else paint_large)(c, self.snap or {}, self.anim, self.shown)
            c.close()
            return height
        finally:
            probe.close()

    def update(self):
        if getattr(self, 'choosing', False):   # the folder dialog is open (its own loop runs this window's timer)
            return
        self.read()
        show, compact, done = self.decide()
        if done:
            user32.DestroyWindow(self.hwnd)
            return
        if not show:
            if self.visible:
                user32.ShowWindow(self.hwnd, SW_HIDE)
                self.visible = False
            return
        x, y, w, h = self.place(compact)
        if not self.visible or covered(self.hwnd):
            user32.SetWindowPos(self.hwnd, W.HWND(HWND_TOPMOST), x, y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW)
        else:   # on top already, or only under another launcher's progress window: no raise (they took turns, 13 Dec)
            user32.SetWindowPos(self.hwnd, None, x, y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_NOZORDER)
        if not self.visible:
            user32.ShowWindow(self.hwnd, SW_SHOWNOACTIVATE)
        self.visible, self.compact, self.size = True, compact, (w, h)
        user32.InvalidateRect(self.hwnd, None, False)

    def animate(self):
        target = float((self.snap or {}).get('fraction') or 0.0)
        if target > self.shown:
            self.shown = min(target, self.shown + max(0.004, (target - self.shown) * 0.25))

    def paint(self, hdc):
        w, h = self.size
        if not w or not h or self.snap is None:
            return
        surface = Surface(w, h)
        try:
            c = Canvas(surface.dc, self.scale)
            c.fill(0, 0, w / self.scale + 1, h / self.scale + 1, BG)
            (paint_compact if self.compact else paint_large)(c, self.snap, self.anim, self.shown)
            c.fill(0, h / self.scale - 1, w / self.scale + 1, 1, BORDER)
            c.close()
            gdi32.BitBlt(hdc, 0, 0, w, h, surface.dc, 0, 0, SRCCOPY)
        finally:
            surface.close()

    def shoot(self):
        """--shots: a picture of the window as it is on its (off-screen) place, at every new state."""
        snap = self.snap or {}
        stamp = (snap.get('step'), snap.get('state'), snap.get('detail'), self.compact, snap.get('stuck'))
        if self.shots is None or not self.visible or stamp == self.shot_stamp:
            return
        if self.shown + 0.02 < float(snap.get('fraction') or 0.0):
            return   # the bar is still easing in: the picture once it is there
        self.shot_stamp = stamp
        w, h = self.size
        surface = Surface(w, h)
        try:
            user32.PrintWindow(self.hwnd, surface.dc, PW_RENDERFULLCONTENT)
            self.shot_count += 1
            name = f"{self.shot_count:02d}-{snap.get('kind', 'wait')}-{snap.get('step', '')}{'-banner' if self.compact else ''}.png"
            write_png(self.shots / name, w, h, surface.pixels())
        finally:
            surface.close()

    def wndproc(self, hwnd, msg, wparam, lparam):
        if msg == WM_TIMER:
            self.anim += 1
            self.animate()
            if self.anim % READ_EVERY == 0:
                self.update()
            elif self.visible:
                user32.InvalidateRect(hwnd, None, False)
            if self.visible:
                self.shoot()
            return 0
        if msg == WM_PAINT:
            ps = PAINTSTRUCT()
            hdc = user32.BeginPaint(hwnd, ctypes.byref(ps))
            self.paint(hdc)
            user32.EndPaint(hwnd, ctypes.byref(ps))
            return 0
        if msg == WM_PRINTCLIENT:
            self.paint(W.HDC(wparam))
            return 0
        if msg == WM_ERASEBKGND:
            return 1
        if msg == WM_MOUSEACTIVATE:
            return MA_NOACTIVATE
        if msg == WM_LBUTTONUP:
            x, y = ctypes.c_short(lparam & 0xFFFF).value, ctypes.c_short((lparam >> 16) & 0xFFFF).value
            bx, by, bw, bh = close_box(COMPACT_WIDTH if self.compact else WIDTH, self.compact)
            s = getattr(self, 'scale', 1.0)
            if bx * s <= x <= (bx + bw) * s and by * s <= y <= (by + bh) * s:
                self.exit_code = 0   # closed by the player (the launcher does not open it again for this wait)
                mark_closed(self.file, self.snap)
                user32.DestroyWindow(hwnd)
                return 0
            box = button_box(self.snap or {}) if not self.compact else None
            if box and box[0] * s <= x <= (box[0] + box[2]) * s and box[1] * s <= y <= (box[1] + box[3]) * s:
                if press(self.snap):
                    self.exit_code = 0
                    user32.DestroyWindow(hwnd)
                return 0
            action = hit_button(self.snap or {}, x, y, s) if not self.compact else None
            if action and self.act(action):
                user32.DestroyWindow(hwnd)
            return 0
        if msg == WM_DESTROY:
            user32.PostQuitMessage(self.exit_code)
            return 0
        return user32.DefWindowProcW(hwnd, msg, wparam, lparam)

    def act(self, action, choose=None, start=None):
        """A failure's button: True when the window closes now. close: as the x. again: the installed X4 Online icon
        (press), which opens a window of its own. choose: Windows' folder dialog; the folder is written for the next
        start (write_choice), which then runs at once (again) and checks it."""
        snap = self.snap or {}
        if action == 'close':
            self.exit_code = 0
            mark_closed(self.file, snap)
            return True
        if action == 'again':
            if press({'button': {'open': snap.get('again')}}, start=start):
                self.exit_code = 0
                return True
            return False
        if action == 'choose':
            if getattr(self, 'choosing', False):
                return False
            self.choosing = True
            try:
                folder = (choose or choose_folder)(self.hwnd)
            finally:
                self.choosing = False
            if not folder:
                return False
            try:
                write_choice(self.file, folder)
            except OSError:
                return False
            self.exit_code = 0
            press({'button': {'open': snap.get('again')}}, start=start)   # the start again, with the folder
            return True
        return False

    def run(self):
        dpi_aware()
        instance = kernel32.GetModuleHandleW(None)
        cls = WNDCLASSEXW()
        cls.cbSize = ctypes.sizeof(WNDCLASSEXW)
        cls.lpfnWndProc = self.proc
        cls.hInstance = instance
        cls.hCursor = user32.LoadCursorW(None, ctypes.c_void_p(32512))
        cls.lpszClassName = 'X4OnlineProgress'
        user32.RegisterClassExW(ctypes.byref(cls))
        self.hwnd = user32.CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, 'X4OnlineProgress',
                                           'X4 Online', WS_POPUP, -32000, -32000, 10, 10, None, None, instance, None)
        if not self.hwnd:
            raise OSError(f'CreateWindowExW failed ({ctypes.get_last_error()})')
        try:   # Windows 11: rounded corners
            corner = ctypes.c_int(2)
            ctypes.WinDLL('dwmapi').DwmSetWindowAttribute(W.HWND(self.hwnd), 33, ctypes.byref(corner), 4)
        except (OSError, AttributeError):
            pass
        user32.SetTimer(self.hwnd, 1, POLL_MS, None)
        self.update()
        msg = W.MSG()
        while user32.GetMessageW(ctypes.byref(msg), None, 0, 0) > 0:
            user32.TranslateMessage(ctypes.byref(msg))
            user32.DispatchMessageW(ctypes.byref(msg))
        return int(msg.wParam)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('--file', required=True)
    parser.add_argument('--owner', type=int, default=0)
    parser.add_argument('--shot', help='one picture of the file\'s state, no window')
    parser.add_argument('--compact', action='store_true', help='--shot: the banner')
    parser.add_argument('--scale', type=float, default=1.0)
    parser.add_argument('--offscreen', action='store_true', help='the real window, off every screen (tests)')
    parser.add_argument('--shots', help='--offscreen: a picture at every new state into this folder')
    o = parser.parse_args(argv)
    if sys.platform != 'win32':
        return 2
    if o.shot:
        snap = json.loads(Path(o.file).read_text(encoding='utf-8'))
        width, height, pixels = render(snap, o.scale, o.compact)
        write_png(o.shot, width, height, pixels)
        return 0
    return App(o.file, o.owner, offscreen=o.offscreen, shots=o.shots).run()


if __name__ == '__main__':
    sys.exit(main())
