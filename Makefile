CXX                 ?= g++
CXXFLAGS            ?= -Wall -Wextra
CXXFLAGS_TEST       ?= $(CXXFLAGS)
PKG_CONFIG          ?= pkg-config
CMAKE               ?= cmake
GTEST_CXX_STANDARD  ?= $(shell if $(PKG_CONFIG) --atleast-version=1.17.0 gtest_main; then echo c++17; else echo c++14; fi)
GTEST_CFLAGS         = $(shell $(PKG_CONFIG) --cflags gtest_main)
GTEST_LIBS           = $(shell $(PKG_CONFIG) --libs gtest_main) -pthread

BUILD ?= build/make
ifeq ($(strip $(BUILD)),)
$(error BUILD must name a build directory)
endif

# BUILD is caller-owned. All Make outputs live in a dedicated child directory.
output_dir := $(BUILD)/arguments-parser
# Escape rule paths for Make and quote the original path in recipes.
empty :=
space := $(empty) $(empty)
build_dir := $(subst $(space),\$(space),$(output_dir))

GTEST_NAMES   := test_argument_parser test_subcommand_parser test_output_stream test_parser_parity
SMOKE_NAMES   := test_include_both test_include_both_reverse test_registration_failures
TEST_NAMES    := $(GTEST_NAMES) $(SMOKE_NAMES)
EXAMPLE_NAMES := example1 example2

GTEST_TESTS       := $(addprefix $(build_dir)/,$(GTEST_NAMES))
SMOKE_TESTS       := $(addprefix $(build_dir)/,$(SMOKE_NAMES))
TESTS             := $(GTEST_TESTS) $(SMOKE_TESTS)
EXAMPLES          := $(addprefix $(build_dir)/,$(EXAMPLE_NAMES))
ARGUMENT_HEADER   := $(build_dir)/standalone/example1/ArgumentParser.h
SUBCOMMAND_HEADER := $(build_dir)/standalone/example2/SubCommandParser.h
DEPFILES          := $(addprefix $(build_dir)/,$(addsuffix .d,$(TEST_NAMES) $(EXAMPLE_NAMES)))

.PHONY: all examples test check-shared-headers prepare-build clean

all: $(TESTS) $(EXAMPLES)

examples: $(EXAMPLES)

prepare-build:
	@set -e; mkdir -p "$(BUILD)"; \
	dir="$(output_dir)"; \
	if mkdir "$$dir" 2>/dev/null; then \
		touch "$$dir/.arguments-parser-build"; \
	elif [ -L "$$dir" ] || [ ! -f "$$dir/.arguments-parser-build" ]; then \
		echo "Refusing to use unowned build directory: $$dir" >&2; exit 1; \
	fi; \
	for subdir in standalone standalone/example1 standalone/example2; do \
		if [ -L "$$dir/$$subdir" ]; then echo "Unexpected symlink: $$dir/$$subdir" >&2; exit 1; fi; \
	done

# Explicit source rules preserve paths containing spaces.
define program_source
$(build_dir)/$(1): tests/$(1).cpp Makefile | prepare-build
endef
$(foreach program,$(TEST_NAMES) $(EXAMPLE_NAMES),$(eval $(call program_source,$(program))))

$(GTEST_TESTS):
	$(CXX) $(CPPFLAGS) -I. -std=$(GTEST_CXX_STANDARD) $(CXXFLAGS_TEST) $(GTEST_CFLAGS) -MMD -MP -MF "$@.d" -MQ "$@" $(LDFLAGS) -o "$@" "$<" $(GTEST_LIBS) $(LDLIBS)

$(SMOKE_TESTS):
	$(CXX) $(CPPFLAGS) -I. -std=c++11 $(CXXFLAGS) -MMD -MP -MF "$@.d" -MQ "$@" $(LDFLAGS) -o "$@" "$<" $(LDLIBS)

$(ARGUMENT_HEADER): ArgumentParser.h
$(SUBCOMMAND_HEADER): SubCommandParser.h
$(ARGUMENT_HEADER) $(SUBCOMMAND_HEADER): | prepare-build
	mkdir -p "$$(dirname "$@")"
	cp "$<" "$@"

$(EXAMPLES):
	$(CXX) -I"$(output_dir)/standalone/$$(basename "$@")" $(CPPFLAGS) -std=c++11 $(CXXFLAGS) -MMD -MP -MF "$@.d" -MQ "$@" $(LDFLAGS) -o "$@" "$<" $(LDLIBS)
$(build_dir)/example1: $(ARGUMENT_HEADER)
$(build_dir)/example2: $(SUBCOMMAND_HEADER)

check-shared-headers:
	$(CMAKE) -P cmake/VerifySharedHeaders.cmake

test: check-shared-headers $(TESTS) $(EXAMPLES)
	@set -e; for executable in $(TEST_NAMES); do "$(output_dir)/$$executable"; done
	@set -e; for example in $(EXAMPLE_NAMES); do "$(output_dir)/$$example" --help >/dev/null; done

clean:
	@set -e; dir="$(output_dir)"; \
	[ ! -L "$$dir" ] && [ -f "$$dir/.arguments-parser-build" ] || exit 0; \
	CDPATH= cd -- "$$dir"; \
	for program in $(TEST_NAMES) $(EXAMPLE_NAMES); do \
		rm -f -- "$$program" "$$program.d"; \
	done; \
	if [ ! -L standalone ]; then \
		[ -L standalone/example1 ] || rm -f -- standalone/example1/ArgumentParser.h; \
		[ -L standalone/example2 ] || rm -f -- standalone/example2/SubCommandParser.h; \
	fi

ifneq ($(wildcard $(build_dir)/.arguments-parser-build),)
-include $(DEPFILES)
endif
