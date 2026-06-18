API=api
CC=arm-none-eabi-gcc
OBJCOPY=arm-none-eabi-objcopy
CFLAGS=-DNDEBUG -ggdb3 -I$(API) -Os -mcpu=cortex-m7 -mthumb -mfpu=fpv5-sp-d16 -mfloat-abi=hard -fno-common -fdata-sections -ffunction-sections -fno-exceptions
LDFLAGS=-Wl,-L$(API) -Wl,--gc-sections -Wl,--entry=entrypoint --specs=nosys.specs -nostartfiles -Wl,-Ur -lapi -lm

OBJS = main.o parser.o

%.o: %.c
	$(CC) $(CFLAGS) -c $<

app.elf: $(OBJS)
	$(CC) $^ -o $@ $(CFLAGS) $(LDFLAGS)

test: parser_test
	./parser_test

parser_test: parser.c parser_test.c
	gcc parser.c parser_test.c -lm -o parser_test

clean:
	rm -f *.elf *.o parser_test
