#!/usr/bin/env python3
"""patch.py: the one tool of this repository. Python 3.11 or later; nothing to install.

    python3 patch.py check                      check every patch file (do this before a pull request)
    python3 patch.py check patches/halo_3/halo_3.patch.toml     check one file, in about a second
    python3 patch.py new my_game                start patches/my_game/my_game.patch.toml
    python3 patch.py new my_game default.xex    the same, with the title ID read from the game
    python3 patch.py build halo_3               compile a game's C into its .code.toml (needs LLVM)
    python3 patch.py test                       the tool's own tests

README.md explains every step, from your first change to code in C. This file reads top to bottom:
the instruction table, the assembler, the checks, the C build, `new`, and the tests at the bottom.
"""
import base64
import glob
import hashlib
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile

try:
    import tomllib
except ImportError:
    sys.exit(f"patch.py needs Python 3.11 or later; this is {sys.version.split()[0]}. python.org has it.")

ROOT = os.path.dirname(os.path.abspath(__file__))
SUFFIX = ".patch.toml"


class AsmError(Exception):
    pass


# ==== 1. The instructions =========================================================================
# The Xbox 360's CPU (PowerPC, without its vector unit), as `[[patch.asm]]` blocks write it. The
# app's assembler is generated from these two tables when the app is built, so both assemble alike.
#
# An operand field: name, the bit it starts at (0 is the lowest), how many bits, and what it holds:
# r(egister), f(loat register), cr (condition field), n(umber) or s(igned number).
FIELD_TABLE = """
rD 21 5 r   rS 21 5 r   rA 16 5 r   rB 11 5 r   fD 21 5 f   fS 21 5 f   fA 16 5 f   fB 11 5 f
fC 6 5 f    crfD 23 3 cr  crfS 18 3 cr  simm 0 16 s  uimm 0 16 n  sh 11 5 n  mb 6 5 n  me 1 5 n
bo 21 5 n   bi 16 5 n   crbD 21 5 n  crbA 16 5 n  crbB 11 5 n  to 21 5 n  crm 12 8 n  fm 17 8 n
l 21 1 n
"""
# Every spelling: its operands, then each name with its fixed bits. `name[.]` is two spellings, the
# second with the record bit set. An operand ending in ? may be left out (cr0, the first form).
# Other operands: d(rA)/ds(rA) an offset and a register, bd/li a branch target, spr a special
# register (lr, ctr, xer or a number), sh6/mb6 64-bit shifts and masks, n:slwi/n:srwi/n:sldi the
# shift of those short forms, crfBI the cr field of a conditional branch, rS=rB one register in two.
# Short forms come before the instructions they stand for.
SPELLING_TABLE = """
-              | nop 60000000
rD simm        | li 38000000
rD uimm        | lis 3C000000
rA rS=rB       | mr[.] 7C000378  not 7C0000F8
-              | blr 4E800020  blrl 4E800021  bctr 4E800420  bctrl 4E800421
rD             | mflr 7C0802A6
rS             | mtlr 7C0803A6
rD             | mfctr 7C0902A6
rS             | mtctr 7C0903A6
rD             | mftb 7C0C42E6
rS             | mtcr 7C0FF120
rD             | mfcr 7C000026
-              | lwsync 7C2004AC  sync 7C0004AC  isync 4C00012C  trap 7FE00008
crfD? rA simm  | cmpwi 2C000000
crfD? rA uimm  | cmplwi 28000000
crfD? rA simm  | cmpdi 2C200000
crfD? rA uimm  | cmpldi 28200000
crfD? rA rB    | cmpw 7C000000  cmplw 7C000040  cmpd 7C200000  cmpld 7C200040
crfD fA fB     | fcmpu FC000000  fcmpo FC000040
rA rS n:slwi   | slwi 54000000
rA rS n:srwi   | srwi 54000000
rA rS mb       | clrlwi[.] 5400003E
rA rS sh       | rotlwi 5400003E
rA rS sh mb me | rlwinm[.] 54000000  rlwimi[.] 50000000
rA rS rB mb me | rlwnm[.] 5C000000
rA rS mb6      | clrldi 78000000
rA rS n:sldi   | sldi 78000004
rA rS sh6 mb6  | rldicl[.] 78000000  rldicr[.] 78000004  rldic[.] 78000008  rldimi[.] 7800000C
crfBI? bd      | blt 41800000  bltl 41800001
crfBI?         | bltlr 4D800020  bltctr 4D800420
crfBI? bd      | bge 40800000  bgel 40800001
crfBI?         | bgelr 4C800020  bgectr 4C800420
crfBI? bd      | bgt 41810000  bgtl 41810001
crfBI?         | bgtlr 4D810020  bgtctr 4D810420
crfBI? bd      | ble 40810000  blel 40810001
crfBI?         | blelr 4C810020  blectr 4C810420
crfBI? bd      | beq 41820000  beql 41820001
crfBI?         | beqlr 4D820020  beqctr 4D820420
crfBI? bd      | bne 40820000  bnel 40820001
crfBI?         | bnelr 4C820020  bnectr 4C820420
crfBI? bd      | bso 41830000  bsol 41830001
crfBI?         | bsolr 4D830020  bsoctr 4D830420
crfBI? bd      | bns 40830000  bnsl 40830001
crfBI?         | bnslr 4C830020  bnsctr 4C830420
bd             | bdnz 42000000  bdz 42400000
li             | b 48000000  bl 48000001  ba 48000002  bla 48000003
bo bi bd       | bc 40000000  bcl 40000001
bo bi          | bclr 4C000020  bcctr 4C000420
rD spr         | mfspr 7C0002A6
spr rS         | mtspr 7C0003A6
crm rS         | mtcrf 7C000120
fm fB          | mtfsf FC00058E
fD             | mffs FC00048E
crbD crbA crbB | crand 4C000202  cror 4C000382  crxor 4C000182  crnor 4C000042  crnand 4C0001C2
crbD crbA crbB | crandc 4C000102  creqv 4C000242  crorc 4C000342
crfD crfS      | mcrf 4C000000
to rA simm     | twi 0C000000
to rA rB       | tw 7C000008
rD rA simm     | addi 38000000
rD rA uimm     | addis 3C000000
rD rA simm     | addic 30000000  addic. 34000000  subfic 20000000  mulli 1C000000
rA rS uimm     | ori 60000000  oris 64000000  xori 68000000  xoris 6C000000  andi. 70000000  andis. 74000000
rD d(rA)       | lwz 80000000  lwzu 84000000  lbz 88000000  lbzu 8C000000  lhz A0000000  lhzu A4000000
rD d(rA)       | lha A8000000  lhau AC000000  lmw B8000000
rS d(rA)       | stw 90000000  stwu 94000000  stb 98000000  stbu 9C000000  sth B0000000  sthu B4000000
rS d(rA)       | stmw BC000000
fD d(rA)       | lfs C0000000  lfsu C4000000  lfd C8000000  lfdu CC000000
fS d(rA)       | stfs D0000000  stfsu D4000000  stfd D8000000  stfdu DC000000
rD ds(rA)      | ld E8000000  ldu E8000001  lwa E8000002
rS ds(rA)      | std F8000000  stdu F8000001
rD rA rB       | lwzx 7C00002E  lbzx 7C0000AE  lhzx 7C00022E  lhax 7C0002AE  ldx 7C00002A  lwax 7C0002AA
rD rA rB       | lwbrx 7C00042C  lwarx 7C000028  lwzux 7C00006E
rS rA rB       | stwx 7C00012E  stbx 7C0001AE  sthx 7C00032E  stdx 7C00012A  stwbrx 7C00052C  stwux 7C00016E
fD rA rB       | lfsx 7C00042E  lfdx 7C0004AE  lfsux 7C00046E
fS rA rB       | stfsx 7C00052E  stfdx 7C0005AE  stfiwx 7C0007AE
rS rA rB       | stwcx. 7C00012D
rA rB          | dcbt 7C00022C  dcbst 7C00006C  dcbf 7C0000AC
rD rA rB       | add[.] 7C000214  subf[.] 7C000050  mullw[.] 7C0001D6  divw[.] 7C0003D6  divwu[.] 7C000396
rD rA rB       | mulhw[.] 7C000096  mulhwu[.] 7C000016  addc[.] 7C000014  subfc[.] 7C000010  adde[.] 7C000114
rD rA rB       | subfe[.] 7C000110  mulld[.] 7C0001D2  divd[.] 7C0003D2  divdu[.] 7C000392
rD rA          | neg[.] 7C0000D0  addze[.] 7C000194  addme[.] 7C0001D4  subfze[.] 7C000190  subfme[.] 7C0001D0
rA rS rB       | and[.] 7C000038  andc[.] 7C000078  or[.] 7C000378  orc[.] 7C000338  xor[.] 7C000278
rA rS rB       | nor[.] 7C0000F8  nand[.] 7C0003B8  eqv[.] 7C000238  slw[.] 7C000030  srw[.] 7C000430
rA rS rB       | sraw[.] 7C000630  sld[.] 7C000036  srd[.] 7C000436  srad[.] 7C000634
rA rS sh       | srawi[.] 7C000670
rA rS          | extsb[.] 7C000774  extsh[.] 7C000734  extsw[.] 7C0007B4  cntlzw[.] 7C000034  cntlzd[.] 7C000074
fD fA fB       | fadds[.] EC00002A  fsubs[.] EC000028  fdivs[.] EC000024  fadd[.] FC00002A  fsub[.] FC000028
fD fA fB       | fdiv[.] FC000024
fD fA fC       | fmuls[.] EC000032  fmul[.] FC000032
fD fA fC fB    | fmadds[.] EC00003A  fmsubs[.] EC000038  fnmadds[.] EC00003E  fnmsubs[.] EC00003C
fD fA fC fB    | fmadd[.] FC00003A  fmsub[.] FC000038  fnmadd[.] FC00003E  fnmsub[.] FC00003C  fsel[.] FC00002E
fD fB          | fsqrts[.] EC00002C  fres[.] EC000030  fsqrt[.] FC00002C  frsqrte[.] FC000034  fmr[.] FC000090
fD fB          | fneg[.] FC000050  fabs[.] FC000210  fnabs[.] FC000110  frsp[.] FC000018  fctiw[.] FC00001C
fD fB          | fctiwz[.] FC00001E  fctid[.] FC00065C  fctidz[.] FC00065E  fcfid[.] FC00069C
"""

# FIELDS: {name: (shift, width, kind)}; SPELLINGS: [(name, bits, operands)], in the table's order.
_f = FIELD_TABLE.split()
FIELDS = {_f[i]: (int(_f[i + 1]), int(_f[i + 2]), _f[i + 3]) for i in range(0, len(_f), 4)}
SPELLINGS = []
for _line in SPELLING_TABLE.strip().split("\n"):
    _ops, _names = _line.split("|")
    _ops = tuple(o for o in _ops.split() if o != "-")
    _t = _names.split()
    for _name, _bits in zip(_t[::2], _t[1::2]):
        SPELLINGS.append((_name.removesuffix("[.]"), int(_bits, 16), _ops))
        if _name.endswith("[.]"):
            SPELLINGS.append((_name[:-3] + ".", int(_bits, 16) | 1, _ops))
BY_NAME = {}
for _s in SPELLINGS:
    BY_NAME.setdefault(_s[0], []).append(_s)
SPR_NUM = {"lr": 8, "ctr": 9, "xer": 1}

# The text rules, shared with the app's assembler. Numbers: decimal (at most 10 digits) or 0x hex
# (at most 8), optionally negative, at most 0xFFFFFFFF. A .float: [-]digits[.digits][e[+-]digits].
NUMBER = re.compile(r"^(-?)(0[xX][0-9A-Fa-f]{1,8}|[0-9]{1,10})$")
PLACE_NUMBER = r"(?:0x[0-9A-Fa-f]{1,8}|[0-9]{1,10})"
FLOAT = re.compile(r"^-?[0-9]{1,40}(?:\.[0-9]{1,40})?(?:[eE][-+]?[0-9]{1,2})?$")
HALF = re.compile(r"^(ha|lo)\((.+)\)$")
MEM = re.compile(r"^(.*)\((r[0-9]+)\)$")
PLAIN_CODE = re.compile(r"^[\x20-\x7e\t\r]*$")   # code outside comments: printable ASCII
REG = {"r": re.compile(r"^r([0-9]+)$"), "f": re.compile(r"^f([0-9]+)$"), "cr": re.compile(r"^cr([0-9])$")}
LINE = re.compile(r"^\s*(?:([A-Za-z_][A-Za-z0-9_.]*):)?\s*(.*?)\s*$", re.ASCII)
MAX_NUMBER = 0xFFFFFFFF
FLT_MAX = struct.unpack(">f", bytes.fromhex("7f7fffff"))[0]


# ==== 2. The assembler: text to words =============================================================

def num(t):
    m = NUMBER.match(t.strip(" \t\r"))
    if not m:
        raise AsmError(f"not a number: {t.strip()} (write it as 42, -8 or 0x1F)")
    v = int(m.group(2), 16) if m.group(2)[:2] in ("0x", "0X") else int(m.group(2), 10)
    if v > MAX_NUMBER:
        raise AsmError(f"not a number: {t.strip()} (at most 0xFFFFFFFF)")
    return -v if m.group(1) else v


def as_float(t):
    """A .float's word: the value rounded to a float, as the app does."""
    t = t.strip(" \t\r")
    if not FLOAT.match(t) or abs(float(t)) > FLT_MAX:
        raise AsmError(f"not a float: {t} (write it as 1.0, -0.5 or 2.5e3)")
    return struct.unpack(">I", struct.pack(">f", float(t)))[0]


def in_range(v, lo, hi, what):
    if not lo <= v <= hi:
        raise AsmError(f"{what} {v} out of range ({lo} to {hi})")
    return v


def split_ops(text):
    """Operands split at commas outside parentheses."""
    out, depth, cur = [], 0, ""
    for ch in text:
        depth += (ch == "(") - (ch == ")")
        if ch == "," and depth == 0:
            out.append(cur.strip())
            cur = ""
        else:
            cur += ch
    return out + [cur.strip()] if cur.strip() else out


class Place:
    """A place in the game: a base (a symbol, or "" for a plain address) and an offset."""

    def __init__(self, base, off):
        self.base, self.off = base, off

    @staticmethod
    def parse(text, labels=None, block=None):
        text = text.replace(" ", "")
        if re.match(rf"^{PLACE_NUMBER}$", text):
            return Place("", num(text))
        m = re.match(rf"^([A-Za-z_][A-Za-z0-9_.]*)?((?:[+-]{PLACE_NUMBER})*)$", text)
        if not m or (not m.group(1) and not m.group(2)):
            raise AsmError(f"not a place: {text} (a label, a symbol, symbol+0x10, or an address)")
        off = 0
        for x in re.findall(rf"[+-]{PLACE_NUMBER}", m.group(2)):
            off += num(x.lstrip("+"))
            if abs(off) > MAX_NUMBER:
                raise AsmError(f"not a place: {text}")
        if labels is not None and m.group(1) in labels:      # a label of the block comes first
            return Place(block.base, block.off + labels[m.group(1)] + off)
        return Place(m.group(1) or "", off)

    def text(self):
        if not self.base:
            return f"0x{self.off & 0xFFFFFFFF:08X}"
        if self.off == 0:
            return self.base
        return f"{self.base}{'+' if self.off > 0 else '-'}0x{abs(self.off):x}"


def half_target(which, text, labels, start):
    """The place in ha()/lo(); lo() also takes the distance between two: lo(a+0xc-b)."""
    t = text.replace(" ", "")
    m = re.match(r"^(.+?[^+-])-([A-Za-z_][A-Za-z0-9_]*)$", t)
    if which == "lo" and m:
        return Place.parse(m.group(1), labels, start).text() + "-" + m.group(2)
    return Place.parse(t, labels, start).text()


def register(kind, t):
    m = REG[kind].match(t.strip())
    if not m:
        what = {"r": "a register (r0 to r31)", "f": "a float register (f0 to f31)", "cr": "a cr field (cr0 to cr7)"}
        raise AsmError(f"expected {what[kind]}: {t}")
    v = int(m.group(1))
    if v > (7 if kind == "cr" else 31):
        raise AsmError(f"no register {t}")
    return v


def put(field, v):
    shift, width, _ = FIELDS[field]
    return (v & ((1 << width) - 1)) << shift


def encode(name, bits, ops, args, pc, labels, start):
    """(word, reloc, target) of one spelling with its operand texts; AsmError if they don't fit."""
    required = [o for o in ops if not o.endswith("?")]
    if not len(required) <= len(args) <= len(ops):
        raise AsmError(f"{name} takes {len(required)} operand(s)" + (f" or {len(ops)}" if len(required) < len(ops) else ""))
    if len(args) < len(ops):
        ops = required
    w, reloc, target = bits, "", ""
    for op, a in zip(ops, args):
        op = op.rstrip("?")
        if "=" in op:                                        # one register in two fields (mr)
            x, y = op.split("=")
            v = register("r", a)
            w |= put(x, v) | put(y, v)
        elif op in FIELDS:
            shift, width, kind = FIELDS[op]
            m = HALF.match(a.replace(" ", ""))
            if m and op in ("simm", "uimm"):
                reloc, target = m.group(1), half_target(m.group(1), m.group(2), labels, start)
                continue
            if kind in REG:
                v = register(kind, a)
            elif kind == "s":
                v = in_range(num(a), -0x8000, 0x7FFF, "immediate")
            else:
                v = in_range(num(a), -0x8000 if op == "uimm" else 0, (1 << width) - 1, op)
            w |= put(op, v)
        elif op == "crfBI":
            w |= register("cr", a) << 18
        elif op in ("d(rA)", "ds(rA)"):
            m = MEM.match(a.replace(" ", ""))
            if not m:
                raise AsmError(f"expected an offset and a register, like 8(r3): {a}")
            d, ra = m.group(1), register("r", m.group(2))
            h = HALF.match(d)
            if h:
                reloc, target = h.group(1), half_target(h.group(1), h.group(2), labels, start)
                if op == "ds(rA)":
                    raise AsmError("ha()/lo() in a DS-form offset")
                dv = 0
            else:
                dv = in_range(num(d) if d else 0, -0x8000, 0x7FFF, "offset")
                if op == "ds(rA)" and dv & 3:
                    raise AsmError("offset not a multiple of 4")
            w |= (dv & (0xFFFF if op == "d(rA)" else 0xFFFC)) | ra << 16
        elif op in ("bd", "li"):
            t = Place.parse(a, labels, start)
            if name in ("ba", "bla"):
                if t.base:
                    raise AsmError("ba/bla take an address")
                if t.off < 0 or t.off & 3 or 0x02000000 <= t.off < 0xFE000000:
                    raise AsmError(f"ba/bla can't reach {a}")
                w |= t.off & 0x03FFFFFC
                continue
            if t.base == pc.base:                            # worked out here
                delta, n = t.off - pc.off, 16 if op == "bd" else 26
                if delta & 3 or not -(1 << (n - 1)) <= delta < 1 << (n - 1):
                    raise AsmError(f"branch out of reach: {a}")
                w |= delta & (0xFFFC if op == "bd" else 0x03FFFFFC)
            elif op == "li":                                 # worked out when the game loads
                reloc, target = ("bl" if w & 1 else "b"), t.text()
            else:
                raise AsmError(f"a conditional branch can only go to its own block's base: {a} "
                               "(branch to a label of the block, or use b)")
        elif op == "spr":
            v = SPR_NUM.get(a.strip())
            v = in_range(num(a), 0, 1023, "spr") if v is None else v
            w |= (v & 0x1F) << 16 | (v >> 5) << 11
        elif op in ("sh6", "mb6"):
            v = in_range(num(a), 0, 63, op)
            w |= ((v & 0x1F) << 11 | (v >> 5) << 1) if op == "sh6" else ((v & 0x1F) << 6 | (v >> 5) << 5)
        elif op == "n:slwi":
            n = in_range(num(a), 0, 31, "shift")
            w |= n << 11 | (31 - n) << 1
        elif op == "n:srwi":
            n = in_range(num(a), 1, 31, "shift")
            w |= (32 - n) % 32 << 11 | n << 6 | 31 << 1
        elif op == "n:sldi":
            n = in_range(num(a), 0, 63, "shift")
            me = 63 - n
            w |= (n & 0x1F) << 11 | (n >> 5) << 1 | (me & 0x1F) << 6 | (me >> 5) << 5
    return w & 0xFFFFFFFF, reloc, target


def directive(name, args):
    if name not in (".long", ".float"):
        raise AsmError(f"unknown directive {name} (.long and .float are the two)")
    if not args:
        raise AsmError(f"{name} needs a value")
    if name == ".long":
        return [in_range(num(a), -(1 << 31), MAX_NUMBER, ".long") & 0xFFFFFFFF for a in args]
    return [as_float(a) for a in args]


def assemble(text, at):
    """[(word, reloc, target, line)] of a block starting at `at` (a Place or its text). A reloc is
    "", or b, bl, ha or lo with the target the app fills in when the game loads."""
    pc0 = at if isinstance(at, Place) else Place.parse(at)
    lines = text.split("\n")
    labels, n, parsed = {}, 0, []                            # labels first: each line is one word
    for i, raw in enumerate(lines, 1):
        code = raw.partition("#")[0]
        if not PLAIN_CODE.match(code):
            raise AsmError(f"line {i}: only ASCII outside a comment")
        m = LINE.match(code)
        label, body = m.group(1), m.group(2)
        if label:
            if label in labels:
                raise AsmError(f"line {i}: label {label} twice")
            labels[label] = n * 4
        if body:
            name, rest = (re.split(r"\s+", body, maxsplit=1, flags=re.ASCII) + [""])[:2]
            args = split_ops(rest.strip()) if rest.strip() else []
            parsed.append((i, name, args))
            n += len(args) if name.startswith(".") else 1
    out, off = [], 0
    for i, name, args in parsed:
        pc = Place(pc0.base, pc0.off + off)
        try:
            if name.startswith("."):
                for v in directive(name, args):
                    out.append((v, "", "", i))
                    off += 4
                continue
            if name not in BY_NAME:
                raise AsmError(f"unknown instruction {name} (the table at the top of patch.py lists them)")
            err = None
            for spelling in BY_NAME[name]:
                try:
                    w, reloc, target = encode(*spelling, args, pc, labels, pc0)
                    break
                except AsmError as e:
                    err = e
            else:
                raise err
            out.append((w, reloc, target, i))
            off += 4
        except (AsmError, ValueError) as e:
            raise AsmError(f"line {i}: {lines[i - 1].partition('#')[0].strip()}: {e}") from None
    return out


# ==== 3. Patch files: blocks to entries ===========================================================

SIZES = {"be8": 1, "be16": 2, "be32": 4, "be64": 8, "f32": 4, "f64": 8}
VALUE_TYPES = ("be8", "be16", "be32", "be64", "f32", "f64", "string", "u16string", "array")
BLOCK_KEYS = {"at", "code", "expect", "builds", "edram"}


def expect_words(block, words, at):
    """Each word's expect: a number, "XX XX ?? XX" when a byte may be anything, or None."""
    e, n = block.get("expect"), len(words)
    if e is None:
        return [None] * n
    if isinstance(e, int) and not isinstance(e, bool):
        if n != 1:
            raise AsmError("a number as expect is for a block of one word")
        if not -(1 << 31) <= e <= MAX_NUMBER:
            raise AsmError("expect out of range")
        return [e & 0xFFFFFFFF]
    if not isinstance(e, str):
        raise AsmError('expect is "zeros", hex bytes or assembly')
    if e.strip() == "zeros":
        return [0] * n
    h = re.sub(r"\s", "", e, flags=re.ASCII)
    if re.fullmatch(r"[0-9A-Fa-f?\s]+", e, re.ASCII) and len(h) == 8 * n:
        out = []
        for i in range(0, len(h), 8):
            pairs = [h[j:j + 2] for j in range(i, i + 8, 2)]
            if any("?" in b and b != "??" for b in pairs):
                raise AsmError("expect: ?? stands for a whole byte")
            out.append(int(h[i:i + 8], 16) if "?" not in h[i:i + 8] else " ".join(b.upper() for b in pairs))
        return out
    ws = assemble(e, at)
    if len(ws) != n or any(w[1] for w in ws):
        raise AsmError(f"expect has {len(ws)} word(s) for a block of {n}")
    return [w[0] for w in ws]


def block_entries(block):
    """The be32 entries a `[[patch.asm]]` block stands for: what the app writes."""
    unknown = sorted(set(block) - BLOCK_KEYS)
    if unknown:
        raise AsmError(f"unknown key {unknown[0]} (a block has at, code, expect, builds and edram)")
    at = block.get("at")
    if isinstance(at, bool) or not isinstance(at, (int, str)):
        raise AsmError('it has no at (where the first instruction goes: at = "symbol" or at = 0x82000000)')
    if isinstance(at, int) and not 0 <= at <= MAX_NUMBER:
        raise AsmError("not an address")
    if not isinstance(block.get("code"), str):
        raise AsmError("it has no code (code = '''...''', one instruction a line)")
    place = Place.parse(at) if isinstance(at, str) else Place("", at)
    words = assemble(block["code"], place)
    out = []
    for i, ((w, reloc, target, _), ex) in enumerate(zip(words, expect_words(block, words, place))):
        p = Place(place.base, place.off + 4 * i)
        e = {"address": p.text() if p.base else p.off, "value": w}
        if reloc:
            e[reloc] = target
        if ex is not None:
            e["expect"] = ex
        for k in ("builds", "edram"):
            if k in block:
                e[k] = block[k]
        out.append(e)
    return out


def read(path):
    """A patch file as the app reads it: blocks as be32 entries, values by build one entry a build.
    Raises AsmError naming the patch and block, or tomllib's error with its line."""
    doc = tomllib.loads(open(path, encoding="utf-8").read())
    for p in doc.get("patch", []):
        for t in VALUE_TYPES:
            if t in p:
                out = []
                for e in p[t]:
                    v = e.get("value")
                    if isinstance(v, dict):
                        only = e.get("builds") or list(v)
                        out += [{**e, "builds": [b], "value": x} for b, x in v.items() if b in only]
                    else:
                        out.append(e)
                p[t] = out
        for b in p.pop("asm", None) or []:
            try:
                p.setdefault("be32", []).extend(block_entries(b))
            except AsmError as e:
                raise AsmError(f"patch {p.get('name')!r}, block at {b.get('at')}: {e}") from None
    return doc


def block_words(root=ROOT):
    """One line a word of every block of every patch file: file, patch, address, word, its b/bl/ha/lo
    and target, its expect. The app's build writes these, and its tests compare its own words."""
    base = os.path.join(root, "patches")
    out = []
    for name in sorted(os.path.relpath(p, base).replace(os.sep, "/")
                       for p in glob.glob(os.path.join(base, "**", "*" + SUFFIX), recursive=True)):
        doc = tomllib.loads(open(os.path.join(base, name), encoding="utf-8").read())
        for p in doc.get("patch", []):
            for b in p.get("asm", []):
                for e in block_entries(b):
                    a = e["address"]
                    a = a if isinstance(a, str) else f"0x{a & 0xFFFFFFFF:08X}"
                    k = next((k for k in ("b", "bl", "ha", "lo") if k in e), None)
                    x = e.get("expect")
                    x = "-" if x is None else f"{x & 0xFFFFFFFF:08X}" if isinstance(x, int) else x.replace(" ", "")
                    out.append(f"{name}\t{p.get('name', '')}\t{a}\t{e['value']:08X}\t{f'{k} {e[k]}' if k else '-'}\t{x}")
    return out


# ==== 4. check ====================================================================================

SNAKE = re.compile(r"^[a-z0-9]+(_[a-z0-9]+)*$")
PLAIN_NAME = re.compile(r"^[A-Za-z0-9_-][A-Za-z0-9_.-]*$")
DEVICES = {"CON", "PRN", "AUX", "NUL"} | {f"{d}{i}" for d in ("COM", "LPT") for i in range(10)}
# What no file of the repository may carry. Add your own (your machines' names, say) as
# "what<TAB>regular expression" lines in the file PATCH_SCRUB_RULES names, or ~/.config/xenios-patches/scrub.tsv.
SCRUB = [
    ("a note of a test run", re.compile(r"^\s*#\s*(Verified\b|Not verified\b|Options, off by default\. Run and looked at)"), ".toml"),
    ("a name a disassembler made up", re.compile(r"\b(sub|loc|off|dword|byte|word|qword|unk|nullsub)_[0-9A-Fa-f]{6,8}\b"), ""),
    ("a SHA-1 in a comment", re.compile(r"#.*\b[0-9a-fA-F]{40}\b"), ".toml"),
    ("a path on your computer", re.compile(r"(?<![\w.])(/Users/|/home/|/Volumes/|/private/|/var/folders/|[A-Za-z]:\\[A-Za-z])"), ""),
    ("a machine name", re.compile(r"\b[\w-]+\.local\b"), ""),
]
_rules = os.environ.get("PATCH_SCRUB_RULES") or os.environ.get("XENIOS_SCRUB_RULES") or \
    os.path.expanduser("~/.config/xenios-patches/scrub.tsv")
if os.path.isfile(_rules):
    for _line in open(_rules, encoding="utf-8").read().splitlines():
        if _line.strip() and not _line.startswith("#"):
            _what, _rx = _line.split("\t", 1)
            SCRUB.append((_what, re.compile(_rx, re.I), ""))

# TODO(xenios-jp): run these at their larger sizes, look at the right edge, and give them a multiple of 80.
# Unreal Engine 3 games round the size that follows the screen to 32 pixels; the rounding has to change.
WIDTH_TODO = {"burnout_revenge", "gears_of_war", "gears_of_war_2", "lost_odyssey", "mirrors_edge"}
# TODO(xenios-jp): change the picture size while these run, from a place of the game's own where nothing
# is drawn: write the list the app leaves at `size_request`, then make the targets again.
LIVE_SIZE_TODO = {
    "ace_combat_6_fires_of_liberation", "assassins_creed", "assassins_creed_ii", "beautiful_katamari",
    "dark_souls", "dark_souls_ii", "diablo_iii", "dishonored", "fable_ii", "final_fantasy_xiii",
    "left_4_dead_2", "lost_planet", "minecraft", "nhl_legacy_edition", "nier", "pure",
    "red_dead_redemption", "resident_evil_5", "resident_evil_revelations", "skate_3",
    "sonic_unleashed", "ssxtm", "the_amazing_spider_man", "the_elder_scrolls_iv_oblivion",
    "the_elder_scrolls_v_skyrim", "the_simpsons_game", "virtua_fighter_5",
}


def plain_name(name):
    """A file name that stays in its folder on every system, as the app requires."""
    return isinstance(name, str) and bool(PLAIN_NAME.match(name)) and name.split(".")[0].upper() not in DEVICES


def checks_something(expect):
    """An expect of only ?? (bytes that may be anything) checks nothing, as in the app."""
    if expect is None:
        return False
    return not (isinstance(expect, str) and expect.strip() != "zeros" and re.fullmatch(r"[?\s]+", expect, re.ASCII))


def hashed(patch, entry, kind):
    """Whether an entry lies inside a range the patch's `[[patch.expect_hash]]` checks."""
    size = SIZES.get(kind)

    def place(at):
        try:
            return Place.parse(at) if isinstance(at, str) else Place("", at)
        except AsmError:
            return None
    e = place(entry.get("address"))
    for h in patch.get("expect_hash", []) if size else []:
        r = place(h.get("at"))
        if e and r and r.base == e.base and (not h.get("builds") or h["builds"] == entry.get("builds", [])) \
                and r.off <= e.off and e.off + size <= r.off + h.get("size", 0):
            return True
    return False


def odd_widths(patch):
    """Picture widths that a 40 MB EDRAM patch draws in place of a stock one, not a multiple of 80."""
    def width(v, kind):
        if isinstance(v, int) and kind == "be32" and 0x44000000 <= v < 0x45800000:
            v = struct.unpack(">f", struct.pack(">I", v))[0]
        return None if not isinstance(v, (int, float)) else v if isinstance(v, float) or v < 0x10000 else v & 0xFFFF
    out = set()
    for kind in ("be32", "be16", "f32"):
        for e in patch.get(kind, []):
            stock = e.get("value_original", e.get("expect"))
            if e.get("edram") != "extended" or width(stock, kind) not in (960, 1024, 1120, 1152, 1280):
                continue
            for k in ("value", "value_medium"):
                for v in e[k].values() if isinstance(e.get(k), dict) else [e.get(k)]:
                    same = not isinstance(v, int) or not isinstance(stock, int) or v >> 16 == stock >> 16 or v >> 24 == 0x44
                    w = width(v, kind)
                    if w and same and 1280 < w < 2048 and w % 80:
                        out.add(int(w))
    return sorted(out)


def written_over(patch):
    """Places where a be32 entry limited to some builds or an EDRAM size is written again by a later entry without
    that limit, so it never shows. The app writes a patch's own be32 entries first and its blocks' words after."""
    def limits(e):
        return e.get("edram"), None if e.get("builds") is None else frozenset(e["builds"])
    seen, lost = {}, []
    for e in patch.get("be32", []):
        a = addr(e.get("address"))
        edram, builds = limits(e)
        for old_edram, old_builds in seen.get(a, []):
            wider = (edram, builds) != (old_edram, old_builds)
            if wider and edram in (None, old_edram) and (builds is None or old_builds is not None and builds >= old_builds):
                lost.append(a)
        seen.setdefault(a, []).append((edram, builds))
    return sorted(set(lost))


def sizes_at_start_only(patch):
    return "size_request" not in patch and any(
        "value_medium" in e or "value_original" in e
        for entries in patch.values() if isinstance(entries, list) for e in entries if isinstance(e, dict))


def show(path):
    rel = os.path.relpath(path)
    return path if rel.startswith("..") else rel


def addr(a):
    return f"0x{a:08X}" if isinstance(a, int) else str(a)


class Report:
    """Problems found, each with where it is and what to write instead."""

    def __init__(self):
        self.problems, self.notes = [], []

    def add(self, path, text, patch, message, fix="", note=False):
        line = find_line(text, patch)
        where = show(path) + (f":{line}" if line else "")
        out = f"{where}: " + (f"{patch}: " if patch else "") + message + (f"\n    {fix}" if fix else "")
        (self.notes if note else self.problems).append(out)


def find_line(text, patch, after=""):
    """The line of a patch's name in the file (and of `after` below it), for messages."""
    if not text or not patch:
        return 0
    lines = text.split("\n")
    for i, l in enumerate(lines):
        if re.match(rf'^\s*name\s*=\s*"{re.escape(patch)}"\s*$', l):
            for j in range(i, len(lines)):
                if after and after in lines[j]:
                    return j + 1
            return i + 1
    return 0


def block_line(text, patch, at, n):
    """The file's line of line n of the block at `at` of a patch (or of the block, or the patch)."""
    lines = text.split("\n")
    start = find_line(text, patch) or 1
    at_line = next((j for j in range(start - 1, len(lines)) if re.match(rf"^\s*at\s*=\s*\"?{re.escape(at)}\"?\s*(#|$)",
                                                                       lines[j])), None)
    if at_line is None:
        return start
    code = next((j for j in range(at_line - 3, len(lines)) if re.match(r"^\s*code\s*=", lines[j])), None)
    if code is None or not n:
        return at_line + 1
    return code + int(n) + (1 if lines[code].rstrip().endswith("\'\'\'") else 0)


def valid_module_path(name):
    """Use the same relative path components as the loader's IsPlainFileName."""
    if not isinstance(name, str):
        return False
    for part in re.split(r"[/\\]", name):
        if not re.fullmatch(r"[a-zA-Z0-9_-][a-zA-Z0-9_.-]*", part):
            return False
        if re.fullmatch(r"CON|PRN|AUX|NUL|(?:COM|LPT)[1-9]", part.split(".")[0].upper()):
            return False
    return True


READ_TYPES = set(SIZES) | {"s8", "s16", "s32", "s64"}
HEX = r"[0-9a-fA-F]{2}"
PATTERN = re.compile(rf"[ \t\r\n]*{HEX}(?:(?:[ \t\r\n]*(?:{HEX}|\?\?))*[ \t\r\n]*{HEX})?[ \t\r\n]*")


def symbol_problems(symbols):
    for name, d in symbols.items():
        if not isinstance(d, dict):
            yield f"{name}: expected a symbol table"
            continue
        if "pattern" in d and not (isinstance(d["pattern"], str) and PATTERN.fullmatch(d["pattern"])):
            yield f"{name}: a pattern is whole bytes and ??, and starts and ends with a fixed byte"
        if not ({"base", "read"} & d.keys()):
            continue
        if "read" in d and (not isinstance(d["read"], str) or d["read"] not in READ_TYPES):
            yield f"{name}: unknown read type"
        if "ea" in d and ("read" in d or type(d["ea"]) is not bool):
            yield f"{name}: invalid ea"
        if type(d.get("at", 0)) is not int or abs(d.get("at", 0)) > 0xffffffff:
            yield f"{name}: invalid at"
        relative = "base" in d and type(d["base"]) is not int
        addresses = set(d) - {"read", "at", "pattern", "ea"}
        if relative:
            addresses.discard("base")
        if any(type(d[b]) is not int or not 0 <= d[b] <= 0xffffffff for b in addresses):
            yield f"{name}: invalid build address"
        if relative:
            if addresses or "pattern" in d:
                yield f"{name}: base conflicts with a pattern or build address"
            seen, current = {name}, d
            while "base" in current and type(current["base"]) is not int:
                base = current["base"]
                if not isinstance(base, str) or base in seen or not isinstance(symbols.get(base), dict):
                    yield f"{name}: missing or circular base"
                    break
                seen.add(base)
                current = symbols[base]
                if "read" in current:
                    yield f"{name}: base must be an address"
                    break
        elif not addresses and "pattern" not in d:
            yield f"{name}: read needs a pattern, base or build address"


TEXT_ENCODINGS = {"string": "utf-8", "u16string": "utf-16-le"}
VALUE_MODIFIERS = {"ha", "lo", "b", "bl", "addr32", "aspect", "value_medium", "value_original"}
SYMBOL_NAME = r"[A-Za-z_][A-Za-z_0-9.]*"
EXPRESSION = re.compile(rf"{SYMBOL_NAME}(?:\s*[+-]\s*(?:{SYMBOL_NAME}|0[xX][0-9a-fA-F]+|[0-9]+))*")


def entry_problem(kind, entry, value, symbols):
    if "null_terminated" in entry:
        if kind not in TEXT_ENCODINGS or type(entry["null_terminated"]) is not bool or not isinstance(value, str):
            return "null_terminated requires text and a boolean"
        expect = entry.get("expect")
        if entry["null_terminated"] and isinstance(expect, str):
            terminated = value if value.endswith("\0") else value + "\0"
            size = len(terminated.encode(TEXT_ENCODINGS[kind]))
            if len("".join(expect.split())) != 2 * size:
                return f"expect must cover the terminated string ({size} bytes)"
    if kind not in SIZES or not isinstance(value, str):
        return
    if VALUE_MODIFIERS.intersection(entry):
        return "conflicting symbolic value"
    if not EXPRESSION.fullmatch(value):
        return "invalid symbolic value"
    if kind.startswith("f"):
        source = symbols.get(value)
        if not isinstance(source, dict) or source.get("read") != kind:
            return f"expected a {kind} capture"
    else:
        for term in re.split(r"\s*[+-]\s*", value):
            source = symbols.get(term)
            if isinstance(source, dict) and source.get("read") in ("f32", "f64"):
                return f"{term} is a float in an integer expression"


def check_file(path, r, explicit=False):
    """Every check of one game's file and its folder."""
    folder, file = os.path.split(path)
    game = os.path.basename(folder)
    text = open(path, encoding="utf-8").read()
    if file != game + SUFFIX:
        r.add(path, "", "", f"a game's file is named after its folder: patches/{game}/{game}{SUFFIX}")
    if not SNAKE.match(game):
        r.add(path, "", "", "a game's folder name is lowercase ASCII snake_case, like call_of_duty_world_at_war")
    try:
        d = read(path)
    except tomllib.TOMLDecodeError as e:
        r.add(path, "", "", f"not a valid TOML file: {e}", "Look at that line: a missing quote, bracket or comma, "
              "or a key given twice. README.md, \"Every key\", shows each key's form.")
        return
    except AsmError as e:
        m = re.match(r"patch '(.*?)', block at (.*?): (?:line (\d+): )?(.*)$", str(e), re.S)
        patch, at, n, msg = m.groups() if m else ("", "", None, str(e))
        r.problems.append(f"{show(path)}:{block_line(text, patch, at, n)}: {patch}: {msg}\n    README.md, "
                          "\"Several instructions\", shows a working block; the instructions are in the table at "
                          "the top of patch.py.")
        return
    if not d.get("title_name") or not d.get("title_ids") or not d.get("builds"):
        r.add(path, "", "", "the file needs title_name, title_ids and [builds] at the top",
              "python3 patch.py new <game> writes a file that has them.")
    symbols = d.get("symbols", {})
    for issue in symbol_problems(symbols):
        r.add(path, "", "", f"symbol {issue}", "Use a pattern, an address per build or a base symbol.")
    builds = set(d.get("builds", {}))
    patches = d.get("patch", [])
    modules = {b for b, v in d.get("builds", {}).items() if "module" in v}
    for build in sorted(modules):
        if not valid_module_path(d["builds"][build]["module"]):
            r.add(path, "", "", f"build {build} needs a module path relative to the game folder",
                  'Use a filename or a path such as "hl2/bin/Client_360.dll".')
    at_start = [x.get("name") for x in patches if sizes_at_start_only(x)]
    if at_start and game not in LIVE_SIZE_TODO:
        r.add(path, text, at_start[0], "picture sizes (value_medium, value_original) without `size_request`: "
              "the size could only change at start", "Give the patch a size_request word (README.md, "
              "\"A picture size the player picks\").")
    if not at_start and game in LIVE_SIZE_TODO:
        r.add(path, "", "", f"{game} needs nothing more for live picture sizes: take it off LIVE_SIZE_TODO in patch.py")
    for x in patches:
        name = x.get("name")
        for kind in VALUE_TYPES:
            for e in x.get(kind, []):
                v = e.get("value")
                for value in v.values() if isinstance(v, dict) else [v]:
                    issue = entry_problem(kind, e, value, symbols)
                    if issue:
                        r.add(path, text, name, f"{addr(e.get('address'))}: {issue}")
                if kind not in SIZES:
                    continue
                if "expect" in e and not checks_something(e["expect"]):
                    r.add(path, text, name, f"the expect at {addr(e.get('address'))} is only ?? and checks nothing",
                          "Fix one byte, or check the range with [[patch.expect_hash]].")
                elif explicit and "expect" not in e and not hashed(x, e, kind):
                    r.add(path, text, name, f"writes at {addr(e.get('address'))} without `expect`: nothing stops it "
                          "writing over other code on another version", "Add expect = what is there now.", note=True)
        for a in written_over(x):
            r.add(path, text, name, f"the limited entry at {a} is written over by a later one for every build or "
                  "EDRAM size: blocks are written after the patch's own be32 entries",
                  "Write the limited one as a [[patch.asm]] block below the block it changes.")
        if "edits" in x:
            r.add(path, text, name, "`edits` is an old form", "Write them as [[patch.asm]] blocks.")
        if "use" in x:
            r.add(path, text, name, "`use` names an engine file, and there are none", "Write the patch out in full.")
        for h in x.get("expect_hash", []):
            hs = h.get("sha256")
            hs = hs if isinstance(hs, list) else [hs]
            if not (isinstance(h.get("at"), (str, int)) and isinstance(h.get("size"), int) and h["size"] > 0
                    and hs and all(re.fullmatch(r"[0-9a-fA-F]{64}", str(s)) for s in hs)):
                r.add(path, text, name, "an expect_hash needs at, size and sha256 (64 hex digits, or a list of them)")
        if game not in WIDTH_TODO and odd_widths(x):
            r.add(path, text, name, f"draws {odd_widths(x)} wide with 40 MB of EDRAM, not a multiple of 80 "
                  "(an EDRAM tile): the right edge shows a strip", "Round the width to a multiple of 80.")
        if set(x.get("builds", [])) - builds:
            r.add(path, text, name, f"builds names {sorted(set(x['builds']) - builds)}, not in [builds]",
                  f"Use one of: {', '.join(sorted(builds))}.")
        if modules and modules != builds and "builds" not in x:
            r.add(path, text, name, "a file with DLL builds (module = ...) gives every patch `builds`")
    for name in dict.fromkeys(x.get("name") for x in patches):
        same = [x for x in patches if x.get("name") == name]
        if len(same) > 1 and not any("builds" in x for x in same):
            continue  # the app tries them in turn and takes the first that fits
        sets = [set(x.get("builds", builds)) for x in patches if x.get("name") == name]
        if sum(len(s) for s in sets) != len(set().union(*sets)):
            r.add(path, text, name, "two patches of this name can apply to one build",
                  "Give each its own builds = [...], or a name of its own.")
    check_picture(path, text, d, r)
    check_code(path, d, game, r)


RESOLUTION = re.compile(r"^\s*(native |force )?\d{3,4} ?x ?\d{3,4}( resolution| picture\b.*)?\s*$|^force 720p$", re.I)
LEVELS = ("original", "medium", "high")
PICTURE_KEYS = {"screen", "levels", "edram", "metalfx", "alternatives"}


def check_picture(path, text, d, r):
    """The picture's size, the EDRAM and MetalFX are the [picture_setting]'s alone: no switch changes them
    by itself, and the Canary patches that set the size are its alternatives, never on with ours."""
    pic = d.get("picture_setting")
    patches = d.get("patch", [])
    screen = pic.get("screen") if isinstance(pic, dict) else None
    alternatives = set(pic.get("alternatives", [])) if isinstance(pic, dict) else set()
    fix = "Say it in [picture_setting] (README.md, \"The Picture setting\")."
    if isinstance(pic, dict):
        if set(pic) - PICTURE_KEYS:
            r.add(path, "", "", f"[picture_setting] has {sorted(set(pic) - PICTURE_KEYS)}, not keys of it",
                  f"Its keys: {', '.join(sorted(PICTURE_KEYS))}.")
        levels = pic.get("levels", [])
        if not levels or "original" not in levels or set(levels) - set(LEVELS):
            r.add(path, "", "", "[picture_setting] levels lists original and any of medium and high")
        if set(pic.get("edram", [])) - set(levels) or "original" in pic.get("edram", []):
            r.add(path, "", "", "[picture_setting] edram lists levels of `levels`, never original: "
                  "the console's own size fits the console's EDRAM")
        names = {x.get("name") for x in patches}
        for n in [screen, *alternatives]:
            if n not in names:
                r.add(path, "", "", f"[picture_setting] names \"{n}\", which is no patch of this file")
    for x in patches:
        name = x.get("name")
        sized = any("value_medium" in e or "value_original" in e
                    for v in x.values() if isinstance(v, list) for e in v if isinstance(e, dict))
        if name in alternatives:
            if name == screen or x.get("is_enabled"):
                r.add(path, text, name, "an alternative to the Picture setting's sizes is off by default")
            continue
        if name == screen:
            for k in ("edram", "metalfx"):
                if k in x:
                    r.add(path, text, name, f"`{k}` is the Picture setting's, per level, not the patch's", fix)
            continue
        what = [k for k in ("edram", "metalfx", "size_request") if k in x] + (["picture sizes"] if sized else [])
        if what:
            r.add(path, text, name, f"a switch that changes {', '.join(what)} by itself: the player would get "
                  "a bigger picture, more memory or MetalFX without seeing it", fix)
        elif pic is not None and RESOLUTION.match(name or ""):
            r.add(path, text, name, "sets the picture's size, as the Picture setting does: never both at once",
                  "List it in [picture_setting] alternatives.")
    if pic is None and any("aspect_auto" in x and (x.get("edram") or x.get("metalfx")) for x in patches):
        r.add(path, "", "", "a Fill Screen that sets edram or metalfx needs a [picture_setting]", fix)


def check_code(path, d, game, r):
    """The [code] table: each record names files that are there, and the code file is up to date.
    Every other file of the folder is a source or code file of it."""
    folder, named = os.path.dirname(path), {os.path.basename(path)}
    for name, rec in (d.get("code") or {}).items():
        if not isinstance(rec, dict) or set(rec) != {"file", "sources"} or not isinstance(rec["sources"], list) \
                or not all(plain_name(n) for n in [rec["file"], *rec["sources"]]):
            r.add(path, "", "", f"[code] {name}: write {name} = {{ file = \"{name}.code.toml\", sources = "
                  "[\"stubs.S\", \"my.c\"] }, plain file names (letters, digits, '_', '-' and '.')")
            continue
        named.update([rec["file"], *rec["sources"]])
        absent = [s for s in [rec["file"], *rec["sources"]] if not os.path.isfile(os.path.join(folder, s))]
        if absent:
            r.add(path, "", "", f"[code] {name}: not in the folder: {', '.join(absent)}",
                  f"python3 patch.py build {game} writes {rec['file']}." if rec["file"] in absent else "")
            continue
        code = open(os.path.join(folder, rec["file"]), encoding="utf-8").read()
        if tomllib.loads(code).get("sources_sha256") != sources_hash(folder, rec["sources"]):
            r.add(path, "", "", f"[code] {name}: {rec['file']} is out of date with its sources",
                  f"Run python3 patch.py build {game}, and commit {rec['file']} with the sources.")
    for f in sorted(os.listdir(folder)):
        if f not in named and not f.startswith("."):
            r.add(path, "", "", f"{f}: a game's folder holds its patch file and the files its [code] names",
                  "Name it in [code], or move it out.")


def scrub(paths, r):
    for f in paths:
        try:
            lines = open(f, encoding="utf-8").read().split("\n")
        except (UnicodeDecodeError, FileNotFoundError, IsADirectoryError):
            continue
        for n, line in enumerate(lines, 1):
            for what, rx, ext in SCRUB:
                if f.endswith(ext) and rx.search(line):
                    r.problems.append(f"{show(f)}:{n}: {what}, which a public file "
                                      f"doesn't carry: {line.strip()[:80]}")


def repo_files():
    try:
        out = subprocess.run(["git", "-C", ROOT, "ls-files", "-z"], capture_output=True, text=True, check=True).stdout
        return [os.path.join(ROOT, x) for x in out.split("\0") if x]
    except (OSError, subprocess.CalledProcessError):
        return [os.path.join(d, f) for d, _, fs in os.walk(ROOT) if "/.git" not in d for f in fs]


def check(args):
    r = Report()
    if args:
        files = [os.path.abspath(a) for a in args]
        for f in files:
            if not os.path.isfile(f) or not f.endswith(SUFFIX):
                r.problems.append(f"{f}: not a patch file (patches/<game>/<game>{SUFFIX})")
        files = [f for f in files if os.path.isfile(f) and f.endswith(SUFFIX)]
        scrub([*files, *(os.path.join(os.path.dirname(f), x) for f in files for x in os.listdir(os.path.dirname(f))
                         if not x.endswith(SUFFIX))], r)
    else:
        base = os.path.join(ROOT, "patches")
        files = []
        for g in sorted(os.listdir(base)):
            f = os.path.join(base, g, g + SUFFIX)
            if os.path.isfile(f):
                files.append(f)
            elif not g.startswith("."):
                r.problems.append(f"patches/{g}: patches/ holds a folder per game, each with its <game>{SUFFIX}")
        scrub([f for f in repo_files() if os.path.abspath(f) != os.path.abspath(__file__)], r)
    for f in files:
        check_file(f, r, explicit=bool(args))
    for line in r.problems + r.notes:
        print(line)
    print(f"{len(files)} file(s): {len(r.problems)} problem(s)" + (f", {len(r.notes)} note(s)" if r.notes else "")
          + ("" if r.problems else ". Ready to share: README.md, \"Check and share\"."))
    return 1 if r.problems else 0


# ==== 5. build: C to a code file ==================================================================

FLAGS = ["-target", "powerpc-unknown-linux-gnu", "-mcpu=970", "-mno-altivec", "-fno-pic", "-ffreestanding",
         "-fno-builtin", "-fno-math-errno", "-ffp-contract=off", "-fno-stack-protector",
         "-fno-asynchronous-unwind-tables", "-fno-unwind-tables", "-ffunction-sections", "-fno-common"]
MAX_CODE = 16 << 20   # the app's cap on one block of code


def sources_hash(folder, names):
    """One hash of the sources, in their order, each with its name; line ends don't count."""
    h = hashlib.sha256()
    for n in names:
        h.update(n.encode() + b"\0")
        h.update(open(os.path.join(folder, n), "rb").read().replace(b"\r\n", b"\n") + b"\0")
    return h.hexdigest()


def llvm_tool(env, name):
    t = os.environ.get(env) or shutil.which(name)
    if not t:
        sys.exit(f"build needs LLVM's {name}, which isn't on PATH. Install LLVM (macOS: brew install llvm lld; "
                 f"Linux: your llvm, clang and lld packages), then put its bin folder on PATH or set {env}.")
    return t


def compile_object(folder, names):
    """The sources compiled (assembly and C) and linked into one relocatable object, in their order."""
    clang, lld, strip = llvm_tool("CLANG", "clang"), llvm_tool("LD_LLD", "ld.lld"), llvm_tool("LLVM_STRIP", "llvm-strip")
    with tempfile.TemporaryDirectory() as tmp:
        objs = []
        for n in (n for n in names if not n.endswith(".h")):
            o = os.path.join(tmp, n + ".o")
            extra = ["-Os", "-Wall"] if n.endswith(".c") else []
            if subprocess.run([clang, *FLAGS, *extra, "-c", os.path.join(folder, n), "-o", o]).returncode:
                sys.exit(f"{n} didn't compile: the compiler's messages above say where. (If it says the "
                         "target 'powerpc' is unknown, this clang has no PowerPC: use LLVM's own, not Apple's.)")
            objs.append(o)
        out = os.path.join(tmp, "out.o")
        subprocess.run([lld, "-r", "--no-relax", "-o", out, *objs], check=True)
        subprocess.run([strip, "--strip-debug", "-R", ".comment", "-R", ".note.GNU-stack", "-R", ".llvm_addrsig", out],
                       check=True)
        return open(out, "rb").read()


def link(data, name):
    """A relocatable PowerPC object laid out as one block, as the app reserves it: code, then data,
    then zeroed data. Returns (bytes, {global: offset}, [(offset, name, source)] where things start,
    [(offset, word, key, target)] the entries the app finishes when it knows where the block and the
    game's symbols are). Raises ValueError for anything the app can't place."""
    u16, u32 = (lambda o: struct.unpack_from(">H", data, o)[0]), (lambda o: struct.unpack_from(">I", data, o)[0])
    if len(data) < 52 or data[:6] != b"\x7fELF\x01\x02" or u16(16) != 1 or u16(18) != 20:
        raise ValueError("not a 32-bit big-endian PowerPC relocatable object")
    shoff, shentsize, shnum = u32(32), u16(46), u16(48)
    if shentsize < 40 or not shnum or shoff + shentsize * shnum > len(data):
        raise ValueError("bad section table")
    secs = [struct.unpack_from(">10I", data, shoff + i * shentsize) for i in range(shnum)]
    for i, (_, typ, _, _, off, size, _, _, align, _) in enumerate(secs):
        if (size > MAX_CODE) if typ == 8 else (off + size > len(data)):
            raise ValueError(f"section {i} out of the file")
        if align > 4096 or align & (align - 1):
            raise ValueError(f"section {i} alignment {align}")
        if typ == 9:
            raise ValueError("REL relocations aren't supported (only RELA)")
    symtabs = [s for s in secs if s[1] == 2]
    if len(symtabs) != 1 or symtabs[0][6] >= shnum or secs[symtabs[0][6]][1] != 3 or symtabs[0][9] != 16:
        raise ValueError("bad symbol table")
    if any(s[1] == 4 and (s[9] != 12 or s[5] % 12) for s in secs):
        raise ValueError("bad relocation table")
    symtab, strtab = symtabs[0], secs[symtabs[0][6]]

    def string(o):
        if o >= strtab[5]:
            return ""
        raw = data[strtab[4] + o:strtab[4] + strtab[5]]
        return raw[:raw.find(b"\0") if b"\0" in raw else len(raw)].decode()
    at, offsets = 0, {}
    for kind in range(3):
        for i, (_, typ, flags, _, _, size, _, _, align, _) in enumerate(secs):
            if flags & 2 and size and typ in (1, 8) and kind == (0 if flags & 4 else 2 if typ == 8 else 1):
                at = -(-at // max(align, 1)) * max(align, 1)
                offsets[i] = at
                at += size
                if at > MAX_CODE:
                    raise ValueError("code too large")
    block = bytearray(-(-at // 4) * 4)
    for i, o in offsets.items():
        if secs[i][1] == 1:
            block[o:o + secs[i][5]] = data[secs[i][4]:secs[i][4] + secs[i][5]]
    syms, symbols, starts, file, file_of = [], {}, [], "", {}   # syms: ("in", offset), ("abs", v), ("ext", name)
    for i in range(symtab[5] // 16):
        nm, value, _, info, _, shndx = struct.unpack_from(">IIIBBH", data, symtab[4] + i * 16)
        nm, bind, typ = string(nm), info >> 4, info & 15
        if typ == 4:
            file = nm
        if shndx == 0xFFF2:
            raise ValueError(f"common symbol {nm} (build with -fno-common)")
        syms.append(("ext", nm) if shndx == 0 and i else ("abs", value) if shndx == 0xFFF1 else
                    ("in", offsets[shndx] + value) if shndx in offsets else (None, nm))
        if shndx in offsets and nm and typ in (0, 1, 2):
            if bind == 0:
                file_of.setdefault(shndx, file)
            else:
                symbols[nm] = offsets[shndx] + value
            starts.append((offsets[shndx] + value, nm, shndx))
    starts = sorted({(o, n, file_of.get(sh, "")) for o, n, sh in starts})
    fixes = []
    for rela in secs:
        if rela[1] != 4 or rela[7] not in offsets:
            continue
        base = offsets[rela[7]]
        for k in range(rela[5] // 12):
            off, info, add = struct.unpack_from(">IIi", data, rela[4] + k * 12)
            typ, sym = info & 0xFF, info >> 8
            if sym >= len(syms) or off + (4 if typ in (1, 10, 11, 26) else 2) > secs[rela[7]][5]:
                raise ValueError("bad relocation")
            place, (where, s) = base + off, syms[sym]
            if where is None:
                raise ValueError(f"relocation to {s}, which isn't loaded")
            word = struct.unpack_from(">I", block, place & ~3)[0]
            if where == "ext":
                target = s + (f"+0x{add:X}" if add > 0 else f"-0x{-add:X}" if add < 0 else "")
            else:
                value = (s + add) & 0xFFFFFFFF
                target = f"{name}+0x{value:X}" if where == "in" else None
            rel = (value - place) if where == "in" else None
            if typ == 10 and word >> 26 == 18 and not word & 2:
                if rel is not None:
                    if rel & 3 or not -0x2000000 <= rel < 0x2000000:
                        raise ValueError(f"branch at {place:X} out of reach")
                    struct.pack_into(">I", block, place, (word & 0xFC000003) | (rel & 0x03FFFFFC))
                else:
                    fixes.append((place, word, "bl" if word & 1 else "b", target))
            elif typ == 11 and rel is not None and not rel & 3 and -0x8000 <= rel < 0x8000:
                struct.pack_into(">I", block, place, (word & 0xFFFF0003) | (rel & 0xFFFC))
            elif typ == 26 and rel is not None:
                struct.pack_into(">I", block, place, rel & 0xFFFFFFFF)
            elif typ == 1 and where == "abs":
                struct.pack_into(">I", block, place, value)
            elif typ == 1 and not place & 3:
                fixes.append((place, 0, "addr32", target))
            elif typ in (4, 6) and place & 3 == 2 and where != "abs":
                fixes.append((place - 2, word, "lo" if typ == 4 else "ha", target))
            else:
                raise ValueError(f"relocation type {typ} at {place:X} isn't one the app can place")
    return bytes(block), symbols, starts, sorted(fixes)


def code_text(game, name, data, sources, sources_sha256):
    """The code file: the block the app reserves and the entries that fill it, in the patch format."""
    block, symbols, starts, fixes = link(data, name)
    out = [f"# Generated by python3 patch.py build {game} from {', '.join(sources)}: the code",
           f"# of [code] {name} for the app to place. Edit the sources and build again, not this file.",
           f'sources_sha256 = "{sources_sha256}"', f"size = 0x{len(block):X}", "", "[symbols]"]
    out += [f"{n} = 0x{o:X}" for n, o in sorted(symbols.items(), key=lambda x: (x[1], x[0]))]
    cuts = sorted({0, len(block)} | {o for o, _, _ in starts if o < len(block)})
    names = {}
    for o, n, f in starts:
        names.setdefault(o, []).append(n + (f" ({f})" if f else ""))
    for a, b in zip(cuts, cuts[1:]):
        out += ["", f"# {', '.join(names.get(a, [])) or f'0x{a:X}'}", "[[array]]", f'address = "{name}+0x{a:X}"',
                f'value = "{block[a:b].hex().upper()}"']
        for o, w, key, t in fixes:
            if a <= o < b:
                out += ["[[be32]]", f'address = "{name}+0x{o:X}"', f"value = 0x{w:08X}", f'{key} = "{t}"']
    return "\n".join(out) + "\n"


def build(game, data=None):
    """Compile each [code] of a game and write its code file; `data`: an object to use instead."""
    folder = os.path.join(ROOT, "patches", game)
    path = os.path.join(folder, game + SUFFIX)
    if not os.path.isfile(path):
        sys.exit(f"no patches/{game}/{game}{SUFFIX}: give the name of a folder in patches/")
    code = tomllib.loads(open(path, encoding="utf-8").read()).get("code") or {}
    if not code:
        sys.exit(f"{game} has no [code] table: README.md, \"Your own code in C\", shows one.")
    for name, rec in code.items():
        if not isinstance(rec, dict) or not isinstance(rec.get("sources"), list) or rec.get("file") != f"{name}.code.toml" \
                or not all(plain_name(n) for n in rec["sources"]):
            sys.exit(f'{game}: write [code] {name} = {{ file = "{name}.code.toml", sources = ["stubs.S", "{name}.c"] }}')
        obj = data or compile_object(folder, rec["sources"])
        try:
            text = code_text(game, name, obj, rec["sources"], sources_hash(folder, rec["sources"]))
        except ValueError as e:
            sys.exit(f"{game}: [code] {name} can't be placed by the app: {e}")
        open(os.path.join(folder, rec["file"]), "w", encoding="utf-8").write(text)
        print(f"patches/{game}/{rec['file']}: {tomllib.loads(text)['size']} bytes of code. Put it beside the "
              "patch file, and commit it with the sources.")
    return 0


# ==== 6. new: a file to start from ================================================================

def xex_title_id(path):
    """The title ID in a default.xex's header (its execution info), or None."""
    try:
        data = open(path, "rb").read(0x10000)
        if data[:4] != b"XEX2":
            return None
        for i in range(struct.unpack_from(">I", data, 0x14)[0]):
            key, value = struct.unpack_from(">II", data, 0x18 + 8 * i)
            if key == 0x00040006:
                return f"{struct.unpack_from('>I', data, value + 12)[0]:08X}"
    except (OSError, struct.error):
        return None
    return None


def ask(what, rx, where):
    if not sys.stdin.isatty():
        sys.exit(f"give the {what}: {where}")
    while True:
        v = input(f"{what} ({where}): ").strip().upper()
        if re.fullmatch(rx, v):
            return v
        print(f"  that isn't a {what}: {where}")


def new(game, xex=None, title_id=None, version=None, base=ROOT):
    if not SNAKE.match(game):
        sys.exit(f"{game}: name the game in lowercase ASCII snake_case, like call_of_duty_world_at_war")
    path = os.path.join(base, "patches", game, game + SUFFIX)
    if os.path.exists(path):
        sys.exit(f"patches/{game}/{game}{SUFFIX} is already there: copy it to your patches folder and change it")
    title_id = title_id or (xex_title_id(xex) if xex else None)
    if xex and not title_id:
        print(f"{xex}: no title ID found in it (is it the game's default.xex?)")
    title_id = title_id or ask("title ID", r"[0-9A-F]{8}", "8 hex digits; patch.py reads it from the game's default.xex")
    version = version or ask("Game version", r"[0-9A-F]{16}",
                             "16 hex digits: the game's page in the app, under Patches; tap it to copy")
    title = " ".join(w.capitalize() for w in game.split("_"))
    os.makedirs(os.path.dirname(path), exist_ok=True)
    open(path, "w", encoding="utf-8").write(f'''# {title}: patches for XeniOS. README.md walks through each step.
title_name = "{title}"            # the game's name, as the app shows it
title_ids = ["{title_id}"]

[builds]                          # every version this file is for, by its Game version
stock = {{ hash = "{version}" }}

# [symbols]                       places found by a pattern, so one patch fits every version:
#                                 README.md, "One patch for every version"

# Your first patch: take the # off each line below, put in an address and what is there now, and
# check it with python3 patch.py check. README.md, "Change a number" and "Replace one instruction".
#
# [[patch]]
#     name = "No motion blur"
#     desc = "What the player gets, in a sentence."
#     author = "you"
#     is_enabled = false
#
#     [[patch.be32]]
#         address = 0x82000000    # where
#         expect = 1              # what is there now
#         value = 0               # what to write
''')
    print(f"patches/{game}/{game}{SUFFIX}: written. Next: README.md, \"Your first change in five minutes\".")
    return 0


# ==== 7. test =====================================================================================

def test():
    bad = []
    symbols = {"load": {"base": 0x82000000}, "field": {"base": "load", "at": 2, "read": "s16"},
               "scale": {"stock": 0x82000004, "read": "f32"}}
    bad.extend(symbol_problems(symbols))
    for invalid in ({"base": "x"}, {"read": "be24", "stock": 1}, {"base": "field", "read": "be8"}):
        if not list(symbol_problems({**symbols, "x": invalid})):
            bad.append(f"accepted invalid symbol {invalid}")
    for pattern, valid in (("7D 88 ?? ??  39", True), ("7D", True), ("7D ??", False), ("?? 7D", False), ("7D 8", False),
                           ("7D ?8 39", False), ("7 D", False), ("", False), (7, False)):
        if bool(list(symbol_problems({"x": {"pattern": pattern}}))) == valid:
            bad.append(f"wrong validation for pattern {pattern!r}")
    for kind, value, fields, valid in (
        ("be16", "field+4", {}, True), ("be16", "field+scale", {}, False),
        ("f32", "scale", {}, True), ("f64", "scale", {}, False),
        ("string", "A", {"null_terminated": True, "expect": "41 00"}, True),
        ("u16string", "A", {"null_terminated": True, "expect": "41 00"}, False),
    ):
        if bool(entry_problem(kind, fields, value, symbols)) == valid:
            bad.append(f"wrong validation for {kind} {value!r}")
    for name in ("BF.Main.xex", "hl2/bin/Client_360.dll", r"bin\client.dll"):
        if not valid_module_path(name):
            bad.append(f"rejected module {name}")
    for name in (None, "", "/a.dll", "a//b", "bin/", "c:/a.dll", r"bin\..\a.dll", "bin/NUL.dll"):
        if valid_module_path(name):
            bad.append(f"accepted invalid module {name}")
    for n, case in enumerate(CASES.strip().split("\n"), 1):          # the assembler
        at, code, want = (x.strip() for x in case.split(" | "))
        try:
            got = ", ".join(f"{w:08X}" + (f" {k}={t}" if k else "") for w, k, t, _ in
                            assemble(code.replace(" ; ", "\n"), Place.parse(at)))
        except AsmError as e:
            got = "error"
            if want != "error":
                bad.append(f"case {n} ({code}): {e}")
                continue
        if got != want:
            bad.append(f"case {n} ({code}): {got}, not {want}")
    block, symbols, _, fixes = link(test_object(), "t")             # the linker
    if (len(block), symbols, fixes) != (24, {"f": 4}, [(4, 0x38800000, "lo", "t+0x4")]):
        bad.append(f"link: the test object gives {len(block)} bytes, {symbols}, {fixes}")
    for why, edit in BROKEN.items():
        try:
            link(test_object(edit), "t")
            bad.append(f"link: a malformed object is placed: {why}")
        except ValueError:
            pass
    for data in (test_object()[:40], b"\x7fELF"):
        try:
            link(data, "t")
            bad.append("link: a truncated object is placed")
        except ValueError:
            pass
    try:
        link(base64.b64decode(EVERY_RELOCATION), "t")
        bad.append("link: a relocation the app can't place is written")
    except ValueError as e:
        if "relocation type" not in str(e):
            bad.append(f"link: every relocation: {e}")
    over = [{"address": "c+0x4", "value": 1, "edram": "extended"}, {"address": "c+0x4", "value": 2}]
    if written_over({"be32": over}) != ["c+0x4"] or written_over({"be32": over[::-1]}):   # the order of writes
        bad.append("check: a limited entry that a later one writes over is not caught")
    with tempfile.TemporaryDirectory() as tmp:                      # new writes a file check passes
        os.makedirs(os.path.join(tmp, "patches"))
        out = sys.stdout
        try:
            sys.stdout = open(os.devnull, "w")
            new("test_game", title_id="4D5307E6", version="19EB90F06A070ED6", base=tmp)
            r = Report()
            check_file(os.path.join(tmp, "patches", "test_game", "test_game" + SUFFIX), r, True)
        finally:
            sys.stdout.close()
            sys.stdout = out
        bad += [f"new: {p}" for p in r.problems + r.notes]
    print("\n".join(bad) or f"{len(CASES.strip().split(chr(10)))} assembler cases, {len(BROKEN) + 4} linker cases "
          f"and the new file: all pass")
    return 1 if bad else 0


def test_object(edit=None):
    """A small relocatable object: .text (li r3, 7; li r4, 0), its RELA (ADDR16_LO of f at +6),
    .symtab, .strtab and .bss; `edit(sections, put32, put16, bytes)` breaks it first."""
    b = bytearray(0x100 + 6 * 40)
    b[:7] = b"\x7fELF\x01\x02\x01"
    put16 = lambda at, v: struct.pack_into(">H", b, at, v & 0xFFFF)
    put32 = lambda at, v: struct.pack_into(">I", b, at, v & 0xFFFFFFFF)
    for at, v in ((16, 1), (18, 20), (20, 1), (32, 0x100), (40, 52), (46, 40), (48, 6), (0x40, 0x38600007),
                  (0x44, 0x38800000), (0x48, 6), (0x4C, (1 << 8) | 4), (0x70, 1), (0x74, 4)):
        (put16 if at in (16, 18, 40, 46, 48) else put32)(at, v)
    b[0x7C], b[0x81] = (1 << 4) | 2, ord("f")
    put16(0x7E, 1)
    secs = {1: [0, 1, 6, 0, 0x40, 8, 0, 0, 4, 0], 2: [0, 4, 0, 0, 0x48, 12, 3, 1, 4, 12],
            3: [0, 2, 0, 0, 0x60, 32, 4, 1, 4, 16], 4: [0, 3, 0, 0, 0x80, 3, 0, 0, 1, 0],
            5: [0, 8, 3, 0, 0, 16, 0, 0, 8, 0]}
    if edit:
        edit(secs, put32, put16, b)
    for i, f in secs.items():
        struct.pack_into(">10I", b, 0x100 + i * 40, *[x & 0xFFFFFFFF for x in f])
    return bytes(b)


_SIZE, _OFF, _LINK, _ENTSIZE, _ALIGN = 5, 4, 6, 9, 8
BROKEN = {   # objects the linker must refuse: (sections, put32, put16, bytes) -> broken
    "short section": lambda s, p32, p16, b: s[1].__setitem__(_SIZE, 1),
    "relocation far past": lambda s, p32, p16, b: p32(0x48, 0x100000),
    "relocation 1 past": lambda s, p32, p16, b: p32(0x48, 7),
    "relocation at -1": lambda s, p32, p16, b: p32(0x48, 0xFFFFFFFF),
    "ADDR32 in 2 bytes": lambda s, p32, p16, b: (p32(0x48, 6), p32(0x4C, (1 << 8) | 1)),
    "no such symbol": lambda s, p32, p16, b: p32(0x4C, (9 << 8) | 4),
    "RELA entry size": lambda s, p32, p16, b: s[2].__setitem__(_ENTSIZE, 13),
    "RELA size": lambda s, p32, p16, b: s[2].__setitem__(_SIZE, 13),
    "huge .bss": lambda s, p32, p16, b: s[5].__setitem__(_SIZE, 0x80000000),
    "16 MB .bss": lambda s, p32, p16, b: s[5].__setitem__(_SIZE, 16 << 20),
    "huge alignment": lambda s, p32, p16, b: s[5].__setitem__(_ALIGN, 0x80000000),
    "alignment 3": lambda s, p32, p16, b: s[5].__setitem__(_ALIGN, 3),
    "wrapping layout": lambda s, p32, p16, b: (s[5].__setitem__(_SIZE, 0x7FFFFFFC), s[1].__setitem__(_ALIGN, 0x1000)),
    "symtab links .bss": lambda s, p32, p16, b: s[3].__setitem__(_LINK, 5),
    "symtab links .text": lambda s, p32, p16, b: s[3].__setitem__(_LINK, 1),
    "symtab links 99": lambda s, p32, p16, b: s[3].__setitem__(_LINK, 99),
    "symtab entry size": lambda s, p32, p16, b: s[3].__setitem__(_ENTSIZE, 8),
    ".text off the end": lambda s, p32, p16, b: s[1].__setitem__(_OFF, 0xFFFFFFFC),
    ".text too long": lambda s, p32, p16, b: s[1].__setitem__(_SIZE, 0x10000),
    "strtab off the end": lambda s, p32, p16, b: s[4].__setitem__(_OFF, 0x80000000),
    "65535 sections": lambda s, p32, p16, b: p16(48, 0xFFFF),
    "section table off the end": lambda s, p32, p16, b: p32(32, 0xFFFFFFF0),
    "section entry size 8": lambda s, p32, p16, b: p16(46, 8),
    "two symbol tables": lambda s, p32, p16, b: s.__setitem__(5, [0, 2, 0, 0, 0x60, 32, 4, 1, 4, 16]),
}

# clang -target powerpc -fno-pic -Os of C and assembly with every relocation an object may have:
# REL14, ADDR16_HI, REL32 and ADDR16 to the game, which the app can't place, so build refuses it.
EVERY_RELOCATION = (
    "f0VMRgECAQAAAAAAAAAAAAABABQAAAABAAAAAAAAAAAAAAK0AAAAAAA0AAAAAAAoAAkABywDAABBggAAPIAAAGCEAAA4oAAAToAA"
    "IHwIAqaUIf/wkAEAFDygAACTwQAIfH4beDxgAACAgwAAgKUAAHyE8hSQgwAAfGUiFEgAAAE8YAAAV8QXeoPBAAg4YwAAfGMgLoBj"
    "AACAAQAUOCEAEHwIA6ZOgAAgAAAAAAAAAAAAAAAAAAAAAAAAAAQAAAULAAAAAAAAAAoAAAYFAAAAAAAAAA4AAAYEAAAAAAAAABIA"
    "AAcEAAAAAAAAACYAAAYGAAAAAAAAADIAAAoGAAAAAAAAADYAAAoEAAAAAAAAADoAAAYEAAAAAAAAAEIAAAoEAAAAAAAAAEgAAAUK"
    "AAAAAAAAAE4AAAsGAAAAAAAAAFoAAAsEAAAAAAAAAAAAAAUaAAAAAAAAAAQAAAcDAAAAAAAAAAgAAAoBAAAAAAAAAAwAAAYBAAAA"
    "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAADAAAFAAAAAAAAAAAAAAAAAwAAAQAAAAAAAAAAAAAAAAMAAAMAAABAAAAAAAAA"
    "AAAQAAABAAAAEQAAAAAAAAAAEAAAAAAAAC8AAAAAAAAAABAAAAAAAAAfAAAAAAAAAAAQAAAAAAAAAQAAAAAAAAAAEAAAAwAAACoA"
    "AAAYAAAAXBIAAAEAAAAJAAAAAAAAAAQRAAAFAAAAOgAAAAgAAAAIEQAAAwAucmVsYS50ZXh0AC5ic3MALnNoc3RydGFiAC5zdHJ0"
    "YWIALnN5bXRhYgAucmVsYS5kYXRhAABvZmZzZXRzAGNvdW50ZXIAZ2FtZV9mdW5jdGlvbgBnYW1lX3NtYWxsAGhvb2sAZ2FtZV92"
    "YWx1ZQB0YWJsZQBlZGdlAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAABgAAAAEAAAAGAAAAAAAA"
    "ADQAAAB0AAAAAAAAAAAAAAAEAAAAAAAAAAEAAAAEAAAAQAAAAAAAAAC4AAAAkAAAAAYAAAABAAAABAAAAAwAAAAwAAAAAQAAAAMA"
    "AAAAAAAAqAAAABAAAAAAAAAAAAAAAAQAAAAAAAAAKwAAAAQAAABAAAAAAAAAAUgAAAAwAAAABgAAAAMAAAAEAAAADAAAAAwAAAAI"
    "AAAAAwAAAAAAAAFIAAAABAAAAAAAAAAAAAAABAAAAAAAAAAjAAAAAgAAAAAAAAAAAAABeAAAAMAAAAAIAAAABAAAAAQAAAAQAAAA"
    "EQAAAAMAAAAAAAAAAAAAAjgAAAA2AAAAAAAAAAAAAAABAAAAAAAAABsAAAADAAAAAAAAAAAAAAJuAAAARQAAAAAAAAAAAAAAAQAA"
    "AAA=")

# The assembler's cases: AT | CODE (lines split at " ; ") | WORDS, or "error" for a block it refuses.
# WORDS: each word in hex, with b=, bl=, ha= or lo= and the place the app fills in when the game loads.
CASES = r"""
0 | cmpwi r4, -0x10 | 2C04FFF0
0 | cmpwi cr3, r4, -0x10 | 2D84FFF0
0 | cmplwi r4, 0x10 | 28040010
0 | cmplwi cr3, r4, 0x10 | 29840010
0 | cmpdi r4, -0x10 | 2C24FFF0
0 | cmpdi cr3, r4, -0x10 | 2DA4FFF0
0 | cmpldi r4, 0x10 | 28240010
0 | cmpldi cr3, r4, 0x10 | 29A40010
0 | cmpw r4, r5 | 7C042800
0 | cmpw cr3, r4, r5 | 7D842800
0 | cmplw r4, r5 | 7C042840
0 | cmplw cr3, r4, r5 | 7D842840
0 | cmpd r4, r5 | 7C242800
0 | cmpd cr3, r4, r5 | 7DA42800
0 | cmpld r4, r5 | 7C242840
0 | cmpld cr3, r4, r5 | 7DA42840
0 | blt 0x10 | 41800010
0 | blt cr3, 0x10 | 418C0010
0 | bltl 0x10 | 41800011
0 | bltl cr3, 0x10 | 418C0011
0 | bltlr | 4D800020
0 | bltlr cr3 | 4D8C0020
0 | bltctr | 4D800420
0 | bltctr cr3 | 4D8C0420
0 | bge 0x10 | 40800010
0 | bge cr3, 0x10 | 408C0010
0 | bgel 0x10 | 40800011
0 | bgel cr3, 0x10 | 408C0011
0 | bgelr | 4C800020
0 | bgelr cr3 | 4C8C0020
0 | bgectr | 4C800420
0 | bgectr cr3 | 4C8C0420
0 | bgt 0x10 | 41810010
0 | bgt cr3, 0x10 | 418D0010
0 | bgtl 0x10 | 41810011
0 | bgtl cr3, 0x10 | 418D0011
0 | bgtlr | 4D810020
0 | bgtlr cr3 | 4D8D0020
0 | bgtctr | 4D810420
0 | bgtctr cr3 | 4D8D0420
0 | ble 0x10 | 40810010
0 | ble cr3, 0x10 | 408D0010
0 | blel 0x10 | 40810011
0 | blel cr3, 0x10 | 408D0011
0 | blelr | 4C810020
0 | blelr cr3 | 4C8D0020
0 | blectr | 4C810420
0 | blectr cr3 | 4C8D0420
0 | beq 0x10 | 41820010
0 | beq cr3, 0x10 | 418E0010
0 | beql 0x10 | 41820011
0 | beql cr3, 0x10 | 418E0011
0 | beqlr | 4D820020
0 | beqlr cr3 | 4D8E0020
0 | beqctr | 4D820420
0 | beqctr cr3 | 4D8E0420
0 | bne 0x10 | 40820010
0 | bne cr3, 0x10 | 408E0010
0 | bnel 0x10 | 40820011
0 | bnel cr3, 0x10 | 408E0011
0 | bnelr | 4C820020
0 | bnelr cr3 | 4C8E0020
0 | bnectr | 4C820420
0 | bnectr cr3 | 4C8E0420
0 | bso 0x10 | 41830010
0 | bso cr3, 0x10 | 418F0010
0 | bsol 0x10 | 41830011
0 | bsol cr3, 0x10 | 418F0011
0 | bsolr | 4D830020
0 | bsolr cr3 | 4D8F0020
0 | bsoctr | 4D830420
0 | bsoctr cr3 | 4D8F0420
0 | bns 0x10 | 40830010
0 | bns cr3, 0x10 | 408F0010
0 | bnsl 0x10 | 40830011
0 | bnsl cr3, 0x10 | 408F0011
0 | bnslr | 4C830020
0 | bnslr cr3 | 4C8F0020
0 | bnsctr | 4C830420
0 | bnsctr cr3 | 4C8F0420
0 | fnmadds. f1, f2, f3, f4 | EC2220FF
0 | fnmsubs. f1, f2, f3, f4 | EC2220FD
0 | frsqrte. f1, f2 | FC201035
0 | fnmadds f1, f2, f3, f4 | EC2220FE
0 | fnmsubs f1, f2, f3, f4 | EC2220FC
0 | frsqrte f1, f2 | FC201034
0 | ba 0x100 | 48000102
0 | bla 0x1fffffc | 49FFFFFF
0 | ld r3, -8(r4) | E864FFF8
0 | std r3, 0x7ffc(r1) | F8617FFC
0 | mfspr r3, 1023 | 7C7FFAA6
0 | mtspr 1013, r3 | 7C75FBA6
0 | mfspr r3, lr | 7C6802A6
0 | mtspr ctr, r3 | 7C6903A6
0 | li r3, -0x8000 | 38608000
0 | lis r3, 0xffff | 3C60FFFF
0 | ori r3, r3, 0xffff | 6063FFFF
0x82000100 | top: nop ; b top ; bne cr1, top ; bdnz top | 60000000, 4BFFFFFC, 4086FFF8, 4200FFF4
cave+0x20 | b cave ; bl cave+0x40 | 4BFFFFE0, 4800001D
cave | b next+4 ; next: nop ; nop | 48000008, 60000000, 60000000
cave+0x10 | loop: addic. r3, r3, -1 ; bne loop ; beq cr7, loop+8 | 3463FFFF, 4082FFFC, 419E0000
cave | b func ; bl func+0x8 ; b 0x82000000 | 48000000 b=func, 48000001 bl=func+0x8, 48000000 b=0x82000000
0x82000000 | b 0x82000010 ; bl 0x81fffff0 | 48000010, 4BFFFFED
0 | ba 0xffffff00 ; bla 0xfe000000 | 4BFFFF02, 4A000003
cave | lis r11, ha(sym+0x10) ; lfs f0, lo(sym+0x10)(r11) | 3D600000 ha=sym+0x10, C00B0000 lo=sym+0x10
cave | addi r3, r3, lo(a+0xc-b) | 38630000 lo=a+0xc-b
cave+0x8 | lis r3, ha(top) ; addi r3, r3, lo(top) ; top: nop | 3C600000 ha=cave+0x10, 38630000 lo=cave+0x10, 60000000
0 | .long 0x12345678, -1, 0xFFFFFFFF, -0x80000000 ; .float 1.5, -0.25, 0.1, 1e38, -3.4e38 | 12345678, FFFFFFFF, FFFFFFFF, 80000000, 3FC00000, BE800000, 3DCCCCCD, 7E967699, FF7FC99E
0 | x: .long 7 ; y: lwz r3, 0(r4) | 00000007, 80640000
0 | li r3, 0xFFFFFFFFFFFFFFFF | error
0 | li r3, 0x123456789 | error
0 | li r3, 99999999999 | error
0 | lis r3, 0x10000 | error
0 | li r3, 0x8000 | error
0 | .long 0x100000000 | error
0 | .long -0x80000001 | error
0 | .float 1e39 | error
0 | .float 1_000.0 | error
0 | .float 0x10 | error
0 | .float inf | error
0 | .long | error
0 | .float | error
0 | .align 4 | error
0 | li r3, ٣ | error
0 | li r3, 1 | error
0 | mr r٣, r4 | error
0 | mfspr r3, 1024 | error
0 | mtspr -1, r3 | error
0 | ba 0x82000000 | error
0 | ba 0x102 | error
0 | ba sym | error
0 | ld r3, 6(r4) | error
cave | b cave+0xFFFFFFFF+0x1 | error
cave | bne other | error
0 | x: nop ; x: nop | error
0 | frob r3 | error
0 | nop ; b 0x2000004 | error
0x100000000 | nop | error
"""


def main(argv):
    cmd, args = (argv[0], argv[1:]) if argv else (None, [])
    if cmd == "check":
        return check(args)
    if cmd == "build" and len(args) == 1:
        return build(args[0])
    if cmd == "new" and len(args) in (1, 2):
        return new(args[0], args[1] if len(args) == 2 else None)
    if cmd == "test" and not args:
        return test()
    print(__doc__.split("\n\nREADME")[0].strip())
    return 0 if cmd in (None, "-h", "--help", "help") else 1


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv[1:]))
    except KeyboardInterrupt:
        sys.exit(1)
