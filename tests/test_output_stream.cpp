#include "ArgumentParser.h"
#include "SubCommandParser.h"

#include <gtest/gtest.h>

#include <sstream>
#include <string>

TEST(OutputStream, ArgumentParserHelp)
{
    ArgumentParser parser("tool", "description");
    parser.add_help();

    std::ostringstream output;
    parser.print_help(output);

    EXPECT_NE(output.str().find("Usage: tool"), std::string::npos);
}

TEST(OutputStream, ArgumentParserRestoresFormatting)
{
    ArgumentParser parser("tool", "description");
    parser.add_flag('v', "verbose", "verbose output");

    std::ostringstream output;
    output.setf(std::ios::right, std::ios::adjustfield);
    output.fill('*');
    output.precision(3);
    output.width(16);
    const std::ios::fmtflags flags = output.flags();

    parser.print_help(output);

    EXPECT_EQ(output.flags(), flags);
    EXPECT_EQ(output.fill(), '*');
    EXPECT_EQ(output.precision(), 3);
    EXPECT_EQ(output.width(), 16);
    EXPECT_EQ(output.str().find("tool: description\n"), 0U);
}

TEST(OutputStream, ArgumentParserVersion)
{
    ArgumentParser parser("tool", "description");
    parser.set_version("1.2.3");

    std::ostringstream output;
    output.fill('*');
    output.width(16);
    parser.print_version(output);

    EXPECT_EQ(output.str(), "tool 1.2.3\n");
    EXPECT_EQ(output.width(), 16);
}

TEST(OutputStream, SubCommandParserHelp)
{
    SubCommandParser parser("tool", "description");
    parser.add_subcommand("run", "run a task", [](ArgumentOptions&) { return 0; });

    std::ostringstream output;
    parser.print_help(output);

    EXPECT_NE(output.str().find("Usage: tool <command>"), std::string::npos);
    EXPECT_NE(output.str().find("run"), std::string::npos);
}

TEST(OutputStream, SubCommandParserRestoresFormatting)
{
    SubCommandParser parser("tool", "description");
    parser.add_subcommand("run", "run a task", [](ArgumentOptions&) { return 0; });

    std::ostringstream output;
    output.setf(std::ios::right, std::ios::adjustfield);
    output.fill('*');
    output.precision(3);
    output.width(16);
    const std::ios::fmtflags flags = output.flags();

    parser.print_help(output);

    EXPECT_EQ(output.flags(), flags);
    EXPECT_EQ(output.fill(), '*');
    EXPECT_EQ(output.precision(), 3);
    EXPECT_EQ(output.width(), 16);
    EXPECT_EQ(output.str().find("tool: description\n"), 0U);
}

TEST(OutputStream, SubcommandHelpRestoresWidth)
{
    SubCommandParser parser("tool", "description");
    parser.add_subcommand("run", "run a task", [](ArgumentOptions&) { return 0; });

    std::ostringstream output;
    output.fill('*');
    output.width(16);
    parser.print_subcommand_help("run", output);

    EXPECT_EQ(output.str().find("tool run: run a task\n"), 0U);
    EXPECT_EQ(output.width(), 16);
}

TEST(OutputStream, SubCommandParserVersion)
{
    SubCommandParser parser("tool", "description");
    parser.set_version("1.2.3");

    std::ostringstream output;
    output.fill('*');
    output.width(16);
    parser.print_version(output);

    EXPECT_EQ(output.str(), "tool 1.2.3\n");
    EXPECT_EQ(output.width(), 16);
}

TEST(ParseResult, ArgumentParserBooleanContract)
{
    ArgumentParser parser("tool", "description");
    parser.set_version("1.0.0");
    parser.add_positional<std::string>("input", "input", true);
    parser.add_help();
    parser.add_version();

    char program[] = "tool";
    char input[] = "input.txt";
    char help[] = "--help";
    char version[] = "--version";
    char* normal_argv[] = {program, input};
    char* help_argv[] = {program, help};
    char* version_argv[] = {program, version};

    EXPECT_TRUE(parser.parse_args(2, normal_argv));

    testing::internal::CaptureStdout();
    EXPECT_FALSE(parser.parse_args(2, help_argv));
    testing::internal::GetCapturedStdout();

    testing::internal::CaptureStdout();
    EXPECT_FALSE(parser.parse_args(2, version_argv));
    testing::internal::GetCapturedStdout();
}

TEST(ParseResult, SubCommandParserBooleanContract)
{
    SubCommandParser parser("tool", "description");
    parser.set_version("1.0.0");
    parser.add_version();
    parser.add_subcommand("run", "run a task", [](ArgumentOptions&) { return 0; });

    char program[] = "tool";
    char run[] = "run";
    char help[] = "--help";
    char version[] = "--version";
    char* normal_argv[] = {program, run};
    char* help_argv[] = {program, help};
    char* version_argv[] = {program, version};

    EXPECT_TRUE(parser.parse_args(2, normal_argv));

    testing::internal::CaptureStdout();
    EXPECT_FALSE(parser.parse_args(2, help_argv));
    testing::internal::GetCapturedStdout();

    testing::internal::CaptureStdout();
    EXPECT_FALSE(parser.parse_args(2, version_argv));
    testing::internal::GetCapturedStdout();
}

TEST(ParseResult, PositionalCountIsCheckedBeforeConversionForBothParsers)
{
    ArgumentParser parser;
    parser.add_positional<int>("count", "count");
    SubCommandParser commands("tool", "test");
    auto& options = commands.add_subcommand("run", "run", [](ArgumentOptions&) { return 0; });
    options.add_positional<int>("count", "count");
    char tool[] = "tool", run[] = "run", invalid[] = "bad", extra[] = "extra";
    char* argv[] = {tool, run, invalid, extra};
    for (bool subcommand : {false, true})
    {
        try
        {
            if (subcommand)
                (void)commands.parse_args(4, argv);
            else
                (void)parser.parse_args(3, argv + 1);
            FAIL() << "Extra positional argument accepted";
        }
        catch (const std::runtime_error& error)
        {
            EXPECT_STREQ(error.what(), "Unexpected positional argument: extra");
        }
    }
}

TEST(ParseResult, BothParsersRejectNumericVersionAliases)
{
    ArgumentParser parser;
    SubCommandParser commands("tool", "test");
    for (char alias : {'1', '.'})
    {
        EXPECT_THROW(parser.add_version(alias, "version"), std::runtime_error);
        EXPECT_THROW(commands.add_version(alias, "version"), std::runtime_error);
    }
}

TEST(OutputStream, BothParsersUseTheSameArgumentSections)
{
    ArgumentParser parser("tool run", "run");
    SubCommandParser commands("tool", "test");
    auto& options = commands.add_subcommand("run", "run", [](ArgumentOptions&) { return 0; });
    parser.add_required<int>('n', "number", "number");
    options.add_required<int>('n', "number", "number");
    parser.add_flag("verbose", "verbose");
    options.add_flag("verbose", "verbose");
    parser.add_positional_variadic<std::string>("files", "files", true);
    options.add_positional_variadic<std::string>("files", "files", true);
    std::ostringstream first, second;
    parser.print_help(first);
    commands.print_subcommand_help("run", second);
    EXPECT_EQ(first.str(), second.str());
}
