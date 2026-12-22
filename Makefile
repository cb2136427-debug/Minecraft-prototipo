EE_BIN = minecraft.elf
EE_OBJS = main.o
EE_CFLAGS += -std=gnu99
EE_INCS = -I$(GSKIT)/include
EE_LDFLAGS = -L$(GSKIT)/lib
EE_LIBS = -lgskit -ldmakit -lpad -lm

all: $(EE_BIN)
main.o: extra.h
clean:
	rm -f $(EE_BIN) $(EE_OBJS)

include $(PS2SDK)/samples/Makefile.pref
include $(PS2SDK)/samples/Makefile.eeglobal
