#!/bin/sh
# Local release checks for Linux and macOS. No downloads or system installation.
set -eu
CDPATH= cd "$(dirname "$0")/.."
work=$(mktemp -d "${TMPDIR:-/tmp}/arguments-release.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
export CXX="${CXX:-c++}"
jobs=${JOBS:-2}
printf 'Platform: %s\n' "$(uname -srm)"
"$CXX" --version

cmake -S . -B "$work/cmake" \
    -DCMAKE_BUILD_TYPE=Release \
    -DARGUMENTS_PARSER_BUILD_TESTS=ON \
    -DARGUMENTS_PARSER_BUILD_EXAMPLES=ON \
    -DARGUMENTS_PARSER_WARNINGS_AS_ERRORS=ON \
    -DCMAKE_INSTALL_PREFIX="$work/install"
cmake --build "$work/cmake" --parallel "$jobs"
(cd "$work/cmake" && ctest --output-on-failure)
cmake --build "$work/cmake" --target install

# Relocate the installation before consuming it. Do not fall back to a system package.
mv "$work/install" "$work/relocated prefix"
for header in ArgumentParser.h SubCommandParser.h; do
    cmp "$header" "$work/relocated prefix/include/$header"
done
cmp LICENSE "$work/relocated prefix/share/licenses/ArgumentsParser/LICENSE"
mkdir "$work/consumer"
cat > "$work/consumer/CMakeLists.txt" <<'CMAKE'
cmake_minimum_required(VERSION 3.14)
project(Consumer LANGUAGES CXX)
find_package(ArgumentsParser CONFIG REQUIRED PATHS "${ARGUMENTS_INSTALL_ROOT}" NO_DEFAULT_PATH)
add_executable(consumer main.cpp)
target_link_libraries(consumer PRIVATE ArgumentsParser::ArgumentsParser)
set_target_properties(consumer PROPERTIES CXX_STANDARD 11 CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO)
CMAKE
cat > "$work/consumer/main.cpp" <<'CPP'
#include <ArgumentParser.h>
#include <SubCommandParser.h>

int main(int argc, char** argv)
{
    ArgumentParser parser("demo", "Test installed headers");
    parser.add_optional<unsigned>("jobs", "Workers", 2);
    SubCommandParser commands("demo", "Commands");
    commands.add_subcommand("run", "Run", [](ArgumentOptions& args) {
        return args.get<unsigned>("jobs") == 3 ? 0 : 1;
    }).add_optional<unsigned>("jobs", "Workers", 2);
    return parser.parse_args(argc - 1, argv + 1) && parser.get<unsigned>("jobs") == 3 &&
           commands.parse_args(argc, argv) ? commands.execute() : 1;
}
CPP
cmake -S "$work/consumer" -B "$work/downstream" -DARGUMENTS_INSTALL_ROOT="$work/relocated prefix"
cmake --build "$work/downstream" --parallel "$jobs"
"$work/downstream/consumer" run --jobs=3

make_cmd=${MAKE:-make}
"$make_cmd" -j"$jobs" test BUILD="$work/make build" CXXFLAGS="-Wall -Wextra -Wpedantic -Werror"
"$make_cmd" clean BUILD="$work/make build"
sh tests/test_build.sh
echo "Release checks passed on $(uname -s) with $CXX."
