#pragma once
// Small 6502 / 6510 emulator for running the player routine of .sid files
// (all documented opcodes plus the common undocumented ones that players use).
// Memory is a flat 64 KB array; reads and writes go through callbacks so the
// caller can catch SID register writes.

#include <array>
#include <cstdint>
#include <functional>

namespace bk
{

class Cpu6502
{
public:
    std::array<uint8_t, 65536> mem {};
    std::function<uint8_t (uint16_t)>        onRead;    // optional: I/O reads ($D000-$DFFF)
    std::function<void (uint16_t, uint8_t)>  onWrite;   // optional: I/O writes ($D000-$DFFF)

    uint16_t pc = 0;
    uint8_t a = 0, x = 0, y = 0, sp = 0xff;
    bool c = false, z = false, i = true, d = false, v = false, n = false;
    uint64_t cycles = 0;
    bool jammed = false;

    // Calls a subroutine like JSR and runs until it returns or maxCycles pass.
    // asIrq: enter like the KERNAL IRQ entry ($FF48): status, A, X, Y on the stack,
    // so handlers that end with RTI or JMP $EA31/$EA81 return properly
    // (installKernalStubs() puts the exit code at $EA31/$EA81).
    // Returns false on a jam or a timeout.
    bool call (uint16_t address, uint8_t acc, uint64_t maxCycles, bool asIrq = false);
    void installKernalStubs();

    // Runs one instruction.
    void step();

private:
    uint8_t rd (uint16_t addr);
    void    wr (uint16_t addr, uint8_t value);
    uint16_t rd16 (uint16_t addr) { return (uint16_t) (rd (addr) | (rd ((uint16_t) (addr + 1)) << 8)); }
    void push (uint8_t value)     { mem[0x100 + sp] = value; --sp; }
    uint8_t pop()                 { ++sp; return mem[0x100 + sp]; }
    uint8_t status (bool brk) const;
    void setStatus (uint8_t p);
    void nz (uint8_t value)       { z = value == 0; n = (value & 0x80) != 0; }

    void adc (uint8_t value);
    void sbc (uint8_t value);
    void cmp (uint8_t reg, uint8_t value) { const int r = reg - value; c = r >= 0; nz ((uint8_t) r); }
};

} // namespace bk
