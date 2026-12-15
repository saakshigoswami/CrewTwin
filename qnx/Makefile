QNX_ARCH ?= x86_64
QCC ?= qcc -Vgcc_nto$(QNX_ARCH)
CFLAGS ?= -std=c99 -D_QNX_SOURCE -O2 -Wall -Wextra
LDFLAGS ?= -lm

BIN_DIR := bin
COMMON_C := common/util.c
DSP_C := dsp/dsp_lib.c
STATE_C := state/state_lib.c

TARGETS := \
	$(BIN_DIR)/acq \
	$(BIN_DIR)/dsp \
	$(BIN_DIR)/state \
	$(BIN_DIR)/ui \
	$(BIN_DIR)/supervisor \
	$(BIN_DIR)/loadgen

.PHONY: all clean

all: $(BIN_DIR) $(TARGETS)

$(BIN_DIR):
	mkdir -p $(BIN_DIR)

$(BIN_DIR)/acq: acq/main.c $(COMMON_C) $(STATE_C) $(DSP_C)
	$(QCC) $(CFLAGS) -Icommon -Idsp -Istate $^ -o $@ $(LDFLAGS) -lsocket

$(BIN_DIR)/dsp: dsp/main.c $(COMMON_C) $(DSP_C) $(STATE_C)
	$(QCC) $(CFLAGS) -Icommon -Idsp -Istate $^ -o $@ $(LDFLAGS)

$(BIN_DIR)/state: state/main.c $(COMMON_C) $(STATE_C) $(DSP_C)
	$(QCC) $(CFLAGS) -Icommon -Idsp -Istate $^ -o $@ $(LDFLAGS)

$(BIN_DIR)/ui: ui/main.c $(COMMON_C) $(STATE_C) $(DSP_C)
	$(QCC) $(CFLAGS) -Icommon -Idsp -Istate $^ -o $@ $(LDFLAGS) -lsocket

$(BIN_DIR)/supervisor: supervisor/main.c $(COMMON_C) $(STATE_C) $(DSP_C)
	$(QCC) $(CFLAGS) -Icommon -Idsp -Istate $^ -o $@ $(LDFLAGS)

$(BIN_DIR)/loadgen: ../tools/loadgen.c
	$(QCC) $(CFLAGS) $^ -o $@

clean:
	rm -rf $(BIN_DIR)
