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
    size_t len = 5 * (size_t)page_size;

    char *buffer = mmap(NULL, len, PROT_READ | PROT_WRITE,
                        MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (buffer == MAP_FAILED) {
        perror("mmap");
        return 1;
    }
    
    for (int i=0; i<5; i++)
      buffer[i * page_size] = 'A';

    int pm = open("/proc/self/pagemap", O_RDONLY);
    if (pm < 0) { perror("open"); munmap(buffer, len); return 1; }
      
      for (int i=0; i<5; i++) {
      uintptr_t virtual_address = (uintptr_t)(buffer + i * page_size);
      off_t file_offset = (virtual_address / page_size) * sizeof(uint64_t);

      uint64_t entry;
      if (pread(pm, &entry, sizeof entry, file_offset) != sizeof entry) {
            perror("pread"); break;
      }

      if (((entry >> 63) & 1) == 0) {
          printf("Page %d: not in RAM\n", i);
          continue;
      }

      uint64_t pfn = entry & 0x7FFFFFFFFFFFFFULL;
      uintptr_t phys_addr = (pfn * page_size) + (virtual_address % page_size);

      printf("Virtual address:  0x%lx\n", (unsigned long)virtual_address);
      printf("PFN:              0x%llx\n", (unsigned long long)pfn);
      printf("Physical address: 0x%lx\n", (unsigned long)phys_addr);
    }
  
  close(pm);
  munmap(buffer, len);
  return 0;
}
