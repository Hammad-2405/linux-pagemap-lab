#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>

int main(void) {
    long page_size = sysconf(_SC_PAGESIZE);
    if (page_size == -1) {
        perror("sysconf");
        return 1;
    }
    printf("Page size: %ld\n", page_size);

    char *buffer = malloc(page_size);
    if (buffer == NULL) {
        perror("malloc");
        return 1;
    }

    uintptr_t virtual_address = (uintptr_t)buffer;
    strcpy(buffer, "hello");

    off_t file_offset = (virtual_address / page_size) * sizeof(uint64_t);

    int pm = open("/proc/self/pagemap", O_RDONLY);
    if (pm < 0) {
        perror("open");
        free(buffer);
        return 1;
    }

    uint64_t entry = 0;
    ssize_t bytes_read = pread(pm, &entry, sizeof(uint64_t), file_offset);
    close(pm);

    if (bytes_read != sizeof(uint64_t)) {
        perror("pread");
        free(buffer);
        return 1;
    }

    if (((entry >> 63) & 1) == 0) {
        printf("Page not in RAM\n");
        free(buffer);
        return 0;
    }

    uint64_t pfn = entry & 0x7FFFFFFFFFFFFFULL;
    uintptr_t phys_addr = (pfn * page_size) + (virtual_address % page_size);

    printf("Virtual address:  0x%lx\n", (unsigned long)virtual_address);
    printf("PFN:              0x%llx\n", (unsigned long long)pfn);
    printf("Physical address: 0x%lx\n", (unsigned long)phys_addr);

    free(buffer);
    return 0;
}

