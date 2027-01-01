"""Windows payload checks shared by the packager and test download verifier."""
import struct


ARCHITECTURES = (("x64", "amd64", 0x8664), ("arm64", "arm64", 0xaa64))
LAUNCHER = "Open SupraLink Installer.cmd"
FILEOPS = "tools/gaugedeck-fileops"


def check_exe(data, machine, embedded):
    if len(data) < 64 or data[:2] != b"MZ":
        raise ValueError("Windows executable header missing")
    pe = struct.unpack_from("<I", data, 60)[0]
    if pe + 6 > len(data) or data[pe:pe+4] != b"PE\0\0" or struct.unpack_from("<H", data, pe+4)[0] != machine:
        raise ValueError("Incorrect Windows architecture")
    for name, contents in embedded.items():
        if not contents or contents not in data:
            raise ValueError(f"Windows executable is missing embedded {name}")
