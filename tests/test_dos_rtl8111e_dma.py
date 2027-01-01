"""Execute the unprivileged real 16-bit C ABI fixture, not a NIC driver."""
import sys
from pathlib import Path
from dos_linked import linked_probe
from unicorn import UC_HOOK_INTR
from unicorn.x86_const import UC_X86_REG_AX

cpu, _, invoke = linked_probe(Path(sys.argv[1]), "RTLDMAT")
def unexpected(*args):
    raise AssertionError("DMA fixture must not execute a DOS/BIOS interrupt")
cpu.hook_add(UC_HOOK_INTR, unexpected)
invoke("whp_dos_dma_abi_test")
assert cpu.reg_read(UC_X86_REG_AX) == 0
print("RTL8111E real 16-bit DMA mapping ABI fixture passed")
