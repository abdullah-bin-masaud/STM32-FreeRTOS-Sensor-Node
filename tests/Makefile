# Host unit tests: build the portable firmware modules with the PC compiler and run them.
APP := ../firmware/app
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g -I$(APP) -fsanitize=address,undefined
SRC := test_app.c $(APP)/crc.c $(APP)/ringbuf.c $(APP)/sensor_math.c $(APP)/telemetry.c $(APP)/cli.c

test: $(SRC)
	$(CC) $(CFLAGS) $(SRC) -o test_app
	./test_app

clean:
	rm -f test_app
