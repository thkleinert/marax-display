# Renders the display's screens to PNG on a PC, no display or SDL needed.
#
#   make -C sim            download LVGL once, build, render into sim/out/
#   make -C sim clean      remove the build, keep the LVGL download
#
# Needs a C compiler, make, curl and tar.

LVGL_VERSION := 9.6.0
BUILD := build
LVGL := $(BUILD)/lvgl-$(LVGL_VERSION)
UI := ../timer-p4/src/ui
OUT := out

CC ?= cc
CFLAGS := -O2 -g -std=c11 -DLV_CONF_INCLUDE_SIMPLE -I. -I$(LVGL) -I$(LVGL)/src -I../timer-p4/src -I$(UI)
WARN := -Wall -Wextra -Wno-unused-parameter

LVGL_SRCS = $(shell find $(LVGL)/src -name '*.c')
LVGL_OBJS = $(patsubst $(LVGL)/%.c,$(BUILD)/lvgl/%.o,$(LVGL_SRCS))
UI_SRCS := $(wildcard $(UI)/*.c) $(wildcard $(UI)/fonts/*.c)
UI_OBJS := $(patsubst $(UI)/%.c,$(BUILD)/ui/%.o,$(UI_SRCS)) $(BUILD)/shot_rules.o

.PHONY: all render clean
all: render

render: $(BUILD)/render
	@mkdir -p $(OUT)
	@echo "Rendering into sim/$(OUT)/"
	@./$(BUILD)/render $(OUT)

$(LVGL)/lvgl.h:
	@mkdir -p $(BUILD)
	curl -sfL https://github.com/lvgl/lvgl/archive/refs/tags/v$(LVGL_VERSION).tar.gz | tar xz -C $(BUILD)
	@touch $@

# LVGL's sources are only known after the download, so they're built in a second make run
$(BUILD)/liblvgl.a: $(LVGL)/lvgl.h lv_conf.h
	@$(MAKE) --no-print-directory lvgl-objs
	@rm -f $@ && ar rcs $@ $(LVGL_OBJS)

.PHONY: lvgl-objs
lvgl-objs: $(LVGL_OBJS)

$(BUILD)/lvgl/%.o: $(LVGL)/%.c lv_conf.h
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) -w -c $< -o $@

$(BUILD)/ui/%.o: $(UI)/%.c $(wildcard $(UI)/*.h) lv_conf.h $(LVGL)/lvgl.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(WARN) -c $< -o $@

$(BUILD)/shot_rules.o: ../timer-p4/src/shot_rules.c ../timer-p4/src/shot_rules.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(WARN) -c $< -o $@

$(BUILD)/main.o: main.c $(wildcard $(UI)/*.h) ../timer-p4/src/local_beans.h lv_conf.h $(LVGL)/lvgl.h
	$(CC) $(CFLAGS) $(WARN) -c $< -o $@

$(BUILD)/render: $(BUILD)/main.o $(UI_OBJS) $(BUILD)/liblvgl.a
	$(CC) -o $@ $^ -lm

clean:
	rm -rf $(BUILD)/ui $(BUILD)/lvgl $(BUILD)/*.o $(BUILD)/*.a $(BUILD)/render $(OUT)
