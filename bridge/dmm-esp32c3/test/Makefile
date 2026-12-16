# Host tests for the portable bridge core (plain gcc, no ESP-IDF).
#   make            build and run the tests, plain and with ASan/UBSan
#   make lib        build libdmmcore.so for pc/fake_meter_bridge.py
#   make pc-check   run the PC stand-in over TCP (needs python3)
#   make clean
CC      ?= gcc
CORE    := ../components/dmm_core
SRCS    := $(CORE)/dmm_decode.c $(CORE)/dmm_unit.c $(CORE)/dmm_line.c
CFLAGS  := -std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Wconversion \
           -Wno-sign-conversion -Werror -I$(CORE)/include
SANFLAGS := -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all
BUILD   := build

.PHONY: all check lib pc-check clean
all: check pc-check

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/test_dmm: test_dmm.c $(SRCS) $(CORE)/include/dmm_core.h | $(BUILD)
	$(CC) $(CFLAGS) -o $@ test_dmm.c $(SRCS)

$(BUILD)/test_dmm_san: test_dmm.c $(SRCS) $(CORE)/include/dmm_core.h | $(BUILD)
	$(CC) $(CFLAGS) $(SANFLAGS) -o $@ test_dmm.c $(SRCS)

$(BUILD)/libdmmcore.so: $(SRCS) $(CORE)/include/dmm_core.h | $(BUILD)
	$(CC) $(CFLAGS) -shared -fPIC -o $@ $(SRCS)

check: $(BUILD)/test_dmm $(BUILD)/test_dmm_san
	./$(BUILD)/test_dmm
	@echo "--- again with AddressSanitizer + UndefinedBehaviorSanitizer ---"
	./$(BUILD)/test_dmm_san > $(BUILD)/san.log; r=$$?; tail -n 1 $(BUILD)/san.log; exit $$r

lib: $(BUILD)/libdmmcore.so

pc-check: lib
	python3 ../pc/test_fake_bridge.py

clean:
	rm -rf $(BUILD)
