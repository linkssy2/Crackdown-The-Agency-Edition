"""Stream RAR members from the bundled libarchive reader. Never extract by name."""
import ctypes as c
from contextlib import nullcontext
from functools import lru_cache
import os
from pathlib import Path
import stat


@lru_cache(maxsize=1)
def library():
    here = Path(__file__).resolve().parent
    windows = os.name == "nt"
    folder = here
    if here.name == "launcher":  # Source checkout
        folder = here.parent / "out/build" / ("rar-windows/bin/Release" if windows else "rar-linux/libarchive")
    path = folder / ("archive.dll" if windows else "libarchive.so")
    if here.name != "launcher" and path.resolve() != path:
        raise ValueError("Refusing a redirected RAR library.")
    lib = c.CDLL(str(path))
    ptr = c.c_void_p

    def bind(name, result, *args):
        function = getattr(lib, "archive_" + name)
        function.restype = result
        function.argtypes = args

    bind("read_new", ptr)
    bind("read_free", c.c_int, ptr)
    bind("read_support_format_rar", c.c_int, ptr)
    bind("read_support_format_rar5", c.c_int, ptr)
    bind("read_open_filename_w", c.c_int, ptr, c.c_wchar_p, c.c_size_t)
    bind("read_next_header", c.c_int, ptr, c.POINTER(ptr))
    bind("entry_pathname_w", c.c_wchar_p, ptr)
    bind("entry_size", c.c_int64, ptr)
    bind("entry_filetype", c.c_uint, ptr)
    bind("entry_is_encrypted", c.c_int, ptr)
    bind("entry_hardlink", ptr, ptr)
    bind("read_data", c.c_ssize_t, ptr, ptr, c.c_size_t)
    return lib


class MemberStream:
    def __init__(self, lib, reader):
        self.lib = lib
        self.reader = reader
        self.buffer = c.create_string_buffer(1 << 20)

    def read(self, size):
        count = self.lib.archive_read_data(self.reader, self.buffer, min(size, len(self.buffer)))
        if count < 0:
            raise ValueError("Invalid or unsupported RAR member.")
        return self.buffer[:count]


def rar_entries(path):
    lib = library()
    reader = lib.archive_read_new()
    if not reader:
        raise ValueError("Could not initialize RAR reader.")
    try:
        if (lib.archive_read_support_format_rar(reader) or lib.archive_read_support_format_rar5(reader) or
                lib.archive_read_open_filename_w(reader, str(path), 131072)):
            raise ValueError(f"Cannot open RAR archive {path}")
        entry = c.c_void_p()
        stream = MemberStream(lib, reader)
        while True:
            status = lib.archive_read_next_header(reader, c.byref(entry))
            if status == 1:  # ARCHIVE_EOF
                return
            if status != 0:
                raise ValueError(f"Invalid or unsupported RAR archive {path}")
            name = lib.archive_entry_pathname_w(entry)
            regular = (stat.S_ISREG(lib.archive_entry_filetype(entry)) and
                       not lib.archive_entry_is_encrypted(entry) and not lib.archive_entry_hardlink(entry))
            # A RAR is sequential. Consume the current entry before advancing to the next.
            yield name or "", lib.archive_entry_size(entry), regular, lambda: nullcontext(stream)
    finally:
        lib.archive_read_free(reader)
