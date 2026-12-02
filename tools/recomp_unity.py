"""UnityPlayer's video codec uses SIMD forms missing from the pinned translator."""

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "vendor/Recomp-Framework/tools"))
import recomp64

original_mmx = recomp64.FuncGen.mmx
original_vec = recomp64.FuncGen.vec


def mmx(self, insn, mnemonic, ops):
    def mm(op):
        return f"C.mm[{self.rn(op.reg)[2:]}]"

    if mnemonic == "pextrw" and self.ismm(ops[1]):
        shift = 16 * (ops[2].imm & 3)
        self.e(self.wr(ops[0], f"(uint16_t)({mm(ops[1])} >> {shift})"))
        return True
    if ops and self.ismm(ops[0]):
        dest = mm(ops[0])
        if mnemonic == "movdq2q":
            self.e(f"{dest} = {self.xmm(ops[1])}.q[0];")
            return True
        if mnemonic in ("pshufw", "psadbw", "pmaddubsw"):
            src = mm(ops[1]) if self.ismm(ops[1]) else self.rd(ops[1])
            if mnemonic == "pshufw":
                words = ", ".join(f"s.w[{(ops[2].imm >> k) & 3}]" for k in (0, 2, 4, 6))
                body = f"MM64 r = {{.w = {{{words}}}}}; {dest} = r.q[0];"
            elif mnemonic == "psadbw":
                body = f"unsigned sum = 0; for (int k=0;k<8;k++) sum += __builtin_abs(d.b[k]-s.b[k]); {dest} = sum;"
            else:
                body = ("MM64 r; for (int k=0;k<4;k++) { int i=2*k; int n=d.b[i]*s.c[i]+d.b[i+1]*s.c[i+1]; "
                        f"r.h[k]=n < -32768 ? -32768 : n > 32767 ? 32767 : n; }} {dest}=r.q[0];")
            self.e(f"{{ MM64 s={{.q={{{src}}}}}, d={{.q={{{dest}}}}}; {body} }}")
            return True
    return original_mmx(self, insn, mnemonic, ops)


def vec(self, insn, mnemonic, ops):
    if 0x160010000 <= self.addr < 0x160020000 and mnemonic in ("pshufb", "pmaddubsw") and self.isx(ops[0]):
        dest = self.xmm(ops[0])
        src = self.xmm(ops[1]) if self.isx(ops[1]) else f"rdx({self.ea(ops[1])})"
        self.e(f"{dest} = house_{mnemonic}({dest}, {src});")
        return True
    if mnemonic == "mpsadbw" and self.isx(ops[0]):
        dest = self.xmm(ops[0])
        src = self.xmm(ops[1]) if self.isx(ops[1]) else f"rdx({self.ea(ops[1])})"
        imm = ops[2].imm
        self.e(f"{{ XMM d={dest}, s={src}, r; for(int k=0;k<8;k++) {{ unsigned sum=0; "
               f"for(int j=0;j<4;j++) sum+=__builtin_abs(d.b[{imm & 4}+k+j]-s.b[{4*(imm & 3)}+j]); "
               f"r.w[k]=sum; }} {dest}=r; }}")
        return True
    return original_vec(self, insn, mnemonic, ops)


if __name__ == "__main__":
    recomp64.FuncGen.mmx = mmx
    recomp64.FuncGen.vec = vec
    recomp64.main()
