struct thread {
	char stack[STACK_SIZE];
	enum tstate state;
	struct context context;
};
