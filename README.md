# ArgumentsParser

A lightweight, header-only C++11 command-line argument parsing library with support for both simple argument parsing and complex subcommand structures.

## Features

### Core Features
- **Short options**: `-a`, `-p 10`, `-p10`
- **Combined short flags**: `-abc` (multiple boolean flags)
- **Long options**: `--param=10`, `--param 10`
- **Positional arguments**: Order-based unnamed arguments
- **Flag arguments**: Boolean switches (no value required)
- **Required/Optional arguments**: Enforce or suggest parameters
- **Default values**: Fallback values for optional arguments
- **Type safety**: Template-based type checking
- **Subcommands**: Git-style subcommand support (e.g., `git add`, `git commit`)
- **Automatic help generation**: `-h/--help` with formatted output
- **Argument validation**: Range and choice constraints
- **Deprecation support**: Mark arguments as deprecated
- **Custom path type**: Store paths and check existence explicitly
- **Repeatable arguments**: Collect multiple values into `std::vector<T>`
- **C++11 compatible**: No external dependencies

## Requirements

- C++11 or later
- Standard library only (no external dependencies)

## Installation

Each header works on its own. Copy `ArgumentParser.h` for basic argument parsing
or `SubCommandParser.h` for subcommand support. Include both headers when
using both parsers.

```cpp
#include "ArgumentParser.h"      // For simple argument parsing
#include "SubCommandParser.h"    // For subcommand support
```

## Quick Start

### Example 1: Simple Argument Parsing

```cpp
#include "ArgumentParser.h"
#include <cstdlib>
#include <exception>
#include <iostream>

int main(int argc, char *argv[])
{
    ArgumentParser parser("myapp", "My application description");
    parser.set_version("1.0.0");
    parser.add_version('V', "version", "Show version information");

    // Add required argument
    parser.add_required<int>("number", "An integer number");

    // Add optional argument with default value
    parser.add_optional<std::string>('n', "name", "Your name", "World");

    // Add flag
    parser.add_flag('v', "verbose", "Enable verbose output");

    // Add positional arguments
    parser.add_positional<std::string>("input", "Input file", true);
    parser.add_positional<std::string>("output", "Output file");
    // Add help
    parser.add_help('h', "help", "Show help message");

    try
    {
        if (!parser.parse_args(argc, argv))
            return EXIT_SUCCESS;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Error: " << error.what() << '\n';
        return EXIT_FAILURE;
    }

    int number = parser.get<int>("number");
    std::string name = parser.get<std::string>("name");
    bool verbose = parser.get<bool>("verbose");
    std::string input = parser.get<std::string>("input");

    std::cout << "Hello, " << name << "!" << std::endl;
    std::cout << "Number: " << number << std::endl;
    if (verbose) {
        std::cout << "Verbose mode enabled" << std::endl;
    }
    return EXIT_SUCCESS;
}
```

**Usage:**
```bash
myapp --number 42 --name Alice -v input.txt output.txt
myapp --number 42 input.txt output.txt          # Uses default name "World"
myapp -h                                         # Show help
```

### Example 2: Subcommand Support

```cpp
#include "SubCommandParser.h"
#include <cstdlib>
#include <exception>
#include <iostream>

int main(int argc, char *argv[])
{
    SubCommandParser app("git-demo", "Git-like command demo");
    app.set_version("1.0.0");

    // Add "add" subcommand
    auto &add_parser = app.add_subcommand("add", "Add two numbers",
        [](ArgumentOptions &parser) -> int {
            int a = parser.get<int>("first");
            int b = parser.get<int>("second");
            std::cout << "Result: " << (a + b) << std::endl;
            return EXIT_SUCCESS;
        });
    add_parser.add_required<int>('a', "first", "First number");
    add_parser.add_required<int>('b', "second", "Second number");
    add_parser.add_help();

    // Add "multiply" subcommand
    auto &mul_parser = app.add_subcommand("multiply", "Multiply two numbers",
        [](ArgumentOptions &parser) -> int {
            int a = parser.get<int>("first");
            int b = parser.get<int>("second");
            std::cout << "Result: " << (a * b) << std::endl;
            return EXIT_SUCCESS;
        });
    mul_parser.add_required<int>('a', "first", "First number");
    mul_parser.add_required<int>('b', "second", "Second number");
    mul_parser.add_help();

    try
    {
        if (!app.parse_args(argc, argv))
            return EXIT_SUCCESS;
        return app.execute();
    }
    catch (const std::exception& error)
    {
        std::cerr << "Error: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
```

**Usage:**
```bash
git-demo add -a 10 -b 20          # Output: Result: 30
git-demo multiply -a 5 -b 6       # Output: Result: 30
git-demo add -h                   # Show help for "add" subcommand
git-demo -h                       # Show main help with all subcommands
```

## Argument Types

### 1. Required Arguments
Must be provided by the user, or an error is thrown.

```cpp
parser.add_required<int>("count", "Number of items");
parser.add_required<std::string>('f', "file", "Input file path");
```

**Usage:** `myapp --count 10 --file input.txt`

### 2. Optional Arguments
Have default values, can be omitted.

```cpp
parser.add_optional<int>("port", "Port number", 8080);
parser.add_optional<std::string>('h', "host", "Host address", "localhost");
```

**Usage:** `myapp --port 9000` or `myapp` (uses default 8080)

### 3. Flag Arguments
Boolean switches, presence indicates `true`.

```cpp
parser.add_flag('v', "verbose", "Verbose output");
parser.add_flag("debug", "Enable debug mode");
```

**Usage:** `myapp -v` or `myapp --verbose` or `myapp -v --debug`

### 4. Positional Arguments
Order-based arguments without flags. Required positionals must be registered before optional positionals.

```cpp
parser.add_positional<std::string>("input", "Input file", true);
parser.add_positional<std::string>("output", "Output file");
```

**Usage:** `myapp <input> [output]`

### 5. Repeatable Arguments
Collect multiple values into a `std::vector<T>`. The template type parameter **must be specified explicitly**.

```cpp
// Collect multiple values into std::vector<std::string>
parser.add_repeatable<std::string>('f', "field", "Field name (repeatable)");
parser.add_repeatable<int>("count", "Count value (repeatable)");
parser.add_repeatable<std::string>('t', "tag", "Required tag", true);

// Retrieve as vector
auto fields = parser.get<std::vector<std::string>>("field");
auto counts = parser.get<std::vector<int>>("count");
```

**Usage:** `myapp -f name -f age -f score` → `fields = {"name", "age", "score"}`

> **Note:** `add_repeatable<T>` requires an explicit template argument — the compiler cannot deduce `T` from the string parameters.

## Advanced Features

### Numeric Defaults

Built-in numeric defaults must be finite and exactly representable by the
registered type. Registration throws `std::runtime_error` before narrowing a
value such as `1.9` to `int` or converting `-1` to `unsigned`. Exact conversions
such as `0` to `double` and `1.0` to `int` are allowed. For a `float` default,
write `0.1f` if you intend single precision. A conversion already performed by
the caller cannot be checked against the original value.

### 1. Argument Constraints

For the built-in constraints, match the element type to the argument type.
For example, use `Range<double>(0, 1)` for a `double` argument. A mismatched
`Range<int>` or `Choices<int>` fails at compile time, preventing a narrowing
conversion during validation. Custom constraints still use `check()` and `desc()`.

#### Range Constraint
```cpp
parser.add_optional<int, Range<int>>(
    'a', "age", "Age", 25, 
    Range<int>(18, 65, BoundType::Closed)  // [18, 65]
);
```

**Bound Types:**
- `BoundType::Closed`: `[min, max]`
- `BoundType::Open`: `(min, max)`
- `BoundType::LeftOpen`: `(min, max]`
- `BoundType::RightOpen`: `[min, max)`

#### Choices Constraint
```cpp
parser.add_optional<std::string, Choices<std::string>>(
    'c', "color", "Color", "red",
    Choices<std::string>{{"red", "green", "blue"}}
);
```

### 2. File Path Type
```cpp
parser.add_optional<File>('i', "input", "Input file", File("default.txt"));

File input_file = parser.get<File>("input");
if (input_file.exists()) {
    std::cout << "File exists: " << std::string(input_file) << std::endl;
}
```

`File` stores the path. Call `exists()` explicitly to check whether the path exists.
The check uses filesystem metadata, so it does not open the file for reading.

### 3. Argument Deprecation
```cpp
parser.add_flag('o', "old-flag", "Old flag (deprecated)");
parser.deprecate("old-flag");  // Mark as deprecated

// Using deprecated argument will throw an error
```

### 4. Custom Help and Footnotes
```cpp
parser.add_help('h', "help", "Show this help message");
parser.footnote("Maintainer: Your Name, Email: your@email.com");
```

## Supported Option Formats

### Short Options
```bash
-a              # Flag
-p 10           # Option with value (space-separated)
-p10            # Option with value (no space)
-abc            # Combined flags (only for flags)
-p10 -abc       # Mixed
```

The whole short flag cluster is validated before printing help or version
information. Unknown, repeated, deprecated and value-taking members are
errors. `-h=false` and `-V=2` are rejected like their long forms. In a valid
cluster containing both requests, the first request determines the output.
Separate tokens after a help or version request are not parsed.

### Long Options

Long option names use valid UTF-8 and require at least two code points. Use a short
option such as `-x` for a single ASCII letter. Short options are printable ASCII
excluding whitespace, `-`, `=`, digits and `.`. An unknown short option is reported
as a complete UTF-8 character or an escaped byte if the sequence is malformed.

```bash
--param=10      # Option with value (equals sign)
--param 10      # Option with value (space-separated)
--verbose       # Flag
```

### Subcommand Names and Version Options

Subcommand names and positional names can consist of a single UTF-8 code point.
The same UTF-8 checks apply to long options and subcommands. Names cannot start
with `-` or contain ASCII whitespace, control characters or `=`. The command
name `help` is reserved.

Calling `set_program_name("Runner")` on the options returned by
`add_subcommand("run", ...)` changes the subcommand help heading to
`tool Runner`. The command list, usage line, dispatch and `get_current_command()`
keep the registered name `run`. An empty display name restores the registered
name in the heading.

`set_version()` sets the version string. Each call to `add_version()` registers
another way to print it. Both parsers keep previously registered aliases and
reject duplicate short or long options. The subcommand dispatcher reserves
`-h` and `--help` and recognizes version options before the command name.

```cpp
parser.set_version("1.2.3");
parser.add_version();               // -V and --version
parser.add_version('r', "release");  // -r and --release
```

## Supported Types

Built-in type support:
- `int`
- `float`
- `double`
- `bool` (`true/false`, `yes/no`, `on/off`, `1/0`; case-insensitive)
- `std::string`
- `File` (custom type with existence checking)
- `std::vector<T>` (any of the above as element type, used with `add_repeatable`)

## Help Output Example

```
myapp: Application description
Version: 1.0.0
Usage: myapp [options] <input> <output>

Required arguments:
  --number        int     An integer number

Optional arguments:
  -n, --name      string  Your name (default: World)
  -v, --verbose   bool    Enable verbose output
  -h, --help      bool    Show help message

Maintainer: Your Name, Email: your@email.com
```

## Best Practices

1. **Always add help**: Call `parser.add_help()` for user-friendly CLI
2. **Check the result**: Continue only when `parse_args()` returns `true`
3. **Use exceptions**: Catch parsing errors at the application boundary
4. **Return exit codes**: Return `EXIT_SUCCESS` or `EXIT_FAILURE` from `main`
5. **Validate early**: Use constraints (Range, Choices) instead of manual validation
6. **Use subcommands**: For complex applications with multiple operations
7. **Type safety**: Specify template types explicitly: `parser.get<int>("count")`
8. **Repeatable type**: Always specify element type for `add_repeatable`: `add_repeatable<std::string>(...)`, not `add_repeatable(...)`

## Parsing Behavior

- A single `-` is treated as a positional value, commonly used by applications to represent standard input or output.
- An option that needs a separate value takes the next token, even if it starts with a dash.
  For example, `--output --verbose` stores the string `--verbose`, while `--port --verbose`
  reports an invalid integer. A missing value is reported only at the end of the command line.
- `--` ends option parsing when no option is waiting for a value. In `--output -- --verbose`,
  the output is `--` and `--verbose` is parsed as an option. In `--output=-- -- --verbose`,
  the output is `--` and `--verbose` is positional.
- `--name=` passes an empty string explicitly.
- Built-in numeric arguments use ASCII digits and `.` as the decimal point in every locale.
  `.5` and `-.5` are valid for floating-point arguments. Comma decimals and full-width digits
  produce a format error.
- `signed char` and `unsigned char` accept decimal integers within their type limits.
  Plain `char` requires exactly one byte, including a space, a tab or a literal `-`.
  No whitespace is trimmed. Help and constraint messages show printable ASCII
  characters directly and escape other bytes as `\xNN` for display.
- Each floating-point `Choices` entry must be finite. Registration rejects NaN and
  either infinity, even when other entries are finite. A `Range` can have infinite
  endpoints if the interval still contains a representable finite value.
- Both parsers reject extra positional arguments before converting positional values.
- Boolean flags do not accept an inline value such as `--verbose=false`; use a typed boolean option when a value is required.
- `parse_args()` returns `true` after normal parsing and `false` after handling help or version output.
- Parsing errors throw without printing help automatically. Applications decide whether an error should be followed by `print_help()`.
- Each ordinary parse resets its registered arguments. A subcommand parse resets the selected command's
  arguments, while other commands retain their own last parsed state. Help displays registered defaults.
- A parser with an active help option and no required arguments displays help when invoked without
  arguments. The same rule applies to a selected subcommand and skips its callback.
  Deprecated help options do not trigger automatic help and are rejected when used explicitly.
- `get("x")` first looks up the exact registered name, then falls back to the single-character
  short option. String overloads of `exists()`, `was_set()`, and `deprecate()`
  use exact registered names. Use a character such as `'x'` for explicit short-option access.
- To migrate a required argument, change its registration before marking it deprecated.
  `deprecate()` throws if the argument is still required. Only the final optional positional can
  be deprecated. Registering another positional after it is an error.
- Invalid command lines throw `std::runtime_error`. Allocation failures propagate as `std::bad_alloc`.
  Only read argument values when `parse_args()` returns `true`.
- A variadic positional argument must be the final positional argument.
- Sequence labels in help use `int[]`, `string[]`, etc. A `get<T>()` type mismatch reports
  the concrete container, e.g. `expected std::list<int>, got std::vector<int>`.
- Repeating a non-repeatable option is an error. Use `add_repeatable<T>` when multiple values are expected.
- Pass `true` as the final argument to `add_positional`, `add_positional_variadic`, or `add_repeatable` to place it in the required arguments. Flags are always optional.
- Required positionals must precede optional and variadic positionals.

## Custom Output Streams

Help and version output defaults to `std::cout`. Pass any `std::ostream`
when output must be captured or redirected:

```cpp
std::ostringstream output;
parser.print_help(output);

parser.print_version(std::cerr);
```

Help uses spaces for padding and restores the caller's formatting on return.
Column widths account for common CJK and fullwidth characters and combining
accents. Complex emoji sequences and terminal-specific font settings may
produce different alignments.

## Building and Testing

ArgumentsParser is a header-only C++11 library. CMake 3.14 or later
can configure, test and install it with the following commands.

```bash
cmake -S . -B build \
  -DARGUMENTS_PARSER_BUILD_TESTS=ON \
  -DARGUMENTS_PARSER_BUILD_EXAMPLES=ON \
  -DCMAKE_INSTALL_PREFIX="$HOME/.local"
cmake --build build --parallel
(cd build && ctest --output-on-failure)
cmake --build build --target install
```

The tests require a locally installed GoogleTest CMake package. GoogleTest
targets inherit the package's compiler standard. The standalone and
include-order smoke tests compile under C++11. `ARGUMENTS_PARSER_BUILD_TESTS`
enables these tests, subject to CTest's `BUILD_TESTING` switch.

A downstream CMake project can load and link the installed package.

```cmake
find_package(ArgumentsParser CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE ArgumentsParser::ArgumentsParser)
```

From the downstream project directory, configure CMake with the installation
prefix used above.

```bash
cmake -S . -B build -DCMAKE_PREFIX_PATH="$HOME/.local"
cmake --build build
```

The `test_parser_parity` suite compares 33,825 command lines between a standalone
parser and a subcommand. It checks parsed values, explicit argument presence,
help output and error messages. Both CMake and Make run the suite.

The Makefile stores its outputs in `$(BUILD)/arguments-parser` (default `build/make/arguments-parser`). `make test` uses `pkg-config`
to find the locally installed `gtest_main` package. Tests default to C++14,
or C++17 with GoogleTest 1.17 and later. Set `GTEST_CXX_STANDARD` if your
GoogleTest package requires another standard. Example and smoke programs
default to C++11. The test target compiles and runs both examples using
isolated copies of their headers and uses local CMake to verify the shared
definitions. You can set `CXX`, `CXXFLAGS`, and `BUILD` in the environment or on the command line.
Set `CMAKE` to select the CMake executable used by `make test`.

```bash
make test
make examples
```

Make creates and marks its own `arguments-parser` subdirectory. It refuses an
unmarked or symlinked output directory. `make clean` only removes known
artifacts inside that marked subdirectory. Existing files in `BUILD`,
including outputs from older Makefiles, are left alone.

### Release verification

Run the following on Linux with GCC or Clang, or on macOS with Apple Clang.
The script requires local CMake, GNU Make, GoogleTest and pkg-config.
It runs the Release tests, checks a relocated installation from a separate
C++11 project, runs the Makefile suite and checks invalid constraint types
and cleanup. All build and installation paths are temporary.

```bash
CXX=clang++ sh tests/test_release.sh
CXX=g++ sh tests/test_release.sh  # Linux with GCC
```

Run `sh tests/test_build.sh` for just the compile-time constraint and
Makefile isolation checks.

## Project Structure

Each header can be copied and included independently. Their shared implementation
is guarded by `ARGUMENTS_PARSER_CORE_INCLUDED`. Keep this section
identical in both headers. `cmake/VerifySharedHeaders.cmake` checks it during tests.

| Internal component | Responsibility |
| --- | --- |
| `ArgumentRegistry` | Owns registered arguments and maintains name, alias and positional indexes. |
| `OptionParser` | Resets values, scans options, binds positionals and checks required arguments. |
| `TypedArgument<T>` | Stores the initial and current values and handles conversion errors. |
| `Argument<T, U>` | Validates a candidate against its constraint before storing it. |
| `HelpFormatter` | Formats usage parameters and the required, optional and positional sections. |

`SubCommandParser` selects a command and runs the same option parser on its
arguments. It also handles global help, version output and callback dispatch.

```
ArgumentsParser/
|-- ArgumentParser.h       # Simple argument parsing
|-- SubCommandParser.h     # Subcommand support
|-- tests/
|   |-- example1.cpp       # Basic usage example
|   |-- example2.cpp       # Subcommand example
|   `-- test_parser_parity.cpp  # Cross-parser regression tests
`-- README.md              # This file
```

## License

ArgumentsParser is distributed under the [MIT License](LICENSE).
Both standalone headers include the copyright and license notice.
