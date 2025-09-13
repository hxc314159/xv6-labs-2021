// 通常在 kernel/proc.h 或 user/uthread.h 中定义
struct context {
  uint64 ra; // 返回地址
  uint64 sp; // 栈指针
  uint64 s0; // 保存的寄存器 s0-s11
  uint64 s1;
  uint64 s2;
  uint64 s3;
  uint64 s4;
  uint64 s5;
  uint64 s6;
  uint64 s7;
  uint64 s8;
  uint64 s9;
  uint64 s10;
  uint64 s11;
};
