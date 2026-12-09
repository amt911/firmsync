# Host build: the pure logic in src/core/ plus vendored code, tested with the system C compiler.
# Included by the top-level Makefile when every goal is a host goal. No devkitPro needed.

HOSTCC		?=	cc
HOST_BUILD	:=	build/host
HOST_STD	:=	-std=c99
HOST_WARN	:=	-Wall -Wextra -Werror
HOST_FLAGS	:=	-g -O1 -fno-omit-frame-pointer -fsanitize=address,undefined \
			-fno-sanitize-recover=all -Iinclude -Ilib/cJSON $(HOST_EXTRA_FLAGS)

CORE_SRCS	:=	$(wildcard src/core/*.c)
VENDOR_SRCS	:=	$(wildcard lib/cJSON/cJSON.c)
TEST_SRCS	:=	$(wildcard tests/test_*.c)
TEST_SUPPORT	:=	$(filter-out $(TEST_SRCS),$(wildcard tests/*.c))
TEST_BINS	:=	$(patsubst tests/%.c,$(HOST_BUILD)/%,$(TEST_SRCS))

CORE_OBJS	:=	$(patsubst %.c,$(HOST_BUILD)/obj/%.o,$(CORE_SRCS))
SUPPORT_OBJS	:=	$(patsubst %.c,$(HOST_BUILD)/obj/%.o,$(TEST_SUPPORT))
VENDOR_OBJS	:=	$(patsubst %.c,$(HOST_BUILD)/obj/%.o,$(VENDOR_SRCS))

.PHONY: test firmcheck host-clean
.SECONDARY:

test: $(TEST_BINS)
	@set -e; for t in $(TEST_BINS); do echo "== $$t"; ./$$t; done

test-%: $(HOST_BUILD)/test_%
	./$<

$(HOST_BUILD)/test_%: $(HOST_BUILD)/obj/tests/test_%.o $(CORE_OBJS) $(SUPPORT_OBJS) $(VENDOR_OBJS)
	$(HOSTCC) $(HOST_FLAGS) $^ -o $@

# Our code: warnings are errors.
$(HOST_BUILD)/obj/src/%.o: src/%.c
	@mkdir -p $(@D)
	$(HOSTCC) $(HOST_STD) $(HOST_WARN) $(HOST_FLAGS) -MMD -MP -c $< -o $@

$(HOST_BUILD)/obj/tests/%.o: tests/%.c
	@mkdir -p $(@D)
	$(HOSTCC) $(HOST_STD) $(HOST_WARN) $(HOST_FLAGS) -MMD -MP -c $< -o $@

# Vendored code: compiled as shipped, warnings shown but not fatal.
$(HOST_BUILD)/obj/lib/%.o: lib/%.c
	@mkdir -p $(@D)
	$(HOSTCC) $(HOST_STD) $(HOST_FLAGS) -MMD -MP -c $< -o $@

firmcheck: $(HOST_BUILD)/firmcheck

$(HOST_BUILD)/firmcheck: $(HOST_BUILD)/obj/tools/firmcheck.o $(CORE_OBJS) $(VENDOR_OBJS)
	$(HOSTCC) $(HOST_FLAGS) $^ -o $@

$(HOST_BUILD)/obj/tools/%.o: tools/%.c
	@mkdir -p $(@D)
	$(HOSTCC) $(HOST_STD) $(HOST_WARN) $(HOST_FLAGS) -MMD -MP -c $< -o $@

host-clean:
	rm -rf $(HOST_BUILD)

-include $(shell find $(HOST_BUILD) -name '*.d' 2>/dev/null)
