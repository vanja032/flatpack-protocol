# Flatpack Protocol

Experimental Linux kernel module that handles a custom Ethernet EtherType for the Flatpack protocol. It parses a compact 10-byte header and exposes per-CPU runtime statistics via debugfs.

## Quick start

Requirements: Linux with kernel headers for your running kernel, `make`, and a compiler toolchain.

Build the module:

```bash
cd kmod
make          # in-tree build

# or
make build    # out-of-tree build to kmod/build/

# or just simply run script build.sh
sudo chmod +x build.sh
./build.sh
```

Load the module (adjust parameters as needed):

```bash
sudo insmod kmod/flatpack_kmod.ko eth_type=0x88B5 ifname=eth0 log_level=1
```

Verify it’s loaded:

```bash
dmesg | grep -i flatpack
```

View runtime stats (debugfs):

```bash
sudo cat /sys/kernel/debug/flatpack/stats
```

Unload:

```bash
sudo rmmod flatpack
```

## Module parameters

- `eth_type` (u16): EtherType to handle (default `0x88B5`)
- `ifname` (string): Interface name filter (default `eth0`)
- `log_level` (u8): 0=silent, 1=info, 2=debug

## Project layout

- `kmod/` — kernel module source and Makefile
- `kmod/build/` — optional out-of-tree build output
- `build.sh` — convenience script to build into `kmod/build/`

## License

GPL-2.0-or-later. See `LICENSE` for details.
