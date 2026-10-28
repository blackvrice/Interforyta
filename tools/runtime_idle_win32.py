"""Owned-process Win32 observations and focus anchor for R3; no global hooks or unrelated window actions."""
import ctypes as C
from ctypes import wintypes as W
import os
import json
import time


class MemoryCounters(C.Structure):
    _fields_ = [("cb", W.DWORD), ("PageFaultCount", W.DWORD),
        *[(name, C.c_size_t) for name in ("PeakWorkingSetSize", "WorkingSetSize", "QuotaPeakPagedPoolUsage",
            "QuotaPagedPoolUsage", "QuotaPeakNonPagedPoolUsage", "QuotaNonPagedPoolUsage", "PagefileUsage", "PeakPagefileUsage")]]


class Win32:
    focus_acquired=False
    def __init__(self):
        if os.name != "nt":
            raise RuntimeError("R3 native collector requires Windows")
        self.user = C.WinDLL("user32", use_last_error=True)
        self.kernel = C.WinDLL("kernel32", use_last_error=True)
        self.psapi = C.WinDLL("psapi", use_last_error=True)
        def bind(dll, name, arguments, result):
            fn = getattr(dll, name)
            fn.argtypes, fn.restype = arguments, result
            return fn
        self.owner = bind(self.user, "GetWindowThreadProcessId", [W.HWND, C.POINTER(W.DWORD)], W.DWORD)
        self.foreground = bind(self.user, "GetForegroundWindow", [], W.HWND)
        self.visible = bind(self.user, "IsWindowVisible", [W.HWND], W.BOOL)
        self.iconic = bind(self.user, "IsIconic", [W.HWND], W.BOOL)
        self.show = bind(self.user, "ShowWindow", [W.HWND, C.c_int], W.BOOL)
        self.activate = bind(self.user, "SetForegroundWindow", [W.HWND], W.BOOL)
        self.allow = bind(self.user, "AllowSetForegroundWindow", [W.DWORD], W.BOOL)
        self.destroy = bind(self.user, "DestroyWindow", [W.HWND], W.BOOL)
        self.post = bind(self.user, "PostMessageW", [W.HWND, W.UINT, W.WPARAM, W.LPARAM], W.BOOL)
        self.peek = bind(self.user, "PeekMessageW", [C.POINTER(W.MSG), W.HWND, W.UINT, W.UINT, W.UINT], W.BOOL)
        self.translate = bind(self.user, "TranslateMessage", [C.POINTER(W.MSG)], W.BOOL)
        self.dispatch = bind(self.user, "DispatchMessageW", [C.POINTER(W.MSG)], W.LPARAM)
        self.client_rect = bind(self.user, "GetClientRect", [W.HWND, C.POINTER(W.RECT)], W.BOOL)
        self.rect = bind(self.user, "GetWindowRect", [W.HWND, C.POINTER(W.RECT)], W.BOOL)
        self.position = bind(self.user, "SetWindowPos", [W.HWND, W.HWND, C.c_int, C.c_int, C.c_int, C.c_int, W.UINT], W.BOOL)
        self.enum_callback = C.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)
        self.enum = bind(self.user, "EnumWindows", [self.enum_callback, W.LPARAM], W.BOOL)
        self.create = bind(self.user, "CreateWindowExW", [W.DWORD, W.LPCWSTR, W.LPCWSTR, W.DWORD,
            C.c_int, C.c_int, C.c_int, C.c_int, W.HWND, W.HMENU, W.HINSTANCE, W.LPVOID], W.HWND)
        self.metrics = bind(self.user, "GetSystemMetrics", [C.c_int], C.c_int)
        self.open_process = bind(self.kernel, "OpenProcess", [W.DWORD, W.BOOL, W.DWORD], W.HANDLE)
        self.close_handle = bind(self.kernel, "CloseHandle", [W.HANDLE], W.BOOL)
        self.process_times = bind(self.kernel, "GetProcessTimes", [W.HANDLE, *([C.POINTER(W.FILETIME)] * 4)], W.BOOL)
        self.memory = bind(self.psapi, "GetProcessMemoryInfo", [W.HANDLE, C.POINTER(MemoryCounters), W.DWORD], W.BOOL)
        self.cpu_count = bind(self.kernel, "GetActiveProcessorCount", [W.WORD], W.DWORD)

    def window_owner(self, hwnd):
        pid = W.DWORD()
        thread = self.owner(hwnd, C.byref(pid))
        return pid.value, thread

    def require_owned(self, hwnd, pid):
        if not hwnd or self.window_owner(hwnd)[0] != pid:
            raise ValueError("R3 action requires the declared process's window")

    def find_window(self, pid):
        found = []
        @self.enum_callback
        def visit(hwnd, _):
            rect = W.RECT()
            if self.window_owner(hwnd)[0] == pid and self.visible(hwnd) and self.client_rect(hwnd, C.byref(rect)) and rect.right >= 640 and rect.bottom >= 500:
                found.append(hwnd)
            return True
        self.enum(visit, 0)
        if len(found) != 1:
            raise ValueError("Exactly one owned visible benchmark window required")
        return found[0]

    def anchor(self):
        self.anchor_clicked=False
        hwnd = self.create(0, "STATIC", "GraphicsUI R3 focus anchor", 0x00CF0100,
            max(0, self.metrics(0)-350), max(0, self.metrics(1)-170), 330, 140, None, None, None, None)
        if not hwnd:
            raise C.WinError(C.get_last_error())
        self.show(hwnd, 4)
        self.anchor_handle=hwnd
        return hwnd

    def pump(self):
        msg = W.MSG()
        while self.peek(C.byref(msg), None, 0, 0, 1):
            if msg.hWnd==getattr(self,"anchor_handle",None) and msg.message==0x0202:
                self.anchor_clicked=True
            self.translate(C.byref(msg))
            self.dispatch(C.byref(msg))

    def acquire_anchor(self, hwnd):
        self.require_owned(hwnd,os.getpid())
        start=time.perf_counter()
        if Win32.focus_acquired:
            self.activate(hwnd)
            self.pump()
            if self.foreground()==hwnd:return dict(input_gate=False,elapsed_s=time.perf_counter()-start)
        Win32.focus_acquired=False
        print(json.dumps({"focus_input_required":True,"window":"GraphicsUI R3 focus anchor"}),flush=True)
        deadline=start+90
        while time.perf_counter()<deadline:
            self.pump()
            if self.anchor_clicked and self.foreground()==hwnd:
                Win32.focus_acquired=True
                return dict(input_gate=True,elapsed_s=time.perf_counter()-start)
            time.sleep(0.05)
        raise ValueError("R3 controller normal input focus was not established")

    def state(self, hwnd, pid, anchor):
        owner, thread = self.window_owner(hwnd)
        front = self.foreground()
        return dict(owned=owner == pid, thread=thread, visible=bool(self.visible(hwnd)),
            minimized=bool(self.iconic(hwnd)), foreground="target" if front == hwnd else "anchor" if front == anchor else "other")

    def transition(self, hwnd, pid, anchor, state, matches):
        self.require_owned(hwnd, pid)
        self.require_owned(anchor, os.getpid())
        history = []
        started = time.perf_counter()
        deadline = started + 5
        stable_since = None
        attempts = 0
        next_request = started
        while time.perf_counter() < deadline:
            self.pump()
            actual = self.state(hwnd, pid, anchor)
            now = time.perf_counter()
            actual.update(elapsed_s=now-started, activation_requested=False)
            if not matches(state, actual) and attempts < 3 and now >= next_request:
                self.show(hwnd, 6 if state == "minimized" else 9)
                if state == "foreground":
                    self.allow(pid)
                    self.activate(hwnd)
                else:
                    self.show(anchor, 5)
                    self.activate(anchor)
                attempts += 1
                next_request = now + 0.25
                actual["activation_requested"] = True
            history.append(actual)
            if matches(state, actual):
                if stable_since is None:
                    stable_since = now
                if now-stable_since >= 1:
                    return history
            else:
                stable_since = None
            time.sleep(0.05)
        return history

    def process_handle(self, pid):
        handle = self.open_process(0x1000, False, pid)
        if not handle:
            raise C.WinError(C.get_last_error())
        return handle

    def resources(self, handle):
        times = [W.FILETIME() for _ in range(4)]
        if not self.process_times(handle, *(C.byref(t) for t in times)):
            raise C.WinError(C.get_last_error())
        memory = MemoryCounters()
        memory.cb = C.sizeof(memory)
        if not self.memory(handle, C.byref(memory), memory.cb):
            raise C.WinError(C.get_last_error())
        value = lambda t: (t.dwHighDateTime << 32) | t.dwLowDateTime
        return dict(kernel_100ns=value(times[2]), user_100ns=value(times[3]),
            working_set_bytes=memory.WorkingSetSize, lifetime_peak_working_set_bytes=memory.PeakWorkingSetSize)

    def window_rect(self, hwnd):
        value = W.RECT()
        if not self.rect(hwnd, C.byref(value)):
            raise C.WinError(C.get_last_error())
        return [value.left, value.top, value.right, value.bottom]
