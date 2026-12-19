#include "Cpu6502.h"

namespace bk
{
namespace
{
    // base cycle counts (page crossings ignored; good enough for frame budgets)
    const uint8_t kCycles[256] = {
        7,6,2,8,3,3,5,5,3,2,2,2,4,4,6,6, 2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,
        6,6,2,8,3,3,5,5,4,2,2,2,4,4,6,6, 2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,
        6,6,2,8,3,3,5,5,3,2,2,2,3,4,6,6, 2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,
        6,6,2,8,3,3,5,5,4,2,2,2,5,4,6,6, 2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,
        2,6,2,6,3,3,3,3,2,2,2,2,4,4,4,4, 2,6,2,6,4,4,4,4,2,5,2,5,5,5,5,5,
        2,6,2,6,3,3,3,3,2,2,2,2,4,4,4,4, 2,5,2,5,4,4,4,4,2,4,2,4,4,4,4,4,
        2,6,2,8,3,3,5,5,2,2,2,2,4,4,6,6, 2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,
        2,6,2,8,3,3,5,5,2,2,2,2,4,4,6,6, 2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,
    };
    constexpr uint16_t kSentinel = 0xfff0;   // return address used by call()
}

uint8_t Cpu6502::rd (uint16_t addr)
{
    if (addr >= 0xd000 && addr < 0xe000 && onRead) return onRead (addr);
    return mem[addr];
}

void Cpu6502::wr (uint16_t addr, uint8_t value)
{
    if (addr >= 0xd000 && addr < 0xe000)
    {
        if (onWrite) onWrite (addr, value);
        if (addr >= 0xd400 && addr < 0xd800) return;   // SID: write-only, not memory
    }
    mem[addr] = value;
}

uint8_t Cpu6502::status (bool brk) const
{
    return (uint8_t) ((n ? 0x80 : 0) | (v ? 0x40 : 0) | 0x20 | (brk ? 0x10 : 0) | (d ? 0x08 : 0)
                      | (i ? 0x04 : 0) | (z ? 0x02 : 0) | (c ? 0x01 : 0));
}

void Cpu6502::setStatus (uint8_t p)
{
    n = p & 0x80; v = p & 0x40; d = p & 0x08; i = p & 0x04; z = p & 0x02; c = p & 0x01;
}

void Cpu6502::adc (uint8_t m)
{
    if (d)
    {
        int lo = (a & 0x0f) + (m & 0x0f) + (c ? 1 : 0);
        int hi = (a >> 4) + (m >> 4);
        if (lo > 9) { lo += 6; ++hi; }
        z = ((a + m + (c ? 1 : 0)) & 0xff) == 0;
        n = (hi & 0x08) != 0;
        v = ((((hi << 4) ^ a) & 0x80) != 0) && (((a ^ m) & 0x80) == 0);
        if (hi > 9) hi += 6;
        c = hi > 15;
        a = (uint8_t) (((hi << 4) | (lo & 0x0f)) & 0xff);
        return;
    }
    const int r = a + m + (c ? 1 : 0);
    v = (~(a ^ m) & (a ^ r) & 0x80) != 0;
    c = r > 0xff;
    a = (uint8_t) r;
    nz (a);
}

void Cpu6502::sbc (uint8_t m)
{
    if (d)
    {
        const int borrow = c ? 0 : 1;
        int lo = (a & 0x0f) - (m & 0x0f) - borrow;
        int hi = (a >> 4) - (m >> 4);
        if (lo < 0) { lo -= 6; --hi; }
        if (hi < 0) hi -= 6;
        const int r = a - m - borrow;
        c = r >= 0;
        v = ((a ^ m) & (a ^ r) & 0x80) != 0;
        nz ((uint8_t) r);
        a = (uint8_t) (((hi << 4) | (lo & 0x0f)) & 0xff);
        return;
    }
    adc ((uint8_t) ~m);
}

bool Cpu6502::call (uint16_t address, uint8_t acc, uint64_t maxCycles, bool asIrq)
{
    jammed = false;
    if (asIrq)
    {
        push ((uint8_t) (kSentinel >> 8));
        push ((uint8_t) (kSentinel & 0xff));
        push (status (false));
        push (acc); push (x); push (y);
        i = true;
    }
    else
    {
        const uint16_t ret = (uint16_t) (kSentinel - 1);
        push ((uint8_t) (ret >> 8));
        push ((uint8_t) (ret & 0xff));
    }
    a = acc;
    pc = address;
    const uint64_t end = cycles + maxCycles;
    while (cycles < end)
    {
        if (pc == kSentinel) return true;
        step();
        if (jammed) return false;
    }
    return false;
}

void Cpu6502::installKernalStubs()
{
    // $EA31: JMP $EA81    $EA81: PLA TAY PLA TAX PLA RTI
    const uint8_t ea31[] = { 0x4c, 0x81, 0xea };
    const uint8_t ea81[] = { 0x68, 0xa8, 0x68, 0xaa, 0x68, 0x40 };
    for (int k = 0; k < 3; ++k) mem[0xea31 + k] = ea31[k];
    for (int k = 0; k < 6; ++k) mem[0xea81 + k] = ea81[k];
    // $FF48 KERNAL IRQ entry for code that jumps there
    const uint8_t ff48[] = { 0x48, 0x8a, 0x48, 0x98, 0x48, 0x6c, 0x14, 0x03 };   // PHA TXA PHA TYA PHA JMP ($0314)
    for (int k = 0; k < 8; ++k) mem[0xff48 + k] = ff48[k];
}

void Cpu6502::step()
{
    const uint8_t op = rd (pc++);
    cycles += kCycles[op];

    auto imm  = [&] { return pc++; };
    auto zp   = [&] { return (uint16_t) rd (pc++); };
    auto zpx  = [&] { return (uint16_t) ((rd (pc++) + x) & 0xff); };
    auto zpy  = [&] { return (uint16_t) ((rd (pc++) + y) & 0xff); };
    auto ab   = [&] { const uint16_t r = rd16 (pc); pc += 2; return r; };
    auto abx  = [&] { const uint16_t r = (uint16_t) (rd16 (pc) + x); pc += 2; return r; };
    auto aby  = [&] { const uint16_t r = (uint16_t) (rd16 (pc) + y); pc += 2; return r; };
    auto inx  = [&] { const uint8_t p = (uint8_t) (rd (pc++) + x); return (uint16_t) (mem[p] | (mem[(uint8_t) (p + 1)] << 8)); };
    auto iny  = [&] { const uint8_t p = rd (pc++); return (uint16_t) ((mem[p] | (mem[(uint8_t) (p + 1)] << 8)) + y); };
    auto branch = [&] (bool cond)
    {
        const int8_t off = (int8_t) rd (pc++);
        if (cond) { pc = (uint16_t) (pc + off); ++cycles; }
    };
    // read-modify-write helpers
    auto asl = [&] (uint8_t m) { c = m & 0x80; m = (uint8_t) (m << 1); nz (m); return m; };
    auto lsr = [&] (uint8_t m) { c = m & 0x01; m = (uint8_t) (m >> 1); nz (m); return m; };
    auto rol = [&] (uint8_t m) { const bool o = c; c = m & 0x80; m = (uint8_t) ((m << 1) | (o ? 1 : 0)); nz (m); return m; };
    auto ror = [&] (uint8_t m) { const bool o = c; c = m & 0x01; m = (uint8_t) ((m >> 1) | (o ? 0x80 : 0)); nz (m); return m; };
    auto rmw = [&] (uint16_t ad, auto fn) { const uint8_t r = fn (rd (ad)); wr (ad, r); return r; };

    // the eight addressing modes of the "cc = 01" group, by bits 2..4
    auto groupAddr = [&] (uint8_t o) -> uint16_t
    {
        switch ((o >> 2) & 7)
        {
            case 0: return inx();
            case 1: return zp();
            case 2: return imm();
            case 3: return ab();
            case 4: return iny();
            case 5: return zpx();
            case 6: return aby();
            default: return abx();
        }
    };

    switch (op)
    {
        // ---- loads / stores
        case 0xa9: case 0xa5: case 0xb5: case 0xad: case 0xbd: case 0xb9: case 0xa1: case 0xb1:
            a = rd (groupAddr (op)); nz (a); break;
        case 0xa2: x = rd (imm()); nz (x); break;
        case 0xa6: x = rd (zp());  nz (x); break;
        case 0xb6: x = rd (zpy()); nz (x); break;
        case 0xae: x = rd (ab());  nz (x); break;
        case 0xbe: x = rd (aby()); nz (x); break;
        case 0xa0: y = rd (imm()); nz (y); break;
        case 0xa4: y = rd (zp());  nz (y); break;
        case 0xb4: y = rd (zpx()); nz (y); break;
        case 0xac: y = rd (ab());  nz (y); break;
        case 0xbc: y = rd (abx()); nz (y); break;
        case 0x85: case 0x95: case 0x8d: case 0x9d: case 0x99: case 0x81: case 0x91:
            wr (groupAddr (op), a); break;
        case 0x86: wr (zp(), x); break;
        case 0x96: wr (zpy(), x); break;
        case 0x8e: wr (ab(), x); break;
        case 0x84: wr (zp(), y); break;
        case 0x94: wr (zpx(), y); break;
        case 0x8c: wr (ab(), y); break;

        // ---- ALU (cc = 01 group)
        case 0x09: case 0x05: case 0x15: case 0x0d: case 0x1d: case 0x19: case 0x01: case 0x11:
            a |= rd (groupAddr (op)); nz (a); break;
        case 0x29: case 0x25: case 0x35: case 0x2d: case 0x3d: case 0x39: case 0x21: case 0x31:
            a &= rd (groupAddr (op)); nz (a); break;
        case 0x49: case 0x45: case 0x55: case 0x4d: case 0x5d: case 0x59: case 0x41: case 0x51:
            a ^= rd (groupAddr (op)); nz (a); break;
        case 0x69: case 0x65: case 0x75: case 0x6d: case 0x7d: case 0x79: case 0x61: case 0x71:
            adc (rd (groupAddr (op))); break;
        case 0xe9: case 0xeb: case 0xe5: case 0xf5: case 0xed: case 0xfd: case 0xf9: case 0xe1: case 0xf1:
            sbc (rd (op == 0xeb ? imm() : groupAddr (op))); break;
        case 0xc9: case 0xc5: case 0xd5: case 0xcd: case 0xdd: case 0xd9: case 0xc1: case 0xd1:
            cmp (a, rd (groupAddr (op))); break;
        case 0xe0: cmp (x, rd (imm())); break;
        case 0xe4: cmp (x, rd (zp())); break;
        case 0xec: cmp (x, rd (ab())); break;
        case 0xc0: cmp (y, rd (imm())); break;
        case 0xc4: cmp (y, rd (zp())); break;
        case 0xcc: cmp (y, rd (ab())); break;
        case 0x24: { const uint8_t m = rd (zp()); z = (a & m) == 0; n = m & 0x80; v = m & 0x40; break; }
        case 0x2c: { const uint8_t m = rd (ab()); z = (a & m) == 0; n = m & 0x80; v = m & 0x40; break; }

        // ---- shifts / inc / dec
        case 0x0a: a = asl (a); break;
        case 0x4a: a = lsr (a); break;
        case 0x2a: a = rol (a); break;
        case 0x6a: a = ror (a); break;
        case 0x06: rmw (zp(), asl); break;  case 0x16: rmw (zpx(), asl); break;
        case 0x0e: rmw (ab(), asl); break;  case 0x1e: rmw (abx(), asl); break;
        case 0x46: rmw (zp(), lsr); break;  case 0x56: rmw (zpx(), lsr); break;
        case 0x4e: rmw (ab(), lsr); break;  case 0x5e: rmw (abx(), lsr); break;
        case 0x26: rmw (zp(), rol); break;  case 0x36: rmw (zpx(), rol); break;
        case 0x2e: rmw (ab(), rol); break;  case 0x3e: rmw (abx(), rol); break;
        case 0x66: rmw (zp(), ror); break;  case 0x76: rmw (zpx(), ror); break;
        case 0x6e: rmw (ab(), ror); break;  case 0x7e: rmw (abx(), ror); break;
        case 0xe6: case 0xf6: case 0xee: case 0xfe:
        {
            const uint16_t ad = op == 0xe6 ? zp() : op == 0xf6 ? zpx() : op == 0xee ? ab() : abx();
            const uint8_t r = (uint8_t) (rd (ad) + 1); wr (ad, r); nz (r); break;
        }
        case 0xc6: case 0xd6: case 0xce: case 0xde:
        {
            const uint16_t ad = op == 0xc6 ? zp() : op == 0xd6 ? zpx() : op == 0xce ? ab() : abx();
            const uint8_t r = (uint8_t) (rd (ad) - 1); wr (ad, r); nz (r); break;
        }
        case 0xe8: ++x; nz (x); break;
        case 0xc8: ++y; nz (y); break;
        case 0xca: --x; nz (x); break;
        case 0x88: --y; nz (y); break;

        // ---- transfers / stack / flags
        case 0xaa: x = a; nz (x); break;
        case 0xa8: y = a; nz (y); break;
        case 0x8a: a = x; nz (a); break;
        case 0x98: a = y; nz (a); break;
        case 0xba: x = sp; nz (x); break;
        case 0x9a: sp = x; break;
        case 0x48: push (a); break;
        case 0x68: a = pop(); nz (a); break;
        case 0x08: push (status (true)); break;
        case 0x28: setStatus (pop()); break;
        case 0x18: c = false; break;  case 0x38: c = true; break;
        case 0x58: i = false; break;  case 0x78: i = true; break;
        case 0xb8: v = false; break;
        case 0xd8: d = false; break;  case 0xf8: d = true; break;

        // ---- jumps / branches
        case 0x4c: pc = ab(); break;
        case 0x6c:
        {
            const uint16_t p = ab();
            pc = (uint16_t) (rd (p) | (rd ((uint16_t) ((p & 0xff00) | ((p + 1) & 0xff))) << 8));
            break;
        }
        case 0x20: { const uint16_t t = ab(); const uint16_t r = (uint16_t) (pc - 1); push ((uint8_t) (r >> 8)); push ((uint8_t) r); pc = t; break; }
        case 0x60: { const uint8_t lo = pop(); const uint8_t hi = pop(); pc = (uint16_t) (((hi << 8) | lo) + 1); break; }
        case 0x40: { setStatus (pop()); const uint8_t lo = pop(); const uint8_t hi = pop(); pc = (uint16_t) ((hi << 8) | lo); break; }
        case 0x00:
        {
            const uint16_t r = (uint16_t) (pc + 1);
            push ((uint8_t) (r >> 8)); push ((uint8_t) r); push (status (true)); i = true;
            pc = rd16 (0xfffe);
            if (pc == 0) jammed = true;
            break;
        }
        case 0x10: branch (! n); break;  case 0x30: branch (n); break;
        case 0x50: branch (! v); break;  case 0x70: branch (v); break;
        case 0x90: branch (! c); break;  case 0xb0: branch (c); break;
        case 0xd0: branch (! z); break;  case 0xf0: branch (z); break;

        // ---- NOPs (documented and undocumented)
        case 0xea: case 0x1a: case 0x3a: case 0x5a: case 0x7a: case 0xda: case 0xfa: break;
        case 0x80: case 0x82: case 0x89: case 0xc2: case 0xe2: case 0x04: case 0x44: case 0x64:
        case 0x14: case 0x34: case 0x54: case 0x74: case 0xd4: case 0xf4: ++pc; break;
        case 0x0c: case 0x1c: case 0x3c: case 0x5c: case 0x7c: case 0xdc: case 0xfc: pc += 2; break;

        // ---- common undocumented opcodes
        case 0xa7: a = x = rd (zp());  nz (a); break;                         // LAX
        case 0xb7: a = x = rd (zpy()); nz (a); break;
        case 0xaf: a = x = rd (ab());  nz (a); break;
        case 0xbf: a = x = rd (aby()); nz (a); break;
        case 0xa3: a = x = rd (inx()); nz (a); break;
        case 0xb3: a = x = rd (iny()); nz (a); break;
        case 0xab: a = x = rd (imm()); nz (a); break;
        case 0x87: wr (zp(), a & x); break;                                   // SAX
        case 0x97: wr (zpy(), a & x); break;
        case 0x8f: wr (ab(), a & x); break;
        case 0x83: wr (inx(), a & x); break;
        case 0xc7: case 0xd7: case 0xcf: case 0xdf: case 0xdb: case 0xc3: case 0xd3:   // DCP
        {
            const uint16_t ad = op == 0xc7 ? zp() : op == 0xd7 ? zpx() : op == 0xcf ? ab() : op == 0xdf ? abx()
                              : op == 0xdb ? aby() : op == 0xc3 ? inx() : iny();
            const uint8_t r = (uint8_t) (rd (ad) - 1); wr (ad, r); cmp (a, r); break;
        }
        case 0xe7: case 0xf7: case 0xef: case 0xff: case 0xfb: case 0xe3: case 0xf3:   // ISC
        {
            const uint16_t ad = op == 0xe7 ? zp() : op == 0xf7 ? zpx() : op == 0xef ? ab() : op == 0xff ? abx()
                              : op == 0xfb ? aby() : op == 0xe3 ? inx() : iny();
            const uint8_t r = (uint8_t) (rd (ad) + 1); wr (ad, r); sbc (r); break;
        }
        case 0x07: case 0x17: case 0x0f: case 0x1f: case 0x1b: case 0x03: case 0x13:   // SLO
        {
            const uint16_t ad = op == 0x07 ? zp() : op == 0x17 ? zpx() : op == 0x0f ? ab() : op == 0x1f ? abx()
                              : op == 0x1b ? aby() : op == 0x03 ? inx() : iny();
            const uint8_t r = asl (rd (ad)); wr (ad, r); a |= r; nz (a); break;
        }
        case 0x27: case 0x37: case 0x2f: case 0x3f: case 0x3b: case 0x23: case 0x33:   // RLA
        {
            const uint16_t ad = op == 0x27 ? zp() : op == 0x37 ? zpx() : op == 0x2f ? ab() : op == 0x3f ? abx()
                              : op == 0x3b ? aby() : op == 0x23 ? inx() : iny();
            const uint8_t r = rol (rd (ad)); wr (ad, r); a &= r; nz (a); break;
        }
        case 0x47: case 0x57: case 0x4f: case 0x5f: case 0x5b: case 0x43: case 0x53:   // SRE
        {
            const uint16_t ad = op == 0x47 ? zp() : op == 0x57 ? zpx() : op == 0x4f ? ab() : op == 0x5f ? abx()
                              : op == 0x5b ? aby() : op == 0x43 ? inx() : iny();
            const uint8_t r = lsr (rd (ad)); wr (ad, r); a ^= r; nz (a); break;
        }
        case 0x67: case 0x77: case 0x6f: case 0x7f: case 0x7b: case 0x63: case 0x73:   // RRA
        {
            const uint16_t ad = op == 0x67 ? zp() : op == 0x77 ? zpx() : op == 0x6f ? ab() : op == 0x7f ? abx()
                              : op == 0x7b ? aby() : op == 0x63 ? inx() : iny();
            const uint8_t r = ror (rd (ad)); wr (ad, r); adc (r); break;
        }
        case 0x0b: case 0x2b: a &= rd (imm()); nz (a); c = n; break;          // ANC
        case 0x4b: a &= rd (imm()); a = lsr (a); break;                       // ALR
        case 0x6b: a &= rd (imm()); a = ror (a); c = a & 0x40; v = ((a >> 6) ^ (a >> 5)) & 1; break;  // ARR
        case 0xcb: { const int r = (a & x) - rd (imm()); c = r >= 0; x = (uint8_t) r; nz (x); break; }  // AXS

        default:                                                              // KIL / unknown
            jammed = true;
            --pc;
            break;
    }
}

} // namespace bk
