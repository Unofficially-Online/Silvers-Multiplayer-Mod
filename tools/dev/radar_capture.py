"""Radar icon measurement from pictures of one X4 test client's window (display side only; nothing in the game is read
or changed): a burst of PrintWindow pictures of the HUD radar's region, then every frame's icons (small blobs of the
icon colours inside the radar's disc) tracked from one picture to the next.

    py -3.12 tools/dev/radar_capture.py capture PID OUT.npz [--seconds 60] [--box FX0,FY0,FX1,FY1]
    py -3.12 tools/dev/radar_capture.py measure OUT.npz [--json]
    py -3.12 tools/dev/radar_capture.py frame OUT.npz INDEX PNG          (one picture, to check the box)
    py -3.12 tools/dev/radar_capture.py bars VIDEO [--json] [--csv OUT.csv]  (the hull/shield bars against the icons)

What `measure` reports, per second of pictures:
  appear / vanish   icons that have no icon within --gate px in the previous (next) picture: an icon that pops in or out
  blinks            an icon gone in one picture and back at its place within 6 pictures (out and in again)
  jitter            for an icon tracked over three pictures, |p(t+1) - 2 p(t) + p(t-1)| (px): zero for an icon that moves
                    evenly, large for one that jumps back and forth
  flips             tracked icons whose motion reverses (the dot product of two successive moves < 0, both > 1 px)
The pictures come at whatever rate PrintWindow allows (about 15 to 30 a second), not at the game's frame rate, so these are
counts for comparing two runs of the same scene, not the frames X4 drew.

The radar's region (--box, fractions of the client area) defaults to X4 9.00's HUD radar at the bottom centre of a 16:9
window. Icons: pixels of a saturated colour (red, green, blue, yellow, cyan, magenta: hostile, own, friendly, mission
markers) or bright white, grouped 8-connected, 2..400 px each; the radar's own grid lines are thin and grey and are left
out by the saturation and size rules."""
import argparse
import json
import sys
import time
from pathlib import Path

import numpy as np

DEFAULT_BOX = (0.32, 0.62, 0.68, 1.0)
RADAR_SUB = (0.26, 0.45, 0.74, 0.88)   # X4 9.00's HUD radar inside DEFAULT_BOX (16:9, the default UI scale)


def grab_setup(pid):
    import ctypes
    from ctypes import wintypes
    ctypes.windll.shcore.SetProcessDpiAwareness(2)
    user, gdi = ctypes.WinDLL('user32'), ctypes.WinDLL('gdi32')
    found = []

    @ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    def each(hwnd, _):
        owner = wintypes.DWORD(0)
        user.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        if owner.value == pid and user.IsWindowVisible(hwnd) and not user.GetWindow(hwnd, 4):
            found.append(hwnd)
        return True
    user.EnumWindows(each, 0)
    if not found:
        raise SystemExit(f'no window of process {pid}')
    hwnd = found[0]
    rect = wintypes.RECT()
    user.GetClientRect(hwnd, ctypes.byref(rect))
    width, height = rect.right - rect.left, rect.bottom - rect.top
    handle = ctypes.c_void_p
    user.GetDC.argtypes, user.GetDC.restype = [wintypes.HWND], handle
    user.ReleaseDC.argtypes = [wintypes.HWND, handle]
    user.PrintWindow.argtypes = [wintypes.HWND, handle, wintypes.UINT]
    gdi.CreateCompatibleDC.argtypes, gdi.CreateCompatibleDC.restype = [handle], handle
    gdi.CreateCompatibleBitmap.argtypes, gdi.CreateCompatibleBitmap.restype = [handle, ctypes.c_int, ctypes.c_int], handle
    gdi.SelectObject.argtypes, gdi.SelectObject.restype = [handle, handle], handle
    gdi.GetDIBits.argtypes = [handle, handle, wintypes.UINT, wintypes.UINT, ctypes.c_void_p, ctypes.c_void_p, wintypes.UINT]
    gdi.DeleteObject.argtypes, gdi.DeleteDC.argtypes = [handle], [handle]
    screen = user.GetDC(hwnd)
    dc = gdi.CreateCompatibleDC(screen)
    bitmap = gdi.CreateCompatibleBitmap(screen, width, height)
    gdi.SelectObject(dc, bitmap)

    class Header(ctypes.Structure):
        _fields_ = [('size', wintypes.DWORD), ('width', ctypes.c_long), ('height', ctypes.c_long), ('planes', wintypes.WORD),
                    ('bits', wintypes.WORD), ('compression', wintypes.DWORD), ('image', wintypes.DWORD),
                    ('xppm', ctypes.c_long), ('yppm', ctypes.c_long), ('used', wintypes.DWORD), ('important', wintypes.DWORD)]
    header = Header(ctypes.sizeof(Header), width, -height, 1, 32, 0, 0, 0, 0, 0, 0)
    buffer = (ctypes.c_ubyte * (width * height * 4))()

    def grab():
        user.PrintWindow(hwnd, dc, 3)          # PW_CLIENTONLY | PW_RENDERFULLCONTENT
        gdi.GetDIBits(dc, bitmap, 0, height, buffer, ctypes.byref(header), 0)
        return np.frombuffer(buffer, dtype=np.uint8).reshape(height, width, 4)[:, :, 2::-1]   # BGRA -> RGB

    def close():
        gdi.DeleteObject(bitmap)
        gdi.DeleteDC(dc)
        user.ReleaseDC(hwnd, screen)
    return grab, close, (width, height)


def capture(pid, out, seconds, box):
    grab, close, (width, height) = grab_setup(pid)
    x0, y0, x1, y1 = int(box[0] * width), int(box[1] * height), int(box[2] * width), int(box[3] * height)
    frames, stamps = [], []
    end = time.perf_counter() + seconds
    try:
        while time.perf_counter() < end:
            image = grab()
            stamps.append(time.perf_counter())
            frames.append(image[y0:y1, x0:x1].copy())
    finally:
        close()
    stamps = np.array(stamps) - stamps[0]
    np.savez_compressed(out, frames=np.stack(frames), t=stamps, box=np.array(box), size=np.array((width, height)))
    print(f'{len(frames)} pictures in {stamps[-1]:.1f} s ({len(frames) / max(stamps[-1], 1e-6):.1f}/s), '
          f'region {x1 - x0}x{y1 - y0} of {width}x{height}: {out}')


CLASSES = ('red', 'blue', 'other')
BLINK_PICTURES = 6   # about 0.2 s at 30 pictures a second
ICON_MIN_PX = 8      # an icon's triangle or square (the 2x2 marks where a height line meets the radar's plane are left out)


def icon_masks(rgb):
    """Per icon class, the pixels of that colour: red (hostile, also its darker obstructed shade), bright blue (X4's neutral
    and friendly triangles; the radar's own grid lines are thinner and are taken out by the opening in icons()), other
    (white, magenta, green: own ships, players, mission marks)."""
    rgb = rgb.astype(np.int16)
    r, g, b = rgb[:, :, 0], rgb[:, :, 1], rgb[:, :, 2]
    lo = rgb.min(axis=2)
    red = (r >= 100) & (r - np.maximum(g, b) >= 60)
    blue = (b >= 170) & (b - r >= 90) & ~red
    other = ((lo >= 170) | ((r >= 120) & (b >= 140) & (g <= 110)) | ((g >= 170) & (r <= 160) & (b <= 160) & (g - b >= 40))) & ~red & ~blue
    return {'red': red, 'blue': blue, 'other': other}


def disc(shape):
    """The radar's disc inside the region: an ellipse touching the region's sides (the HUD radar is drawn in perspective)."""
    h, w = shape
    yy, xx = np.mgrid[0:h, 0:w]
    return ((xx - w / 2) / (w / 2)) ** 2 + ((yy - h / 2) / (h / 2)) ** 2 <= 0.97


def icons(rgb, inside):
    """Per class: the centres of the icons (blobs that survive a 2x2 opening: a thin line does not; ICON_MIN_PX..80 px) and the
    class's raw pixels (for whether anything of that colour is left at a place)."""
    from scipy import ndimage
    out = {}
    for name, raw in icon_masks(rgb).items():
        raw = raw & inside
        mask = ndimage.binary_opening(raw, structure=np.ones((2, 2)))
        labels, n = ndimage.label(mask, structure=np.ones((3, 3)))
        keep = []
        if n:
            sizes = ndimage.sum(mask, labels, range(1, n + 1))
            keep = [i + 1 for i, size in enumerate(sizes) if ICON_MIN_PX <= size <= 80]
        out[name] = (np.array(ndimage.center_of_mass(mask, labels, keep)) if keep else np.zeros((0, 2)), raw)
    return out


def present(raw, point, radius=3):
    """Pixels of the class within radius px of point: the icon (or a part of it) is still drawn there."""
    r, c = int(round(point[0])), int(round(point[1]))
    window = raw[max(0, r - radius):r + radius + 1, max(0, c - radius):c + radius + 1]
    return int(window.sum()) >= 3


def nearest(a, b):
    """For every point of a: the index of the nearest point of b and its distance (inf without one)."""
    if not len(a) or not len(b):
        return np.full(len(a), -1), np.full(len(a), np.inf)
    d = np.linalg.norm(a[:, None, :] - b[None, :, :], axis=2)
    j = d.argmin(axis=1)
    return j, d[np.arange(len(a)), j]


def churn(frames, seconds, gate):
    """frames: per picture (points, raw pixels) of one class. An icon appears (vanishes) when no icon of its class is within
    gate px in the previous (next) picture AND no pixel of its colour is left at its place there (a blob that the
    colour rules split or merged for a picture is not counted); a blink is one that vanishes and is back at its place
    within BLINK_PICTURES pictures."""
    points = [f[0] for f in frames]
    appear = vanish = blinks = 0
    jitter, flips, tracked = [], 0, 0
    counts = [len(p) for p in points]
    for k in range(1, len(points)):
        _, d_back = nearest(points[k], points[k - 1])
        appear += sum(1 for i in np.nonzero(d_back > gate)[0] if not present(frames[k - 1][1], points[k][i]))
        _, d_fwd = nearest(points[k - 1], points[k])
        for i in np.nonzero(d_fwd > gate)[0]:
            here = points[k - 1][i]
            if present(frames[k][1], here):
                continue
            vanish += 1
            for j in range(k + 1, min(len(points), k + 1 + BLINK_PICTURES)):
                if present(frames[j][1], here, radius=int(gate) + 1):
                    blinks += 1
                    break
    for k in range(1, len(points) - 1):
        j_prev, d_prev = nearest(points[k], points[k - 1])
        j_next, d_next = nearest(points[k], points[k + 1])
        ok = (d_prev <= gate) & (d_next <= gate)
        for i in np.nonzero(ok)[0]:
            p0, p1, p2 = points[k - 1][j_prev[i]], points[k][i], points[k + 1][j_next[i]]
            jitter.append(float(np.linalg.norm(p2 - 2 * p1 + p0)))
            m1, m2 = p1 - p0, p2 - p1
            if np.linalg.norm(m1) > 1 and np.linalg.norm(m2) > 1 and float(np.dot(m1, m2)) < 0:
                flips += 1
            tracked += 1
    jit = np.array(jitter) if jitter else np.zeros(1)
    mean = float(np.mean(counts)) if counts else 0.0
    return {'icons_mean': round(mean, 1), 'icons_max': int(max(counts)) if counts else 0,
            'appear_per_s': round(appear / seconds, 2), 'vanish_per_s': round(vanish / seconds, 2),
            'blinks_per_s': round(blinks / seconds, 3), 'blinks_per_icon_min': round(60 * blinks / seconds / max(mean, 1e-6), 2),
            'tracked': tracked, 'jitter_mean_px': round(float(jit.mean()), 3), 'jitter_p90_px': round(float(np.percentile(jit, 90)), 3),
            'jitter_over_1px_share': round(float((jit > 1).mean()), 4), 'flips_per_s': round(flips / seconds, 2),
            'flip_share': round(flips / max(tracked, 1), 4)}


def measure(path, gate=4.0, sub=None):
    data = np.load(path)
    frames, t = data['frames'], data['t']
    sub = sub or RADAR_SUB
    if sub:   # the radar's own box inside the pictures (fractions of the picture)
        h, w = frames.shape[1:3]
        frames = frames[:, int(sub[1] * h):int(sub[3] * h), int(sub[0] * w):int(sub[2] * w)]
    inside = disc(frames.shape[1:3])
    per = [icons(f, inside) for f in frames]
    seconds = float(t[-1] - t[0]) if len(t) > 1 else 1.0
    out = {'pictures': len(frames), 'seconds': round(seconds, 1), 'rate': round(len(frames) / max(seconds, 1e-6), 1)}
    for name in CLASSES:
        out[name] = churn([p[name] for p in per], seconds, gate)
    return out


BAR_MIN_W, BAR_MAX_H = 5, 3   # a hull or shield bar: a short horizontal line, at least 5 px wide and at most 3 px high


def video_frames(path):
    """The frames of a recording (radarbars' -radar.mkv or the whole-window .mp4), as RGB arrays, by ffmpeg."""
    import subprocess
    probe = subprocess.run(['ffprobe', '-v', 'error', '-select_streams', 'v:0', '-show_entries', 'stream=width,height',
                            '-of', 'csv=p=0', str(path)], capture_output=True, text=True, check=True).stdout.split(',')
    w, h = int(probe[0]), int(probe[1])
    proc = subprocess.Popen(['ffmpeg', '-v', 'error', '-i', str(path), '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-'], stdout=subprocess.PIPE)
    size = w * h * 3
    while True:
        raw = proc.stdout.read(size)
        if len(raw) < size:
            break
        yield np.frombuffer(raw, dtype=np.uint8).reshape(h, w, 3)
    proc.wait()


def bar_and_icon_centres(rgb):
    """The centres of the bars (white or bright blue runs BAR_MIN_W+ px wide, BAR_MAX_H px high at most) and of the red icons."""
    from scipy import ndimage
    a = rgb.astype(np.int16)
    r, g, b = a[:, :, 0], a[:, :, 1], a[:, :, 2]
    white = (a.min(axis=2) >= 200)
    blue = (b >= 200) & (b - r >= 80) & (g >= 100)
    bars = []
    for mask in (white, blue):
        labels, n = ndimage.label(mask, structure=np.ones((3, 3)))
        for sl in ndimage.find_objects(labels):
            if sl is None:
                continue
            hh, ww = sl[0].stop - sl[0].start, sl[1].stop - sl[1].start
            if ww >= BAR_MIN_W and hh <= BAR_MAX_H:
                bars.append(((sl[1].start + sl[1].stop) / 2, (sl[0].start + sl[0].stop) / 2))
    red = icon_masks(rgb)['red']
    red = ndimage.binary_opening(red, structure=np.ones((2, 2)))
    labels, n = ndimage.label(red, structure=np.ones((3, 3)))
    icons_at = [((sl[1].start + sl[1].stop) / 2, (sl[0].start + sl[0].stop) / 2) for sl in ndimage.find_objects(labels)
                if sl is not None and (sl[0].stop - sl[0].start) * (sl[1].stop - sl[1].start) >= ICON_MIN_PX]
    return np.array(bars).reshape(-1, 2), np.array(icons_at).reshape(-1, 2)


def bars(path, csv=None):
    """Per frame: the bars' centroid minus the red icons' centroid (px). The bars fly as one group (the owner's pictures), so
    the offset's spread around its median is the drift; frames with no bar or no icon are left out."""
    rows = []
    for i, frame in enumerate(video_frames(path)):
        b, c = bar_and_icon_centres(frame)
        if len(b) and len(c):
            d = b.mean(axis=0) - c.mean(axis=0)
            rows.append((i, len(b), len(c), float(d[0]), float(d[1])))
    if csv:
        Path(csv).write_text('frame,bars,icons,dx,dy\n' + ''.join('%d,%d,%d,%.2f,%.2f\n' % r for r in rows))
    if not rows:
        return {'frames_with_both': 0}
    d = np.array([(r[3], r[4]) for r in rows])
    med = np.median(d, axis=0)
    dev = np.hypot(d[:, 0] - med[0], d[:, 1] - med[1])
    return {'frames_with_both': len(rows), 'bars_mean': round(float(np.mean([r[1] for r in rows])), 1),
            'offset_median_px': [round(float(med[0]), 1), round(float(med[1]), 1)],
            'drift_p50_px': round(float(np.percentile(dev, 50)), 2), 'drift_p90_px': round(float(np.percentile(dev, 90)), 2),
            'drift_max_px': round(float(dev.max()), 2)}


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest='command', required=True)
    c = sub.add_parser('capture')
    c.add_argument('pid', type=int)
    c.add_argument('out', type=Path)
    c.add_argument('--seconds', type=float, default=60)
    c.add_argument('--box', default=','.join(map(str, DEFAULT_BOX)))
    m = sub.add_parser('measure')
    m.add_argument('path', type=Path)
    m.add_argument('--gate', type=float, default=4.0, help='px: the farthest an icon moves between two pictures and is the same')
    m.add_argument('--json', action='store_true')
    m.add_argument('--sub', help='FX0,FY0,FX1,FY1: the radar inside the pictures (default: all of it)')
    bb = sub.add_parser('bars')
    bb.add_argument('path', type=Path)
    bb.add_argument('--json', action='store_true')
    bb.add_argument('--csv', type=Path)
    f = sub.add_parser('frame')
    f.add_argument('path', type=Path)
    f.add_argument('index', type=int)
    f.add_argument('png', type=Path)
    a = p.parse_args(argv)
    if a.command == 'capture':
        capture(a.pid, a.out, a.seconds, tuple(float(x) for x in a.box.split(',')))
    elif a.command == 'bars':
        result = bars(a.path, a.csv)
        print(json.dumps(result) if a.json else '\n'.join(f'{k:22} {v}' for k, v in result.items()))
    elif a.command == 'measure':
        result = measure(a.path, a.gate, tuple(float(x) for x in a.sub.split(',')) if a.sub else None)
        print(json.dumps(result) if a.json else '\n'.join(f'{k:22} {v}' for k, v in result.items()))
    else:
        from PIL import Image
        data = np.load(a.path)
        Image.fromarray(data['frames'][a.index]).save(a.png)
        print(a.png)
    return 0


if __name__ == '__main__':
    sys.exit(main())
