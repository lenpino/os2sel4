"""Writes the test disk images without storing their zeros on the host.

The images of the suites are FAT16 volumes of 131 MB that are almost all
zeros. write_image writes the same bytes as Path.write_bytes, with the same
SHA-256, but leaves the blocks of zeros as holes of the host file, so an image
takes less than 1 MB of the host disk. The programs that read the image, QEMU
and VMware Fusion included, see zeros there. cp keeps the holes.
"""

import struct
import sys

BLOCK = 65536
F_PUNCHHOLE = 99    # fcntl of macOS, <sys/fcntl.h>


def punch(f, holes):
    """On APFS a seek past the end can still allocate the blocks: this frees them."""
    import fcntl
    for start, end in holes:
        try:
            # struct fpunchhole: fp_flags, reserved, fp_offset, fp_length
            fcntl.fcntl(f.fileno(), F_PUNCHHOLE, struct.pack("=IIqq", 0, 0, start, end - start))
        except OSError:
            return    # a file system without holes: the image is whole, only larger


def write_image(path, data):
    """Writes data in path, replacing what it held."""
    data = memoryview(data)
    zeros = bytes(BLOCK)
    holes = []
    with open(path, "wb") as f:
        for o in range(0, len(data), BLOCK):
            block = data[o:o + BLOCK]
            if block != zeros:
                f.seek(o)
                f.write(block)
            elif holes and holes[-1][1] == o:
                holes[-1][1] = o + BLOCK
            else:
                holes.append([o, o + BLOCK])
        f.truncate(len(data))
        f.flush()
        if sys.platform == "darwin":
            punch(f, holes)
