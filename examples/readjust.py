"""One-shot API example for Hawk Point table 0x004C0009: lower Fast PPT."""

from argparse import ArgumentParser
import math
import os, sys
from ctypes import *
from shutil import copyfile

lib_path = os.path.dirname(os.path.abspath(__file__))
os.chdir(lib_path)

if sys.platform == 'win32' or sys.platform == 'cygwin':
    try:
        os.add_dll_directory(lib_path)
    except AttributeError:
        pass #not needed for old python version

    winring0_driver_file_path = os.path.join(os.path.dirname(os.path.abspath(sys.executable)), 'WinRing0x64.sys')
    if not os.path.isfile(winring0_driver_file_path):
        copyfile(os.path.join(lib_path, 'WinRing0x64.sys'), winring0_driver_file_path)

    lib = cdll.LoadLibrary('libryzenadj')
else:
    lib = cdll.LoadLibrary('libryzenadj.so')

# define ctype mappings for types which can not be mapped automatically
lib.init_ryzenadj.restype = c_void_p
lib.cleanup_ryzenadj.argtypes = [c_void_p]
lib.cleanup_ryzenadj.restype = None
lib.refresh_table.argtypes = [c_void_p]
lib.refresh_table.restype = c_int
lib.get_fast_limit.restype = c_float
lib.get_fast_limit.argtypes = [c_void_p]
lib.get_table_ver.argtypes = [c_void_p]
lib.get_table_ver.restype = c_uint32
lib.set_fast_limit.argtypes = [c_void_p, c_uint32]
lib.set_fast_limit.restype = c_int

def read_limit(ry):
    rc = lib.refresh_table(ry)
    if rc:
        raise RuntimeError(f"refresh_table returned {rc}")
    if lib.get_table_ver(ry) != 0x004C0009:
        raise RuntimeError("unsupported PM table for this example")
    value = lib.get_fast_limit(ry)
    if not math.isfinite(value) or value <= 0:
        raise RuntimeError("Fast PPT is unavailable for this CPU/table")
    return value


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("fast_limit_mw", type=int, help="requested ceiling in milliwatts")
    raw = parser.parse_args().fast_limit_mw
    if not 0 < raw <= 0xffffffff:
        parser.error("the Fast PPT ceiling must be a positive 32-bit integer")
    target = raw / 1000
    encoded = {c_float(target).value, c_float(c_float(raw).value * c_float(0.001).value).value}
    ry = lib.init_ryzenadj()
    if not ry:
        raise RuntimeError("RyzenAdj initialization failed (permissions, driver or SMU busy)")
    try:
        before = read_limit(ry)
        if before <= target or before in encoded:
            print(f"Fast PPT already at or below {target:g} W ({before:g} W)")
            return
        rc = lib.set_fast_limit(ry, raw)
        if rc:
            raise RuntimeError(f"set_fast_limit returned {rc}")
        after = read_limit(ry)
        if after not in encoded:
            raise RuntimeError(f"requested {target:g} W but read {after:g} W")
        print(f"Fast PPT changed from {before:g} W to {after:g} W")
    finally:
        lib.cleanup_ryzenadj(ry)


if __name__ == "__main__":
    try:
        main()
    except RuntimeError as exc:
        sys.exit(str(exc))
