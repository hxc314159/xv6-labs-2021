#include "types.h"
#include "riscv.h"
#include "param.h"
#include "defs.h"
#include "date.h"
#include "memlayout.h"
#include "spinlock.h"
#include "proc.h"

uint64
sys_exit(void)
{
  int n;
  if(argint(0, &n) < 0)
    return -1;
  exit(n);
  return 0;  // not reached
}

uint64
sys_getpid(void)
{
  return myproc()->pid;
}

uint64
sys_fork(void)
{
  return fork();
}

uint64
sys_wait(void)
{
  uint64 p;
  if(argaddr(0, &p) < 0)
    return -1;
  return wait(p);
}

uint64
sys_sbrk(void)
{
  int addr;
  int n;

  if(argint(0, &n) < 0)
    return -1;
  
  addr = myproc()->sz;
  if(growproc(n) < 0)
    return -1;
  return addr;
}

uint64
sys_sleep(void)
{
  int n;
  uint ticks0;


  if(argint(0, &n) < 0)
    return -1;
  acquire(&tickslock);
  ticks0 = ticks;
  while(ticks - ticks0 < n){
    if(myproc()->killed){
      release(&tickslock);
      return -1;
    }
    sleep(&ticks, &tickslock);
  }
  release(&tickslock);
  return 0;
}



#ifdef LAB_PGTBL
#define MAXPAG 32
int
sys_pgaccess(void)
{
    uint64 va;              //the starting virtual address of the first user page to check
    int n;                  //the number of pages to check
    uint64 bitmask_addr;    //a user address to a buffer to store the results into a bitmask

    if(argaddr(0, &va) < 0)
        return -1;
    if(argint(1, &n) < 0)
        return -1;
    if(argaddr(2, &bitmask_addr) < 0)
        return -1;

    if(n > MAXPAG){         //MAXPAG常量定义在riscv.h中，用于限制最多可查询的页面数量，这里由于bitmask变量为32位的usigned int类型，故MAXPAG设为32 
        printf("error : too much pages to check\n");
        return -1;
    }

    struct proc *p = myproc();
    pagetable_t pagetable = p->pagetable;


    unsigned int bitmask = 0;
    pte_t *pte;
    for(int i = 0; i < n; i++){
        pte = walk(pagetable, va, 0);

        if(*pte & PTE_A && i != 0){
	    *pte &= ~PTE_A;
            bitmask = (bitmask | (1 << i));
        }
        va += PGSIZE;

    }

    if(copyout(pagetable, bitmask_addr, (char *)&bitmask, sizeof(bitmask)) < 0)
        return -1;

    return 0;
}
#endif

uint64
sys_kill(void)
{
  int pid;

  if(argint(0, &pid) < 0)
    return -1;
  return kill(pid);
}

// return how many clock tick interrupts have occurred
// since start.
uint64
sys_uptime(void)
{
  uint xticks;

  acquire(&tickslock);
  xticks = ticks;
  release(&tickslock);
  return xticks;
}
