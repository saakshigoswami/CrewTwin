PYTHON ?= python3
HOST ?= 127.0.0.1
PORT ?= 5005

.PHONY: test listen bridge

test:
	$(PYTHON) -m pytest -v bridge/tests

listen:
	$(PYTHON) tools/udp_listen.py --host $(HOST) --port $(PORT)

bridge:
	$(PYTHON) -m bridge.bridge --source synthetic --host $(HOST) --port $(PORT) --rate 250 --channels 4
