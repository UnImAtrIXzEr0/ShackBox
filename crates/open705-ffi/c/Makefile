# Host test of the C interface. OPEN705 points at a clone of Open705.
OPEN705 ?= ../../../../Open705
ROOT    := ../../..
LIB     := $(ROOT)/target/release/libopen705_modes.a

test: test_host test_wspr
	./test_host
	./test_wspr

$(LIB):
	cd $(ROOT) && cargo build --release -p open705-ffi

test_host: test_host.c aprs_mode.c ../include/open705_aprs.h $(LIB)
	$(CC) -std=c11 -Wall -Wextra -Werror -O2 -I../include -I$(OPEN705)/src/modes \
		test_host.c aprs_mode.c $(LIB) -lm -lpthread -ldl -o $@

test_wspr: test_wspr.c wspr_mode.c ../include/open705_wspr.h $(LIB)
	$(CC) -std=c11 -Wall -Wextra -Werror -O2 -I../include -I$(OPEN705)/src/modes \
		test_wspr.c wspr_mode.c $(LIB) -lm -lpthread -ldl -o $@

clean:
	rm -f test_host test_wspr

.PHONY: test clean $(LIB)
