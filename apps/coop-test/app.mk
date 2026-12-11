# coop on a new soc: two tasks interleave through timers, a child coroutine returns a value and an
# external event wakes a task. prints the trace "a0b1c2KE" (then "mem ok").
OBJS-1 += $(OUT)/apps/coop-test/main.o \
		  $(OUT)/noxx/malloc.o
