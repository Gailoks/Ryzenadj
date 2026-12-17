import os, sys, time
from ctypes import *
from shutil import copyfile
from shutil import get_terminal_size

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
lib.get_table_ver.argtypes = [c_void_p]
lib.get_table_ver.restype = c_uint32
lib.get_table_size.argtypes = [c_void_p]
lib.get_table_size.restype = c_size_t
lib.get_table_values.restype = POINTER(c_float)
lib.get_table_values.argtypes = [c_void_p]
lib.refresh_table.argtypes = [c_void_p]
lib.refresh_table.restype = c_int


def read_snapshot():
    ry = lib.init_ryzenadj()
    if not ry:
        raise RuntimeError("RyzenAdj initialization failed (permissions, driver or SMU busy)")
    try:
        rc = lib.refresh_table(ry)
        if rc:
            raise RuntimeError(f"refresh_table returned {rc}")
        size = lib.get_table_size(ry)
        table = lib.get_table_values(ry)
        if not size or size % 4 or not table:
            raise RuntimeError("invalid PM table")
        return lib.get_table_ver(ry), table[:size // 4]
    finally:
        lib.cleanup_ryzenadj(ry)


def display(version, table):
    columns, lines = get_terminal_size()
    width = max(1, columns // 16)
    os.system('cls' if sys.platform == 'win32' else 'clear')
    print(f"PM table version: {version:08x}")
    visible = max(1, lines - 2) * width
    for index in range(0, min(visible, len(table)), width):
        print("\t".join(f"{i:3d}:{table[i]:8.2f}"
                        for i in range(index, min(len(table), index + width))))
    if len(table) > visible:
        print(f"{len(table) - visible:d} more entries ...")


if __name__ == "__main__":
    try:
        while True:
            try:
                display(*read_snapshot())
            except RuntimeError as exc:
                print(f"PM table unavailable: {exc}", file=sys.stderr)
            time.sleep(1)
    except KeyboardInterrupt:
        pass
