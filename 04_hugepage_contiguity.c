/*
 * 04_hugepage_contiguity.c
 *
 * Compares the physical layout of a 2 MiB buffer backed by ordinary
 * 4 KiB pages with a 2 MiB buffer backed by one huge page (MAP_HUGETLB).
 * For each buffer it reads the pagemap entry of all 512 4 KiB pieces and
 * counts how many physically contiguous runs they form.
 *
 * Needs root to see frame numbers, and reserved huge pages:
 *   echo 4 | sudo tee /proc/sys/vm/nr_hugepages
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>

#define HUGE_SIZE (2UL * 1024 * 1024)   /* 2 MiB, default huge page size on x86-64 */

/* Reads the frame number of every 4 KiB piece of buf and prints a summary. */
static int report(const char *label, char *buf, size_t len, long page_size, int pm)
{
    size_t npages = len / page_size;
    uint64_t prev_pfn = 0;
    size_t runs = 0, missing = 0;

    for (size_t i = 0; i < npages; i++) {
        uintptr_t va = (uintptr_t)(buf + i * page_size);
        off_t off = (va / page_size) * sizeof(uint64_t);
        uint64_t entry;

        if (pread(pm, &entry, sizeof entry, off) != sizeof entry) {
            perror("pread");
            return -1;
        }
        if (!((entry >> 63) & 1)) {
            missing++;
            continue;
        }
        uint64_t pfn = entry & 0x7FFFFFFFFFFFFFULL;
        if (pfn == 0) {
            fprintf(stderr, "Frame numbers read as 0: run with sudo.\n");
            return -1;
        }
        if (i < 4)
            printf("  piece %3zu: VA 0x%lx -> PFN 0x%llx\n", i,
                   (unsigned long)va, (unsigned long long)pfn);
        if (runs == 0 || pfn != prev_pfn + 1)
            runs++;                 /* a new physically contiguous run starts */
        prev_pfn = pfn;
    }

    printf("  ...\n  %s: %zu pieces of 4 KiB, %zu not present, "
           "%zu physically contiguous run(s)\n\n", label, npages, missing, runs);
    return 0;
}

int main(void)
{
    long page_size = sysconf(_SC_PAGESIZE);
    if (page_size == -1) {
        perror("sysconf");
        return 1;
    }

    int pm = open("/proc/self/pagemap", O_RDONLY);
    if (pm < 0) {
        perror("open /proc/self/pagemap");
        return 1;
    }

    /* 1. Ordinary 4 KiB pages. MADV_NOHUGEPAGE stops the kernel from
     *    silently backing this buffer with a transparent huge page. */
    char *normal = mmap(NULL, HUGE_SIZE, PROT_READ | PROT_WRITE,
                        MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (normal == MAP_FAILED) {
        perror("mmap (normal)");
        close(pm);
        return 1;
    }
    madvise(normal, HUGE_SIZE, MADV_NOHUGEPAGE);
    for (size_t off = 0; off < HUGE_SIZE; off += page_size)
        normal[off] = 'A';          /* touch every 4 KiB page */

    printf("Normal 2 MiB buffer (4 KiB pages):\n");
    report("normal", normal, HUGE_SIZE, page_size, pm);

    /* 2. One 2 MiB huge page. A single write faults in the whole page. */
    char *huge = mmap(NULL, HUGE_SIZE, PROT_READ | PROT_WRITE,
                      MAP_PRIVATE | MAP_ANONYMOUS | MAP_HUGETLB, -1, 0);
    if (huge == MAP_FAILED) {
        perror("mmap (MAP_HUGETLB)");
        fprintf(stderr, "Reserve huge pages first: "
                        "echo 4 | sudo tee /proc/sys/vm/nr_hugepages\n");
        munmap(normal, HUGE_SIZE);
        close(pm);
        return 1;
    }
    huge[0] = 'A';

    printf("Huge-page 2 MiB buffer (MAP_HUGETLB):\n");
    report("huge page", huge, HUGE_SIZE, page_size, pm);

    munmap(huge, HUGE_SIZE);
    munmap(normal, HUGE_SIZE);
    close(pm);
    return 0;
}
