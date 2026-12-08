# Linux Pagemap Lab

Small C experiments that look at how Linux maps a process's virtual memory to physical RAM, using the kernel's `/proc/self/pagemap` interface. I wrote them after reading the FastXenBlk paper (Middleware 2023), where a userland storage driver has to translate the virtual addresses of IO buffers into physical addresses before an NVMe device can access them. I wanted to see that translation, and why it is costly, for myself.

## How pagemap works

`/proc/self/pagemap` holds one 64-bit entry for every virtual page of the calling process. The entry for a virtual address is at offset `(address / page_size) * 8`:

- **bit 63:** the page is present in RAM
- **bits 0–54:** the physical frame number (PFN)

The physical address is `PFN * page_size + (address % page_size)`.

Since Linux 4.2, the PFN field reads as 0 unless the process has `CAP_SYS_ADMIN`, because physical addresses help attackers aim Rowhammer. The programs therefore have to run with `sudo` to show real frame numbers.

## The experiments

| Program | What it shows |
|---|---|
| `01_virt_to_phys.c` | Translates the virtual address of a buffer into its physical address. |
| `02_demand_paging.c` | A freshly mapped page is **not present** in RAM until the program writes to it: Linux allocates the physical frame lazily, on the first page fault. |
| `03_scattered_frames.c` | Five pages that are contiguous in virtual memory land in **separate pieces** of physical memory. |
| `04_hugepage_contiguity.c` | A 2 MiB buffer of ordinary 4 KiB pages is split across many physical runs, while a 2 MiB huge page (`MAP_HUGETLB`) is **one contiguous run**. |

## Requirements

- Linux on x86-64, with `gcc` and `make`
- Root privileges, to read frame numbers
- For `04`, some reserved huge pages: `echo 4 | sudo tee /proc/sys/vm/nr_hugepages`

Run these on a personal machine or VM, not on a shared server.

## Usage

```bash
make
sudo ./01_virt_to_phys
sudo ./02_demand_paging
sudo ./03_scattered_frames
echo 4 | sudo tee /proc/sys/vm/nr_hugepages
sudo ./04_hugepage_contiguity
```

## Results

**03: five consecutive virtual pages**

| Page | Virtual address | Physical frame |
|---|---|---|
| 0 | 0x7a740605c000 | 0x219dbe |
| 1 | 0x7a740605d000 | 0x219dbf |
| 2 | 0x7a740605e000 | 0x27a0c0 |
| 3 | 0x7a740605f000 | 0x27a0c1 |
| 4 | 0x7a7406060000 | 0x21642f |

The virtual addresses increase by exactly 4 KiB, but the frames form three separate physical pieces. A device that writes into this buffer by DMA therefore needs a list of physical ranges (a scatter-gather list), not a single address.

**04: normal pages versus one huge page**

```text
Normal 2 MiB buffer (4 KiB pages):
  piece   0: VA 0x709574800000 -> PFN 0x2c7952
  piece   1: VA 0x709574801000 -> PFN 0x2bec5b
  piece   2: VA 0x709574802000 -> PFN 0x2d0ecf
  piece   3: VA 0x709574803000 -> PFN 0x2bc8a9
  ...
  normal: 512 pieces of 4 KiB, 0 not present, 512 physically contiguous run(s)

Huge-page 2 MiB buffer (MAP_HUGETLB):
  piece   0: VA 0x709574600000 -> PFN 0x29f400
  piece   1: VA 0x709574601000 -> PFN 0x29f401
  piece   2: VA 0x709574602000 -> PFN 0x29f402
  piece   3: VA 0x709574603000 -> PFN 0x29f403
  ...
  huge page: 512 pieces of 4 KiB, 0 not present, 1 physically contiguous run(s)
```

With ordinary pages, none of the 512 pieces were next to each other in physical memory: the buffer was split into 512 separate runs. The huge page was one contiguous run of 512 frames.

The normal buffer uses `madvise(MADV_NOHUGEPAGE)` so that the kernel does not silently back it with a transparent huge page, which would hide the difference.

## Why it matters

FastXenBlk uses SPDK, which looks up physical addresses through pagemap. Each lookup is a system call, so SPDK works with 2 MiB huge pages, where one lookup covers 512 contiguous 4 KiB pieces, and caches the addresses of recycled buffers. When FastXenBlk maps a virtual machine's IO buffers directly instead, they arrive as separate 4 KiB pages like those in experiment 03, and each one needs its own lookup. These experiments reproduce both sides of that trade-off.

## What I learned

*   A page returned by mmap doesn't exist in RAM until I write to it. Linux allocates the physical frame lazily, on the first 
    pagfault.
*   Memory that is contiguous for my program is usually scattered in physical RAM. Five consecutive pages landed in three separate    physical pieces, so a device using DMA needs a separate physical address for each piece.
*   A 2 MiB huge page is one contiguous physical block. This is why SPDK uses huge pages: one pagemap lookup covers 512 pieces of     4 KiB instead of one.
*   Linux hides physical addresses from normal users since version 4.2, because knowing them helps attackers aim Rowhammer.  
    Without sudo, the frame numbers read as 0.
