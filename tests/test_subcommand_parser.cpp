#include "SubCommandParser.h"
#include <gtest/gtest.h>
#include <cmath>
#include <sstream>
#include <string>
#include <vector>

// ---- Helper: build argc/argv from an initializer list -------------------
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
// SubCommandParser tests
// ========================================================================

static int s_sub_result = -9999;

static int sub_add_fn(ArgumentOptions &opts)
{
    int x = opts.get<int>("first");
    int y = opts.get<int>("second");
    s_sub_result = x + y;
    return 0;
}

static int sub_subtract_fn(ArgumentOptions &opts)
{
    int x = opts.get<int>("first");
    int y = opts.get<int>("second");
    s_sub_result = x - y;
    return 0;
}

static std::vector<std::string> s_captured_fields;

static int annotate_fn(ArgumentOptions &opts)
{
    s_captured_fields = opts.get<std::vector<std::string>>("field");
    return 0;
}

TEST(SubCommand, EndOfOptsMarker)
{
    // "--" should end option processing; remaining tokens go to positionals.
    static std::string captured_input;
    static std::string captured_output;
    SubCommandParser cmd("tool", "tool");
    ArgumentOptions &p = cmd.add_subcommand("run", "run",
        [](ArgumentOptions &opts) -> int {
            captured_input  = opts.get<std::string>("input");
            captured_output = opts.get<std::string>("output");
            return 0;
        });
    p.add_positional<std::string>("input",  "input");
    p.add_positional<std::string>("output", "output");

    Args a({"tool", "run", "--", "--not-an-opt", "also-positional"});
    (void)cmd.parse_args(a.argc(), a.argv());
    cmd.execute();
    EXPECT_EQ(captured_input,  "--not-an-opt");
    EXPECT_EQ(captured_output, "also-positional");
}

TEST(SubCommand, SingleDashIsPositional)
{
    std::string captured;
    SubCommandParser cmd("tool", "tool");
    ArgumentOptions &p = cmd.add_subcommand("run", "run", [&captured](ArgumentOptions &args) {
        captured = args.get<std::string>("input");
        return 0;
    });
    p.add_positional<std::string>("input", "input");
    Args a({"tool", "run", "-"});
    (void)cmd.parse_args(a.argc(), a.argv());
    EXPECT_EQ(cmd.execute(), 0);
    EXPECT_EQ(captured, "-");
}

TEST(SubCommand, VariadicPositional)
{
    static std::vector<std::string> captured_files;
    SubCommandParser cmd("tool", "tool");
    ArgumentOptions &p = cmd.add_subcommand("process", "process files",
        [](ArgumentOptions &opts) -> int {
            captured_files = opts.get<std::vector<std::string>>("files");
            return 0;
        });
    p.add_positional_variadic<std::string>("files", "input files");

    Args a({"tool", "process", "a.txt", "b.txt", "c.txt"});
    (void)cmd.parse_args(a.argc(), a.argv());
    cmd.execute();
    ASSERT_EQ(captured_files.size(), static_cast<size_t>(3));
    EXPECT_EQ(captured_files[0], "a.txt");
    EXPECT_EQ(captured_files[1], "b.txt");
    EXPECT_EQ(captured_files[2], "c.txt");
}

TEST(SubCommand, RequiredVariadicPositional)
{
    SubCommandParser cmd("tool", "tool");
    ArgumentOptions &p = cmd.add_subcommand("run", "run", [](ArgumentOptions &) { return 0; });
    p.add_positional_variadic<std::string>("files", "files", true);

    Args missing({"tool", "run"});
    testing::internal::CaptureStdout();
    EXPECT_THROW((void)cmd.parse_args(missing.argc(), missing.argv()), std::runtime_error);
    EXPECT_EQ(testing::internal::GetCapturedStdout().find("Usage: tool run"), std::string::npos);

    Args present({"tool", "run", "one.txt", "two.txt"});
    EXPECT_NO_THROW((void)cmd.parse_args(present.argc(), present.argv()));
    EXPECT_EQ(p.get<std::vector<std::string>>("files"),
              std::vector<std::string>({"one.txt", "two.txt"}));
}

TEST(SubCommand, FlagIsOptionalByDefault)
{
    SubCommandParser cmd("tool", "tool");
    ArgumentOptions &p = cmd.add_subcommand("run", "run", [](ArgumentOptions &) { return 0; });
    p.add_flag('v', "verbose", "verbose");

    Args args({"tool", "run"});
    EXPECT_NO_THROW((void)cmd.parse_args(args.argc(), args.argv()));
    EXPECT_FALSE(p.get<bool>("verbose"));
}

TEST(SubCommand, OptionalNoDefault)
{
    // add_optional without a default value must compile and not throw.
    SubCommandParser cmd("tool", "tool");
    ArgumentOptions &p = cmd.add_subcommand("run", "run",
        [](ArgumentOptions &opts) -> int {
            opts.get<std::string>("host");
            return 0;
        });
    EXPECT_NO_THROW(p.add_optional<std::string>('H', "host", "host address"));
}

TEST(SubCommand, AcceptsTypedZeroAndParsesBooleanTextDefaults)
{
    SubCommandParser cmd("tool", "tool");
    auto& options = cmd.add_subcommand("run", "run", [](ArgumentOptions&) { return 0; });
    options.add_optional<double>("threshold", "threshold", 0);
    options.add_optional<bool>("enabled", "enabled", "false");
    EXPECT_THROW(options.add_optional<bool>("broken", "broken", "maybe"), std::runtime_error);
    EXPECT_FALSE(options.exists("broken"));

    Args args({"tool", "run"});
    ASSERT_TRUE(cmd.parse_args(args.argc(), args.argv()));
    EXPECT_DOUBLE_EQ(options.get<double>("threshold"), 0.0);
    EXPECT_FALSE(options.get<bool>("enabled"));
}

TEST(SubCommand, VersionArgumentCanBeRegistered)
{
    SubCommandParser cmd("tool", "tool");
    cmd.set_version("2.3.1");
    EXPECT_NO_THROW(cmd.add_version());
    EXPECT_EQ(cmd.get_version(), "2.3.1");
}

TEST(SubCommand, MainHelpListsHelpWithoutVersion)
{
    SubCommandParser cmd("tool", "tool");
    Args a({"tool", "--help"});
    testing::internal::CaptureStdout();
    (void)cmd.parse_args(a.argc(), a.argv());
    const std::string output = testing::internal::GetCapturedStdout();
    EXPECT_NE(output.find("--help"), std::string::npos);
}

TEST(SubCommand, VersionRejectsInvalidNames)
{
    SubCommandParser cmd("tool", "tool");
    EXPECT_THROW(cmd.add_version('-', "version"), std::runtime_error);
    EXPECT_THROW(cmd.add_version('V', "--version"), std::runtime_error);
    EXPECT_THROW(cmd.add_version('V', "bad=name"), std::runtime_error);
    EXPECT_THROW(cmd.add_version('h', "version"), std::runtime_error);
    EXPECT_THROW(cmd.add_version('V', "help"), std::runtime_error);
}

TEST(SubCommand, HelpReturnsWithoutExecutingCommand)
{
    bool called = false;
    SubCommandParser cmd("tool", "tool");
    ArgumentOptions &p = cmd.add_subcommand("run", "run", [&called](ArgumentOptions &) {
        called = true;
        return 0;
    });
    p.add_positional_variadic<std::string>("files", "input files");
    p.add_help();
    Args a({"tool", "run", "--help"});
    testing::internal::CaptureStdout();
    EXPECT_NO_THROW((void)cmd.parse_args(a.argc(), a.argv()));
    const std::string output = testing::internal::GetCapturedStdout();
    EXPECT_NE(output.find("Usage:"), std::string::npos);
    EXPECT_NE(output.find("Positional arguments:"), std::string::npos);
    EXPECT_NE(output.find("files..."), std::string::npos);
    EXPECT_EQ(cmd.execute(), 0);
    EXPECT_FALSE(called);
}

TEST(SubCommand, RecognizesEveryHelpOption)
{
    SubCommandParser cmd("tool", "tool");
    auto& options = cmd.add_subcommand("run", "run", [](ArgumentOptions&) { return 7; });
    options.add_help();
    options.add_help('H', "manual");

    for (const char* option : {"-h", "--help", "-H", "--manual"})
    {
        SCOPED_TRACE(option);
        Args args({"tool", "run", option});
        bool ready = false;
        testing::internal::CaptureStdout();
        EXPECT_NO_THROW(ready = cmd.parse_args(args.argc(), args.argv()));
        const std::string output = testing::internal::GetCapturedStdout();
        EXPECT_FALSE(ready);
        EXPECT_NE(output.find("Usage:"), std::string::npos);
        EXPECT_EQ(cmd.execute(), 0);
    }
}

TEST(SubCommand, HelpShowsRegisteredDefault)
{
    SubCommandParser cmd("tool", "tool");
    auto& options = cmd.add_subcommand("run", "run", [](ArgumentOptions&) { return 0; });
    options.add_optional<int>("limit", "limit", 10);
    Args args({"tool", "run", "--limit", "99"});
    ASSERT_TRUE(cmd.parse_args(args.argc(), args.argv()));

    std::ostringstream help;
    cmd.print_subcommand_help("run", help);
    EXPECT_NE(help.str().find("(default: 10)"), std::string::npos);
    EXPECT_EQ(options.get<int>("limit"), 99);
}

TEST(SubCommand, HelpShowsBothFootnotesAndPositionalDeprecation)
{
    SubCommandParser cmd("tool", "tool");
    cmd.footnote("Global usage notes.");
    auto& options = cmd.add_subcommand("run", "run", [](ArgumentOptions&) { return 0; });
    options.footnote("Run usage notes.");
    options.add_positional<std::string>("legacy", "retired input");
    ASSERT_TRUE(options.deprecate("legacy"));

    std::ostringstream help;
    cmd.print_subcommand_help("run", help);
    const std::string text = help.str();
    EXPECT_NE(text.find("Global usage notes."), std::string::npos);
    EXPECT_NE(text.find("Run usage notes."), std::string::npos);
    EXPECT_NE(text.find("[Deprecated] retired input"), std::string::npos);
}

TEST(SubCommand, BuiltinHelpRejectsExtraArguments)
{
    SubCommandParser cmd("tool", "tool");
    cmd.add_subcommand("run", "run", [](ArgumentOptions&) { return 0; });
    Args args({"tool", "help", "run", "extra"});

    testing::internal::CaptureStdout();
    EXPECT_THROW((void)cmd.parse_args(args.argc(), args.argv()), std::runtime_error);
    const std::string output = testing::internal::GetCapturedStdout();
    EXPECT_TRUE(output.empty());
}

TEST(SubCommand, AutomaticHelpResetsPreviouslyParsedOptions)
{
    SubCommandParser cmd("tool", "tool");
    auto& options = cmd.add_subcommand("run", "run", [](ArgumentOptions&) { return 0; });
    options.add_optional<int>("limit", "limit", 10);
    options.add_help();

    Args args({"tool", "run", "--limit", "99"});
    ASSERT_TRUE(cmd.parse_args(args.argc(), args.argv()));
    ASSERT_TRUE(options.was_set("limit"));

    Args empty({"tool", "run"});
    bool ready = false;
    testing::internal::CaptureStdout();
    EXPECT_NO_THROW(ready = cmd.parse_args(empty.argc(), empty.argv()));
    const std::string output = testing::internal::GetCapturedStdout();
    EXPECT_FALSE(ready);
    EXPECT_NE(output.find("Usage:"), std::string::npos);
    EXPECT_FALSE(options.was_set("limit"));
    EXPECT_EQ(options.get<int>("limit"), 10);
}

TEST(SubCommand, BasicInvocation)
{
    s_sub_result = -9999;
    SubCommandParser cmd("calc", "calculator");
    ArgumentOptions &add_p = cmd.add_subcommand("add", "add two numbers", sub_add_fn);
    add_p.add_required<int>('a', "first",  "first number");
    add_p.add_required<int>('b', "second", "second number");
    Args a({"calc", "add", "-a", "7", "-b", "3"});
    (void)cmd.parse_args(a.argc(), a.argv());
    cmd.execute();
    EXPECT_EQ(s_sub_result, 10);
}

TEST(SubCommand, ResolvesSingleCharacterPositionalNames)
{
    SubCommandParser command("tool", "tool");
    auto& options = command.add_subcommand("run", "run", [](ArgumentOptions&) { return 0; });
    options.add_positional<std::string>("x", "first");
    options.add_positional<std::string>("y", "second");
    options.add_flag('x', "execute", "execute");
    options.add_flag('v', "verbose", "verbose");
    Args args({"tool", "run", "-x", "-v", "first", "second"});
    ASSERT_TRUE(command.parse_args(args.argc(), args.argv()));

    EXPECT_EQ(options.get<std::string>("x"), "first");
    EXPECT_EQ(options.get<std::string>("y"), "second");
    EXPECT_TRUE(options.get<bool>('x'));
    EXPECT_TRUE(options.get<bool>("v"));
    EXPECT_THROW(options.get<std::string>('y'), std::runtime_error);
    try
    {
        (void)options.get<int>("x");
        FAIL() << "Expected a type mismatch";
    }
    catch (const std::runtime_error& error)
    {
        EXPECT_STREQ(error.what(), "Type mismatch for positional argument 'x': expected int, got string.");
    }
}

TEST(SubCommand, UnknownSubcommandThrows)
{
    SubCommandParser cmd("calc", "calculator");
    cmd.add_subcommand("add", "add", sub_add_fn);
    Args a({"calc", "nonexistent"});
    try
    {
        (void)cmd.parse_args(a.argc(), a.argv());
        FAIL() << "Expected unknown subcommand failure";
    }
    catch (const std::runtime_error& error)
    {
        EXPECT_NE(std::string(error.what()).find("Available commands: add"), std::string::npos);
    }
}

TEST(SubCommand, MultipleSubcommands)
{
    s_sub_result = -9999;
    SubCommandParser cmd("calc", "calculator");
    ArgumentOptions &add_p = cmd.add_subcommand("add", "add", sub_add_fn);
    add_p.add_required<int>('a', "first",  "first");
    add_p.add_required<int>('b', "second", "second");
    ArgumentOptions &sub_p = cmd.add_subcommand("subtract", "subtract", sub_subtract_fn);
    sub_p.add_required<int>('a', "first",  "first");
    sub_p.add_required<int>('b', "second", "second");

    // Test add
    {
        SubCommandParser cmd2("calc", "calculator");
        ArgumentOptions &p2 = cmd2.add_subcommand("add", "add", sub_add_fn);
        p2.add_required<int>('a', "first",  "first");
        p2.add_required<int>('b', "second", "second");
        Args a({"calc", "add", "-a", "10", "-b", "4"});
        (void)cmd2.parse_args(a.argc(), a.argv());
        cmd2.execute();
        EXPECT_EQ(s_sub_result, 14);
    }

    // Test subtract
    {
        SubCommandParser cmd3("calc", "calculator");
        ArgumentOptions &p3 = cmd3.add_subcommand("subtract", "subtract", sub_subtract_fn);
        p3.add_required<int>('a', "first",  "first");
        p3.add_required<int>('b', "second", "second");
        Args a({"calc", "subtract", "-a", "10", "-b", "4"});
        (void)cmd3.parse_args(a.argc(), a.argv());
        cmd3.execute();
        EXPECT_EQ(s_sub_result, 6);
    }
}

TEST(SubCommand, SubcommandRequiredArgMissing)
{
    SubCommandParser cmd("calc", "calculator");
    ArgumentOptions &add_p = cmd.add_subcommand("add", "add two numbers", sub_add_fn);
    add_p.add_required<int>('a', "first",  "first number");
    add_p.add_required<int>('b', "second", "second number");
    // Only provide one required argument → should throw on missing required
    Args a({"calc", "add", "-a", "5", "extra_token"});
    EXPECT_THROW((void)cmd.parse_args(a.argc(), a.argv()), std::runtime_error);
}

TEST(SubCommand, MissingRequiredArgThrowsWithoutPrintingHelp)
{
    SubCommandParser cmd("tool", "tool");
    ArgumentOptions &p = cmd.add_subcommand("run", "run", [](ArgumentOptions &) { return 0; });
    p.add_required<int>('n', "number", "number");
    p.add_help();

    Args args({"tool", "run"});
    testing::internal::CaptureStdout();
    EXPECT_THROW((void)cmd.parse_args(args.argc(), args.argv()), std::runtime_error);
    const std::string output = testing::internal::GetCapturedStdout();
    EXPECT_EQ(output.find("Usage: tool run"), std::string::npos);
    EXPECT_EQ(output.find("--number"), std::string::npos);
}

TEST(SubCommand, RepeatableArgInSubcommand)
{
    s_captured_fields.clear();
    SubCommandParser cmd("tool", "tool");
    ArgumentOptions &ann = cmd.add_subcommand("annotate", "annotate", annotate_fn);
    ann.add_required<std::string>('i', "input",  "input");
    ann.add_required<std::string>('o', "output", "output");
    ann.add_repeatable<std::string>('f', "field", "field spec");

    Args a({"tool", "annotate", "-i", "in.vcf", "-o", "out.vcf",
            "-f", "db1:bed:col1", "-f", "db2:vcf:col2"});
    (void)cmd.parse_args(a.argc(), a.argv());
    cmd.execute();
    ASSERT_EQ(s_captured_fields.size(), static_cast<size_t>(2));
    EXPECT_EQ(s_captured_fields[0], "db1:bed:col1");
    EXPECT_EQ(s_captured_fields[1], "db2:vcf:col2");
}

TEST(SubCommand, RequiredRepeatableArg)
{
    SubCommandParser cmd("tool", "tool");
    ArgumentOptions &p = cmd.add_subcommand("run", "run", [](ArgumentOptions &) { return 0; });
    p.add_repeatable<std::string>('t', "tag", "tag", true);

    Args missing({"tool", "run"});
    testing::internal::CaptureStdout();
    EXPECT_THROW((void)cmd.parse_args(missing.argc(), missing.argv()), std::runtime_error);
    EXPECT_EQ(testing::internal::GetCapturedStdout().find("Usage: tool run"), std::string::npos);

    Args present({"tool", "run", "--tag", "one", "--tag", "two"});
    EXPECT_NO_THROW((void)cmd.parse_args(present.argc(), present.argv()));
    EXPECT_EQ(p.get<std::vector<std::string>>("tag"),
              std::vector<std::string>({"one", "two"}));
}

TEST(SubCommandEdgeCases, EmptyInlineValueIsPreserved)
{
    SubCommandParser cmd("tool", "tool");
    ArgumentOptions &p = cmd.add_subcommand("run", "run", [](ArgumentOptions &) { return 0; });
    p.add_optional<std::string>('n', "name", "name", "default");
    Args a({"tool", "run", "--name="});
    (void)cmd.parse_args(a.argc(), a.argv());
    EXPECT_EQ(p.get<std::string>("name"), "");
}

TEST(SubCommandEdgeCases, FlagWithInlineValueThrows)
{
    SubCommandParser cmd("tool", "tool");
    ArgumentOptions &p = cmd.add_subcommand("run", "run", [](ArgumentOptions &) { return 0; });
    p.add_flag('v', "verbose", "verbose");
    Args a({"tool", "run", "--verbose=false"});
    EXPECT_THROW((void)cmd.parse_args(a.argc(), a.argv()), std::runtime_error);
}

TEST(SubCommandEdgeCases, ExtraPositionalThrows)
{
    SubCommandParser cmd("tool", "tool");
    ArgumentOptions &p = cmd.add_subcommand("run", "run", [](ArgumentOptions &) { return 0; });
    p.add_positional<std::string>("input", "input");
    Args a({"tool", "run", "one", "two"});
    EXPECT_THROW((void)cmd.parse_args(a.argc(), a.argv()), std::runtime_error);
}

TEST(SubCommandEdgeCases, NumericTrailingCharactersThrow)
{
    SubCommandParser cmd("tool", "tool");
    ArgumentOptions &p = cmd.add_subcommand("run", "run", [](ArgumentOptions &) { return 0; });
    p.add_optional<int>('n', "number", "number", 0);
    Args a({"tool", "run", "--number", "123abc"});
    EXPECT_THROW((void)cmd.parse_args(a.argc(), a.argv()), std::runtime_error);
}

TEST(SubCommandEdgeCases, ConversionErrorContainsArgumentContext)
{
    SubCommandParser cmd("tool", "tool");
    ArgumentOptions &p = cmd.add_subcommand("run", "run", [](ArgumentOptions &) { return 0; });
    p.add_optional<int>('n', "number", "number", 0);
    Args a({"tool", "run", "--number", "abc"});
    try
    {
        (void)cmd.parse_args(a.argc(), a.argv());
        FAIL() << "Expected parse failure";
    }
    catch (const std::runtime_error& error)
    {
        const std::string message = error.what();
        EXPECT_EQ(message, "Invalid value 'abc' for argument '--number': expected int.");
    }
}

TEST(SubCommandEdgeCases, VariadicPositionalErrorUsesRegisteredName)
{
    SubCommandParser cmd("tool", "tool");
    ArgumentOptions &p = cmd.add_subcommand("run", "run", [](ArgumentOptions &) { return 0; });
    p.add_positional_variadic<int>("counts", "counts");
    Args args({"tool", "run", "1", "abc"});
    try
    {
        (void)cmd.parse_args(args.argc(), args.argv());
        FAIL() << "Expected parse failure";
    }
    catch (const std::runtime_error& error)
    {
        EXPECT_STREQ(error.what(), "Invalid value 'abc' for argument 'counts': expected int[].");
    }
}

TEST(SubCommandEdgeCases, RejectsFloatingPointUnderflowToZero)
{
    SubCommandParser cmd("tool", "tool");
    ArgumentOptions &p = cmd.add_subcommand("run", "run", [](ArgumentOptions &) { return 0; });
    p.add_optional<float>("ratio", "ratio", 0.5f);

    Args underflow({"tool", "run", "--ratio=-1e-100"});
    EXPECT_THROW((void)cmd.parse_args(underflow.argc(), underflow.argv()), std::runtime_error);

    Args zero({"tool", "run", "--ratio=-.0e-100"});
    ASSERT_TRUE(cmd.parse_args(zero.argc(), zero.argv()));
    EXPECT_TRUE(std::signbit(p.get<float>("ratio")));
    EXPECT_EQ(p.get<float>("ratio"), 0.0f);
}

TEST(SubCommandEdgeCases, MissingValueAtEndOfCommandLine)
{
    SubCommandParser cmd("tool", "tool");
    ArgumentOptions &p = cmd.add_subcommand("run", "run", [](ArgumentOptions &) { return 0; });
    p.add_optional<int>('p', "port", "port", 80);
    for (const std::string option : {"--port", "-p"})
    {
        Args args({"tool", "run", option});
        try
        {
            (void)cmd.parse_args(args.argc(), args.argv());
            FAIL() << "Expected missing option value";
        }
        catch (const std::runtime_error& error)
        {
            EXPECT_EQ(std::string(error.what()), "Argument " + option + " requires a value");
        }
    }
}

TEST(SubCommandEdgeCases, RegisteredOptionIsParsedAsNumericInput)
{
    SubCommandParser cmd("tool", "tool");
    ArgumentOptions &p = cmd.add_subcommand("run", "run", [](ArgumentOptions &) { return 0; });
    p.add_optional<int>('p', "port", "port", 80);
    p.add_flag('v', "verbose", "verbose");
    Args a({"tool", "run", "--port", "--verbose"});
    try
    {
        (void)cmd.parse_args(a.argc(), a.argv());
        FAIL() << "Expected invalid integer value";
    }
    catch (const std::runtime_error& error)
    {
        EXPECT_EQ(std::string(error.what()), "Invalid value '--verbose' for argument '--port': expected int.");
    }
}

TEST(SubCommandEdgeCases, BoolMixedCaseVariants)
{
    SubCommandParser cmd("tool", "tool");
    ArgumentOptions &p = cmd.add_subcommand("run", "run", [](ArgumentOptions &) { return 0; });
    p.add_optional<bool>('f', "flag", "flag", false);
    Args a({"tool", "run", "--flag", "yEs"});
    (void)cmd.parse_args(a.argc(), a.argv());
    EXPECT_TRUE(p.get<bool>("flag"));
}

TEST(SubCommandEdgeCases, HelpLikeValueIsNotSpecial)
{
    SubCommandParser cmd("tool", "tool");
    ArgumentOptions &p = cmd.add_subcommand("run", "run", [](ArgumentOptions &) { return 0; });
    p.add_optional<std::string>('o', "output", "output", "default");
    p.add_help();
    Args a({"tool", "run", "--output", "--help"});
    (void)cmd.parse_args(a.argc(), a.argv());
    EXPECT_EQ(p.get<std::string>("output"), "--help");
}

TEST(SubCommandEdgeCases, DoubleDashIsAValueWhenExpected)
{
    SubCommandParser cmd("tool", "tool");
    auto& options = cmd.add_subcommand("run", "run", [](ArgumentOptions&) { return 0; });
    options.add_optional<std::string>("output", "output");
    options.add_flag('v', "verbose", "verbose");
    options.add_positional_variadic<std::string>("files", "input files");

    Args separate({"tool", "run", "--output", "--", "--verbose", "reads.bam"});
    ASSERT_TRUE(cmd.parse_args(separate.argc(), separate.argv()));
    EXPECT_EQ(options.get<std::string>("output"), "--");
    EXPECT_TRUE(options.get<bool>("verbose"));
    EXPECT_EQ(options.get<std::vector<std::string>>("files"), (std::vector<std::string>{"reads.bam"}));

    Args literal({"tool", "run", "--output=--", "--", "--verbose", "reads.bam"});
    ASSERT_TRUE(cmd.parse_args(literal.argc(), literal.argv()));
    EXPECT_EQ(options.get<std::string>("output"), "--");
    EXPECT_FALSE(options.get<bool>("verbose"));
    EXPECT_EQ(options.get<std::vector<std::string>>("files"), (std::vector<std::string>{"--verbose", "reads.bam"}));
}

TEST(SubCommandRegistration, RejectsDeprecatingRequiredArgument)
{
    SubCommandParser cmd("tool", "tool");
    auto& options = cmd.add_subcommand("run", "run", [](ArgumentOptions&) { return 0; });
    options.add_required<int>('c', "count", "count");

    EXPECT_THROW(options.deprecate("count"), std::runtime_error);
    EXPECT_THROW(options.deprecate('c'), std::runtime_error);

    Args args({"tool", "run", "-c", "3"});
    ASSERT_TRUE(cmd.parse_args(args.argc(), args.argv()));
    EXPECT_EQ(options.get<int>("count"), 3);
}

TEST(SubCommandRegistration, DeprecatedPositionalMustRemainLast)
{
    SubCommandParser cmd("tool", "tool");
    auto& options = cmd.add_subcommand("run", "run", [](ArgumentOptions&) { return 0; });
    options.add_positional<std::string>("input", "input");
    options.add_positional<std::string>("legacy", "legacy");

    EXPECT_THROW(options.deprecate("input"), std::runtime_error);
    ASSERT_TRUE(options.deprecate("legacy"));
    EXPECT_THROW(options.add_positional<std::string>("output", "output"), std::runtime_error);
    EXPECT_FALSE(options.exists("output"));

    Args args({"tool", "run", "reads.bam"});
    ASSERT_TRUE(cmd.parse_args(args.argc(), args.argv()));
    EXPECT_EQ(options.get<std::string>("input"), "reads.bam");
}

TEST(SubCommandRegistration, RejectsInvalidOptionNames)
{
    ArgumentOptions p;
    EXPECT_THROW(p.add_flag('-', "bad", "bad"), std::runtime_error);
    EXPECT_THROW(p.add_flag('1', "once", "digit alias"), std::runtime_error);
    EXPECT_THROW(p.add_flag('.', "decimal", "decimal alias"), std::runtime_error);
    EXPECT_THROW(p.add_flag('x', "x", "bad"), std::runtime_error);
    EXPECT_THROW(p.add_required<int>("n", "bad"), std::runtime_error);
    EXPECT_NO_THROW(p.add_flag('x', "execute", "valid"));
    SubCommandParser cmd("tool", "tool");
    EXPECT_THROW(cmd.add_version('V', "v"), std::runtime_error);
    EXPECT_THROW(p.add_flag("bad=name", "bad"), std::runtime_error);
    EXPECT_THROW(p.add_flag("--bad", "bad"), std::runtime_error);
    EXPECT_THROW(p.add_flag("bad name", "bad"), std::runtime_error);
    EXPECT_THROW(p.add_flag(u8"\u00e9", "single character"), std::runtime_error);
    EXPECT_THROW(p.add_flag("bad\x01", "control character"), std::runtime_error);
    EXPECT_NO_THROW(p.add_flag(u8"\u8f93\u51fa", "valid flag"));
}

TEST(SubCommandRegistration, RejectsEmbeddedNullInLongOptionName)
{
    ArgumentOptions options;
    const std::string name("work\0tail", 9);
    EXPECT_THROW(options.add_flag('w', name, "work"), std::runtime_error);
    EXPECT_FALSE(options.exists(name));
    EXPECT_NO_THROW(options.add_flag('w', "work", "work"));
}

TEST(SubCommandRegistration, RejectsIncompatibleTypes)
{
    struct TestOptions : ArgumentOptions
    {
        using ArgumentOptions::add_argument;
    };
    TestOptions options;
    EXPECT_THROW(options.add_argument<int>('f', "flag", ArgType::Flag, "flag"), std::runtime_error);
    EXPECT_THROW(options.add_argument<int>('n', "number", ArgType::Option, "number",
                                           Expected<int>(), false, false, true),
                 std::runtime_error);
    EXPECT_NO_THROW(options.add_flag('f', "flag", "flag"));
    EXPECT_NO_THROW(options.add_repeatable<int>('n', "number", "number"));
}

TEST(SubCommandRegistration, RejectsConstraintsWithoutAllowedValues)
{
    ArgumentOptions options;
    const Range<int> reversed(5, 3);
    const Choices<int> empty{};
    EXPECT_THROW((options.add_optional<int, Range<int>>("score", "score", Expected<int>(), reversed)),
                 std::runtime_error);
    EXPECT_THROW((options.add_optional<int, Choices<int>>("mode", "mode", Expected<int>(), empty)),
                 std::runtime_error);
    EXPECT_NO_THROW((options.add_optional<int, Range<int>>("score", "score", Expected<int>(), Range<int>(3, 3))));
}

TEST(SubCommandRegistration, ChoicesRejectNonfiniteValuesAndRangesAllowInfiniteBounds)
{
    ArgumentOptions options;
    const float infinity = std::numeric_limits<float>::infinity();
    const float nan = std::numeric_limits<float>::quiet_NaN();
    EXPECT_THROW((options.add_optional<float, Choices<float>>("invalid-choice", "choice", {},
                                                              Choices<float>{{nan, -infinity}})),
                 std::runtime_error);
    for (float invalid : {nan, infinity, -infinity})
    {
        EXPECT_THROW((options.add_optional<float, Choices<float>>("mixed", "choice", {},
                                                                   Choices<float>{{invalid, 1.0f}})),
                     std::runtime_error);
        EXPECT_FALSE(options.exists("mixed"));
    }
    EXPECT_THROW((options.add_optional<float, Range<float>>("negative-infinity", "range", {},
                                                            Range<float>(-infinity, -infinity))),
                 std::runtime_error);
    EXPECT_NO_THROW((options.add_optional<float, Range<float>>("unbounded", "range", {},
                                                               Range<float>(-infinity, infinity, BoundType::Open))));
}

TEST(SubCommandRegistration, AdjacentFloatingPointRangeRequiresAClosedBound)
{
    SubCommandParser cmd("tool", "tool");
    auto& options = cmd.add_subcommand("run", "run", [](ArgumentOptions&) { return 0; });
    const double upper = std::nextafter(1.0, 2.0);
    EXPECT_THROW((options.add_optional<double, Range<double>>(
                     "empty", "empty", Expected<double>(), Range<double>(1.0, upper, BoundType::Open))),
                 std::runtime_error);

    options.add_optional<double, Range<double>>("limit", "limit", upper,
                                                Range<double>(1.0, upper, BoundType::LeftOpen));
    Args args({"tool", "run"});
    ASSERT_TRUE(cmd.parse_args(args.argc(), args.argv()));
    EXPECT_EQ(options.get<double>("limit"), upper);
}

TEST(SubCommandRegistration, RejectsInvalidCommandNames)
{
    SubCommandParser cmd("tool", "tool");
    const auto callback = [](ArgumentOptions &) { return 0; };
    EXPECT_THROW(cmd.add_subcommand("", "empty", callback), std::runtime_error);
    EXPECT_THROW(cmd.add_subcommand("--run", "bad", callback), std::runtime_error);
    EXPECT_THROW(cmd.add_subcommand("bad=name", "bad", callback), std::runtime_error);
    EXPECT_THROW(cmd.add_subcommand("bad name", "bad", callback), std::runtime_error);
    EXPECT_THROW(cmd.add_subcommand("help", "reserved", callback), std::runtime_error);
}

TEST(SubCommandRegistration, ValidatesUtf8AndAllowsSingleCodePoints)
{
    SubCommandParser cmd("tool", "tool");
    const auto callback = [](ArgumentOptions&) { return 7; };
    const std::vector<std::string> invalid = {
        "bad\x01", "bad\x7f", "bad\xc2\x85", "bad\xe0\x80\x80", "bad\xf0\x90",
        "bad\xed\xa0\x80", "bad\xf4\x90\x80\x80", std::string("bad\0name", 8)
    };
    for (const auto& name : invalid)
    {
        EXPECT_THROW(cmd.add_subcommand(name, "bad", callback), std::runtime_error);
        EXPECT_FALSE(cmd.has_command(name));
    }
    for (const auto* name : {"x", u8"\u503c", u8"\u8f93\u5165", u8"\U0001f600"})
    {
        cmd.add_subcommand(name, "valid", callback);
        Args args({"tool", name});
        ASSERT_TRUE(cmd.parse_args(args.argc(), args.argv()));
        EXPECT_EQ(cmd.get_current_command(), name);
        EXPECT_EQ(cmd.execute(), 7);
    }
}

TEST(SubCommand, DisplayNameDoesNotChangeInvocation)
{
    SubCommandParser cmd("tool", "tool");
    auto& options = cmd.add_subcommand("run", "Run a task", [](ArgumentOptions&) { return 7; });
    options.set_program_name("Runner");
    options.add_help();
    EXPECT_EQ(options.get_program_name(), "Runner");
    std::ostringstream help;
    cmd.print_subcommand_help("run", help);
    EXPECT_EQ(help.str().find("tool Runner: Run a task\n"), 0U);
    EXPECT_NE(help.str().find("Usage: tool run [options]"), std::string::npos);
    EXPECT_FALSE(cmd.has_command("Runner"));
    for (const auto& tokens : std::vector<std::vector<std::string>>{{"tool", "run", "--help"}, {"tool", "help", "run"}})
    {
        Args args(tokens);
        testing::internal::CaptureStdout();
        const bool ready = cmd.parse_args(args.argc(), args.argv());
        const auto output = testing::internal::GetCapturedStdout();
        EXPECT_FALSE(ready);
        EXPECT_EQ(output, help.str());
        EXPECT_EQ(cmd.execute(), 0);
    }
    Args invocation({"tool", "run", "--"});
    ASSERT_TRUE(cmd.parse_args(invocation.argc(), invocation.argv()));
    EXPECT_EQ(cmd.get_current_command(), "run");
    EXPECT_EQ(cmd.execute(), 7);

    options.set_program_name("");
    std::ostringstream fallback;
    cmd.print_subcommand_help("run", fallback);
    EXPECT_EQ(fallback.str().find("tool run: Run a task\n"), 0U);
}

TEST(SubCommandRegistration, CannotRegisterAfterVariadic)
{
    ArgumentOptions p;
    p.add_positional_variadic<std::string>("files", "files");
    EXPECT_THROW(p.add_positional<std::string>("output", "output"), std::runtime_error);
}

TEST(SubCommandRegistration, RequiredPositional)
{
    SubCommandParser cmd("tool", "tool");
    ArgumentOptions &p = cmd.add_subcommand("run", "run", [](ArgumentOptions &) { return 0; });
    p.add_positional<std::string>("input", "input", true);
    Args valid({"tool", "run", "file.txt"});
    EXPECT_NO_THROW((void)cmd.parse_args(valid.argc(), valid.argv()));
    EXPECT_EQ(p.get<std::string>("input"), "file.txt");
}

TEST(SubCommandRegistration, RequiredCannotFollowOptional)
{
    ArgumentOptions p;
    p.add_positional<std::string>("output", "output");
    EXPECT_THROW(p.add_positional<std::string>("input", "input", true), std::runtime_error);
}

TEST(SubCommandParse, RepeatedParseResetsValues)
{
    SubCommandParser cmd("tool", "tool");
    ArgumentOptions &p = cmd.add_subcommand("run", "run", [](ArgumentOptions &) { return 0; });
    p.add_optional<int>('n', "number", "number", 7);
    p.add_flag('v', "verbose", "verbose");
    p.add_repeatable<std::string>('t', "tag", "tag");

    Args first({"tool", "run", "--number", "9", "-v", "-t", "one"});
    (void)cmd.parse_args(first.argc(), first.argv());
    EXPECT_EQ(p.get<int>("number"), 9);
    EXPECT_TRUE(p.get<bool>("verbose"));

    Args second({"tool", "run", "-t", "two"});
    (void)cmd.parse_args(second.argc(), second.argv());
    EXPECT_EQ(p.get<int>("number"), 7);
    EXPECT_FALSE(p.get<bool>("verbose"));
    EXPECT_EQ(p.get<std::vector<std::string>>("tag"), std::vector<std::string>({"two"}));
}

TEST(SubCommandParse, RejectsInvalidArgv)
{
    SubCommandParser cmd("tool", "tool");
    EXPECT_THROW((void)cmd.parse_args(0, nullptr), std::runtime_error);
}

TEST(SubCommandParse, UnsignedRejectsNegativeValue)
{
    SubCommandParser cmd("tool", "tool");
    ArgumentOptions &p = cmd.add_subcommand("run", "run", [](ArgumentOptions &) { return 0; });
    p.add_optional<unsigned int>('n', "number", "number", 0U);
    Args a({"tool", "run", "--number=-1"});
    try
    {
        (void)cmd.parse_args(a.argc(), a.argv());
        FAIL() << "Expected unsigned integer conversion to fail";
    }
    catch (const std::runtime_error& error)
    {
        EXPECT_STREQ(error.what(), "Invalid value '-1' for argument '--number': expected unsigned int.");
    }
}

TEST(SubCommandParse, DuplicateOptionThrows)
{
    SubCommandParser cmd("tool", "tool");
    ArgumentOptions &p = cmd.add_subcommand("run", "run", [](ArgumentOptions &) { return 0; });
    p.add_optional<int>('p', "port", "port", 80);
    Args a({"tool", "run", "--port", "8000", "--port", "9000"});
    EXPECT_THROW((void)cmd.parse_args(a.argc(), a.argv()), std::runtime_error);
}

TEST(SubCommandParse, DuplicateAcrossShortAndLongThrows)
{
    SubCommandParser cmd("tool", "tool");
    ArgumentOptions &p = cmd.add_subcommand("run", "run", [](ArgumentOptions &) { return 0; });
    p.add_optional<int>('p', "port", "port", 80);
    Args a({"tool", "run", "-p", "8000", "--port", "9000"});
    EXPECT_THROW((void)cmd.parse_args(a.argc(), a.argv()), std::runtime_error);
}

TEST(SubCommandParse, DuplicateFlagThrows)
{
    SubCommandParser cmd("tool", "tool");
    ArgumentOptions &p = cmd.add_subcommand("run", "run", [](ArgumentOptions &) { return 0; });
    p.add_flag('v', "verbose", "verbose");
    Args a({"tool", "run", "-v", "--verbose"});
    EXPECT_THROW((void)cmd.parse_args(a.argc(), a.argv()), std::runtime_error);
}

TEST(SubCommandParse, PositionalNamesAreNotOptions)
{
    SubCommandParser cmd("tool", "tool");
    ArgumentOptions &p = cmd.add_subcommand("run", "run", [](ArgumentOptions &) { return 0; });
    p.add_positional<std::string>("input", "input", true);
    p.add_positional_variadic<std::string>("files", "files");

    Args named({"tool", "run", "--input=first", "second"});
    EXPECT_THROW((void)cmd.parse_args(named.argc(), named.argv()), std::runtime_error);
    Args separated({"tool", "run", "--input", "first"});
    EXPECT_THROW((void)cmd.parse_args(separated.argc(), separated.argv()), std::runtime_error);
    Args named_variadic({"tool", "run", "first", "--files=second"});
    EXPECT_THROW((void)cmd.parse_args(named_variadic.argc(), named_variadic.argv()), std::runtime_error);

    Args literal({"tool", "run", "--", "--input=first", "--files=second"});
    ASSERT_TRUE(cmd.parse_args(literal.argc(), literal.argv()));
    EXPECT_EQ(p.get<std::string>("input"), "--input=first");
    EXPECT_EQ(p.get<std::vector<std::string>>("files"), (std::vector<std::string>{"--files=second"}));
}

TEST(SubCommandEdgeCases, PositionalNameIsParsedAsNumericInput)
{
    SubCommandParser cmd("tool", "tool");
    ArgumentOptions &p = cmd.add_subcommand("run", "run", [](ArgumentOptions &) { return 0; });
    p.add_optional<int>('p', "port", "port", 80);
    p.add_positional<std::string>("input", "input");
    Args a({"tool", "run", "--port", "--input"});
    try
    {
        (void)cmd.parse_args(a.argc(), a.argv());
        FAIL() << "Expected invalid value failure";
    }
    catch (const std::runtime_error& error)
    {
        EXPECT_EQ(std::string(error.what()), "Invalid value '--input' for argument '--port': expected int.");
    }
}

TEST(SubCommandRegistration, PositionalCannotHaveShortOption)
{
    struct TestOptions : ArgumentOptions
    {
        using ArgumentOptions::add_argument;
    };
    TestOptions p;
    EXPECT_THROW(p.add_argument<std::string>('i', "input", ArgType::Positional, "input"), std::runtime_error);
    EXPECT_NO_THROW(p.add_positional<std::string>("input", "input"));
    p.add_flag('i', "output", "output flag");
    for (const char short_opt : {'i', 'j'})
    {
        try
        {
            p.add_argument<std::string>(short_opt, "input", ArgType::Positional, "input");
            FAIL() << "Expected positional registration to fail";
        }
        catch (const std::runtime_error& error)
        {
            EXPECT_STREQ(error.what(), "Positional argument 'input' cannot have a short option.");
        }
    }

    for (const char short_opt : {'i', 'j'})
    {
        try
        {
            p.add_flag(short_opt, "input", "duplicate");
            FAIL() << "Expected duplicate registration to fail";
        }
        catch (const std::runtime_error& error)
        {
            EXPECT_STREQ(error.what(), short_opt == 'i' ? "Short option 'i' already exists."
                                                         : "Long option 'input' already exists.");
        }
    }
}

TEST(SubCommandParse, DeprecatedAliasesAreRejected)
{
    SubCommandParser cmd("tool", "tool");
    ArgumentOptions &p = cmd.add_subcommand("run", "run", [](ArgumentOptions &) { return 0; });
    p.add_optional<int>('p', "port", "port", 80);
    p.add_flag('q', "quiet", "quiet");
    p.add_flag('v', "verbose", "verbose");
    p.add_positional<std::string>("input", "input");
    ASSERT_TRUE(p.deprecate("port"));
    ASSERT_TRUE(p.deprecate('v'));
    ASSERT_TRUE(p.deprecate("input"));

    const auto rejects = [&](std::vector<std::string> values, const std::string& name) {
        Args args(std::move(values));
        try
        {
            (void)cmd.parse_args(args.argc(), args.argv());
            FAIL() << "Expected deprecated argument failure";
        }
        catch (const std::runtime_error& error)
        {
            EXPECT_EQ(std::string(error.what()), "Argument '" + name + "' is deprecated and cannot be used.");
        }
    };

    rejects({"tool", "run", "--port=9000"}, "--port");
    rejects({"tool", "run", "-p", "9000"}, "--port");
    rejects({"tool", "run", "-p9000"}, "--port");
    rejects({"tool", "run", "-v"}, "--verbose");
    rejects({"tool", "run", "-qv"}, "--verbose");
    rejects({"tool", "run", "--", "file.txt"}, "input");

    Args valid({"tool", "run", "-q"});
    ASSERT_TRUE(cmd.parse_args(valid.argc(), valid.argv()));
    EXPECT_TRUE(p.get<bool>("quiet"));
}

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
