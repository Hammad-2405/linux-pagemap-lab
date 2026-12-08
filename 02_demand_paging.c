#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>

int main(void) {
    long page_size = sysconf(_SC_PAGESIZE);
    if (page_size == -1) {
        perror("sysconf");
        return 1;
    }
    printf("Page size: %ld\n", page_size);

    char *buffer = mmap(NULL, page_size, PROT_READ | PROT_WRITE,
                        MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (buffer == MAP_FAILED) {
        perror("mmap");
        return 1;
    }

    uintptr_t virtual_address = (uintptr_t)buffer;
    off_t file_offset = (virtual_address / page_size) * sizeof(uint64_t);

    int pm = open("/proc/self/pagemap", O_RDONLY);
    if (pm < 0) {
        perror("open");
        munmap(buffer, page_size);
        return 1;
    }

    uint64_t entry = 0;

    // 1. Check BEFORE writing to the page
    if (pread(pm, &entry, sizeof(uint64_t), file_offset) != sizeof(uint64_t)) {
        perror("pread before");
        close(pm);
        munmap(buffer, page_size);
        return 1;
    }
    printf("Before write -> Present bit: %llu (Page %s in RAM)\n",
           (unsigned long long)((entry >> 63) & 1),
           ((entry >> 63) & 1) ? "IS" : "NOT");

    // 2. Write to the buffer (triggers minor page fault -> allocates physical frame)
    strcpy(buffer, "hello");

    // 3. Check AFTER writing to the page
    if (pread(pm, &entry, sizeof(uint64_t), file_offset) != sizeof(uint64_t)) {
        perror("pread after");
        close(pm);
        munmap(buffer, page_size);
        return 1;
    }
    close(pm);

    printf("After write  -> Present bit: %llu (Page %s in RAM)\n",
           (unsigned long long)((entry >> 63) & 1),
           ((entry >> 63) & 1) ? "IS" : "NOT");

    if ((entry >> 63) & 1) {
        uint64_t pfn = entry & 0x7FFFFFFFFFFFFFULL;
        uintptr_t phys_addr = (pfn * page_size) + (virtual_address % page_size);
        printf("Virtual address:  0x%lx\n", (unsigned long)virtual_address);
        printf("Physical address: 0x%lx\n", (unsigned long)phys_addr);
    }

    munmap(buffer, page_size);
    return 0;
}
