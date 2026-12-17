CXX                 ?= g++
CXXFLAGS            ?= -Wall -Wextra
CXXFLAGS_TEST       ?= $(CXXFLAGS)
PKG_CONFIG          ?= pkg-config
CMAKE               ?= cmake
GTEST_CXX_STANDARD  ?= $(shell if $(PKG_CONFIG) --atleast-version=1.17.0 gtest_main; then echo c++17; else echo c++14; fi)
GTEST_CFLAGS         = $(shell $(PKG_CONFIG) --cflags gtest_main)
GTEST_LIBS           = $(shell $(PKG_CONFIG) --libs gtest_main) -pthread

BUILD ?= build/make

# Escape rule paths for Make. Quote the original BUILD path in recipes.
empty :=
space := $(empty) $(empty)
build_dir := $(subst $(space),\$(space),$(BUILD))

GTEST_NAMES   := test_argument_parser test_subcommand_parser test_output_stream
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

.PHONY: all examples test check-shared-headers clean

all: $(TESTS) $(EXAMPLES)

examples: $(EXAMPLES)

$(build_dir):
	mkdir -p "$(BUILD)"

# Explicit source rules preserve paths containing spaces.
define program_source
$(build_dir)/$(1): tests/$(1).cpp Makefile | $(build_dir)
endef
$(foreach program,$(TEST_NAMES) $(EXAMPLE_NAMES),$(eval $(call program_source,$(program))))

$(GTEST_TESTS):
	$(CXX) $(CPPFLAGS) -I. -std=$(GTEST_CXX_STANDARD) $(CXXFLAGS_TEST) $(GTEST_CFLAGS) -MMD -MP -MF "$@.d" -MQ "$@" $(LDFLAGS) -o "$@" "$<" $(GTEST_LIBS) $(LDLIBS)

$(SMOKE_TESTS):
	$(CXX) $(CPPFLAGS) -I. -std=c++11 $(CXXFLAGS) -MMD -MP -MF "$@.d" -MQ "$@" $(LDFLAGS) -o "$@" "$<" $(LDLIBS)

$(ARGUMENT_HEADER): ArgumentParser.h
$(SUBCOMMAND_HEADER): SubCommandParser.h
$(ARGUMENT_HEADER) $(SUBCOMMAND_HEADER):
	mkdir -p "$$(dirname "$@")"
	cp "$<" "$@"

$(EXAMPLES):
	$(CXX) -I"$(BUILD)/standalone/$$(basename "$@")" $(CPPFLAGS) -std=c++11 $(CXXFLAGS) -MMD -MP -MF "$@.d" -MQ "$@" $(LDFLAGS) -o "$@" "$<" $(LDLIBS)
$(build_dir)/example1: $(ARGUMENT_HEADER)
$(build_dir)/example2: $(SUBCOMMAND_HEADER)

check-shared-headers:
	$(CMAKE) -P cmake/VerifySharedHeaders.cmake

test: check-shared-headers $(TESTS) $(EXAMPLES)
	@set -e; for executable in $(TEST_NAMES); do "$(BUILD)/$$executable"; done
	@set -e; for example in $(EXAMPLE_NAMES); do "$(BUILD)/$$example" --help >/dev/null; done

clean:
	rm -rf -- "$(BUILD)"

-include $(DEPFILES)
