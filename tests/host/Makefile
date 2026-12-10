# Host unit tests for the portable firmware modules.
SRC = ../../main
CFLAGS = -O2 -Wall -Wextra -Werror -I$(SRC) -std=c11 -D_DEFAULT_SOURCE -D_USE_MATH_DEFINES
OBJS = $(SRC)/dsp.c $(SRC)/dtmf.c $(SRC)/ctcss.c $(SRC)/cw.c $(SRC)/ulaw.c \
       $(SRC)/jitter.c $(SRC)/iax2_proto.c $(SRC)/dtmf_cmd.c $(SRC)/cmd_table.c $(SRC)/ota_ver.c $(SRC)/totp.c $(SRC)/voice_phrase.c $(SRC)/cat_proto.c $(SRC)/sched_core.c $(SRC)/dash_core.c $(SRC)/http_date.c

test: test_main.c $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ -lm
	./test

clean:
	rm -f test
.PHONY: clean
