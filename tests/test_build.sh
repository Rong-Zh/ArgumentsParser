#!/bin/sh
# Run from the source tree with a local GCC or Clang toolchain.
set -eu
cd "$(dirname "$0")/.."
work=$(mktemp -d "${TMPDIR:-/tmp}/arguments-parser.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
cxx=${CXX:-c++}
make_cmd=${MAKE:-make}

# Compile a valid control first, then require the intended assertion in each failure.
cat > "$work/constraints.cpp" <<'CPP'
#include "ArgumentParser.h"
#include "SubCommandParser.h"

int main()
{
    ArgumentParser parser;
    SubCommandParser commands("tool", "test");
    auto& run = commands.add_subcommand("run", "", [](ArgumentOptions&) { return 0; });
    parser.add_optional<double>("ratio", "", 0.5, Range<RANGE_TYPE>(0, 1));
    run.add_optional<int>("count", "", {}, Choices<CHOICE_TYPE>{{1, 2}});
}
CPP

compile()
{
    "$cxx" -std=c++11 -I. -fsyntax-only "-DRANGE_TYPE=$1" "-DCHOICE_TYPE=$2" "$work/constraints.cpp"
}

compile double int
for constraint in Range Choices; do
    case "$constraint" in
        Range) set -- int int ;;
        Choices) set -- double 'unsigned char' ;;
    esac
    if compile "$@" 2>"$work/compiler.log"; then
        echo "Mismatched $constraint was accepted" >&2
        exit 1
    fi
    grep -Fq "$constraint element type must match the argument type" "$work/compiler.log" ||
        { cat "$work/compiler.log" >&2; exit 1; }
done

# A shared parent may already contain files with exactly the same names.
build="$work/build with spaces"
out="$build/arguments-parser"
mkdir -p "$build/standalone/example1"
for name in example1 test_include_both test_include_both.d standalone/example1/ArgumentParser.h; do
    printf 'keep\n' > "$build/$name"
done
"$make_cmd" clean BUILD="$build"
"$make_cmd" examples BUILD="$build" CXX="$cxx"
test -x "$out/example1"
test -x "$out/example2"
touch "$out/keep.txt"
"$make_cmd" clean BUILD="$build"
"$make_cmd" clean BUILD="$build"
for name in example1 test_include_both test_include_both.d standalone/example1/ArgumentParser.h; do
    test "$(cat "$build/$name")" = keep
done
test -f "$out/keep.txt"
test ! -e "$out/example1"
test ! -e "$out/example2.d"
test ! -e "$out/standalone/example1/ArgumentParser.h"
test ! -e "$out/standalone/example2/SubCommandParser.h"

# Never adopt an existing unmarked child or follow a redirected output tree.
for kind in unmarked linked; do
    build="$work/$kind"
    out="$build/arguments-parser"
    mkdir -p "$build"
    if [ "$kind" = linked ]; then
        mkdir "$work/target"
        touch "$work/target/.arguments-parser-build"
        ln -s "$work/target" "$out"
    else
        mkdir "$out"
    fi
    touch "$out/example1"
    "$make_cmd" clean BUILD="$build"
    test -f "$out/example1"
    if "$make_cmd" examples BUILD="$build" CXX="$cxx" >"$work/refusal" 2>&1; then
        echo "Unexpected build in $out" >&2
        exit 1
    fi
    grep -Fq 'Refusing to use unowned build directory' "$work/refusal"
done

build="$work/links"
out="$build/arguments-parser"
mkdir -p "$out" "$work/external/example1"
touch "$out/.arguments-parser-build" "$work/external/example1/ArgumentParser.h"
ln -s "$work/external" "$out/standalone"
"$make_cmd" clean BUILD="$build"
test -f "$work/external/example1/ArgumentParser.h"
echo "Constraint and Makefile checks passed ($cxx)."
