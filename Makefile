PYTHON ?= python3
CC ?= gcc
CFLAGS ?= -std=c99 -O2 -Wall -Wextra -Werror
LDFLAGS ?= -lm
HOST ?= 127.0.0.1
PORT ?= 5005

SHARED_C := qnx/dsp/dsp_lib.c qnx/state/state_lib.c

.PHONY: test test-host host-pipeline listen bridge clean

test:
	$(PYTHON) -m pytest -v bridge/tests

build/test_host: host/tests/test_host.c $(SHARED_C)
	mkdir -p build
	$(CC) $(CFLAGS) -Iqnx/dsp -Iqnx/state $^ -o $@ $(LDFLAGS)

build/host_pipeline: host/pipeline/main.c $(SHARED_C)
	mkdir -p build
	$(CC) $(CFLAGS) -Iqnx/dsp -Iqnx/state $^ -o $@ $(LDFLAGS)

test-host: build/test_host
	./build/test_host

host-pipeline: build/host_pipeline

listen:
	$(PYTHON) tools/udp_listen.py --host $(HOST) --port $(PORT)

bridge:
	$(PYTHON) -m bridge.bridge --source synthetic --host $(HOST) --port $(PORT) --rate 250 --channels 4

clean:
	rm -rf build
