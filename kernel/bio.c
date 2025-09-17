#include "types.h"
#include "param.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "riscv.h"
#include "defs.h"
#include "fs.h"
#include "buf.h"

#define NBUCKETS 13

struct {
  struct spinlock lock; // 全局锁，仅用于保护下面的lru链表
  struct buf buf[NBUF];

  // LRU cache list.
  // list.next is most recently used, list.prev is least recently used.
  struct buf list;

  // Hash table
  struct spinlock bucket_locks[NBUCKETS];
  struct buf buckets[NBUCKETS];
} bcache;

void
binit(void)
{
  struct buf *b;
  
  initlock(&bcache.lock, "bcache");

  // 初始化LRU链表的头节点
  bcache.list.prev = &bcache.list;
  bcache.list.next = &bcache.list;
  for(b = bcache.buf; b < bcache.buf+NBUF; b++){
    // 将所有buf链接到全局LRU链表中
    b->next = bcache.list.next;
    b->prev = &bcache.list;
    bcache.list.next->prev = b;
    bcache.list.next = b;
    initsleeplock(&b->lock, "buffer");
  }

  // 初始化哈希桶和它们的锁
  for (int i = 0; i < NBUCKETS; i++) {
    initlock(&bcache.bucket_locks[i], "bcache.bucket");
    bcache.buckets[i].next = &bcache.buckets[i];
    bcache.buckets[i].prev = &bcache.buckets[i];
  }
}

static struct buf*
bget(uint dev, uint blockno)
{
  struct buf *b;
  int bucket_idx = blockno % NBUCKETS;

  // 1. 在哈希表中查找 (Cache Hit)
  acquire(&bcache.bucket_locks[bucket_idx]);
  for(b = bcache.buckets[bucket_idx].next; b != &bcache.buckets[bucket_idx]; b = b->next){
    if(b->dev == dev && b->blockno == blockno){
      b->refcnt++;
      release(&bcache.bucket_locks[bucket_idx]);
      acquiresleep(&b->lock);
      return b;
    }
  }
  release(&bcache.bucket_locks[bucket_idx]);

  // 2. 缓存未命中，需要从LRU链表中回收一个
  // 这是避免死锁的关键：先释放桶锁，再去获取全局LRU锁
  acquire(&bcache.lock);
  for(b = bcache.list.prev; b != &bcache.list; b = b->prev){
    if(b->refcnt == 0) {
      // 找到了一个可回收的buf: b
      // 从旧的哈希桶中移除b
      int old_bucket_idx = b->blockno % NBUCKETS;
      acquire(&bcache.bucket_locks[old_bucket_idx]);
      b->prev->next = b->next;
      b->next->prev = b->prev;
      release(&bcache.bucket_locks[old_bucket_idx]);

      // 初始化b的元数据
      b->dev = dev;
      b->blockno = blockno;
      b->valid = 0;
      b->refcnt = 1;
      
      // 释放LRU锁，因为我们已经找到了victim
      release(&bcache.lock);
      
      // 将b加入新的哈希桶
      acquire(&bcache.bucket_locks[bucket_idx]);
      b->prev = &bcache.buckets[bucket_idx];
      b->next = bcache.buckets[bucket_idx].next;
      bcache.buckets[bucket_idx].next->prev = b;
      bcache.buckets[bucket_idx].next = b;
      release(&bcache.bucket_locks[bucket_idx]);
      
      acquiresleep(&b->lock);
      return b;
    }
  }
  release(&bcache.lock);
  
  panic("bget: no buffers");
}


struct buf*
bread(uint dev, uint blockno)
{
  struct buf *b;
  b = bget(dev, blockno);
  if(!b->valid) {
    virtio_disk_rw(b, 0);
    b->valid = 1;
  }
  return b;
}

void
bwrite(struct buf *b)
{
  if(!holdingsleep(&b->lock))
    panic("bwrite");
  b->dirty = 1; // 标记为脏
  virtio_disk_rw(b, 1);
}

void
brelse(struct buf *b)
{
  if(!holdingsleep(&b->lock))
    panic("brelse");

  releasesleep(&b->lock);

  acquire(&bcache.lock);
  b->refcnt--;
  if (b->refcnt == 0) {
    // 当一个buf不再被引用时，将它移动到LRU链表的头部 (最近使用的位置)
    b->next->prev = b->prev;
    b->prev->next = b->next;
    b->next = bcache.list.next;
    b->prev = &bcache.list;
    bcache.list.next->prev = b;
    bcache.list.next = b;
  }
  release(&bcache.lock);
}

void
bpin(struct buf *b) {
  // 注意：修改refcnt需要锁，但这里为了简化，假设调用者已经保证了同步
  // 一个更健壮的实现会获取LRU锁来保护refcnt
	
	int bucket_idx = b->blockno % NBUCKETS;
	acquire(&bcache.bucket_locks[bucket_idx]);
	b->refcnt++;
	release(&bcache.bucket_locks[bucket_idx]);
}

void
bunpin(struct buf *b) {
	int bucket_idx = b->blockno % NBUCKETS;
	acquire(&bcache.bucket_locks[bucket_idx]);
	b->refcnt--;
	release(&bcache.bucket_locks[bucket_idx]);
}
