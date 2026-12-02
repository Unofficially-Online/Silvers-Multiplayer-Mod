"""The Windows audio meter of a process (read only): the peak level of each audio session a process plays into, on
the default output device, as the mixer's own meter shows it (IAudioSessionManager2 -> IAudioSessionControl2 ->
IAudioMeterInformation). Nothing is changed: no volume, no mute (test clients stay muted by the PC's mute watcher;
the session meter reads the stream before the session's volume and mute, see peaks()).

    python tools/dev/audio_meter.py PID [PID ...]          # ten readings a second for five seconds

Used by tools/dev/render_parity.py for the levels of the same scripted sounds on two clients' X4."""
import sys
import time
from ctypes import HRESULT, POINTER, byref, c_float, c_int, c_uint, c_void_p
from ctypes.wintypes import BOOL, DWORD, LPCWSTR

try:
    import comtypes
    from comtypes import COMMETHOD, GUID, IUnknown
except ImportError:          # not Windows, or no comtypes: the meter answers nothing
    comtypes = None

if comtypes is not None:
    class IAudioMeterInformation(IUnknown):
        _iid_ = GUID('{C02216F6-8C67-4B5B-9D00-D008E73E0064}')
        _methods_ = [COMMETHOD([], HRESULT, 'GetPeakValue', (['out'], POINTER(c_float), 'peak')),
                     COMMETHOD([], HRESULT, 'GetMeteringChannelCount', (['out'], POINTER(c_uint), 'count')),
                     COMMETHOD([], HRESULT, 'GetChannelsPeakValues', (['in'], c_uint, 'count'), (['in'], POINTER(c_float), 'peaks')),
                     COMMETHOD([], HRESULT, 'QueryHardwareSupport', (['out'], POINTER(DWORD), 'mask'))]

    class IAudioSessionControl(IUnknown):
        _iid_ = GUID('{F4B1A599-7266-4319-A8CA-E70ACB11E8CD}')
        _methods_ = [COMMETHOD([], HRESULT, 'GetState', (['out'], POINTER(c_int), 'state')),
                     COMMETHOD([], HRESULT, 'GetDisplayName', (['out'], POINTER(c_void_p), 'name')),
                     COMMETHOD([], HRESULT, 'SetDisplayName', (['in'], LPCWSTR, 'name'), (['in'], POINTER(GUID), 'context')),
                     COMMETHOD([], HRESULT, 'GetIconPath', (['out'], POINTER(c_void_p), 'path')),
                     COMMETHOD([], HRESULT, 'SetIconPath', (['in'], LPCWSTR, 'path'), (['in'], POINTER(GUID), 'context')),
                     COMMETHOD([], HRESULT, 'GetGroupingParam', (['out'], POINTER(GUID), 'grouping')),
                     COMMETHOD([], HRESULT, 'SetGroupingParam', (['in'], POINTER(GUID), 'grouping'), (['in'], POINTER(GUID), 'context')),
                     COMMETHOD([], HRESULT, 'RegisterAudioSessionNotification', (['in'], c_void_p, 'events')),
                     COMMETHOD([], HRESULT, 'UnregisterAudioSessionNotification', (['in'], c_void_p, 'events'))]

    class IAudioSessionControl2(IAudioSessionControl):
        _iid_ = GUID('{BFB7FF88-7239-4FC9-8FA2-07C950BE9C6D}')
        _methods_ = [COMMETHOD([], HRESULT, 'GetSessionIdentifier', (['out'], POINTER(c_void_p), 'ident')),
                     COMMETHOD([], HRESULT, 'GetSessionInstanceIdentifier', (['out'], POINTER(c_void_p), 'ident')),
                     COMMETHOD([], HRESULT, 'GetProcessId', (['out'], POINTER(DWORD), 'pid')),
                     COMMETHOD([], HRESULT, 'IsSystemSoundsSession'),
                     COMMETHOD([], HRESULT, 'SetDuckingPreference', (['in'], BOOL, 'optout'))]

    class ISimpleAudioVolume(IUnknown):
        _iid_ = GUID('{87CE5498-68D6-44E5-9215-6DA47EF883D8}')
        _methods_ = [COMMETHOD([], HRESULT, 'SetMasterVolume', (['in'], c_float, 'level'), (['in'], POINTER(GUID), 'context')),
                     COMMETHOD([], HRESULT, 'GetMasterVolume', (['out'], POINTER(c_float), 'level')),
                     COMMETHOD([], HRESULT, 'SetMute', (['in'], BOOL, 'mute'), (['in'], POINTER(GUID), 'context')),
                     COMMETHOD([], HRESULT, 'GetMute', (['out'], POINTER(BOOL), 'mute'))]

    class IAudioSessionEnumerator(IUnknown):
        _iid_ = GUID('{E2F5BB11-0570-40CA-ACDD-3AA01277DEE8}')
        _methods_ = [COMMETHOD([], HRESULT, 'GetCount', (['out'], POINTER(c_int), 'count')),
                     COMMETHOD([], HRESULT, 'GetSession', (['in'], c_int, 'index'), (['out'], POINTER(POINTER(IAudioSessionControl)), 'session'))]

    class IAudioSessionManager2(IUnknown):
        _iid_ = GUID('{77AA99A0-1BD6-484F-8BC7-2C654C9A9B6F}')
        _methods_ = [COMMETHOD([], HRESULT, 'GetAudioSessionControl', (['in'], POINTER(GUID), 'guid'), (['in'], DWORD, 'flags'),
                               (['out'], POINTER(POINTER(IAudioSessionControl)), 'session')),
                     COMMETHOD([], HRESULT, 'GetSimpleAudioVolume', (['in'], POINTER(GUID), 'guid'), (['in'], DWORD, 'flags'),
                               (['out'], POINTER(c_void_p), 'volume')),
                     COMMETHOD([], HRESULT, 'GetSessionEnumerator', (['out'], POINTER(POINTER(IAudioSessionEnumerator)), 'sessions')),
                     COMMETHOD([], HRESULT, 'RegisterSessionNotification', (['in'], c_void_p, 'notify')),
                     COMMETHOD([], HRESULT, 'UnregisterSessionNotification', (['in'], c_void_p, 'notify')),
                     COMMETHOD([], HRESULT, 'RegisterDuckNotification', (['in'], LPCWSTR, 'ident'), (['in'], c_void_p, 'notify')),
                     COMMETHOD([], HRESULT, 'UnregisterDuckNotification', (['in'], c_void_p, 'notify'))]

    class IMMDevice(IUnknown):
        _iid_ = GUID('{D666063F-1587-4E43-81F1-B948E807363F}')
        _methods_ = [COMMETHOD([], HRESULT, 'Activate', (['in'], POINTER(GUID), 'iid'), (['in'], DWORD, 'clsctx'),
                               (['in'], c_void_p, 'params'), (['out'], POINTER(POINTER(IUnknown)), 'interface')),
                     COMMETHOD([], HRESULT, 'OpenPropertyStore', (['in'], DWORD, 'access'), (['out'], POINTER(c_void_p), 'store')),
                     COMMETHOD([], HRESULT, 'GetId', (['out'], POINTER(c_void_p), 'ident')),
                     COMMETHOD([], HRESULT, 'GetState', (['out'], POINTER(DWORD), 'state'))]

    class IMMDeviceEnumerator(IUnknown):
        _iid_ = GUID('{A95664D2-9614-4F35-A746-DE8DB63617E6}')
        _methods_ = [COMMETHOD([], HRESULT, 'EnumAudioEndpoints', (['in'], c_int, 'flow'), (['in'], DWORD, 'mask'),
                               (['out'], POINTER(c_void_p), 'devices')),
                     COMMETHOD([], HRESULT, 'GetDefaultAudioEndpoint', (['in'], c_int, 'flow'), (['in'], c_int, 'role'),
                               (['out'], POINTER(POINTER(IMMDevice)), 'device'))]

    CLSID_MMDeviceEnumerator = GUID('{BCDE0395-E52F-467C-8E3D-C4579291692E}')

E_RENDER, E_MULTIMEDIA, CLSCTX_ALL = 0, 1, 23


class Meter:
    """The sessions of the default output device, looked up again when a wanted process has none yet (X4 opens its
    audio a while after its start). One instance per thread (COM is initialised for the calling thread)."""

    def __init__(self):
        self.ok = comtypes is not None and sys.platform == 'win32'
        self.manager, self.found = None, {}
        if self.ok:
            comtypes.CoInitialize()
            enumerator = comtypes.CoCreateInstance(CLSID_MMDeviceEnumerator, IMMDeviceEnumerator, comtypes.CLSCTX_INPROC_SERVER)
            device = enumerator.GetDefaultAudioEndpoint(E_RENDER, E_MULTIMEDIA)
            self.manager = device.Activate(byref(IAudioSessionManager2._iid_), CLSCTX_ALL, None).QueryInterface(IAudioSessionManager2)

    def scan(self):
        """{pid: [(meter, volume)]} of every session of the device now."""
        out = {}
        sessions = self.manager.GetSessionEnumerator()
        for i in range(sessions.GetCount()):
            control = sessions.GetSession(i).QueryInterface(IAudioSessionControl2)
            try:
                pid = control.GetProcessId()
            except comtypes.COMError:       # the system sounds' session answers with an error code
                continue
            try:
                meter = control.QueryInterface(IAudioMeterInformation)
            except comtypes.COMError:
                continue
            try:
                volume = control.QueryInterface(ISimpleAudioVolume)
            except comtypes.COMError:       # a session without a volume of its own: its mute state is unknown
                volume = None
            out.setdefault(int(pid), []).append((meter, volume))
        return out

    def peaks(self, pids):
        """{pid: (peak 0..1 of its sessions, muted)}: the largest peak of the process's sessions since the last reading (the
        meter's own window). The session meter shows the stream before the session volume and mute are applied (checked on
        a muted test client: its meter moves with the game's sounds); a process without a session is left out."""
        if not self.ok:
            return {}
        if any(int(p) not in self.found for p in pids):
            self.found = self.scan()
        out = {}
        for pid in pids:
            items = self.found.get(int(pid))
            if not items:
                continue
            best, muted = 0.0, True
            for meter, volume in items:
                try:
                    best = max(best, float(meter.GetPeakValue()))
                    muted = muted and volume is not None and bool(volume.GetMute())
                except comtypes.COMError:
                    self.found.pop(int(pid), None)
                    break
            out[int(pid)] = (best, muted)
        return out


def main(argv):
    pids = [int(a) for a in argv]
    meter = Meter()
    if not meter.ok:
        raise SystemExit('no audio meter here (Windows with comtypes only)')
    for _ in range(50):
        print(time.strftime('%H:%M:%S'), ' '.join('%d=%.4f%s' % (p, v, ' (muted)' if m else '') for p, (v, m) in meter.peaks(pids).items()), flush=True)
        time.sleep(0.1)


if __name__ == '__main__':
    main(sys.argv[1:])
