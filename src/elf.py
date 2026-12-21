"""Read the decrypted game ELFs by RVA (patch addresses are p_vaddr)."""
import os, struct


class Elf:
    def __init__(self, path):
        with open(path, 'rb') as f:
            self.b = f.read()
        phoff = struct.unpack_from('<Q', self.b, 32)[0]
        n = struct.unpack_from('<H', self.b, 56)[0]
        self.seg = []
        for i in range(n):
            t, flags, off, va, _, fsz, msz, _ = struct.unpack_from('<IIQQQQQQ', self.b, phoff + 56 * i)
            if t == 1 or t == 0x61000010:
                self.seg.append((va, off, fsz, msz, flags, t))

    def off(self, va):
        for v, off, fsz, *_ in self.seg:
            if v <= va < v + fsz:
                return off + va - v

    def rd(self, va, n):
        o = self.off(va)
        if o is None:
            return bytes(n)          # bss / beyond file: zero
        return self.b[o:o + n]
