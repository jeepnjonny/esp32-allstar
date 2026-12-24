# Host unit tests for the portable firmware modules.
SRC = ../../main
CFLAGS = -O2 -Wall -Wextra -Werror -I$(SRC) -std=c11 -D_DEFAULT_SOURCE -D_USE_MATH_DEFINES
OBJS = $(SRC)/dsp.c $(SRC)/dtmf.c $(SRC)/ctcss.c $(SRC)/cw.c $(SRC)/ulaw.c \
       $(SRC)/jitter.c $(SRC)/iax2_proto.c $(SRC)/dtmf_cmd.c $(SRC)/cmd_table.c $(SRC)/ota_ver.c $(SRC)/totp.c $(SRC)/voice_phrase.c $(SRC)/cat_proto.c $(SRC)/radio_profiles.c $(SRC)/sched_core.c $(SRC)/dash_core.c $(SRC)/http_date.c

all: test test_config test_profiles test_authlimit

test: test_main.c $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ -lm
	./test

# The preset config files load through the firmware's own checks.
# Needs cJSON (Debian/Ubuntu: apt install libcjson-dev).
CJSON_INC ?= /usr/include/cjson
test_config: test_config.c $(SRC)/config.c $(SRC)/cmd_table.c $(SRC)/radio_profiles.c
	$(CC) -O2 -Wall -Werror -Wno-unused-variable -std=c11 -D_DEFAULT_SOURCE -Iconfig_stub -I$(CJSON_INC) -I$(SRC) -o $@ $^ -lcjson -lm
	./test_config ../../configs/presets/*.json ../../configs/example-backup.json

# Storage load/save/clear/factory reset on host with test file paths.
test_profiles: test_radio_profiles.c $(SRC)/radio_profiles.c
	$(CC) $(CFLAGS) -DRP_FILE_PATH='"rp_test_ov.txt"' -DRP_TMP_PATH='"rp_test_ov.new"' -DRP_BAK_PATH='"rp_test_ov.bak"' -o $@ $^
	./test_profiles

# The password-guess lock (web login and IAX2 phone logins).
test_authlimit: test_authlimit.c $(SRC)/authlimit.c
	$(CC) $(CFLAGS) -Iauth_stub -o $@ $^
	./test_authlimit

clean:
	rm -f test test_config test_profiles test_authlimit rp_test_ov.txt rp_test_ov.new rp_test_ov.bak
.PHONY: all clean
