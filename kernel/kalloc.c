// Physical memory allocator, for user processes,
// kernel stacks, page-table pages,
// and pipe buffers. Allocates whole 4096-byte pages.

#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "riscv.h"
#include "defs.h"
#include "proc.h"

void freerange(void *pa_start, void *pa_end);

extern char end[]; // first address after kernel.
                   // defined by kernel.ld.
extern struct cpu cpus[NCPU];

#define MEM_LOCK_NAME_LEN 16
char memlockname[NCPU * MEM_LOCK_NAME_LEN];

void
kinit()
{
  for (int id = 0; id < NCPU; id++) {
    snprintf(memlockname + id * MEM_LOCK_NAME_LEN, MEM_LOCK_NAME_LEN, "kmem.cpu%d", id);
    initlock(&cpus[id].memlock, memlockname + id * MEM_LOCK_NAME_LEN);
  }
  char *p = (char*)PGROUNDUP((uint64)end);
  for(int id = 0; p + PGSIZE <= (char*)PHYSTOP; p += PGSIZE, id = (id + 1) % NCPU) {
    struct run *r = (struct run *)p;
    r -> next = cpus[id].freelist;
    cpus[id].freelist = r;
  }
}

void
freerange(void *pa_start, void *pa_end)
{
  char *p;
  p = (char*)PGROUNDUP((uint64)pa_start);
  for(; p + PGSIZE <= (char*)pa_end; p += PGSIZE)
    kfree(p);
}

// Free the page of physical memory pointed at by pa,
// which normally should have been returned by a
// call to kalloc().  (The exception is when
// initializing the allocator; see kinit above.)
void
kfree(void *pa)
{
  push_off();

  struct cpu *c = mycpu();

  struct run *r;

  if(((uint64)pa % PGSIZE) != 0 || (char*)pa < end || (uint64)pa >= PHYSTOP)
    panic("kfree");

  // Fill with junk to catch dangling refs.
  memset(pa, 1, PGSIZE);

  r = (struct run*)pa;

  acquire(&c -> memlock);
  r->next = c -> freelist;
  c -> freelist = r;
  release(&c -> memlock);
  pop_off();
}

void *steal() {
  for (int id = 0; id < NCPU; id++) {
    if (!cpus[id].freelist) continue;
    acquire(&cpus[id].memlock);
    if (cpus[id].freelist) {
      struct run *r = cpus[id].freelist;
      cpus[id].freelist = r -> next;
      release(&cpus[id].memlock);
      return r;
    }
    release(&cpus[id].memlock);
  }
  return 0;
}

// Allocate one 4096-byte page of physical memory.
// Returns a pointer that the kernel can use.
// Returns 0 if the memory cannot be allocated.
void *
kalloc(void)
{
  struct run *r;

  push_off();

  struct cpu *c = mycpu();

  acquire(&c -> memlock);
  r = c -> freelist;
  if(r)
    c -> freelist = r->next;
  else r = steal();
  release(&c -> memlock);

  pop_off();

  if(r)
    memset((char*)r, 5, PGSIZE); // fill with junk
  return (void*)r;
}
