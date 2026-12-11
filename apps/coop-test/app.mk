# coop on a new soc: two tasks interleave through timers, a child coroutine returns a value and an
# external event wakes a task. prints the trace "a0b1c2KE" (then "mem ok"). uses a virtual clock, so
# only for socs without coop::now_us (ac636n before the timer driver).
OBJS-1 += $(OUT)/apps/coop-test/main.o \
		  $(OUT)/coop/runner.o \
		  $(OUT)/noxx/malloc.o
