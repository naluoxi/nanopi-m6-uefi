"""Exercise the production verifier against a signed release. No block devices."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

import m6fw as fw


def test(base, packet):
    data = fw.verify(base, packet)
    for pos in [0, 8, 12, 16, 20, 60, 92, 124, 156, 256, 512, 3072, len(packet)-1]:
        bad = bytearray(packet)
        bad[pos] ^= 1
        try:
            fw.verify(base, bytes(bad))
        except (ValueError, subprocess.CalledProcessError):
            print('rejected corruption at', pos)
        else:
            raise AssertionError(pos)
    for pos in (32768, fw.END):
        wrong = bytearray(base)
        wrong[pos] ^= 1
        try:
            fw.verify(wrong, packet)
        except ValueError:
            continue
        raise AssertionError('incompatible base')
    with tempfile.TemporaryFile() as disk:
        disk.write(base + b'guard')
        disk.flush()
        fw.commit(disk.fileno(), data)
        disk.seek(0)
        if disk.read() != base[:fw.START] + data + base[fw.END:] + b'guard':
            raise AssertionError('write escaped FIT')
        fw.commit(disk.fileno(), base[fw.START:fw.END])
        if os.pread(disk.fileno(), len(base), 0) != base:
            raise AssertionError('rollback')
    print('fixed-range update and rollback passed')


if __name__ == '__main__':
    test(*(Path(p).read_bytes() for p in sys.argv[1:]))
