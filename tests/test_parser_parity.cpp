#include "ArgumentParser.h"
#include "SubCommandParser.h"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <deque>
#include <iostream>
#include <limits>
#include <list>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace
{
using Tokens = std::vector<std::string>;

template <typename Parser>
void configure(Parser& parser)
{
    parser.template add_optional<int, Range<int>>('n', "number", "Number", 2, Range<int>(-9, 9));
    parser.template add_optional<double>('r', "ratio", "Ratio", 0.5);
    parser.template add_optional<std::string>('o', "output", "Output", "result");
    parser.template add_repeatable<int>('i', "item", "Item");
    parser.add_flag('v', "verbose", "Verbose");
    parser.add_flag('q', "quiet", "Quiet");
    parser.add_flag("legacy", "Legacy");
    parser.deprecate("legacy");
    parser.template add_positional_variadic<std::string>("files", "Files");
    parser.add_help();
}

struct Result
{
    bool parsed = false;
    std::string output;
    std::string error;
};

template <typename Parser>
Result parse(Parser& parser, Tokens args)
{
    std::vector<char*> argv;
    for (auto& arg : args)
        argv.push_back(&arg[0]);

    Result result;
    std::ostringstream output;
    const struct RestoreOutput
    {
        std::streambuf* previous;
        ~RestoreOutput() { std::cout.rdbuf(previous); }
    } restore{std::cout.rdbuf(output.rdbuf())};

    try
    {
        result.parsed = parser.parse_args(static_cast<int>(argv.size()), argv.data());
    }
    catch (const std::runtime_error& error)
    {
        result.error = error.what();
    }
    result.output = output.str();
    return result;
}

TEST(ParserParity, EquivalentCommandLines)
{
    ArgumentParser parser("tool run", "Run");
    SubCommandParser commands("tool", "Commands");
    auto& options = commands.add_subcommand("run", "Run", [](ArgumentOptions&) { return 0; });
    configure(parser);
    configure(options);

    // All token sequences of length zero through three, including empty argument values.
    const Tokens tokens = {
        "--number", "-n", "-n3", "--number=0", "-2", "0", "2", "9", "10", "--ratio", "--ratio=.5", "-.5",
        "-1e-10000", "--output", "-o", "--output=", "--item", "-i4", "-v", "--verbose", "-vq", "-q",
        "--legacy", "-", "--", "--help", "-h", "--unknown", "file", "", "--item=3", "--verbose=no"
    };

    const auto compare = [&](const Tokens& tail) {
        Tokens plain{"tool run"}, nested{"tool", "run"};
        plain.insert(plain.end(), tail.begin(), tail.end());
        nested.insert(nested.end(), tail.begin(), tail.end());
        const auto first = parse(parser, plain);
        const auto second = parse(commands, nested);
        ASSERT_EQ(first.parsed, second.parsed) << testing::PrintToString(tail);
        ASSERT_EQ(first.error, second.error) << testing::PrintToString(tail);
        ASSERT_EQ(first.output, second.output) << testing::PrintToString(tail);
        if (!first.parsed)
            return;

        SCOPED_TRACE(testing::PrintToString(tail));
        EXPECT_EQ(parser.get<int>("number"), options.get<int>("number"));
        EXPECT_EQ(parser.get<double>("ratio"), options.get<double>("ratio"));
        EXPECT_EQ(parser.get<std::string>('o'), options.get<std::string>('o'));
        EXPECT_EQ(parser.get<std::vector<int>>("item"), options.get<std::vector<int>>("item"));
        EXPECT_EQ(parser.get<bool>('v'), options.get<bool>('v'));
        EXPECT_EQ(parser.get<bool>("quiet"), options.get<bool>("quiet"));
        EXPECT_EQ(parser.get<Tokens>("files"), options.get<Tokens>("files"));
        for (char alias : std::string("nroivq"))
            EXPECT_EQ(parser.was_set(alias), options.was_set(alias));
        EXPECT_EQ(parser.was_set("files"), options.was_set("files"));
    };

    compare({});
    for (const auto& a : tokens)
    {
        compare({a});
        for (const auto& b : tokens)
        {
            compare({a, b});
            for (const auto& c : tokens)
            {
                compare({a, b, c});
                if (HasFailure())
                    return;
            }
        }
    }
}

template <typename Parser>
void verify_version_aliases(Parser& parser)
{
    parser.set_version("1.2.3");
    parser.add_version();
    parser.add_version('r', "release", "Print release");
    parser.add_version('\0', "build-info", "Print build");
    EXPECT_THROW(parser.add_version('r', "other"), std::runtime_error);
    EXPECT_THROW(parser.add_version('x', "release"), std::runtime_error);

    std::ostringstream help;
    parser.print_help(help);
    EXPECT_NE(help.str().find("-V, --version"), std::string::npos);
    EXPECT_NE(help.str().find("-r, --release"), std::string::npos);
    EXPECT_NE(help.str().find("--build-info"), std::string::npos);
    for (const auto* option : {"-V", "--version", "-r", "--release", "--build-info"})
    {
        SCOPED_TRACE(option);
        const auto result = parse(parser, {"tool", option});
        EXPECT_FALSE(result.parsed);
        EXPECT_TRUE(result.error.empty()) << result.error;
        EXPECT_EQ(result.output, "tool 1.2.3\n");
    }
}

TEST(ParserParity, VersionAliasesAccumulateAndRejectCollisions)
{
    ArgumentParser parser("tool", "Run");
    SubCommandParser commands("tool", "Commands");
    verify_version_aliases(parser);
    verify_version_aliases(commands);
    EXPECT_EQ(commands.execute(), 0);
}

TEST(ParserParity, CharacterDefaultsAndConstraintsUseCharacterLabels)
{
    ArgumentParser parser("tool run", "Run");
    SubCommandParser commands("tool", "Commands");
    auto& options = commands.add_subcommand("run", "Run", [](ArgumentOptions&) { return 0; });
    const Choices<char> letters{{'A', 'B'}};
    parser.add_optional<char, Choices<char>>("code", "Code", 'A', letters);
    options.add_optional<char, Choices<char>>("code", "Code", 'A', letters);
    std::ostringstream plain, nested;
    parser.print_help(plain);
    commands.print_subcommand_help("run", nested);
    EXPECT_EQ(plain.str(), nested.str());
    EXPECT_NE(plain.str().find("Choices: {A, B} (default: A)"), std::string::npos);
    EXPECT_EQ(Range<char>('a', 'z').desc(), " Range: [a, z]");
    EXPECT_EQ(detail::format_value('\n'), "\\x0A");
    EXPECT_EQ(detail::format_value('\0'), "\\x00");
    EXPECT_EQ(detail::format_value(static_cast<unsigned char>(65)), "65");
    EXPECT_EQ(detail::format_value(static_cast<signed char>(65)), "65");
    const auto result = parse(parser, {"tool run", "--code=C"});
    EXPECT_EQ(result.error, "Invalid value 'C' for argument '--code': expected char one of {A, B}.");
    EXPECT_EQ(parse(commands, {"tool", "run", "--code=C"}).error, result.error);
    ASSERT_TRUE(parse(commands, {"tool", "run", "--code=A"}).parsed);
    EXPECT_EQ(options.get<char>("code"), 'A');
}

TEST(ParserParity, CharacterArgumentsPreserveExactlyOneByte)
{
    ArgumentParser parser("tool run", "Run");
    SubCommandParser commands("tool", "Commands");
    auto& options = commands.add_subcommand("run", "Run", [](ArgumentOptions&) { return 0; });
    parser.add_optional<char>("delimiter", "Delimiter");
    options.add_optional<char>("delimiter", "Delimiter");
    for (const char byte : {' ', '\t', '\n', '-', '0', static_cast<char>(0xff)})
    {
        const std::string value(1, byte);
        ASSERT_TRUE(parse(parser, {"tool run", "--delimiter=" + value}).parsed);
        ASSERT_TRUE(parse(commands, {"tool", "run", "--delimiter", value}).parsed);
        EXPECT_EQ(parser.get<char>("delimiter"), byte);
        EXPECT_EQ(options.get<char>("delimiter"), byte);
    }
    for (const auto* value : {"", " A", "A ", "ab", "\xe8\xbe\x93"})
    {
        const auto plain = parse(parser, {"tool run", "--delimiter", value});
        EXPECT_FALSE(plain.error.empty());
        EXPECT_EQ(parse(commands, {"tool", "run", "--delimiter", value}).error, plain.error);
    }
}

TEST(ParserParity, InvalidShortOptionsPreserveUtf8OrEscapeInvalidBytes)
{
    ArgumentParser parser("tool run", "Run");
    SubCommandParser commands("tool", "Commands");
    auto& options = commands.add_subcommand("run", "Run", [](ArgumentOptions&) { return 0; });
    parser.add_flag('v', "verbose", "Verbose");
    options.add_flag('v', "verbose", "Verbose");
    const std::string input = "\xe8\xbe\x93";
    for (const auto& item : std::vector<std::pair<std::string, std::string>>{
             {"-" + input + "x", "Unknown argument: -" + input},
             {"-v" + input, "Unknown short flag: -" + input},
             {"-\xe8\xbe", "Unknown argument: -\\xE8"},
             {"-v\xff", "Unknown short flag: -\\xFF"}})
    {
        EXPECT_EQ(parse(parser, {"tool run", item.first}).error, item.second);
        EXPECT_EQ(parse(commands, {"tool", "run", item.first}).error, item.second);
    }
}

TEST(ParserParity, OnlyActiveHelpTriggersAutomaticHelp)
{
    ArgumentParser parser("tool run", "Run");
    SubCommandParser commands("tool", "Commands");
    auto& options = commands.add_subcommand("run", "Run", [](ArgumentOptions&) { return 17; });
    parser.add_help();
    options.add_help();
    ASSERT_TRUE(parser.deprecate("help"));
    ASSERT_TRUE(options.deprecate('h'));
    EXPECT_TRUE(parse(parser, {"tool run"}).parsed);
    EXPECT_TRUE(parse(commands, {"tool", "run"}).parsed);
    EXPECT_EQ(commands.execute(), 17);
    EXPECT_FALSE(parse(parser, {"tool run", "--help"}).error.empty());
    EXPECT_FALSE(parse(commands, {"tool", "run", "-h"}).error.empty());

    parser.add_help('?', "usage");
    options.add_help('?', "usage");
    const auto plain = parse(parser, {"tool run"});
    const auto nested = parse(commands, {"tool", "run"});
    EXPECT_FALSE(plain.parsed);
    EXPECT_FALSE(nested.parsed);
    EXPECT_NE(plain.output.find("--usage"), std::string::npos);
    EXPECT_EQ(plain.output, nested.output);
    EXPECT_EQ(commands.execute(), 0);
}

TEST(ParserParity, TypeMismatchNamesTheRequestedAndRegisteredContainers)
{
    ArgumentParser parser("tool run", "Run");
    SubCommandParser commands("tool", "Commands");
    auto& options = commands.add_subcommand("run", "Run", [](ArgumentOptions&) { return 0; });
    parser.add_repeatable<int>("count", "Count");
    options.add_positional_variadic<int>("counts", "Counts");
    ASSERT_TRUE(parse(parser, {"tool run", "--count=1"}).parsed);
    ASSERT_TRUE(parse(commands, {"tool", "run", "1"}).parsed);
    try
    {
        parser.get<std::list<int>>("count");
        FAIL() << "Expected a container mismatch";
    }
    catch (const std::runtime_error& error)
    {
        EXPECT_STREQ(error.what(), "Argument type mismatch: --count, expected std::list<int>, got std::vector<int>");
    }
    try
    {
        options.get<std::deque<int>>("counts");
        FAIL() << "Expected a container mismatch";
    }
    catch (const std::runtime_error& error)
    {
        EXPECT_STREQ(error.what(),
                     "Type mismatch for positional argument 'counts': expected std::deque<int>, got std::vector<int>.");
    }
}

TEST(ParserParity, HelpUsesTerminalColumnsAndIgnoresCustomFill)
{
    const std::string input = "\xe8\xbe\x93\xe5\x85\xa5";  // Two CJK characters
    const std::string accent = "e\xcc\x81";                 // One letter plus combining accent
    ArgumentParser parser("tool run", "Run");
    SubCommandParser commands("tool", "Commands");
    auto& options = commands.add_subcommand("run", "Run", [](ArgumentOptions&) { return 0; });
    commands.add_subcommand(input, "Other", [](ArgumentOptions&) { return 0; });
    commands.add_version('V', input, "Version");
    parser.add_flag(input, "Input");
    parser.add_flag("log", "Log");
    options.add_flag(input, "Input");
    options.add_flag("log", "Log");
    parser.add_positional<int>(accent, "Number");
    parser.add_positional<int>("id", "Identifier");
    options.add_positional<int>(accent, "Number");
    options.add_positional<int>("id", "Identifier");
    std::ostringstream plain, nested, root;
    plain.fill('*');
    root.fill('*');
    parser.print_help(plain);
    commands.print_subcommand_help("run", nested);
    commands.print_help(root);
    EXPECT_EQ(plain.fill(), '*');
    EXPECT_EQ(root.fill(), '*');
    EXPECT_EQ(plain.str(), nested.str());
    EXPECT_EQ(plain.str().find('*'), std::string::npos);
    EXPECT_EQ(root.str().find('*'), std::string::npos);
    EXPECT_NE(plain.str().find("--" + input + "    bool"), std::string::npos);
    EXPECT_NE(plain.str().find("--log     bool"), std::string::npos);
    EXPECT_NE(plain.str().find("  " + accent + "     int"), std::string::npos);
    EXPECT_NE(root.str().find("  run     Run"), std::string::npos);
    EXPECT_NE(root.str().find("  " + input + "    Other"), std::string::npos);
    EXPECT_NE(root.str().find("--" + input + "    Version"), std::string::npos);
    EXPECT_NE(root.str().find("--help    Show help"), std::string::npos);
}

template <typename Parser>
void verify_numeric_defaults(Parser& parser)
{
    EXPECT_THROW(parser.template add_optional<int>("count", "Count", 1.9, Range<int>(0, 1)), std::runtime_error);
    EXPECT_THROW(parser.template add_optional<int>("count", "Count", 1e40), std::runtime_error);
    EXPECT_THROW(parser.template add_optional<unsigned>("count", "Count", -1), std::runtime_error);
    EXPECT_THROW(parser.template add_optional<unsigned char>("count", "Count", 256), std::runtime_error);
    EXPECT_THROW(parser.template add_optional<bool>("count", "Count", 2), std::runtime_error);
    EXPECT_THROW(parser.template add_optional<double>("count", "Count", std::numeric_limits<double>::infinity()),
                 std::runtime_error);
    EXPECT_FALSE(parser.exists("count"));

    parser.template add_optional<int>("count", "Count", 1.0, Range<int>(0, 1));
    parser.template add_optional<unsigned>("jobs", "Jobs", 4);
    parser.template add_optional<double>("ratio", "Ratio", 0);
    parser.template add_optional<float>("scale", "Scale", 0.5);
}

TEST(ParserParity, NumericDefaultsAreCheckedBeforeConversion)
{
    ArgumentParser parser("tool run", "Run");
    SubCommandParser commands("tool", "Commands");
    auto& options = commands.add_subcommand("run", "Run", [](ArgumentOptions&) { return 0; });
    verify_numeric_defaults(parser);
    verify_numeric_defaults(options);
    ASSERT_TRUE(parse(parser, {"tool run"}).parsed);
    ASSERT_TRUE(parse(commands, {"tool", "run"}).parsed);
    EXPECT_EQ(parser.get<int>("count"), 1);
    EXPECT_EQ(options.get<int>("count"), 1);
    EXPECT_EQ(parser.get<unsigned>("jobs"), 4U);
    EXPECT_EQ(options.get<unsigned>("jobs"), 4U);
    EXPECT_EQ(parser.get<double>("ratio"), 0.0);
    EXPECT_EQ(options.get<double>("ratio"), 0.0);
    EXPECT_EQ(parser.get<float>("scale"), 0.5f);
    EXPECT_EQ(options.get<float>("scale"), 0.5f);
}

TEST(ParserParity, NumericDefaultBoundariesDoNotRoundIntoRange)
{
    using Signed = std::int64_t;
    using Unsigned = std::uint64_t;
    const auto signed_limit = std::ldexp(1.0, 63);
    const auto unsigned_limit = std::ldexp(1.0, 64);
    EXPECT_EQ(Expected<Signed>(-signed_limit).get(), std::numeric_limits<Signed>::lowest());
    EXPECT_THROW((void)Expected<Signed>(signed_limit), std::runtime_error);
    EXPECT_THROW((void)Expected<Unsigned>(unsigned_limit), std::runtime_error);
    EXPECT_THROW((void)Expected<Unsigned>(-1.0), std::runtime_error);
    EXPECT_THROW((void)Expected<Signed>((std::numeric_limits<Unsigned>::max)()), std::runtime_error);
    EXPECT_THROW((void)Expected<double>((std::numeric_limits<Unsigned>::max)()), std::runtime_error);
    EXPECT_THROW((void)Expected<float>(16777217), std::runtime_error);
    EXPECT_THROW((void)Expected<float>(0.1), std::runtime_error);
    EXPECT_THROW((void)Expected<float>(1e40), std::runtime_error);
    EXPECT_THROW((void)Expected<float>(1e-100), std::runtime_error);
    EXPECT_THROW((void)Expected<int>(std::numeric_limits<double>::quiet_NaN()), std::runtime_error);
    EXPECT_EQ(Expected<float>(0.1f).get(), 0.1f);
    EXPECT_EQ(Expected<float>(16777216).get(), 16777216.0f);
    EXPECT_EQ(Expected<Unsigned>((std::numeric_limits<Unsigned>::max)()).get(),
              (std::numeric_limits<Unsigned>::max)());
    EXPECT_TRUE(Expected<bool>(1).get());
    EXPECT_FALSE(Expected<bool>(0).get());
}

TEST(ParserParity, ShortFlagsValidateTheWholeClusterBeforePrinting)
{
    ArgumentParser parser("tool", "Test");
    SubCommandParser commands("tool", "Test");
    auto& options = commands.add_subcommand("run", "Run", [](ArgumentOptions&) { return 17; });
    parser.add_help();
    parser.add_version();
    parser.set_version("1.0");
    commands.add_version();
    commands.set_version("1.0");
    options.add_help();
    parser.add_flag('v', "verbose", "Verbose");
    options.add_flag('v', "verbose", "Verbose");

    for (const char* token : {"-h=false", "--help=false", "-h=", "-hZ", "-hh", "-V=2", "--version=2", "-VQ"})
    {
        SCOPED_TRACE(token);
        const auto plain = parse(parser, {"tool", token});
        const auto global = parse(commands, {"tool", token});
        EXPECT_FALSE(plain.error.empty());
        EXPECT_EQ(global.error, plain.error);
        EXPECT_TRUE(plain.output.empty());
        EXPECT_TRUE(global.output.empty());
        EXPECT_EQ(commands.execute(), 0);
    }
    for (const char* token : {"-vh=false", "-hZ", "-vhQ", "-hh", "-hvv", "-v=1"})
    {
        SCOPED_TRACE(token);
        const auto plain = parse(parser, {"tool", token});
        const auto nested = parse(commands, {"tool", "run", token});
        EXPECT_FALSE(plain.error.empty());
        EXPECT_EQ(nested.error, plain.error);
        EXPECT_TRUE(plain.output.empty());
        EXPECT_TRUE(nested.output.empty());
        EXPECT_EQ(commands.execute(), 0);
    }
    EXPECT_EQ(parse(parser, {"tool", "-Vh"}).output, "tool 1.0\n");
    EXPECT_EQ(parse(commands, {"tool", "-Vh"}).output, "tool 1.0\n");
    EXPECT_NE(parse(parser, {"tool", "-hV"}).output.find("Usage:"), std::string::npos);
    EXPECT_NE(parse(commands, {"tool", "-hV"}).output.find("Usage:"), std::string::npos);
    EXPECT_NE(parse(commands, {"tool", "run", "-hv"}).output.find("Usage:"), std::string::npos);
    EXPECT_EQ(commands.execute(), 0);
    ASSERT_TRUE(parse(commands, {"tool", "run", "-v"}).parsed);
    EXPECT_EQ(commands.execute(), 17);
}
}  // namespace
