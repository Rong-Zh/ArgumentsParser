#include "ArgumentParser.h"
#include "SubCommandParser.h"

#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <new>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
bool allocation_failure_enabled = false;
std::size_t allocations_before_failure = 0;

// Replace allocation in this executable only, with the failure disabled at all other times.
struct FailAllocation
{
    explicit FailAllocation(std::size_t index)
    {
        allocations_before_failure = index;
        allocation_failure_enabled = true;
    }

    ~FailAllocation() { allocation_failure_enabled = false; }

    FailAllocation(const FailAllocation&) = delete;
    FailAllocation& operator=(const FailAllocation&) = delete;
};
}  // namespace

void* operator new(std::size_t size)
{
    if (allocation_failure_enabled)
    {
        if (allocations_before_failure == 0)
        {
            allocation_failure_enabled = false;
            throw std::bad_alloc();
        }
        --allocations_before_failure;
    }
    if (void* storage = std::malloc(size == 0 ? 1 : size))
        return storage;
    throw std::bad_alloc();
}

// Avoid a GCC mismatched-new-delete warning when the replacement is inlined.
#if defined(__GNUC__)
[[gnu::noinline]]
#endif
void operator delete(void* storage) noexcept
{
    std::free(storage);
}

// Standard algorithms may request temporary storage with nothrow new.
// Route it through the same malloc/free pair, including under AddressSanitizer.
void* operator new(std::size_t size, const std::nothrow_t&) noexcept
{
    try
    {
        return ::operator new(size);
    }
    catch (const std::bad_alloc&)
    {
        return nullptr;
    }
}

void operator delete(void* storage, const std::nothrow_t&) noexcept
{
    ::operator delete(storage);
}

#if defined(__cpp_sized_deallocation)
void operator delete(void* storage, std::size_t) noexcept
{
    ::operator delete(storage);
}
#endif

namespace
{
void require(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

template <typename Attempt>
void verify_allocation_failures(const Attempt& attempt)
{
    for (std::size_t index = 0; index < 128; ++index)
    {
        if (attempt(index))
        {
            require(index != 0, "The operation did not encounter an injected allocation failure");
            return;
        }
    }
    throw std::runtime_error("The operation did not complete within the allocation sweep");
}

void verify_argument_registration(bool positional)
{
    verify_allocation_failures([positional](std::size_t index) {
        ArgumentParser parser("tool", "tool");
        const auto register_argument = [&] {
            if (positional)
                parser.add_positional<std::string>("input", "input filename");
            else
                parser.add_optional<std::string>('i', "input", "input filename");
        };
        try
        {
            FailAllocation failure(index);
            register_argument();
            return true;
        }
        catch (const std::bad_alloc&)
        {
            require(!parser.exists("input"), "Failed registration retained the argument");
            require(!parser.exists('i'), "Failed registration retained a short option");
            std::ostringstream help;
            parser.print_help(help);
            require(help.str().find("input filename") == std::string::npos, "Failed registration changed help");
            register_argument();
            require(parser.exists("input"), "Argument registration could not be retried");
            return false;
        }
    });
}

void verify_subcommand_registration()
{
    verify_allocation_failures([](std::size_t index) {
        SubCommandParser parser("tool", "tool");
        const auto register_command = [&] {
            parser.add_subcommand("run", "run a task", [](ArgumentOptions&) { return 0; });
        };
        try
        {
            FailAllocation failure(index);
            register_command();
            return true;
        }
        catch (const std::bad_alloc&)
        {
            require(!parser.has_command("run"), "Failed registration retained the subcommand");
            std::ostringstream help;
            parser.print_help(help);
            require(help.str().find("run a task") == std::string::npos, "Failed subcommand registration changed help");
            register_command();
            require(parser.has_command("run"), "Subcommand registration could not be retried");
            return false;
        }
    });
}

void verify_version_option(SubCommandParser& parser, std::string option, bool registered)
{
    std::ostringstream output;
    const struct RestoreOutput
    {
        std::streambuf* buffer;
        ~RestoreOutput() { std::cout.rdbuf(buffer); }
    } restore_output{std::cout.rdbuf(output.rdbuf())};

    char name[] = "tool";
    char* argv[] = {name, &option[0]};
    bool parsed = false;
    try
    {
        parsed = parser.parse_args(2, argv);
    }
    catch (const std::runtime_error& error)
    {
        require(!registered && error.what() == "Unknown subcommand: " + option + ".",
                "Version option reported an unexpected error");
        require(output.str().empty(), "An unregistered version option printed output");
        return;
    }
    require(registered && !parsed && output.str() == "tool 1.2.3\n",
            "Version option did not print the configured version");
}

void verify_version_registration(bool initially_registered)
{
    const std::string additional_name = "additional-version-" + std::string(128, 'x');
    const std::string additional_help = "Additional version help " + std::string(128, 'x');
    const std::string additional_option = "--" + additional_name;
    verify_allocation_failures([&](std::size_t index) {
        SubCommandParser parser("tool", "tool");
        parser.set_version("1.2.3");
        if (initially_registered)
            parser.add_version('V', "version", "Original version help");

        std::ostringstream original_help;
        parser.print_help(original_help);
        const auto register_version = [&] {
            parser.add_version('r', additional_name, additional_help);
        };

        bool completed = true;
        try
        {
            FailAllocation failure(index);
            register_version();
        }
        catch (const std::bad_alloc&)
        {
            completed = false;
            std::ostringstream help_after_failure;
            parser.print_help(help_after_failure);
            require(help_after_failure.str() == original_help.str(), "Failed version registration changed help");
            verify_version_option(parser, "-V", initially_registered);
            verify_version_option(parser, "--version", initially_registered);
            verify_version_option(parser, "-r", false);
            verify_version_option(parser, additional_option, false);

            register_version();
        }

        std::ostringstream updated_help;
        parser.print_help(updated_help);
        require(updated_help.str().find("-r, " + additional_option + "    " + additional_help) != std::string::npos,
                "Version registration did not update help");
        verify_version_option(parser, "-V", initially_registered);
        verify_version_option(parser, "--version", initially_registered);
        verify_version_option(parser, "-r", true);
        verify_version_option(parser, additional_option, true);
        return completed;
    });
}

void verify_parsing_reports_allocation_failures()
{
    verify_allocation_failures([](std::size_t index) {
        ArgumentParser parser("tool", "tool");
        parser.add_repeatable<std::string>("field", "field");
        char name[] = "tool";
        char token[] = "--field=value";
        char* argv[] = {name, token};

        bool completed = true;
        bool parsed = false;
        try
        {
            FailAllocation failure(index);
            parsed = parser.parse_args(2, argv);
        }
        catch (const std::bad_alloc&)
        {
            completed = false;
            parsed = parser.parse_args(2, argv);
        }
        require(parsed, "Parsing a valid option failed");
        require(parser.get<std::vector<std::string>>("field") == std::vector<std::string>{"value"},
                "Parsing a repeatable option yielded incorrect values");
        return completed;
    });
}
}  // namespace

int main()
{
    try
    {
        verify_argument_registration(true);
        verify_argument_registration(false);
        verify_subcommand_registration();
        verify_version_registration(false);
        verify_version_registration(true);
        verify_parsing_reports_allocation_failures();
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
