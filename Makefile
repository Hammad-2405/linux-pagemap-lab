CC      = gcc
CFLAGS  = -Wall -Wextra -O2
PROGS   = 01_virt_to_phys 02_demand_paging 03_scattered_frames 04_hugepage_contiguity

all: $(PROGS)

%: %.c
	$(CC) $(CFLAGS) $< -o $@

clean:
	rm -f $(PROGS)

.PHONY: all clean
