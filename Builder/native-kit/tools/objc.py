"""Read the unmodified ARMv6 image's ObjC2 metadata into a private C header."""
import argparse
import hashlib
import json
import struct
from pathlib import Path

BUILD = Path(__file__).resolve().parents[1] / 'build'
IMAGE_SHA256 = 'abc940acd56e2ec6a732802abbdc810034d11f8791758fc3e878de84584c72b4'


class Image:
    def __init__(self, path):
        self.data = path.read_bytes()
        if hashlib.sha256(self.data).hexdigest() != IMAGE_SHA256:
            raise ValueError('Unexpected Spore2 executable')
        self.segments, self.sections = [], {}
        pos = 28
        for _ in range(self.raw(16)):
            cmd, length = struct.unpack_from('<II', self.data, pos)
            if cmd == 1:
                vm, _, offset, size = struct.unpack_from('<4I', self.data, pos + 24)
                self.segments.append((vm, vm + size, offset))
                for i in range(self.raw(pos + 48)):
                    section = pos + 56 + i * 68
                    name = self.data[section:section + 16].rstrip(b'\0').decode()
                    self.sections[name] = struct.unpack_from('<II', self.data, section + 32)
            if cmd == 2:
                sym, _, strings = struct.unpack_from('<III', self.data, pos + 8)
            if cmd == 11:
                ext, count = struct.unpack_from('<II', self.data, pos + 64)
            pos += length
        self.external = {}
        for i in range(count):
            slot, flags = struct.unpack_from('<II', self.data, ext + 8 * i)
            name = self.rawstr(strings + self.raw(sym + 12 * (flags & 0xffffff)))
            if name.startswith('_OBJC_CLASS_$_'):
                if flags >> 24 != 12 or self.u(slot):
                    raise ValueError(f'Unexpected class relocation at {slot:#x}')
                self.external[slot] = name.split('$_', 1)[1]

    def raw(self, offset):
        return struct.unpack_from('<I', self.data, offset)[0]

    def rawstr(self, offset):
        return self.data[offset:self.data.index(0, offset)].decode()

    def file(self, addr):
        for lo, hi, off in self.segments:
            if lo <= addr < hi:
                return off + addr - lo
        raise ValueError(f'No data at {addr:#x}')

    def u(self, addr):
        return self.raw(self.file(addr))

    def string(self, slot):
        return self.rawstr(self.file(self.u(slot)))

    def slots(self, name):
        base, size = self.sections[name]
        return range(base, base + size, 4)

    def rows(self, slot, stride):
        table = self.u(slot)
        if table:
            if self.u(table) != stride:
                raise ValueError(f'Unexpected element size at {table:#x}')
            for i in range(self.u(table + 4)):
                yield table + 8 + stride * i

    def metadata(self):
        classes, ivars, methods, refs = [], [], [], []
        u = self.u
        names = {u(slot): self.string(u(u(slot) + 16) + 16)
                 for slot in self.slots('__objc_classlist')}

        def owner(slot):
            return names[u(slot)] if u(slot) else self.external[slot]

        def method_list(name, slot, is_class):
            base, size = self.sections['__text']
            for p in self.rows(slot, 12):
                imp = u(p + 8)
                if not base <= (imp & ~1) < base + size:
                    raise ValueError(f'Invalid implementation {imp:#x}')
                methods.append((name, self.string(p), self.string(p + 4), imp, is_class))

        # Categories are installed over the base dispatch table. Search from the front.
        for slot in reversed(self.slots('__objc_catlist')):
            cat = u(slot)
            for is_class in (0, 1):
                method_list(owner(cat + 4), cat + 8 + is_class * 4, is_class)
        for addr, name in names.items():
            meta, ro = u(addr), u(addr + 16)
            size = u(ro + 8)
            classes.append((name, owner(addr + 4), addr, meta, u(addr + 4), size))
            method_list(name, ro + 20, 0)
            method_list(name, u(meta + 16) + 20, 1)
            for p in self.rows(ro + 28, 20):
                offset, width = u(u(p)), u(p + 16)
                if offset + width > size:
                    raise ValueError(f'Invalid ivar in {name} at {p:#x}')
                ivars.append((name, self.string(p + 4), self.string(p + 8), offset, width, u(p)))
        for section in ('__objc_classrefs', '__objc_superrefs'):
            for slot in self.slots(section):
                refs.append((owner(slot), slot, u(slot)))
        return classes, methods, ivars, refs


def write(image, output):
    lines = ['/* Private build output. Original guest addresses, including Thumb IMP bits. */',
             '#pragma once', '#include <stdint.h>']
    specs = [('Class', 'classes', 'const char *name,*super_name; uint32_t addr,meta,super_addr,size;'),
             ('Method', 'methods', 'const char *owner,*sel,*types; uint32_t imp,is_class;'),
             ('Ivar', 'ivars', 'const char *owner,*name,*types; uint32_t offset,size,slot;'),
             ('Ref', 'refs', 'const char *name; uint32_t slot,addr;')]
    for (kind, table, fields), rows in zip(specs, image.metadata(), strict=True):
        lines += [f'typedef struct {{ {fields} }} Obj{kind};',
                  f'#define OBJC_{kind.upper()}_COUNT {len(rows)}u',
                  f'static const Obj{kind} objc_{table}[] = {{']
        for row in rows:
            lines.append('    {' + ', '.join(hex(v) if isinstance(v, int) else json.dumps(v)
                                             for v in row) + '},')
        lines.append('};')
        print(table, len(rows))
    output.write_text('\n'.join(lines) + '\n', encoding='ascii')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--image', type=Path, default=BUILD / 'Spore2')
    parser.add_argument('--output', type=Path, default=BUILD / 'objc.h')
    args = parser.parse_args()
    write(Image(args.image), args.output)
