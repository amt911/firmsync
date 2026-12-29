# Host build: the pure logic in src/core/ plus vendored code, tested with the system C compiler.
# Included by the top-level Makefile when every goal is a host goal. No devkitPro needed.

HOSTCC		?=	cc
HOST_BUILD	?=	build/host
HOST_STD	:=	-std=c99
HOST_WARN	:=	-Wall -Wextra -Werror
HOST_SAN	?=	-fsanitize=address,undefined -fno-sanitize-recover=all
HOST_OPT	?=	-O1
HOST_FLAGS	:=	-g $(HOST_OPT) -fno-omit-frame-pointer $(HOST_SAN) -Iinclude -Ilib/cJSON -Ilib/lzma-sdk -DZ7_PPMD_SUPPORT -DZ7_EXTRACT_ONLY -DCJSON_NESTING_LIMIT=64 $(HOST_EXTRA_FLAGS)

CORE_SRCS	:=	$(wildcard src/core/*.c)
VENDOR_SRCS	:=	$(wildcard lib/cJSON/cJSON.c lib/lzma-sdk/*.c)
TEST_SRCS	:=	$(wildcard tests/test_*.c)
TEST_SUPPORT	:=	$(filter-out $(TEST_SRCS),$(wildcard tests/*.c))
TEST_BINS	:=	$(patsubst tests/%.c,$(HOST_BUILD)/%,$(TEST_SRCS))

CORE_OBJS	:=	$(patsubst %.c,$(HOST_BUILD)/obj/%.o,$(CORE_SRCS))
SUPPORT_OBJS	:=	$(patsubst %.c,$(HOST_BUILD)/obj/%.o,$(TEST_SUPPORT))
VENDOR_OBJS	:=	$(patsubst %.c,$(HOST_BUILD)/obj/%.o,$(VENDOR_SRCS))

.PHONY: test firmcheck venv coverage mutation host-clean check-writers check-writers-selftest audit-strings
.SECONDARY:

test: $(TEST_BINS)
	@set -e; for t in $(TEST_BINS); do echo "== $$t"; ./$$t; done
	@echo "== tools/gen-font-chars.py --selftest"; python3 -I -B tools/gen-font-chars.py --selftest
	@echo "== tools/check-fonts.py --selftest"; python3 -I -B tools/check-fonts.py --selftest
	@echo "== tools/check-cia-version.py --selftest"; python3 -I -B tools/check-cia-version.py --selftest
	@echo "== tools/sharpen-fonts.py --selftest"; python3 -I -B tools/sharpen-fonts.py --selftest
	@echo "== tools/gen-ui-sprites.py --selftest"; python3 -I -B tools/gen-ui-sprites.py --selftest
	@echo "== tools/gen-ui-sprites.py --check"; python3 -I -B tools/gen-ui-sprites.py --check
	@echo "== tools/gen-sounds.py --selftest"; python3 -I -B tools/gen-sounds.py --selftest
	@echo "== tools/gen-sounds.py --check"; python3 -I -B tools/gen-sounds.py --check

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

# The LZMA SDK reads unaligned words on purpose on x86 (CpuArch.h turns that off for 32-bit ARM).
$(HOST_BUILD)/obj/lib/lzma-sdk/%.o: HOST_FLAGS += -fno-sanitize=alignment

firmcheck: $(HOST_BUILD)/firmcheck

$(HOST_BUILD)/firmcheck: $(HOST_BUILD)/obj/tools/firmcheck.o $(CORE_OBJS) $(VENDOR_OBJS)
	$(HOSTCC) $(HOST_FLAGS) $^ -o $@

$(HOST_BUILD)/obj/tools/%.o: tools/%.c
	@mkdir -p $(@D)
	$(HOSTCC) $(HOST_STD) $(HOST_WARN) $(HOST_FLAGS) -MMD -MP -c $< -o $@

# --- dev tools, coverage and mutation gates ------------------------------------------------------
VENV		:=	tools/.venv
GCOVR		:=	$(VENV)/bin/gcovr
COV_BUILD	:=	build/host-cov

venv: $(VENV)/.installed

$(VENV)/.installed: tools/requirements-dev.txt
	python3 -m venv $(VENV)
	$(VENV)/bin/pip install --quiet --disable-pip-version-check -r tools/requirements-dev.txt
	touch $@

# Gate: >= 80 % lines and branches over src/core/, and >= 90 % for EACH safety-critical file
# (gcovr's --fail-under-* applies to the total of its filter, so those get one call per file).
# Built without sanitizers and at -O0: their instrumentation adds branches gcov would count.
COV_CRITICAL	:=	firm paths gm9_policy ctrnand
# SHA-256's rotr runs over 100 million times in the plan tests (every plan hashes the payload): gcovr takes that for the gcov bug
# 68080 unless its limit is raised. Real counts here stay far below 10^10.
GCOVR_ARGS	:=	--root . --object-directory $(COV_BUILD) --exclude-unreachable-branches --gcov-suspicious-hits-threshold 10000000000

coverage: venv
	rm -rf $(COV_BUILD)
	$(MAKE) --no-print-directory test HOST_BUILD=$(COV_BUILD) HOST_SAN= HOST_OPT=-O0 HOST_EXTRA_FLAGS=--coverage
	$(GCOVR) $(GCOVR_ARGS) --filter 'src/core/' --txt-metric branch
	$(GCOVR) $(GCOVR_ARGS) --filter 'src/core/' --fail-under-line 80 --fail-under-branch 80
	@set -e; for f in $(COV_CRITICAL); do \
		$(GCOVR) $(GCOVR_ARGS) --filter "src/core/$$f\\.c" --fail-under-line 90 --fail-under-branch 90 \
			> /dev/null || { echo "coverage gate: src/core/$$f.c is under 90 %"; exit 2; }; \
	done; echo "coverage gate: OK"


# Gate: mutation score >= 0.60 over src/core/ (tools/mutation.sh, run inside the memory cgroup).
mutation: venv
	tools/mutation.sh

# Every FS_TR pair: same printf specifiers in EN and ES, balanced Spanish question marks (tools/audit-strings.py).
audit-strings:
	python3 -I -B tools/audit-strings.py --selftest
	python3 -I -B tools/audit-strings.py --check >/dev/null

# Only src/fsutil.c writes files; src/log.c only appends to the log (AGENTS.md § Console safety).
check-writers:
	tools/check-writers.sh

# Plants every forbidden construct into a scratch copy and requires check-writers to refuse it.
check-writers-selftest:
	tools/check-writers-selftest.sh

host-clean:
	rm -rf $(HOST_BUILD) $(COV_BUILD)

-include $(shell find $(HOST_BUILD) -name '*.d' 2>/dev/null)
