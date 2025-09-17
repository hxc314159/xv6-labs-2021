// Physical memory allocator, for user processes,
// kernel stacks, page-table pages,
// and pipe buffers. Allocates whole 4096-byte pages.

#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "riscv.h"
#include "defs.h"

void freerange(void *pa_start, void *pa_end);

extern char end[]; // first address after kernel.
                   // defined by kernel.ld.

struct run {
  struct run *next;
};

struct {
  struct spinlock lock;
  char lockname[8];
  struct run *freelist;
} kmem[NCPU];

void
kinit()
{
  for(int i = 0 ; i < NCPU ; i++) {
	  snprintf(kmem[i].lockname, sizeof(kmem[i].lockname), "kmem_%d", i);
	  initlock(&kmem[i].lock, kmem[i].lockname);
  }

  freerange(end, (void*)PHYSTOP);
}

void
freerange(void *pa_start, void *pa_end)
{
  char *p;
  p = (char*)PGROUNDUP((uint64)pa_start);
  int i = 0;
  for(; p + PGSIZE <= (char*)pa_end; p += PGSIZE) {
	  struct run *r = (struct run*)p;
	  r->next = kmem[i].freelist;
	  kmem[i].freelist = r;
	  i = (i + 1) % NCPU;
  }
}

// Free the page of physical memory pointed at by v,
// which normally should have been returned by a
// call to kalloc().  (The exception is when
// initializing the allocator; see kinit above.)
void
kfree(void *pa)
{
  struct run *r;

  if(((uint64)pa % PGSIZE) != 0 || (char*)pa < end || (uint64)pa >= PHYSTOP)
    panic("kfree");

  // Fill with junk to catch dangling refs.
  memset(pa, 1, PGSIZE);

  r = (struct run*)pa;
	push_off();
	int cpu_id = cpuid();
  acquire(&kmem[cpu_id].lock);
  r->next = kmem[cpu_id].freelist;
  kmem[cpu_id].freelist = r;
  release(&kmem[cpu_id].lock);
  	pop_off();
}

// Allocate one 4096-byte page of physical memory.
// Returns a pointer that the kernel can use.
// Returns 0 if the memory cannot be allocated.
// A robust and deadlock-free kalloc implementation
void *
kalloc(void)
{
  struct run *r;

  push_off();
  int cid = cpuid();
  
  // --- 1. 尝试本地分配 ---
  acquire(&kmem[cid].lock);
  r = kmem[cid].freelist;
  if (r) {
    kmem[cid].freelist = r->next;
  }
  // 关键点：无论成功与否，在这里立即释放本地锁
  release(&kmem[cid].lock);

  // --- 2. 如果本地分配失败，开始窃取 ---
  if (!r) {
    // 此时不持有任何锁，可以安全地去尝试获取其他锁
    for (int i = 0; i < NCPU; i++) {
      if (i == cid) {
        continue;
      }

      // 尝试获取受害者的锁
      acquire(&kmem[i].lock);
      struct run *victim_list = kmem[i].freelist;
      if (victim_list) {
        // 窃取整个列表，这是最简单的策略
        kmem[i].freelist = 0;
      }
      // 关键点：立即释放受害者的锁
      release(&kmem[i].lock);

      // 如果窃取成功
      if (victim_list) {
        r = victim_list; // 第一个页面 r 将被返回
        struct run *rest = r->next; // 剩下的页面

        // 如果还有剩下的页面，把它们放到我们自己的（当前为空的）freelist里
        if (rest) {
          // 只为修改自己的列表而短暂加锁
          acquire(&kmem[cid].lock);
          kmem[cid].freelist = rest;
          release(&kmem[cid].lock);
        }
        // 窃取成功，必须立即跳出循环
        break; 
      }
    }
  }

  pop_off();

  if (r) {
    memset((char*)r, 5, PGSIZE); // fill with junk
  }
  return (void*)r;
}
