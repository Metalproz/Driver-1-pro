"""C209: pin a running game to one core + a CPU hog on it (c189_coldstart's laptop simulation) for other runner tests."""
import ctypes, subprocess, sys

HOG = r"""
import ctypes, sys, time
k = ctypes.WinDLL("kernel32"); k.GetCurrentProcess.restype = ctypes.c_void_p; h = ctypes.c_void_p(k.GetCurrentProcess())
k.SetProcessAffinityMask(h, ctypes.c_size_t(1 << int(sys.argv[1]))); k.SetPriorityClass(h, 0x8000)
on = float(sys.argv[2]) * 0.100
while True:
    t = time.perf_counter()
    while time.perf_counter() - t < on: pass
    time.sleep(max(0.0, 0.100 - on))
"""


def pin_and_hog(pid, core, load):
    K = ctypes.WinDLL("kernel32"); K.OpenProcess.restype = ctypes.c_void_p
    h = ctypes.c_void_p(K.OpenProcess(0x0200 | 0x0400, False, pid))
    K.SetProcessAffinityMask(h, ctypes.c_size_t(1 << core)); K.CloseHandle(h)
    return subprocess.Popen([sys.executable, "-c", HOG, str(core), str(load)])
