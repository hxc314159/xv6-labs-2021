// kernel/panic.c

void
panic(char *s)
{
  pr.locking = 0;
  printf("panic: ");
  printf(s);
  printf("\n");
  backtrace(); // 在打印 panic 信息后调用 backtrace
  panicked = 1; // freeze uart output from other CPUs
  for(;;)
    ;
}
