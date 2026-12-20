# Native Inferno kernel in QEMU

`build-and-boot.sh` builds the native 386 Inferno kernel `os/pc/pccog` with
Inferno's own compilers and boots it in QEMU, with the console on the serial
line. Run it in Linux or WSL:

```
WORK=$HOME/p9build tests/native-qemu/build-and-boot.sh
```

It needs gcc with 32-bit support (`gcc-multilib`, `libc6-dev-i386`),
`qemu-system-i386` and `python3`. The first run builds mk, the host libraries,
8c/8a/8l, iyacc, data2s, ksize, ndate and limbo in `$WORK/fernos`; later runs
copy only the changed sources and rebuild the kernel (`REBUILD=1` starts
again). Logs are in `$WORK/logs/fernos`.

The kernel's init is `os/init/cogtest.b`. It checks:

- the OpenCog device `#O`: it reads `stats` and makes an atom in its process's
  AtomSpace
- the Limbo `cogfs`, mounted on `/n/cog`: `cog -f conform.cog` must give
  `conform.out` byte for byte
- QEMU's user network: it configures the RTL8139 as 10.0.2.15, mounts
  cogfsd from the host (`tcp!10.0.2.2!5647`) on `/n/cogfsd` with Styx,
  lists it and writes `(Concept "frominferno")`, which the host then reads
  back with plan9port's `9p`

The network check runs when `$COGFSD` names a cogfsd binary (by default
`../cogfsd/build/cogfsd` beside this repository); otherwise it is skipped.
The script ends with `native-qemu: ok` when every check passes.

The kernel is a Plan 9 a.out; the script turns it into a multiboot image and
QEMU loads `plan9.ini` (`console=0 b115200`, `ether0=type=rtl8139`) at
0x1240, where the kernel looks for it.
