#include "ArgumentParser.h"
#include <gtest/gtest.h>
#include <deque>
#include <list>
#include <locale>
#include <new>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace
{
class ScopedGlobalLocale
{
  public:
    explicit ScopedGlobalLocale(const std::locale& locale) : previous_(std::locale::global(locale)) {}
    ~ScopedGlobalLocale() { std::locale::global(previous_); }

    ScopedGlobalLocale(const ScopedGlobalLocale&) = delete;
    ScopedGlobalLocale& operator=(const ScopedGlobalLocale&) = delete;

  private:
    std::locale previous_;
};

class CommaDecimalPoint : public std::numpunct<char>
{
    char do_decimal_point() const override { return ','; }
};

class FailingNumericFacet : public std::num_get<char>
{
    iter_type do_get(iter_type, iter_type, std::ios_base&, std::ios_base::iostate&, long&) const override
    {
        throw std::bad_alloc();
    }
};

struct StreamNumber
{
    long value;
};

std::istream& operator>>(std::istream& input, StreamNumber& number)
{
    return input >> number.value;
}
}  // namespace

// ---- Helper: build argc/argv from an initializer list -------------------
// Store strings so pointers remain valid for the lifetime of Args.
struct Args
{
    std::vector<std::string> store;
    std::vector<char *>      ptrs;

    explicit Args(std::vector<std::string> argv_strs)
        : store(std::move(argv_strs))
    {
        for (auto &s : store)
            ptrs.push_back(&s[0]);
    }

    int    argc() const { return static_cast<int>(ptrs.size()); }
    char **argv()       { return ptrs.data(); }
};

// ========================================================================
// Long / short option parsing
// ========================================================================

TEST(LongOpt, SpaceSeparated)
{
    ArgumentParser p("prog", "test");
    p.add_optional<std::string>('n', "name", "name", std::string("default"));
    Args a({"prog", "--name", "Alice"});
    (void)p.parse_args(a.argc(), a.argv());
    EXPECT_EQ(p.get<std::string>("name"), "Alice");
}

TEST(LongOpt, EqualsSeparated)
{
    ArgumentParser p("prog", "test");
    p.add_optional<int>('p', "port", "port", 8080);
    Args a({"prog", "--port=9090"});
    (void)p.parse_args(a.argc(), a.argv());
    EXPECT_EQ(p.get<int>("port"), 9090);
}

TEST(ShortOpt, SpaceSeparated)
{
    ArgumentParser p("prog", "test");
    p.add_optional<std::string>('n', "name", "name", std::string("default"));
    Args a({"prog", "-n", "Bob"});
    (void)p.parse_args(a.argc(), a.argv());
    EXPECT_EQ(p.get<std::string>("name"), "Bob");
}

TEST(ShortOpt, NoSpace)
{
    ArgumentParser p("prog", "test");
    p.add_optional<int>('p', "port", "port", 0);
    Args a({"prog", "-p9000"});
    (void)p.parse_args(a.argc(), a.argv());
    EXPECT_EQ(p.get<int>("port"), 9000);
}

TEST(ShortOpt, NegativeIntValue)
{
    ArgumentParser p("prog", "test");
    p.add_optional<int>('a', "alpha", "a number", 0);
    Args a({"prog", "-a", "-1"});
    (void)p.parse_args(a.argc(), a.argv());
    EXPECT_EQ(p.get<int>("alpha"), -1);
}

TEST(ShortOpt, NegativeDoubleValue)
{
    ArgumentParser p("prog", "test");
    p.add_optional<double>('x', "val", "a float", 0.0);
    Args a({"prog", "-x", "-3.14"});
    (void)p.parse_args(a.argc(), a.argv());
    EXPECT_DOUBLE_EQ(p.get<double>("val"), -3.14);
}

// ========================================================================
// Flags
// ========================================================================

TEST(Flag, SetViaLongOpt)
{
    ArgumentParser p("prog", "test");
    p.add_flag('v', "verbose", "verbose");
    Args a({"prog", "--verbose"});
    (void)p.parse_args(a.argc(), a.argv());
    EXPECT_TRUE(p.get<bool>("verbose"));
}

TEST(Flag, SetViaShortOpt)
{
    ArgumentParser p("prog", "test");
    p.add_flag('v', "verbose", "verbose");
    Args a({"prog", "-v"});
    (void)p.parse_args(a.argc(), a.argv());
    EXPECT_TRUE(p.get<bool>("verbose"));
}

TEST(Flag, DefaultsFalseWhenAbsent)
{
    ArgumentParser p("prog", "test");
    p.add_flag('v', "verbose", "verbose");
    Args a({"prog"});
    (void)p.parse_args(a.argc(), a.argv());
    EXPECT_FALSE(p.get<bool>("verbose"));
}

TEST(Flag, CombinedShortFlags)
{
    ArgumentParser p("prog", "test");
    p.add_flag('v', "verbose", "verbose");
    p.add_flag('x', "extra",   "extra");
    p.add_flag('q', "quiet",   "quiet");
    Args a({"prog", "-vxq"});
    (void)p.parse_args(a.argc(), a.argv());
    EXPECT_TRUE(p.get<bool>("verbose"));
    EXPECT_TRUE(p.get<bool>("extra"));
    EXPECT_TRUE(p.get<bool>("quiet"));
}

TEST(Flag, UsesPresenceAndRegisteredDefault)
{
    ArgumentParser p("prog", "test");
    p.add_flag('v', "verbose", "verbose");
    p.add_argument<bool>('e', "enabled", ArgType::Flag, "enabled", true);
    p.add_optional<bool>("option", "boolean option", true);

    Args absent({"prog"});
    ASSERT_TRUE(p.parse_args(absent.argc(), absent.argv()));
    EXPECT_FALSE(p.get<bool>("verbose"));
    EXPECT_TRUE(p.get<bool>("enabled"));
    EXPECT_FALSE(p.was_set("enabled"));

    Args present({"prog", "-ve", "--option=false"});
    ASSERT_TRUE(p.parse_args(present.argc(), present.argv()));
    EXPECT_TRUE(p.get<bool>("verbose"));
    EXPECT_TRUE(p.get<bool>("enabled"));
    EXPECT_TRUE(p.was_set("enabled"));
    EXPECT_FALSE(p.get<bool>("option"));
    EXPECT_TRUE(p.was_set("option"));

    ASSERT_TRUE(p.parse_args(absent.argc(), absent.argv()));
    EXPECT_FALSE(p.get<bool>("verbose"));
    EXPECT_TRUE(p.get<bool>("enabled"));
    EXPECT_TRUE(p.get<bool>("option"));
    EXPECT_FALSE(p.was_set("enabled"));
}

TEST(Flag, ValidatesConstraintBeforeMarkingFlagAsSet)
{
    ArgumentParser p("prog", "test");
    p.add_argument<bool, Choices<bool>>('v', "verbose", ArgType::Flag, "verbose", false, {{true, false}});
    p.add_argument<bool, Choices<bool>>('o', "off", ArgType::Flag, "off", false, {{false}});

    Args invalid({"prog", "--off"});
    try
    {
        (void)p.parse_args(invalid.argc(), invalid.argv());
        FAIL() << "Expected flag constraint failure";
    }
    catch (const std::runtime_error& error)
    {
        EXPECT_STREQ(error.what(), "Invalid value 'true' for argument '--off': expected bool one of {false}.");
    }
    EXPECT_FALSE(p.was_set("off"));

    Args valid({"prog", "-v"});
    ASSERT_TRUE(p.parse_args(valid.argc(), valid.argv()));
    EXPECT_TRUE(p.get<bool>("verbose"));
    EXPECT_TRUE(p.was_set("verbose"));
    EXPECT_FALSE(p.get<bool>("off"));
}

// ========================================================================
// Positional arguments
// ========================================================================

TEST(Positional, BasicTwoArgs)
{
    ArgumentParser p("prog", "test");
    p.add_positional<std::string>("input",  "input file");
    p.add_positional<std::string>("output", "output file");
    Args a({"prog", "in.txt", "out.txt"});
    (void)p.parse_args(a.argc(), a.argv());
    EXPECT_EQ(p.get<std::string>("input"),  "in.txt");
    EXPECT_EQ(p.get<std::string>("output"), "out.txt");
}

TEST(Positional, CannotBePassedByName)
{
    ArgumentParser p("prog", "test");
    p.add_positional<std::string>("input", "input file", true);
    p.add_positional_variadic<std::string>("files", "other files");

    for (const auto& words : std::vector<std::vector<std::string>>{
             {"prog", "--input=first", "second"}, {"prog", "--input", "first"},
             {"prog", "input.txt", "--files=other.txt"}})
    {
        Args args(words);
        EXPECT_THROW((void)p.parse_args(args.argc(), args.argv()), std::runtime_error);
    }

    Args literal({"prog", "--", "--input=first", "--files=other.txt"});
    ASSERT_TRUE(p.parse_args(literal.argc(), literal.argv()));
    EXPECT_EQ(p.get<std::string>("input"), "--input=first");
    EXPECT_EQ(p.get<std::vector<std::string>>("files"),
              std::vector<std::string>({"--files=other.txt"}));
}

TEST(Positional, RejectsShortAliasAtRegistration)
{
    ArgumentParser p("prog", "test");
    EXPECT_THROW(p.add_argument<std::string>('i', "input", ArgType::Positional, "input file"),
                 std::runtime_error);
    p.add_positional<std::string>("input", "input file");
    p.add_flag('i', "output", "output flag");
    for (const char short_opt : {'i', 'j'})
    {
        try
        {
            p.add_argument<std::string>(short_opt, "input", ArgType::Positional, "input file");
            FAIL() << "Expected positional registration to fail";
        }
        catch (const std::runtime_error& error)
        {
            EXPECT_STREQ(error.what(), "Positional argument 'input' cannot have a short option.");
        }
    }
}

TEST(Positional, Variadic)
{
    ArgumentParser p("prog", "test");
    p.add_positional_variadic<std::string>("files", "input files");
    Args a({"prog", "a.txt", "b.txt", "c.txt"});
    (void)p.parse_args(a.argc(), a.argv());
    auto files = p.get<std::vector<std::string>>("files");
    ASSERT_EQ(files.size(), static_cast<size_t>(3));
    EXPECT_EQ(files[0], "a.txt");
    EXPECT_EQ(files[1], "b.txt");
    EXPECT_EQ(files[2], "c.txt");
}

TEST(Positional, RequiredVariadic)
{
    ArgumentParser p("prog", "test");
    p.add_positional_variadic<std::string>("files", "files", true);

    Args missing({"prog"});
    testing::internal::CaptureStdout();
    EXPECT_THROW((void)p.parse_args(missing.argc(), missing.argv()), std::runtime_error);
    EXPECT_EQ(testing::internal::GetCapturedStdout().find("Usage:"), std::string::npos);

    Args present({"prog", "one.txt", "two.txt"});
    EXPECT_NO_THROW((void)p.parse_args(present.argc(), present.argv()));
    EXPECT_EQ(p.get<std::vector<std::string>>("files"),
              std::vector<std::string>({"one.txt", "two.txt"}));
}

// ========================================================================
// Optional / Required
// ========================================================================

TEST(Positional, VariadicDuplicateThrows)
{
    ArgumentParser p("prog", "test");
    p.add_positional_variadic<std::string>("files", "input files");
    EXPECT_THROW(
        p.add_positional_variadic<std::string>("more", "more files"),
        std::runtime_error);
}

TEST(Optional, DefaultUsedWhenAbsent)
{
    ArgumentParser p("prog", "test");
    p.add_optional<int>('p', "port", "port", 8080);
    Args a({"prog"});
    (void)p.parse_args(a.argc(), a.argv());
    EXPECT_EQ(p.get<int>("port"), 8080);
}

TEST(Optional, AcceptsTypedZeroAndParsesBooleanTextDefaults)
{
    ArgumentParser p("prog", "test");
    p.add_optional<double>("threshold", "threshold", 0);
    p.add_optional<bool>("enabled", "enabled", "FaLsE");
    EXPECT_THROW(p.add_optional<bool>("broken", "broken", "maybe"), std::runtime_error);
    EXPECT_FALSE(p.exists("broken"));

    Args args({"prog"});
    ASSERT_TRUE(p.parse_args(args.argc(), args.argv()));
    EXPECT_DOUBLE_EQ(p.get<double>("threshold"), 0.0);
    EXPECT_FALSE(p.get<bool>("enabled"));
}

TEST(Expected, RejectsNullTextAndPreservesEmptyStrings)
{
    const char* text = nullptr;
    EXPECT_THROW((void)Expected<bool>(text), std::runtime_error);
    EXPECT_THROW((void)Expected<std::string>(text), std::runtime_error);
    EXPECT_EQ(Expected<std::string>("").get(), "");
}

TEST(Expected, SupportsExplicitTextConstructorsWithoutStreamExtraction)
{
    struct Label
    {
        explicit Label(const char* text) : name(text) {}
        std::string name;
    };

    const Expected<Label> label = "false";
    EXPECT_EQ(label.get().name, "false");
}

TEST(Required, MissingThrowsWithoutPrintingHelp)
{
    ArgumentParser p("prog", "test");
    p.add_required<int>("count", "count");
    p.add_help();
    Args a({"prog"});
    testing::internal::CaptureStdout();
    EXPECT_THROW((void)p.parse_args(a.argc(), a.argv()), std::runtime_error);
    const std::string output = testing::internal::GetCapturedStdout();
    EXPECT_EQ(output.find("Usage:"), std::string::npos);
    EXPECT_EQ(output.find("--count"), std::string::npos);
}

TEST(Required, GenericOptionUsesIndependentRequiredFlag)
{
    ArgumentParser p("prog", "test");
    p.add_argument<int>('n', "number", ArgType::Option, "number", Expected<int>(), true);
    p.add_flag('v', "verbose", "verbose");

    Args missing({"prog", "--verbose"});
    EXPECT_THROW((void)p.parse_args(missing.argc(), missing.argv()), std::runtime_error);

    Args present({"prog", "--number", "42"});
    EXPECT_NO_THROW((void)p.parse_args(present.argc(), present.argv()));
    EXPECT_EQ(p.get<int>("number"), 42);
}

TEST(Parse, UnknownLongOptThrows)
{
    ArgumentParser p("prog", "test");
    Args a({"prog", "--unknown"});
    EXPECT_THROW((void)p.parse_args(a.argc(), a.argv()), std::runtime_error);
}

// ========================================================================
// Range constraint
// ========================================================================

TEST(Range, ValidValuePasses)
{
    ArgumentParser p("prog", "test");
    p.add_optional<int, Range<int>>('a', "age", "age", Expected<int>(20), Range<int>{18, 99});
    Args a({"prog", "--age", "30"});
    (void)p.parse_args(a.argc(), a.argv());
    EXPECT_EQ(p.get<int>("age"), 30);
}

TEST(Range, OutOfBoundsThrows)
{
    ArgumentParser p("prog", "test");
    p.add_optional<int, Range<int>>('a', "age", "age", Expected<int>(20), Range<int>{18, 99});
    Args a({"prog", "--age", "200"});
    EXPECT_THROW((void)p.parse_args(a.argc(), a.argv()), std::runtime_error);
}

TEST(Range, OpenBounds)
{
    Range<double> r(0.0, 1.0, BoundType::Open);
    EXPECT_FALSE(r.check(0.0));
    EXPECT_FALSE(r.check(1.0));
    EXPECT_TRUE(r.check(0.5));
}

TEST(Range, LeftOpenBounds)
{
    Range<double> r(0.0, 1.0, BoundType::LeftOpen);
    EXPECT_FALSE(r.check(0.0));
    EXPECT_TRUE(r.check(1.0));
    EXPECT_TRUE(r.check(0.5));
}

TEST(Range, RightOpenBounds)
{
    Range<double> r(0.0, 1.0, BoundType::RightOpen);
    EXPECT_TRUE(r.check(0.0));
    EXPECT_FALSE(r.check(1.0));
    EXPECT_TRUE(r.check(0.5));
}

// ========================================================================
// Choices constraint
// ========================================================================

TEST(Range, NoDefaultDoesNotThrowAtRegistration)
{
    // Registering a Range constraint with no default must not throw.
    EXPECT_NO_THROW((
        ArgumentParser("prog", "test").add_optional<int, Range<int>>(
            'a', "age", "age", Expected<int>(), Range<int>{18, 99})
    ));
}

TEST(Choices, NoDefaultDoesNotThrowAtRegistration)
{
    // Registering a Choices constraint with no default must not throw.
    EXPECT_NO_THROW((
        ArgumentParser("prog", "test").add_optional<std::string, Choices<std::string>>(
            'c', "color", "color",
            Expected<std::string>(),
            Choices<std::string>{{"red", "green", "blue"}})
    ));
}

TEST(Choices, ValidChoicePasses)
{
    ArgumentParser p("prog", "test");
    p.add_optional<std::string, Choices<std::string>>(
        'c', "color", "color",
        Expected<std::string>(std::string("red")),
        Choices<std::string>{{"red", "green", "blue"}});
    Args a({"prog", "--color", "green"});
    (void)p.parse_args(a.argc(), a.argv());
    EXPECT_EQ(p.get<std::string>("color"), "green");
}

TEST(Choices, InvalidChoiceThrows)
{
    ArgumentParser p("prog", "test");
    p.add_optional<std::string, Choices<std::string>>(
        'c', "color", "color",
        Expected<std::string>(std::string("red")),
        Choices<std::string>{{"red", "green", "blue"}});
    Args a({"prog", "--color", "purple"});
    EXPECT_THROW((void)p.parse_args(a.argc(), a.argv()), std::runtime_error);
}

TEST(Choices, InvalidDefaultThrowsAtRegistration)
{
    EXPECT_THROW(
        (ArgumentParser("prog", "test").add_optional<std::string, Choices<std::string>>(
            'c', "color", "color",
            Expected<std::string>(std::string("orange")),
            Choices<std::string>{{"red", "green", "blue"}})),
        std::runtime_error);
}

// ========================================================================
// Repeatable arguments
// ========================================================================

TEST(Repeatable, StringType)
{
    ArgumentParser p("prog", "test");
    p.add_repeatable<std::string>('f', "field", "field");
    Args a({"prog", "-f", "x", "-f", "y", "-f", "z"});
    (void)p.parse_args(a.argc(), a.argv());
    auto fields = p.get<std::vector<std::string>>("field");
    ASSERT_EQ(fields.size(), static_cast<size_t>(3));
    EXPECT_EQ(fields[0], "x");
    EXPECT_EQ(fields[1], "y");
    EXPECT_EQ(fields[2], "z");
}

TEST(Repeatable, IntType)
{
    ArgumentParser p("prog", "test");
    p.add_repeatable<int>('n', "num", "number");
    Args a({"prog", "-n", "1", "-n", "2", "-n", "3"});
    (void)p.parse_args(a.argc(), a.argv());
    auto nums = p.get<std::vector<int>>("num");
    ASSERT_EQ(nums.size(), static_cast<size_t>(3));
    EXPECT_EQ(nums[0], 1);
    EXPECT_EQ(nums[1], 2);
    EXPECT_EQ(nums[2], 3);
}

TEST(Repeatable, Required)
{
    ArgumentParser p("prog", "test");
    p.add_repeatable<std::string>('t', "tag", "tag", true);

    Args missing({"prog"});
    testing::internal::CaptureStdout();
    EXPECT_THROW((void)p.parse_args(missing.argc(), missing.argv()), std::runtime_error);
    EXPECT_EQ(testing::internal::GetCapturedStdout().find("Usage:"), std::string::npos);

    Args present({"prog", "--tag", "one", "--tag", "two"});
    EXPECT_NO_THROW((void)p.parse_args(present.argc(), present.argv()));
    EXPECT_EQ(p.get<std::vector<std::string>>("tag"),
              std::vector<std::string>({"one", "two"}));
}

// ========================================================================
// was_set()
// ========================================================================

TEST(WasSet, TrueWhenProvided)
{
    ArgumentParser p("prog", "test");
    p.add_optional<int>('p', "port", "port", 8080);
    Args a({"prog", "--port", "9090"});
    (void)p.parse_args(a.argc(), a.argv());
    EXPECT_TRUE(p.was_set("port"));
    EXPECT_TRUE(p.was_set('p'));
}

TEST(WasSet, FalseWhenAbsent)
{
    ArgumentParser p("prog", "test");
    p.add_optional<int>('p', "port", "port", 8080);
    Args a({"prog"});
    (void)p.parse_args(a.argc(), a.argv());
    EXPECT_FALSE(p.was_set("port"));
    EXPECT_FALSE(p.was_set('p'));
}

// ========================================================================
// Deprecation
// ========================================================================

TEST(Deprecate, UsageThrows)
{
    ArgumentParser p("prog", "test");
    p.add_flag('o', "old-flag", "old flag");
    p.deprecate("old-flag");
    Args a({"prog", "--old-flag"});
    EXPECT_THROW((void)p.parse_args(a.argc(), a.argv()), std::runtime_error);
}

TEST(Deprecate, ShortAndPositionalFormsThrow)
{
    ArgumentParser p("prog", "test");
    p.add_optional<std::string>('o', "old-output", "old output");
    p.add_flag('a', "active", "active");
    p.add_flag('d', "old-debug", "old debug");
    p.add_positional<std::string>("old-input", "old input");
    p.deprecate('o');
    p.deprecate("old-debug");
    p.deprecate("old-input");

    for (const auto& words : std::vector<std::vector<std::string>>{
             {"prog", "-o", "output.txt"}, {"prog", "-ooutput.txt"},
             {"prog", "-d"}, {"prog", "-ad"}, {"prog", "input.txt"}})
    {
        Args args(words);
        try
        {
            (void)p.parse_args(args.argc(), args.argv());
            FAIL() << "Expected a deprecation error for " << words[1];
        }
        catch (const std::runtime_error& error)
        {
            EXPECT_NE(std::string(error.what()).find("is deprecated"), std::string::npos);
        }
    }
}

TEST(Deprecate, RejectsRequiredArguments)
{
    ArgumentParser p("prog", "test");
    p.add_required<int>('c', "count", "count");
    p.add_positional<std::string>("input", "input", true);

    EXPECT_THROW(p.deprecate("count"), std::runtime_error);
    EXPECT_THROW(p.deprecate('c'), std::runtime_error);
    EXPECT_THROW(p.deprecate("input"), std::runtime_error);

    Args args({"prog", "-c", "3", "reads.bam"});
    ASSERT_TRUE(p.parse_args(args.argc(), args.argv()));
    EXPECT_EQ(p.get<int>("count"), 3);
    EXPECT_EQ(p.get<std::string>("input"), "reads.bam");
}

TEST(Deprecate, DeprecatedPositionalMustRemainLast)
{
    ArgumentParser p("prog", "test");
    p.add_positional<std::string>("input", "input");
    p.add_positional<std::string>("legacy", "legacy");

    EXPECT_THROW(p.deprecate("input"), std::runtime_error);
    ASSERT_TRUE(p.deprecate("legacy"));
    EXPECT_THROW(p.add_positional<std::string>("output", "output"), std::runtime_error);
    EXPECT_FALSE(p.exists("output"));

    Args args({"prog", "reads.bam"});
    ASSERT_TRUE(p.parse_args(args.argc(), args.argv()));
    EXPECT_EQ(p.get<std::string>("input"), "reads.bam");
}

TEST(Deprecate, NonExistentReturnsFalse)
{
    ArgumentParser p("prog", "test");
    EXPECT_FALSE(p.deprecate("no-such-arg"));
}

// ========================================================================
// get<>() error handling
// ========================================================================

TEST(Get, ResolvesSingleCharacterPositionalNames)
{
    ArgumentParser p("prog", "test");
    p.add_positional<std::string>("x", "first");
    p.add_positional<std::string>("y", "second");
    p.add_flag('x', "execute", "execute");
    p.add_flag('v', "verbose", "verbose");
    Args args({"prog", "-x", "-v", "first", "second"});
    ASSERT_TRUE(p.parse_args(args.argc(), args.argv()));

    EXPECT_EQ(p.get<std::string>("x"), "first");
    EXPECT_EQ(p.get<std::string>("y"), "second");
    EXPECT_TRUE(p.get<bool>('x'));
    EXPECT_TRUE(p.get<bool>("v"));
    EXPECT_THROW(p.get<std::string>('y'), std::runtime_error);
}

TEST(Get, TypeMismatchThrows)
{
    ArgumentParser p("prog", "test");
    p.add_optional<int>('p', "port", "port", 8080);
    Args a({"prog"});
    (void)p.parse_args(a.argc(), a.argv());
    EXPECT_THROW(p.get<std::string>("port"), std::runtime_error);
}

TEST(Get, PositionalTypeMismatchUsesRegisteredName)
{
    ArgumentParser p("prog", "test");
    p.add_positional<int>("count", "count");
    Args args({"prog", "3"});
    ASSERT_TRUE(p.parse_args(args.argc(), args.argv()));
    try
    {
        (void)p.get<double>("count");
        FAIL() << "Expected a type mismatch";
    }
    catch (const std::runtime_error& error)
    {
        EXPECT_STREQ(error.what(), "Type mismatch for positional argument 'count': expected double, got int.");
    }
}

TEST(Get, UnknownNameThrows)
{
    ArgumentParser p("prog", "test");
    Args a({"prog"});
    (void)p.parse_args(a.argc(), a.argv());
    EXPECT_THROW(p.get<int>("nope"), std::runtime_error);
}

// ========================================================================
// Special token / edge cases
// ========================================================================

TEST(Parse, EndOfOptsMarker)
{
    ArgumentParser p("prog", "test");
    p.add_positional<std::string>("first",  "first");
    p.add_positional<std::string>("second", "second");
    Args a({"prog", "--", "--not-an-opt", "also-positional"});
    (void)p.parse_args(a.argc(), a.argv());
    EXPECT_EQ(p.get<std::string>("first"),  "--not-an-opt");
    EXPECT_EQ(p.get<std::string>("second"), "also-positional");
}

TEST(Parse, SingleDashIsPositional)
{
    ArgumentParser p("prog", "test");
    p.add_positional<std::string>("input", "input");
    Args a({"prog", "-"});
    (void)p.parse_args(a.argc(), a.argv());
    EXPECT_EQ(p.get<std::string>("input"), "-");
}

TEST(Parse, NegativeDoubleAsPositional)
{
    ArgumentParser p("prog", "test");
    p.add_positional<double>("value", "a numeric value");
    Args a({"prog", "-3.14"});
    (void)p.parse_args(a.argc(), a.argv());
    EXPECT_NEAR(p.get<double>("value"), -3.14, 1e-9);

    Args fractional({"prog", "-.5"});
    ASSERT_TRUE(p.parse_args(fractional.argc(), fractional.argv()));
    EXPECT_NEAR(p.get<double>("value"), -0.5, 1e-9);
}

TEST(Parse, NegativeIntAsPositional)
{
    ArgumentParser p("prog", "test");
    p.add_positional<int>("value", "an integer");
    Args a({"prog", "-42"});
    (void)p.parse_args(a.argc(), a.argv());
    EXPECT_EQ(p.get<int>("value"), -42);
}

// ========================================================================
// BoolParse: test via ArgumentParser public API
// ========================================================================

TEST(BoolParse, TrueVariants)
{
    for (const char *v : {"true", "True", "TRUE", "yes", "YES", "on", "ON", "1"})
    {
        ArgumentParser p("prog", "");
        p.add_optional<bool>('f', "flag", "flag", false);
        Args a({"prog", "--flag", v});
        (void)p.parse_args(a.argc(), a.argv());
        EXPECT_TRUE(p.get<bool>("flag")) << "failed for: " << v;
    }
}

TEST(BoolParse, FalseVariants)
{
    for (const char *v : {"false", "False", "FALSE", "no", "NO", "off", "OFF", "0"})
    {
        ArgumentParser p("prog", "");
        p.add_optional<bool>('f', "flag", "flag", true);
        Args a({"prog", "--flag", v});
        (void)p.parse_args(a.argc(), a.argv());
        EXPECT_FALSE(p.get<bool>("flag")) << "failed for: " << v;
    }
}

TEST(BoolParse, InvalidStringThrows)
{
    ArgumentParser p("prog", "");
    p.add_optional<bool>('f', "flag", "flag", false);
    Args a({"prog", "--flag", "maybe"});
    EXPECT_THROW((void)p.parse_args(a.argc(), a.argv()), std::runtime_error);
}

TEST(BoolParse, MixedCaseVariants)
{
    const std::vector<std::string> true_values = {"tRuE", "yEs", "oN"};
    for (const auto& value : true_values)
    {
        ArgumentParser p("prog", "test");
        p.add_optional<bool>('f', "flag", "flag", false);
        Args a({"prog", "--flag", value});
        (void)p.parse_args(a.argc(), a.argv());
        EXPECT_TRUE(p.get<bool>("flag"));
    }

    const std::vector<std::string> false_values = {"fAlSe", "nO", "oFf"};
    for (const auto& value : false_values)
    {
        ArgumentParser p("prog", "test");
        p.add_optional<bool>('f', "flag", "flag", true);
        Args a({"prog", "--flag", value});
        (void)p.parse_args(a.argc(), a.argv());
        EXPECT_FALSE(p.get<bool>("flag"));
    }
}

// ========================================================================
// Type-specific parsing
// ========================================================================

TEST(Double, ParsePrecision)
{
    ArgumentParser p("prog", "test");
    p.add_optional<double>('d', "discount", "discount", 0.5);
    Args a({"prog", "--discount", "0.75"});
    (void)p.parse_args(a.argc(), a.argv());
    EXPECT_NEAR(p.get<double>("discount"), 0.75, 1e-9);
}

TEST(FileType, PathStored)
{
    ArgumentParser p("prog", "test");
    p.add_optional<File>('i', "input", "input file", File("default.txt"));
    Args a({"prog", "--input", "myfile.vcf"});
    (void)p.parse_args(a.argc(), a.argv());
    File f = p.get<File>("input");
    EXPECT_EQ(std::string(f), "myfile.vcf");
}

// ========================================================================
// Metadata
// ========================================================================

TEST(Metadata, Version)
{
    ArgumentParser p("prog", "test");
    p.set_version("2.3.1");
    EXPECT_EQ(p.get_version(), "2.3.1");
}

TEST(Metadata, VersionArgument)
{
    ArgumentParser p("prog", "test");
    p.set_version("2.3.1");
    p.add_version();

    EXPECT_TRUE(p.exists('V'));
    EXPECT_TRUE(p.exists("version"));
    EXPECT_EQ(p.get_version(), "2.3.1");
}

TEST(Metadata, HelpReturnsWithoutExiting)
{
    ArgumentParser p("prog", "test");
    p.add_required<int>("number", "number");
    p.add_positional<std::string>("input", "input file");
    p.add_help();
    Args a({"prog", "--help"});
    testing::internal::CaptureStdout();
    EXPECT_NO_THROW((void)p.parse_args(a.argc(), a.argv()));
    const std::string output = testing::internal::GetCapturedStdout();
    EXPECT_NE(output.find("Usage:"), std::string::npos);
    EXPECT_EQ(output.find("Version:"), std::string::npos);
    EXPECT_NE(output.find("Positional arguments:"), std::string::npos);
    EXPECT_NE(output.find("input file"), std::string::npos);
}

TEST(Metadata, VersionReturnsWithoutExiting)
{
    ArgumentParser p("prog", "test");
    p.set_version("2.3.1");
    p.add_version();
    Args a({"prog", "--version"});
    testing::internal::CaptureStdout();
    EXPECT_NO_THROW((void)p.parse_args(a.argc(), a.argv()));
    const std::string output = testing::internal::GetCapturedStdout();
    EXPECT_NE(output.find("2.3.1"), std::string::npos);
}

TEST(Metadata, RecognizesEveryHelpOption)
{
    ArgumentParser p("prog", "test");
    p.add_help();
    p.add_help('H', "manual");

    for (const char* option : {"-h", "--help", "-H", "--manual"})
    {
        SCOPED_TRACE(option);
        Args args({"prog", option});
        bool ready = false;
        testing::internal::CaptureStdout();
        EXPECT_NO_THROW(ready = p.parse_args(args.argc(), args.argv()));
        const std::string output = testing::internal::GetCapturedStdout();
        EXPECT_FALSE(ready);
        EXPECT_NE(output.find("Usage:"), std::string::npos);
    }
}

TEST(Metadata, RecognizesEveryVersionOption)
{
    ArgumentParser p("prog", "test");
    p.set_version("2.3.1");
    p.add_version();
    p.add_version('r', "release");

    for (const char* option : {"-V", "--version", "-r", "--release"})
    {
        SCOPED_TRACE(option);
        Args args({"prog", option});
        bool ready = false;
        testing::internal::CaptureStdout();
        EXPECT_NO_THROW(ready = p.parse_args(args.argc(), args.argv()));
        const std::string output = testing::internal::GetCapturedStdout();
        EXPECT_FALSE(ready);
        EXPECT_NE(output.find("2.3.1"), std::string::npos);
    }
}

TEST(Metadata, HelpShowsRegisteredDefault)
{
    ArgumentParser p("prog", "test");
    p.add_optional<int>("limit", "limit", 10);
    Args args({"prog", "--limit", "99"});
    ASSERT_TRUE(p.parse_args(args.argc(), args.argv()));

    std::ostringstream help;
    p.print_help(help);
    EXPECT_NE(help.str().find("(default: 10)"), std::string::npos);
    EXPECT_EQ(p.get<int>("limit"), 99);
}

TEST(Metadata, HelpPreservesSmallFloatingPointDefaultsAndBounds)
{
    ArgumentParser p("prog", "test");
    p.add_optional<double, Range<double>>(
        "threshold", "threshold", 1e-7, Range<double>(1e-8, 2e-7));

    std::ostringstream help;
    p.print_help(help);
    const std::string text = help.str();
    const std::string range_label = "Range: [";
    const std::string default_label = "(default: ";
    const auto range_at = text.find(range_label);
    const auto default_at = text.find(default_label);
    ASSERT_NE(range_at, std::string::npos);
    ASSERT_NE(default_at, std::string::npos);

    std::istringstream bounds(text.substr(range_at + range_label.size()));
    double lower = 0.0;
    double upper = 0.0;
    char separator = '\0';
    ASSERT_TRUE(static_cast<bool>(bounds >> lower >> separator >> upper));
    EXPECT_EQ(separator, ',');
    EXPECT_DOUBLE_EQ(lower, 1e-8);
    EXPECT_DOUBLE_EQ(upper, 2e-7);

    std::istringstream default_text(text.substr(default_at + default_label.size()));
    double default_value = 0.0;
    ASSERT_TRUE(static_cast<bool>(default_text >> default_value));
    EXPECT_DOUBLE_EQ(default_value, 1e-7);
}

TEST(Metadata, PositionalHelpShowsDefaultAndDeprecation)
{
    ArgumentParser p("prog", "test");
    p.add_argument<int>('\0', "input", ArgType::Positional, "current input", Expected<int>(7));
    p.add_positional<std::string>("legacy", "retired input");
    ASSERT_TRUE(p.deprecate("legacy"));

    std::ostringstream help;
    p.print_help(help);
    EXPECT_NE(help.str().find("current input (default: 7)"), std::string::npos);
    EXPECT_NE(help.str().find("[Deprecated] retired input"), std::string::npos);
}

TEST(Metadata, Description)
{
    ArgumentParser p("prog", "initial");
    p.set_description("updated");
    EXPECT_EQ(p.get_description(), "updated");
}

// ========================================================================
// exists()
// ========================================================================

TEST(Exists, LongAndShortOpt)
{
    ArgumentParser p("prog", "test");
    p.add_flag('v', "verbose", "verbose");
    EXPECT_TRUE(p.exists("verbose"));
    EXPECT_FALSE(p.exists("nonexistent"));
    EXPECT_TRUE(p.exists('v'));
    EXPECT_FALSE(p.exists('z'));
}

// ========================================================================
// Mixed scenarios
// ========================================================================

TEST(Mixed, OptsAndPositionals)
{
    ArgumentParser p("prog", "test");
    p.add_optional<int>('p', "port", "port", 8080);
    p.add_flag('v', "verbose", "verbose");
    p.add_positional<std::string>("input", "input");
    Args a({"prog", "--port=3000", "data.txt", "-v"});
    (void)p.parse_args(a.argc(), a.argv());
    EXPECT_EQ(p.get<int>("port"), 3000);
    EXPECT_TRUE(p.get<bool>("verbose"));
    EXPECT_EQ(p.get<std::string>("input"), "data.txt");
}

TEST(ParseEdgeCases, EmptyInlineValueIsPreserved)
{
    ArgumentParser p("prog", "test");
    p.add_optional<std::string>('n', "name", "name", "default");
    Args a({"prog", "--name="});
    (void)p.parse_args(a.argc(), a.argv());
    EXPECT_EQ(p.get<std::string>("name"), "");
}

TEST(ParseEdgeCases, FlagWithInlineValueThrows)
{
    ArgumentParser p("prog", "test");
    p.add_flag('v', "verbose", "verbose");
    Args a({"prog", "--verbose=false"});
    EXPECT_THROW((void)p.parse_args(a.argc(), a.argv()), std::runtime_error);
}

TEST(ParseEdgeCases, ExtraPositionalThrows)
{
    ArgumentParser p("prog", "test");
    p.add_positional<std::string>("input", "input");
    Args a({"prog", "one", "two"});
    EXPECT_THROW((void)p.parse_args(a.argc(), a.argv()), std::runtime_error);
}

TEST(ParseEdgeCases, NumericTrailingCharactersThrow)
{
    ArgumentParser p("prog", "test");
    p.add_optional<int>('n', "number", "number", 0);
    Args a({"prog", "--number", "123abc"});
    EXPECT_THROW((void)p.parse_args(a.argc(), a.argv()), std::runtime_error);
}

TEST(ParseEdgeCases, ConversionErrorContainsArgumentContext)
{
    ArgumentParser p("prog", "test");
    p.add_optional<int>('n', "number", "number", 0);
    Args a({"prog", "--number", "abc"});
    try
    {
        (void)p.parse_args(a.argc(), a.argv());
        FAIL() << "Expected parse failure";
    }
    catch (const std::runtime_error& error)
    {
        const std::string message = error.what();
        EXPECT_EQ(message, "Invalid value 'abc' for argument '--number': expected int.");
    }
}

TEST(ParseEdgeCases, NumericTypesHaveReadableNames)
{
    ArgumentParser p("prog", "test");
    p.add_optional<unsigned int>("threads", "worker count", 4U);
    p.add_optional<long>("limit", "limit", 16L);
    p.add_optional<long double>("scale", "scale", 0.5L);
    p.add_repeatable<unsigned long long>("size", "size");

    struct InvalidValue
    {
        const char* option;
        const char* message;
    };
    const InvalidValue cases[] = {
        {"--threads", "Invalid value 'abc' for argument '--threads': expected unsigned int."},
        {"--limit", "Invalid value 'abc' for argument '--limit': expected long."},
        {"--scale", "Invalid value 'abc' for argument '--scale': expected long double."},
        {"--size", "Invalid value 'abc' for argument '--size': expected unsigned long long[]."}
    };
    for (const auto& test : cases)
    {
        Args args({"prog", test.option, "abc"});
        try
        {
            (void)p.parse_args(args.argc(), args.argv());
            FAIL() << "Expected parse failure for " << test.option;
        }
        catch (const std::runtime_error& error)
        {
            EXPECT_STREQ(error.what(), test.message);
        }
    }

    std::ostringstream help;
    p.print_help(help);
    EXPECT_NE(help.str().find("unsigned int"), std::string::npos);
    EXPECT_NE(help.str().find("long double"), std::string::npos);
    EXPECT_NE(help.str().find("unsigned long long[]"), std::string::npos);
}

TEST(ParseEdgeCases, PositionalErrorsUseRegisteredName)
{
    ArgumentParser p("prog", "test");
    p.add_argument<int, Range<int>>({}, "count", ArgType::Positional, "count", {}, Range<int>(1, 3));
    p.add_positional_variadic<int>("values", "values");

    struct InvalidCase
    {
        std::vector<std::string> args;
        const char* message;
    };
    const InvalidCase cases[] = {
        {{"prog", "abc"}, "Invalid value 'abc' for argument 'count': expected int."},
        {{"prog", "9"}, "Invalid value '9' for argument 'count': expected int in range [1, 3]."},
        {{"prog", "1", "2", "abc"}, "Invalid value 'abc' for argument 'values': expected int[]."}
    };
    for (const auto& test : cases)
    {
        Args args(test.args);
        try
        {
            (void)p.parse_args(args.argc(), args.argv());
            FAIL() << "Expected parse failure";
        }
        catch (const std::runtime_error& error)
        {
            EXPECT_STREQ(error.what(), test.message);
        }
    }
}

TEST(ParseEdgeCases, ParsesAndDisplaysDotDecimalUnderCommaLocale)
{
    const ScopedGlobalLocale locale(std::locale(std::locale::classic(), new CommaDecimalPoint));
    ASSERT_EQ(std::use_facet<std::numpunct<char>>(std::locale()).decimal_point(), ',');

    ArgumentParser p("prog", "test");
    p.add_optional<double>("ratio", "ratio", 0.5);

    std::ostringstream help;
    p.print_help(help);
    EXPECT_NE(help.str().find("(default: 0.5)"), std::string::npos);

    Args dot({"prog", "--ratio=0.5"});
    ASSERT_TRUE(p.parse_args(dot.argc(), dot.argv()));
    EXPECT_DOUBLE_EQ(p.get<double>("ratio"), 0.5);

    Args leading_dot({"prog", "--ratio=.5"});
    ASSERT_TRUE(p.parse_args(leading_dot.argc(), leading_dot.argv()));
    EXPECT_DOUBLE_EQ(p.get<double>("ratio"), 0.5);

    Args comma({"prog", "--ratio=0,5"});
    EXPECT_THROW((void)p.parse_args(comma.argc(), comma.argv()), std::runtime_error);

    Args fullwidth({"prog", u8"--ratio=.\uFF15"});
    EXPECT_THROW((void)p.parse_args(fullwidth.argc(), fullwidth.argv()), std::runtime_error);
}

TEST(ParseEdgeCases, RejectsFloatingPointUnderflowToZero)
{
    ArgumentParser p("prog", "test");
    p.add_optional<double, Range<double>>("ratio", "ratio", 0.5, Range<double>(0.0, 1.0));

    for (const char* input : {"--ratio=-1e-10000", "--ratio=1E-10000"})
    {
        Args args({"prog", input});
        EXPECT_THROW((void)p.parse_args(args.argc(), args.argv()), std::runtime_error) << input;
    }

    for (const char* input : {"--ratio=-0", "--ratio=.0e-999", "--ratio=0E+999"})
    {
        Args args({"prog", input});
        ASSERT_TRUE(p.parse_args(args.argc(), args.argv())) << input;
        EXPECT_EQ(p.get<double>("ratio"), 0.0) << input;
    }
}

TEST(ParseEdgeCases, StreamExtractionPropagatesAllocationFailure)
{
    const ScopedGlobalLocale locale(std::locale(std::locale::classic(), new FailingNumericFacet));

    EXPECT_THROW((void)detail::parse_value<StreamNumber>("7"), std::bad_alloc);
}

TEST(ParseEdgeCases, MissingValueAtEndOfCommandLine)
{
    ArgumentParser p("prog", "test");
    p.add_optional<int>('p', "port", "port", 80);
    for (const std::string option : {"--port", "-p"})
    {
        Args args({"prog", option});
        try
        {
            (void)p.parse_args(args.argc(), args.argv());
            FAIL() << "Expected missing option value";
        }
        catch (const std::runtime_error& error)
        {
            EXPECT_EQ(std::string(error.what()), "Argument " + option + " requires a value");
        }
    }
}

TEST(ParseEdgeCases, RegisteredOptionIsParsedAsNumericInput)
{
    ArgumentParser p("prog", "test");
    p.add_optional<int>('p', "port", "port", 80);
    p.add_flag('v', "verbose", "verbose");
    Args a({"prog", "--port", "--verbose"});
    try
    {
        (void)p.parse_args(a.argc(), a.argv());
        FAIL() << "Expected invalid integer value";
    }
    catch (const std::runtime_error& error)
    {
        EXPECT_EQ(std::string(error.what()), "Invalid value '--verbose' for argument '--port': expected int.");
    }
}

TEST(ParseEdgeCases, RangeErrorHasNaturalDescription)
{
    ArgumentParser p("prog", "test");
    p.add_optional<int, Range<int>>('a', "age", "age", 20, Range<int>(18, 99));
    Args a({"prog", "--age", "200"});
    try
    {
        (void)p.parse_args(a.argc(), a.argv());
        FAIL() << "Expected range failure";
    }
    catch (const std::runtime_error& error)
    {
        EXPECT_EQ(std::string(error.what()),
                  "Invalid value '200' for argument '--age': expected int in range [18, 99].");
    }
}

TEST(ParseEdgeCases, HelpLikeValueIsNotSpecial)
{
    ArgumentParser p("prog", "test");
    p.add_optional<std::string>('o', "output", "output", "default");
    p.add_help();
    Args a({"prog", "--output", "--help"});
    (void)p.parse_args(a.argc(), a.argv());
    EXPECT_EQ(p.get<std::string>("output"), "--help");
}

TEST(ParseEdgeCases, DoubleDashIsAValueWhenExpected)
{
    ArgumentParser p("prog", "test");
    p.add_optional<std::string>("output", "output");
    p.add_flag('v', "verbose", "verbose");
    p.add_positional_variadic<std::string>("files", "input files");

    Args separate({"prog", "--output", "--", "--verbose", "reads.bam"});
    ASSERT_TRUE(p.parse_args(separate.argc(), separate.argv()));
    EXPECT_EQ(p.get<std::string>("output"), "--");
    EXPECT_TRUE(p.get<bool>("verbose"));
    EXPECT_EQ(p.get<std::vector<std::string>>("files"), (std::vector<std::string>{"reads.bam"}));

    Args literal({"prog", "--output=--", "--", "--verbose", "reads.bam"});
    ASSERT_TRUE(p.parse_args(literal.argc(), literal.argv()));
    EXPECT_EQ(p.get<std::string>("output"), "--");
    EXPECT_FALSE(p.get<bool>("verbose"));
    EXPECT_EQ(p.get<std::vector<std::string>>("files"), (std::vector<std::string>{"--verbose", "reads.bam"}));
}

TEST(Registration, RejectsInvalidOptionNames)
{
    ArgumentParser p("prog", "test");
    EXPECT_THROW(p.add_flag('-', "bad", "bad"), std::runtime_error);
    EXPECT_THROW(p.add_flag('1', "once", "digit alias"), std::runtime_error);
    EXPECT_THROW(p.add_flag('.', "decimal", "decimal alias"), std::runtime_error);
    EXPECT_THROW(p.add_flag('x', "x", "bad"), std::runtime_error);
    EXPECT_THROW(p.add_required<int>("n", "bad"), std::runtime_error);
    EXPECT_NO_THROW(p.add_flag('x', "execute", "valid"));
    EXPECT_THROW(p.add_version('V', "v"), std::runtime_error);
    EXPECT_THROW(p.add_flag("bad=name", "bad"), std::runtime_error);
    EXPECT_THROW(p.add_flag("--bad", "bad"), std::runtime_error);
    EXPECT_THROW(p.add_flag("bad name", "bad"), std::runtime_error);
}

TEST(Registration, ValidatesUtf8OptionNames)
{
    ArgumentParser p("prog", "test");
    EXPECT_THROW(p.add_flag(u8"\u00e9", "single character"), std::runtime_error);
    EXPECT_THROW(p.add_flag(u8"\U0001f600", "single character"), std::runtime_error);
    EXPECT_THROW(p.add_flag("bad\x01", "C0 control"), std::runtime_error);
    EXPECT_THROW(p.add_flag("bad\x7f", "DEL"), std::runtime_error);
    EXPECT_THROW(p.add_flag(u8"bad\u0085", "C1 control"), std::runtime_error);
    EXPECT_THROW(p.add_flag("bad\xe0\x80\x80", "overlong UTF-8"), std::runtime_error);
    EXPECT_THROW(p.add_flag("bad\xf0\x90", "incomplete UTF-8"), std::runtime_error);
    EXPECT_THROW(p.add_flag("bad\xed\xa0\x80", "surrogate"), std::runtime_error);
    EXPECT_THROW(p.add_flag("bad\xf4\x90\x80\x80", "out of range"), std::runtime_error);

    p.add_flag(u8"\u8f93\u51fa", "valid flag");
    p.add_flag(u8"\u00e9\U0001f600", "valid flag");
    p.add_positional<int>(u8"\u503c", "single-character positional");
    Args args({"prog", u8"--\u8f93\u51fa", u8"--\u00e9\U0001f600", "3"});
    ASSERT_TRUE(p.parse_args(args.argc(), args.argv()));
    EXPECT_TRUE(p.get<bool>(u8"\u8f93\u51fa"));
    EXPECT_TRUE(p.get<bool>(u8"\u00e9\U0001f600"));
    EXPECT_EQ(p.get<int>(u8"\u503c"), 3);
}

TEST(Registration, RejectsEmbeddedNullInLongOptionName)
{
    ArgumentParser p("prog", "test");
    const std::string name("work\0tail", 9);
    EXPECT_THROW(p.add_flag('w', name, "work"), std::runtime_error);
    EXPECT_FALSE(p.exists(name));
    EXPECT_NO_THROW(p.add_flag('w', "work", "work"));
}

TEST(Registration, RejectsIncompatibleTypes)
{
    ArgumentParser p("prog", "test");
    EXPECT_THROW(p.add_argument<int>('f', "flag", ArgType::Flag, "flag"), std::runtime_error);
    EXPECT_THROW(p.add_argument<int>('n', "number", ArgType::Option, "number",
                                     Expected<int>(), false, false, true),
                 std::runtime_error);
    EXPECT_NO_THROW(p.add_flag('f', "flag", "flag"));
    EXPECT_NO_THROW(p.add_repeatable<int>('n', "number", "number"));
}

TEST(Registration, RejectsConstraintsWithoutAllowedValues)
{
    ArgumentParser p("prog", "test");
    const Range<int> reversed(5, 3);
    const Range<int> open_singleton(3, 3, BoundType::Open);
    const Choices<int> empty{};
    EXPECT_THROW((p.add_optional<int, Range<int>>("score", "score", Expected<int>(), reversed)),
                 std::runtime_error);
    EXPECT_THROW((p.add_optional<int, Range<int>>("score", "score", Expected<int>(), open_singleton)),
                 std::runtime_error);
    EXPECT_THROW((p.add_optional<int, Choices<int>>("mode", "mode", Expected<int>(), empty)),
                 std::runtime_error);
    EXPECT_NO_THROW((p.add_optional<int, Range<int>>("score", "score", Expected<int>(), Range<int>(3, 3))));
}

TEST(Registration, ChoicesRejectNonfiniteValuesAndRangesAllowInfiniteBounds)
{
    ArgumentParser p("prog", "test");
    const double infinity = std::numeric_limits<double>::infinity();
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double lowest = std::numeric_limits<double>::lowest();
    const double highest = (std::numeric_limits<double>::max)();

    EXPECT_THROW((p.add_optional<double, Choices<double>>("invalid-choice", "choice", {},
                                                         Choices<double>{{nan, infinity}})),
                 std::runtime_error);
    EXPECT_THROW((p.add_optional<double, Range<double>>("infinite-point", "range", {},
                                                       Range<double>(infinity, infinity))),
                 std::runtime_error);
    EXPECT_THROW((p.add_optional<double, Range<double>>("below-lowest", "range", {},
                                                       Range<double>(-infinity, lowest, BoundType::RightOpen))),
                 std::runtime_error);
    EXPECT_THROW((p.add_optional<double, Range<double>>("above-highest", "range", {},
                                                       Range<double>(highest, infinity, BoundType::LeftOpen))),
                 std::runtime_error);

    for (double invalid : {nan, infinity, -infinity})
    {
        EXPECT_THROW((p.add_optional<double, Choices<double>>("mixed", "choice", 1.0,
                                                              Choices<double>{{1.0, invalid}})),
                     std::runtime_error);
        EXPECT_FALSE(p.exists("mixed"));
    }
    p.add_optional<double, Choices<double>>("mixed", "choice", {}, Choices<double>{{0.0, 1.0}});
    p.add_optional<double, Range<double>>("positive", "range", {}, Range<double>(0.0, infinity));
    p.add_optional<double, Range<double>>("lowest", "range", {},
                                          Range<double>(-infinity, lowest, BoundType::LeftOpen));
    p.add_optional<double, Range<double>>("highest", "range", {},
                                          Range<double>(highest, infinity, BoundType::RightOpen));
    Args args({"prog", "--mixed=1", "--positive=2.5"});
    ASSERT_TRUE(p.parse_args(args.argc(), args.argv()));
    EXPECT_EQ(p.get<double>("mixed"), 1.0);
    EXPECT_EQ(p.get<double>("positive"), 2.5);
}

TEST(Registration, AdjacentIntegerRangeRequiresAClosedBound)
{
    ArgumentParser p("prog", "test");
    EXPECT_THROW((p.add_optional<int, Range<int>>(
                     "empty", "empty", Expected<int>(), Range<int>(1, 2, BoundType::Open))),
                 std::runtime_error);

    p.add_optional<int, Range<int>>("lower", "lower", Expected<int>(), Range<int>(1, 2, BoundType::RightOpen));
    p.add_optional<int, Range<int>>("upper", "upper", Expected<int>(), Range<int>(1, 2, BoundType::LeftOpen));
    Args args({"prog", "--lower=1", "--upper=2"});
    ASSERT_TRUE(p.parse_args(args.argc(), args.argv()));
    EXPECT_EQ(p.get<int>("lower"), 1);
    EXPECT_EQ(p.get<int>("upper"), 2);
}

TEST(Registration, RequiredFlagIsRejected)
{
    ArgumentParser p("prog", "test");
    EXPECT_THROW(
        p.add_argument<bool>('v', "verbose", ArgType::Flag, "verbose", Expected<bool>(), true),
        std::runtime_error);
}


TEST(Positional, CannotRegisterAfterVariadic)
{
    ArgumentParser p("prog", "test");
    p.add_positional_variadic<std::string>("files", "files");
    EXPECT_THROW(p.add_positional<std::string>("output", "output"), std::runtime_error);
}

TEST(Positional, RequiredPositional)
{
    ArgumentParser p("prog", "test");
    p.add_positional<std::string>("input", "input", true);
    Args valid({"prog", "file.txt"});
    (void)p.parse_args(valid.argc(), valid.argv());
    EXPECT_EQ(p.get<std::string>("input"), "file.txt");

    ArgumentParser missing("prog", "test");
    missing.add_positional<std::string>("input", "input", true);
    Args absent({"prog", "--"});
    EXPECT_THROW((void)missing.parse_args(absent.argc(), absent.argv()), std::runtime_error);
}

TEST(Positional, RequiredCannotFollowOptional)
{
    ArgumentParser p("prog", "test");
    p.add_positional<std::string>("output", "output");
    EXPECT_THROW(p.add_positional<std::string>("input", "input", true), std::runtime_error);
}

TEST(Positional, HelpDistinguishesRequiredAndOptional)
{
    ArgumentParser p("prog", "test");
    p.add_positional<std::string>("input", "input", true);
    p.add_positional<std::string>("output", "output");
    testing::internal::CaptureStdout();
    p.print_help();
    const std::string output = testing::internal::GetCapturedStdout();
    EXPECT_NE(output.find("<input> [output]"), std::string::npos);
}

TEST(Parse, RepeatedParseResetsValues)
{
    ArgumentParser p("prog", "test");
    p.add_optional<int>('n', "number", "number", 7);
    p.add_flag('v', "verbose", "verbose");
    p.add_repeatable<std::string>('t', "tag", "tag");

    Args first({"prog", "--number", "9", "-v", "-t", "one"});
    (void)p.parse_args(first.argc(), first.argv());
    EXPECT_EQ(p.get<int>("number"), 9);
    EXPECT_TRUE(p.get<bool>("verbose"));

    Args second({"prog", "-t", "two"});
    (void)p.parse_args(second.argc(), second.argv());
    EXPECT_EQ(p.get<int>("number"), 7);
    EXPECT_FALSE(p.get<bool>("verbose"));
    EXPECT_EQ(p.get<std::vector<std::string>>("tag"), std::vector<std::string>({"two"}));
}

TEST(Parse, RejectsInvalidArgv)
{
    ArgumentParser p("prog", "test");
    EXPECT_THROW((void)p.parse_args(0, nullptr), std::runtime_error);
}

TEST(Parse, UnsignedRejectsNegativeValue)
{
    ArgumentParser p("prog", "test");
    p.add_optional<unsigned int>('n', "number", "number", 0U);
    Args a({"prog", "--number=-1"});
    EXPECT_THROW((void)p.parse_args(a.argc(), a.argv()), std::runtime_error);
}

TEST(Parse, IntegerOverflowThrows)
{
    ArgumentParser p("prog", "test");
    p.add_optional<int>('n', "number", "number", 0);
    Args a({"prog", "--number=999999999999999999999999"});
    EXPECT_THROW((void)p.parse_args(a.argc(), a.argv()), std::runtime_error);
}

TEST(Parse, DuplicateOptionThrows)
{
    ArgumentParser p("prog", "test");
    p.add_optional<int>('p', "port", "port", 80);
    Args a({"prog", "--port", "8000", "--port", "9000"});
    EXPECT_THROW((void)p.parse_args(a.argc(), a.argv()), std::runtime_error);
}

TEST(Parse, DuplicateAcrossShortAndLongThrows)
{
    ArgumentParser p("prog", "test");
    p.add_optional<int>('p', "port", "port", 80);
    Args a({"prog", "-p", "8000", "--port", "9000"});
    EXPECT_THROW((void)p.parse_args(a.argc(), a.argv()), std::runtime_error);
}

TEST(Parse, DuplicateFlagThrows)
{
    ArgumentParser p("prog", "test");
    p.add_flag('v', "verbose", "verbose");
    Args a({"prog", "-v", "--verbose"});
    EXPECT_THROW((void)p.parse_args(a.argc(), a.argv()), std::runtime_error);
}

TEST(Registration, IndexesSurviveGrowthAndParserMoves)
{
    ArgumentParser source;
    source.add_flag('v', "verbose", "verbose");
    source.add_positional<int>("count", "count", true);
    for (int i = 0; i < 256; ++i)
        source.add_optional<int>("option" + std::to_string(i), "value", i);

    ArgumentParser moved(std::move(source));
    ArgumentParser parser;
    parser.add_flag("old", "old");
    parser = std::move(moved);
    EXPECT_FALSE(parser.exists("old"));

    Args first({"tool", "-v", "3"});
    ASSERT_TRUE(parser.parse_args(first.argc(), first.argv()));
    EXPECT_TRUE(parser.get<bool>('v'));
    EXPECT_EQ(parser.get<int>("count"), 3);
    EXPECT_EQ(parser.get<int>("option255"), 255);

    Args second({"tool", "4"});
    ASSERT_TRUE(parser.parse_args(second.argc(), second.argv()));
    EXPECT_FALSE(parser.get<bool>("verbose"));
    EXPECT_EQ(parser.get<int>("count"), 4);
}

TEST(Registration, HelpMustBeAFlag)
{
    ArgumentParser parser;
    EXPECT_THROW(parser.add_argument<int>('n', "number", ArgType::Option, "number",
                                          Expected<int>(), false, true), std::runtime_error);
    EXPECT_FALSE(parser.exists("number"));
    EXPECT_NO_THROW(parser.add_required<int>('n', "number", "number"));
}

TEST(Registration, PositionalDefaultUsesRegisteredName)
{
    ArgumentParser parser;
    try
    {
        parser.add_argument<int, Range<int>>('\0', "count", ArgType::Positional, "count", 3, Range<int>(0, 1));
        FAIL() << "Invalid positional default accepted";
    }
    catch (const std::runtime_error& error)
    {
        EXPECT_STREQ(error.what(), "Invalid default value '3' for argument 'count': expected int in range [0, 1].");
    }
}

TEST(Parse, ByteIntegersUseNumericValuesAndRejectOverflow)
{
    ArgumentParser parser;
    parser.add_optional<unsigned char>("count", "count");
    parser.add_optional<signed char>("offset", "offset");
    Args valid({"tool", "--count=9", "--offset=-12"});
    ASSERT_TRUE(parser.parse_args(valid.argc(), valid.argv()));
    EXPECT_EQ(parser.get<unsigned char>("count"), 9);
    EXPECT_EQ(parser.get<signed char>("offset"), -12);

    Args limits({"tool", "--count=255", "--offset=-128"});
    ASSERT_TRUE(parser.parse_args(limits.argc(), limits.argv()));
    EXPECT_EQ(parser.get<unsigned char>("count"), 255);
    EXPECT_EQ(parser.get<signed char>("offset"), -128);
    EXPECT_EQ(detail::parse_value<signed char>("127"), 127);
    EXPECT_EQ(detail::parse_value<char>("9"), '9');

    for (const auto* value : {"--count=-1", "--count=-0", "--count=256", "--offset=128", "--offset=-129"})
    {
        Args invalid({"tool", value});
        EXPECT_THROW((void)parser.parse_args(invalid.argc(), invalid.argv()), std::runtime_error);
    }
}

TEST(Repeatable, RegisteredSequenceTypesSupportParsingAndHelp)
{
    ArgumentParser parser;
    using Numbers = std::deque<int>;
    using Fields = std::list<std::string>;
    parser.add_argument<Numbers>('n', "number", ArgType::Option, "numbers", Numbers{1}, false, false, true);
    parser.add_argument<Fields>('f', "field", ArgType::Option, "fields", Fields{}, false, false, true);
    parser.add_flag("verbose", "verbose");
    Args args({"tool", "-n2", "--number=3", "-f", "--verbose", "-f", "name"});
    ASSERT_TRUE(parser.parse_args(args.argc(), args.argv()));
    EXPECT_EQ(parser.get<Numbers>("number"), (Numbers{1, 2, 3}));
    EXPECT_EQ(parser.get<Fields>("field"), (Fields{"--verbose", "name"}));
    EXPECT_FALSE(parser.was_set("verbose"));
    std::ostringstream help;
    parser.print_help(help);
    EXPECT_NE(help.str().find("int[]"), std::string::npos);
    EXPECT_NE(help.str().find("string[]"), std::string::npos);
    EXPECT_NE(help.str().find("(default: 1)"), std::string::npos);
}

TEST(Constraints, CustomDescriptionIsNotParsedAsBuiltinSyntax)
{
    struct Positive
    {
        bool check(int value) const { return value > 0; }
        std::string desc() const { return " Range: positive"; }
    };
    ArgumentParser parser;
    parser.add_optional<int, Positive>("count", "count", 1, Positive{});
    Args args({"tool", "--count=-1"});
    try
    {
        (void)parser.parse_args(args.argc(), args.argv());
        FAIL() << "Invalid value accepted";
    }
    catch (const std::runtime_error& error)
    {
        EXPECT_STREQ(error.what(), "Invalid value '-1' for argument '--count': expected int satisfying Range: positive.");
    }
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
