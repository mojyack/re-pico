# interactive console, commands from the enabled features
OBJS-1 += $(OUT)/apps/shell/main.o \
		  $(OUT)/cmd/core.o \
		  $(OUT)/soc/$(SOC)/cmd.o
OBJS-$(CONFIG_HALOW) += $(OUT)/cmd/halow.o
# the net commands run the stack over the halow link
OBJS-$(CONFIG_HALOW) += $(OUT)/cmd/net.o
