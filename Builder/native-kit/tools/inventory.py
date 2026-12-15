"""Inventory the local, hash-pinned iOS input without extracting game files."""
import argparse
from collections import Counter, defaultdict
import hashlib
import json
from pathlib import Path
import plistlib
import re
import struct
from zipfile import ZipFile


ROOT = Path(__file__).resolve().parents[1]
IPA_HASH = "1d2e54ecc5a109ab98ba1231558b939511bf9915d43c18200d2dc8be7721c21a"
APP = "Payload/Spore2.app/"


def check(ok, context):
    if not ok:
        raise ValueError(context)


def cstr(raw):
    return raw.partition(b"\0")[0].decode("utf-8")


def unpack(raw, offset, fmt):
    return struct.unpack_from("<" + fmt, raw, offset)


def word(raw, offset=0):
    return unpack(raw, offset, "I")[0]


def stub_calls(raw, text, code, bindings):
    """Thumb-1 BLX immediate candidates, including potential literals in N_FUN."""
    stubs = {b["address"]: b for b in bindings if b["kind"] == "stub"}
    for e in code:
        if e["mode"] != "thumb":
            continue
        for va in range(e["address"], e["address"] + e["size"] - 2, 2):
            hi, lo = unpack(raw, va - text["address"] + text["offset"], "HH")
            if hi & 0xf800 != 0xf000 or lo & 0xf801 != 0xe800:
                continue
            disp = ((hi & 0x7ff) << 12) | ((lo & 0x7ff) << 1)
            if disp & 0x400000:
                disp -= 0x800000
            target = ((va + 4) & ~3) + disp
            if target in stubs:
                yield dict(caller=e["address"], site=va, stub=target, name=stubs[target]["name"])


def timer_constants(raw, segments, bindings, calls):
    """Read reviewed literal pools and double-check their selector and call-site identities."""
    def offset(va):
        s = next(s for s in segments if s["address"] <= va < s["address"] + s["file_size"])
        return s["offset"] + va - s["address"]

    def literal(va):
        return word(raw, offset(va))

    def selector(va):
        start = offset(literal(literal(va)))
        return raw[start:raw.index(0, start)].decode("ascii")

    symbols = {e["address"]: e["name"] for e in bindings}
    sites = {c["site"]: c["name"] for c in calls}
    check(sites[0x54a54] == sites[0x54a70] == "_objc_msgSend", "Timer messages")
    check(symbols[literal(0x54b40)] == "_OBJC_CLASS_$_NSTimer", "Timer class")
    check(selector(0x54b44) == "scheduledTimerWithTimeInterval:target:selector:userInfo:repeats:", "NSTimer")
    check(selector(0x54b3c) == "Core_Main_UpdateTimer", "Timer target")
    check(symbols[literal(0x54b54)] == "_OBJC_CLASS_$_UIAccelerometer", "Accelerometer class")
    check(selector(0x54b58) == "setUpdateInterval:", "Accelerometer interval")
    check(sites[0x54b80] == "_CFAbsoluteTimeGetCurrent", "Clock source")
    interval, = unpack(raw, offset(0x54b48), "d")
    sensor, = struct.unpack("<d", struct.pack("<II", literal(0x54b60), literal(0x54b5c)))
    return dict(requested_interval_s=interval, nominal_hz=1/interval, max_delta_us=literal(0x3dcec),
                accelerometer_interval_s=sensor, source="static", timing_measured=False)


def macho(raw):
    magic, cpu, subtype, filetype, ncmds, cmdsize, flags = unpack(raw, 0, "7I")
    check((magic, cpu, subtype, filetype) == (0xfeedface, 12, 6, 2), "Expected thin armv6 MH_EXECUTE")
    segments, sections, dylibs = [], [], []
    entry = cryptid = None
    cursor = 28
    for _ in range(ncmds):
        cmd, size = unpack(raw, cursor, "II")
        p = cursor + 8
        if cmd == 1:
            seg, va, vs, off, length, maxprot, prot, count, _ = unpack(raw, p, "16s8I")
            check(off + length <= len(raw) and length <= vs, cstr(seg))
            segments.append(dict(name=cstr(seg), address=va, size=vs, offset=off,
                                 file_size=length, prot=prot, max_prot=maxprot))
            for j in range(count):
                s = unpack(raw, p + 48 + j * 68, "16s16s9I")
                check(s[1] == seg and va <= s[2] <= s[2] + s[3] <= va + vs, s[:2])
                check(s[6:8] == (0, 0), "Unexpected section relocations")
                sections.append(dict(index=len(sections) + 1, name=cstr(s[0]), segment=cstr(seg),
                                     address=s[2], size=s[3], offset=s[4], align_log2=s[5],
                                     reloff=s[6], nreloc=s[7], flags=s[8], reserved1=s[9], reserved2=s[10]))
        elif cmd == 2:
            symoff, nsyms, stroff, strlen = unpack(raw, p, "4I")
        elif cmd == 11:
            (_, _, _, _, first_undef, nundef, _, _, _, _, _, _, indirect, nindirect,
             extrel, nextrel, _, nlocrel) = unpack(raw, p, "18I")
        elif cmd == 5:
            check(unpack(raw, p, "II") == (1, 17), "LC_UNIXTHREAD")
            entry = word(raw, p + 8 + 15 * 4)
        elif cmd in (12, 0x80000018):
            path = cstr(raw[cursor + word(raw, p):cursor + size])
            dylibs.append(dict(path=path, weak=cmd != 12, ordinal=len(dylibs) + 1))
        elif cmd == 0x21:
            cryptid = word(raw, p + 8)
        cursor += size
    check(cursor == 28 + cmdsize and cryptid == 0 and entry and not nlocrel, "Unknown load commands or protected data")
    table = raw[stroff:stroff + strlen]
    imports, data, code, fun_sizes = {}, [], [], {}
    start = None
    for i in range(nsyms):
        ix, t, sect, desc, va = unpack(raw, symoff + 12 * i, "IBBHI")
        if t & 0xe0:  # STABS metadata, including N_FUN pairs separated by optional line records
            if t == 0x24:
                if sect:
                    check(start is None, "Nested N_FUN")
                    start = va
                else:
                    check(start is not None and start not in fun_sizes, "Invalid N_FUN pair")
                    fun_sizes[start] = va
                    start = None
            continue
        name = table[ix:table.index(0, ix)].decode("utf-8")
        if first_undef <= i < first_undef + nundef:
            ordinal = desc >> 8
            check(1 <= ordinal <= len(dylibs), name)
            imports[i] = dict(index=i, name=name, library=dylibs[ordinal - 1]["path"].split("/")[-1],
                              ordinal=ordinal, weak=bool(desc & 0x40))
        elif t & 0xe == 0xe:
            section = sections[sect - 1]
            if section["name"] == "__text":
                code.append(dict(address=va, name=name, mode="thumb" if desc & 8 else "arm",
                                 size=fun_sizes.get(va)))
            else:
                data.append(dict(address=va, name=name, section=sect))
    code.sort(key=lambda e: e["address"])
    data.sort(key=lambda e: e["address"])
    check(len(code) == len({e["address"] for e in code}) == 3103, "Unexpected symbol aliases")
    check(set(fun_sizes) == {e["address"] for e in code if e["mode"] == "thumb"}, "N_FUN mismatch")
    for e, following in zip(code, code[1:]):
        check(e["address"] + (e["size"] or 0) <= following["address"], e["name"])
    bindings, locals_, initializers = [], [], []
    kinds = {6: "nonlazy", 7: "lazy", 8: "stub"}
    for s in sections:
        typ = s["flags"] & 255
        if typ == 9:
            initializers.extend(unpack(raw, s["offset"], f'{s["size"] // 4}I'))
        if typ not in kinds:
            continue
        width = s["reserved2"] if typ == 8 else 4
        for delta in range(0, s["size"], width):
            slot = s["reserved1"] + delta // width
            check(slot < nindirect, slot)
            symbol = word(raw, indirect + 4 * slot)
            va, fo = s["address"] + delta, s["offset"] + delta
            if symbol not in imports:
                check(typ == 6, "Unexpected local stub")
                locals_.append(dict(address=va, value=word(raw, fo), index=symbol))
                continue
            binding = dict(address=va, kind=kinds[typ], **imports[symbol])
            if typ == 8:
                check(unpack(raw, fo, "II") == (0xe59fc000, 0xe59cf000), "Unexpected ARM stub")
                binding.update(mode="arm", pointer=word(raw, fo + 8))
            bindings.append(binding)
    lazy = {b["address"]: b["index"] for b in bindings if b["kind"] == "lazy"}
    check(all(lazy[b["pointer"]] == b["index"] for b in bindings if b["kind"] == "stub"), "Stub to lazy mismatch")
    # Fixed-address image. External ARM_RELOC_VANILLA records carry VAs, not file offsets.
    for j in range(nextrel):
        va, info = unpack(raw, extrel + j * 8, "II")
        check(info >> 24 == 0x0c, "Expected absolute external 32-bit ARM_RELOC_VANILLA")
        s = next(s for s in sections if s["address"] <= va and va + 4 <= s["address"] + s["size"])
        addend = word(raw, va - s["address"] + s["offset"])
        bindings.append(dict(address=va, kind="external", addend=addend, **imports[info & 0xffffff]))
    check(set(imports) == {b["index"] for b in bindings}, "Unmapped imports")
    check(set(initializers) <= {e["address"] | (e["mode"] == "thumb") for e in code}, "Unresolved init")
    text = next(s for s in sections if s["name"] == "__text")
    calls = list(stub_calls(raw, text, code, bindings))
    return dict(sha256=hashlib.sha256(raw).hexdigest(), size=len(raw), arch="armv6", cryptid=cryptid,
                flags=flags, entry=entry, segments=segments, sections=sections, libraries=dylibs,
                symbol_count=nsyms, code=code, data=data, imports=list(imports.values()), bindings=bindings,
                local_indirect=locals_, local_relocations=nlocrel, external_relocations=nextrel,
                initializers=initializers, thumb_blx_candidates=calls,
                timer=timer_constants(raw, segments, bindings, calls))


def inspect_texture(blob, expected):
    """Count bytes implied by Core_UncompressData packets. Never materialize pixels."""
    if not blob.startswith(bytes.fromhex("59cc0ba92ce99d24")):
        check(len(blob) == expected, ("texture length", len(blob), expected))
        return "raw"
    check(word(blob, 8) == expected, "RLE header")
    pos, decoded = 12, 0
    while pos < len(blob):
        check(pos + 2 <= len(blob), "RLE packet")
        run, value = blob[pos], blob[pos + 1]
        decoded += run or value
        pos += 2 if run else 2 + value
    check(pos == len(blob) and decoded == expected, ("RLE length", pos, len(blob), decoded, expected))
    return "rle"


def parse_dat(path, raw):
    """Interpret only declared entries. Some files have substantial trailing data."""
    stem = Path(path).stem
    match = re.search(r"(texpack|texsack|sndbank|subtexbank|meshbank|strbank|levels)\d+$", stem)
    family = match[1] if match else "manifest"
    if stem.startswith("mg"):
        family = next(x for x in ("mgimage", "mgtexture", "mgstrbnk", "mgtoc") if stem.startswith(x))
    entries = []
    meta = dict(family=family)
    count = word(raw)
    if family == "manifest":
        total, count = unpack(raw, 0, "II")
        end = 8 + count * 44
        check(end == len(raw), path)
        for i in range(count):
            tag, slot, size, name = unpack(raw, 8 + 44*i, "4sII32s")
            entries.append(dict(type=tag[::-1].decode("ascii"), slot=slot, size=size, path="Data/" + cstr(name)))
        check(sum(e["size"] for e in entries) == total, path)
    elif family in ("texpack", "texsack", "mgtexture", "sndbank"):
        header = 8 if family == "mgtexture" else 4
        stride = 52 if family == "sndbank" else 48
        end = header + count * stride
        for i in range(count):
            off = header + i * stride
            name, length = unpack(raw, off, "32sI")
            blob = raw[end:end + length]
            check(length == len(blob), path)
            entry = dict(name=cstr(name), offset=end, size=length, sha256=hashlib.sha256(blob).hexdigest())
            if family != "sndbank":
                fmt, flags, width, height = unpack(raw, off + 36, "4H")
                expected = width * height * (4, 2, 2, 2, 2, 1)[fmt]
                entry.update(format=fmt, flags=flags, width=width, height=height,
                             encoding=inspect_texture(blob, expected), decoded_size=expected)
            entries.append(entry)
            end += length
    elif family == "subtexbank":
        end = 4 + count * 76
        for i in range(count):
            atlas, name, _, x, y, width, height = unpack(raw, 4 + 76*i, "32s32sI4H")
            entries.append(dict(atlas=cstr(atlas), name=cstr(name), x=x, y=y, width=width, height=height))
    elif family in ("strbank", "mgstrbnk"):
        language, count = unpack(raw, 0, "HH")
        meta["language_code"] = language
        header = 8 if family == "mgstrbnk" else 4
        end = header + count * 12
        for i in range(count):
            key, length = unpack(raw, header + 12*i, "HH")
            check(length >= 2 and length % 2 == 0 and raw[end+length-2:end+length] == b"\0\0", path)
            raw[end:end+length].decode("utf-16le")
            entries.append(dict(key=key, offset=end, size=length))
            end += length
    elif family == "levels":
        group, count = unpack(raw, 0, "HH")
        meta["group_field"] = group
        end = 4
        for i in range(count):
            length = word(raw, end)
            check(length >= 4, path)
            entries.append(dict(offset=end, size=length))
            end += length
    elif family == "meshbank":
        end = 4
        for i in range(count):
            name = cstr(raw[end:end+32])
            primitive, vertices = unpack(raw, end + 140, "II")
            fields = [bool(word(raw, end + j)) for j in (152, 160, 164, 168, 172)]
            check(primitive == 3 and fields == [True, True, False, True, False], (path, fields))
            length = 332 + vertices * 32
            entries.append(dict(name=name, offset=end, size=length, vertices=vertices, primitive=primitive))
            end += length
    elif family == "mgimage":
        length, width, height = unpack(raw, 0, "III")
        end = 20 + length
        meta.update(width=width, height=height, encoding=inspect_texture(raw[20:end], width * height * 2))
    else:  # The More Games TOC may contain retired remote URLs. Keep only its hash and length.
        return meta
    check(end <= len(raw), (path, end, len(raw)))
    meta["trailing_bytes"] = len(raw) - end
    if entries:
        meta["entries"] = entries
    return meta


def resources(ipa):
    files, linked = {}, set()
    for name in sorted(ipa.namelist()):
        if not name.startswith(APP) or not name.lower().endswith((".dat", ".mov", ".wav", ".png")):
            continue
        path = name[len(APP):]
        raw = ipa.read(name)
        ext = Path(path).suffix.lower()[1:]
        item = files[path] = dict(size=len(raw), family=ext, sha256=hashlib.sha256(raw).hexdigest())
        if ext == "dat":
            item.update(parse_dat(path, raw))
            if item["family"] == "manifest":
                for e in item["entries"]:
                    check(ipa.getinfo(APP + e["path"]).file_size == e["size"], e["path"])
                    linked.add(e["path"])
        elif ext == "wav":
            check(raw[:4] == b"RIFF" and raw[8:16] == b"WAVEfmt " and raw[36:40] == b"data", path)
            fmt, channels, rate, _, _, bits, _, size = unpack(raw, 20, "HHIIHH4sI")
            check(44 + size == len(raw), path)
            item.update(format=fmt, channels=channels, rate=rate, bits=bits)
    missing = sorted(p for p, f in files.items() if p.startswith("Data/") and p.endswith(".dat")
                     and f["family"] != "manifest" and p not in linked)
    # Do not infer a runtime atlas binding from a matching label alone.
    atlas_sizes = defaultdict(set)
    for f in files.values():
        if f["family"] == "texpack":
            for t in f["entries"]:
                atlas_sizes[t["name"]].add((t["width"], t["height"]))
    rectangles = Counter()
    for f in files.values():
        if f["family"] == "subtexbank":
            for t in f["entries"]:
                sizes = atlas_sizes[t["atlas"]]
                fits = any(t["x"] + t["width"] <= w and t["y"] + t["height"] <= h for w, h in sizes)
                status = "fits_candidate" if fits else "out_of_bounds" if sizes else "no_name_match"
                t["atlas_check"] = status
                rectangles[status] += 1
    return dict(ipa_sha256=IPA_HASH, families=Counter(f["family"] for f in files.values()),
                data_outside_manifests=missing, atlas_checks=rectangles, files=files)


def write_json(path, obj):
    path.write_text(json.dumps(obj, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--ipa", type=Path)
    parser.add_argument("--out", type=Path, default=ROOT / "build/inventory")
    args = parser.parse_args()
    paths = [args.ipa] if args.ipa else sorted(ROOT.glob("Spore_Creatures-v1.0.1*.ipa"))
    for path in paths:
        with path.open("rb") as f:
            if hashlib.file_digest(f, "sha256").hexdigest() == IPA_HASH:
                break
    else:
        raise SystemExit("Expected local IPA missing or SHA-256 mismatch. Use --ipa PATH.")
    args.out.mkdir(exist_ok=True, parents=True)
    with ZipFile(path) as ipa:
        info = plistlib.loads(ipa.read(APP + "Info.plist"))
        binary = macho(ipa.read(APP + info["CFBundleExecutable"]))
        binary["ipa_sha256"] = IPA_HASH
        binary["bundle"] = {k: info.get(k) for k in ("CFBundleIdentifier", "CFBundleVersion",
                              "CFBundleExecutable", "MinimumOSVersion", "DTSDKName")}
        write_json(args.out / "macho.json", binary)
        print("Modes", Counter(x["mode"] for x in binary["code"]))
        print("Bindings", Counter(x["kind"] for x in binary["bindings"]))
        assets = resources(ipa)
        write_json(args.out / "resources.json", assets)
        print("Resources", assets["families"])


if __name__ == "__main__":
    main()
