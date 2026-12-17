#include "ArgumentParser.h"
#include "SubCommandParser.h"

namespace
{
struct PositiveConstraint
{
    PositiveConstraint() = default;
    PositiveConstraint(const PositiveConstraint&) = delete;
    PositiveConstraint& operator=(const PositiveConstraint&) = default;

    bool check(int value) const { return value > 0; }
    std::string desc() const { return " greater than zero"; }
};
}  // namespace

int main()
{
    ArgumentParser parser("tool", "tool");
    SubCommandParser commands("tool", "tool");
    const PositiveConstraint constraint;
    parser.add_optional<int, PositiveConstraint>("number", "number", 1, constraint);
    ArgumentOptions& options =
        commands.add_subcommand("run", "run", [](ArgumentOptions&) { return 0; });
    options.add_optional<int, PositiveConstraint>("number", "number", 1, constraint);
    return parser.get_program_name() == commands.get_program_name() ? 0 : 1;
}
