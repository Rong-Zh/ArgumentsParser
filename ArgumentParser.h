// SPDX-License-Identifier: MIT
/*
MIT License

Copyright (c) 2024 Rong-Zh

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
*/

#pragma once

#ifndef ARGUMENTS_PARSER_SHARED_DEFINITIONS_INCLUDED
#define ARGUMENTS_PARSER_SHARED_DEFINITIONS_INCLUDED

// Keep the shared definitions identical in both standalone headers.

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <deque>
#include <functional>
#include <iomanip>
#include <iostream>
#include <list>
#include <limits>
#include <locale>
#include <memory>
#include <new>
#include <sstream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <typeinfo>
#include <unordered_map>
#include <utility>
#include <vector>

#include <sys/stat.h>

#ifndef ARGUMENTS_PARSER_BASE_TYPES_DEFINED
#define ARGUMENTS_PARSER_BASE_TYPES_DEFINED

enum class BoundType : uint8_t
{
    Closed,
    Open,
    LeftOpen,
    RightOpen
};

enum class ArgType : uint8_t
{
    Option,
    Positional,
    Flag,
};

class File
{
  private:
    std::string path;

  public:
    File() = default;
    File(const std::string& p) : path(p) {}
    bool exists() const
    {
        if (path.find('\0') != std::string::npos)
            return false;
#ifdef _WIN32
        struct _stat64 status;
        return ::_stat64(path.c_str(), &status) == 0;
#else
        struct stat status;
        return ::stat(path.c_str(), &status) == 0;
#endif
    }
    operator std::string() const { return path; }
};

#endif

namespace detail
{

class StreamStateGuard
{
  public:
    explicit StreamStateGuard(std::ios& stream)
        : stream_(stream), flags_(stream.flags()), precision_(stream.precision()), width_(stream.width()),
          fill_(stream.fill())
    {
        stream_.width(0);
    }

    ~StreamStateGuard()
    {
        stream_.flags(flags_);
        stream_.precision(precision_);
        stream_.width(width_);
        stream_.fill(fill_);
    }

  private:
    StreamStateGuard(const StreamStateGuard&);
    StreamStateGuard& operator=(const StreamStateGuard&);

    std::ios& stream_;
    std::ios::fmtflags flags_;
    std::streamsize precision_;
    std::streamsize width_;
    char fill_;
};

inline int stream_width(std::size_t width)
{
    const std::size_t maximum = static_cast<std::size_t>(std::numeric_limits<int>::max());
    return static_cast<int>(std::min(width, maximum));
}

inline bool is_positional_type(ArgType type)
{
    return type == ArgType::Positional;
}

inline std::string format_argument_name(ArgType type, const std::string& name)
{
    return is_positional_type(type) ? name : "--" + name;
}

inline bool starts_with(const std::string& str, const std::string& prefix)
{
    if (prefix.length() > str.length())
    {
        return false;
    }
    return str.compare(0, prefix.length(), prefix) == 0;
}

inline bool ends_with(const std::string& str, const std::string& suffix)
{
    if (suffix.length() > str.length())
    {
        return false;
    }
    return str.compare(str.length() - suffix.length(), suffix.length(), suffix) == 0;
}

inline bool is_long_option_token(const std::string& arg)
{
    return starts_with(arg, "--");
}

inline bool is_numeric_value_prefix(char character)
{
    return std::isdigit(static_cast<unsigned char>(character)) || character == '.';
}

inline bool is_short_option_token(const std::string& arg)
{
    if (arg.size() < 2 || !starts_with(arg, "-") || starts_with(arg, "--"))
    {
        return false;
    }
    // A digit or decimal point after '-' starts a value token.
    return !is_numeric_value_prefix(arg[1]);
}

inline bool accepts_option_token_as_value(const std::string& type)
{
    return type == "string" || type == "file" || type == "string[]" || type == "file[]";
}

inline std::string format_constraint(std::string description)
{
    const size_t first = description.find_first_not_of(' ');
    description = first == std::string::npos ? std::string() : description.substr(first);
    const std::string range_prefix = "Range: ";
    const std::string choices_prefix = "Choices: ";
    if (description.compare(0, range_prefix.size(), range_prefix) == 0)
        return "in range " + description.substr(range_prefix.size());
    if (description.compare(0, choices_prefix.size(), choices_prefix) == 0)
        return "one of " + description.substr(choices_prefix.size());
    return "satisfying " + description;
}

template <typename T>
std::string format_number(const T& value, std::false_type)
{
    return std::to_string(value);
}

template <typename T>
std::string format_number(const T& value, std::true_type)
{
    std::ostringstream output;
    output.imbue(std::locale::classic());
    output << std::setprecision(std::numeric_limits<T>::max_digits10) << value;
    return output.str();
}

template <typename T>
std::string format_value(const T& value)
{
    return format_number(value, std::is_floating_point<T>());
}

template <>
inline std::string format_value(const std::string& value)
{
    return value;
}

template <>
inline std::string format_value<bool>(const bool& value)
{
    return value ? "true" : "false";
}

template <>
inline std::string format_value<File>(const File& value)
{
    return std::string(value);
}

template <typename T>
std::string format_value(const std::vector<T>& value)
{
    if (value.empty())
    {
        return "";
    }
    std::string result = format_value(value[0]);
    for (size_t i = 1; i < value.size(); ++i)
    {
        result += "," + format_value(value[i]);
    }
    return result;
}

template <typename T>
struct TypeName
{
    static std::string name() { return typeid(T).name(); }
};
template <>
struct TypeName<char>
{
    static std::string name() { return "char"; }
};
template <>
struct TypeName<signed char>
{
    static std::string name() { return "signed char"; }
};
template <>
struct TypeName<unsigned char>
{
    static std::string name() { return "unsigned char"; }
};
template <>
struct TypeName<short>
{
    static std::string name() { return "short"; }
};
template <>
struct TypeName<unsigned short>
{
    static std::string name() { return "unsigned short"; }
};
template <>
struct TypeName<int>
{
    static std::string name() { return "int"; }
};
template <>
struct TypeName<unsigned int>
{
    static std::string name() { return "unsigned int"; }
};
template <>
struct TypeName<long>
{
    static std::string name() { return "long"; }
};
template <>
struct TypeName<unsigned long>
{
    static std::string name() { return "unsigned long"; }
};
template <>
struct TypeName<long long>
{
    static std::string name() { return "long long"; }
};
template <>
struct TypeName<unsigned long long>
{
    static std::string name() { return "unsigned long long"; }
};
template <>
struct TypeName<float>
{
    static std::string name() { return "float"; }
};
template <>
struct TypeName<double>
{
    static std::string name() { return "double"; }
};
template <>
struct TypeName<long double>
{
    static std::string name() { return "long double"; }
};
template <>
struct TypeName<bool>
{
    static std::string name() { return "bool"; }
};
template <>
struct TypeName<std::string>
{
    static std::string name() { return "string"; }
};
template <>
struct TypeName<File>
{
    static std::string name() { return "file"; }
};
template <typename T>
struct TypeName<std::vector<T>>
{
    static std::string name() { return TypeName<T>::name() + "[]"; }
};

class ArgumentBase
{
  public:
    ArgumentBase() = default;
    virtual ~ArgumentBase() = default;
    ArgumentBase(const ArgumentBase&) = default;
    ArgumentBase& operator=(const ArgumentBase&) = default;
    ArgumentBase(ArgumentBase&&) = default;
    ArgumentBase& operator=(ArgumentBase&&) = default;
    char short_opt = '\0';
    std::string long_opt;
    std::string help;
    ArgType arg_type = ArgType::Option;
    bool required = false;
    bool has_default = false;  // true if a default value was provided at registration
    bool was_parsed = false;   // true if the user supplied this argument on the command line
    bool deprecated = false;
    bool is_helparg = false;
    bool is_versionarg = false;
    bool is_repeatable = false;
    bool is_variadic = false;  // true if this positional absorbs all remaining positional values

    virtual std::string to_string() const = 0;
    virtual void from_string(const std::string& value) = 0;
    virtual void append_repeatable(const std::string& value) = 0;
    virtual const std::type_info& get_type() const = 0;
    virtual std::string display_type() const = 0;
    virtual void* get_value() = 0;
    virtual void reset() = 0;
    virtual std::string format_default_value() const { return to_string(); }

    std::string label_type() const { return arg_type == ArgType::Flag ? "bool" : display_type(); }
};

inline bool is_presence_flag(const ArgumentBase& argument);

template <typename T>
bool underflows_to_zero(const std::string&, const T&, std::false_type)
{
    return false;
}

template <typename T>
bool underflows_to_zero(const std::string& text, T value, std::true_type)
{
    // Digits in the exponent do not contribute to the significand.
    return value == 0 && text.find_first_of("123456789") < text.find_first_of("eE");
}

template <typename T>
T parse_value(const std::string& str)
{
    std::istringstream input(str);
    if (std::is_arithmetic<T>::value)
        input.imbue(std::locale::classic());
    input.exceptions(std::ios::badbit);

    if (std::is_unsigned<T>::value && (input >> std::ws).peek() == '-')
        throw std::runtime_error("Failed to parse negative string " + str + " as " + TypeName<T>::name());

    T value;
    if ((input >> value) && (input >> std::ws).eof() &&
        !underflows_to_zero(str, value, std::is_floating_point<T>{}))
        return value;

    throw std::runtime_error("Failed to parse string " + str + " as type " + TypeName<T>::name());
}

template <>
inline std::string parse_value<std::string>(const std::string& str)
{
    return str;
}

template <>
inline bool parse_value<bool>(const std::string& str)
{
    if (str == "1")
    {
        return true;
    }
    if (str == "0")
    {
        return false;
    }

    std::string normalized = str;
    std::transform(normalized.begin(), normalized.end(), normalized.begin(), [](char c) {
        return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    });
    if (normalized == "true" || normalized == "yes" || normalized == "on")
    {
        return true;
    }
    if (normalized == "false" || normalized == "no" || normalized == "off")
    {
        return false;
    }
    throw std::runtime_error("Failed to parse string '" + str +
                             "' as bool; expected true, false, yes, no, on, off, 1, or 0");
}

template <>
inline File parse_value<File>(const std::string& str)
{
    return File(str);
}

template <>
inline std::vector<std::string> parse_value<std::vector<std::string>>(const std::string& str)
{
    return {str};
}

// Whitelist: sequential containers treated as appendable for repeatable arguments.
// Excludes std::string which has push_back but is not a container in this context.
template <typename T>
struct is_appendable : std::false_type
{
};

template <typename T, typename A>
struct is_appendable<std::vector<T, A>> : std::true_type
{
};

template <typename T, typename A>
struct is_appendable<std::deque<T, A>> : std::true_type
{
};

template <typename T, typename A>
struct is_appendable<std::list<T, A>> : std::true_type
{
};

template <typename Derived, typename T>
class ArgumentValueBase : public ArgumentBase
{
  public:
    T value;
    T initial_value;

    std::string to_string() const override
    {
        return this->was_parsed && is_presence_flag(*this) ? "true" : format_value(value);
    }

    std::string format_default_value() const override { return format_value(initial_value); }

    const std::type_info& get_type() const override { return typeid(T); }

    std::string display_type() const override { return TypeName<T>::name(); }

    void* get_value() override { return &value; }

    void reset() override
    {
        value = initial_value;
        this->was_parsed = false;
    }

    std::runtime_error argument_parse_error(const std::string& input,
                                           const std::string& constraint = {}) const
    {
        std::string expected = display_type();
        if (!constraint.empty())
            expected += " " + constraint;
        return std::runtime_error("Invalid value '" + input + "' for argument '" +
                                  format_argument_name(this->arg_type, this->long_opt) +
                                  "': expected " + expected + ".");
    }

  protected:
    void initialize_value(const T& initial)
    {
        value = initial;
        initial_value = initial;
    }
};

template <typename T, typename U = void>
class Argument : public ArgumentValueBase<Argument<T, U>, T>
{
  public:
    U constraint;

    Argument() = default;
    Argument(const T& initial, const U& value_constraint) : Argument()
    {
        this->initialize_value(initial);
        constraint = value_constraint;
    }

    void from_string(const std::string& str) override
    {
        try
        {
            this->value = parse_value<T>(str);
        }
        catch (const std::bad_alloc&)
        {
            throw;
        }
        catch (const std::exception&)
        {
            throw this->argument_parse_error(str);
        }
        if (!constraint.check(this->value))
            throw this->argument_parse_error(str, format_constraint(constraint.desc()));
    }

    void append_repeatable(const std::string& str) override
    {
        try
        {
            append_value<T>(str);
        }
        catch (const std::bad_alloc&)
        {
            throw;
        }
        catch (const std::exception&)
        {
            throw this->argument_parse_error(str);
        }
    }

  private:
    template <typename Q>
    typename std::enable_if<is_appendable<Q>::value, void>::type append_value(const std::string& str)
    {
        this->value.push_back(parse_value<typename Q::value_type>(str));
    }

    template <typename Q>
    typename std::enable_if<!is_appendable<Q>::value, void>::type append_value(const std::string&)
    {
        throw std::runtime_error("Argument '--" + this->long_opt +
                                 "' is marked repeatable but its type does not support push_back");
    }
};

template <typename T>
class Argument<T, void> : public ArgumentValueBase<Argument<T, void>, T>
{
  public:
    Argument() = default;
    explicit Argument(const T& initial) : Argument()
    {
        this->initialize_value(initial);
    }

    void from_string(const std::string& str) override
    {
        try
        {
            assign_value<T>(str);
        }
        catch (const std::bad_alloc&)
        {
            throw;
        }
        catch (const std::exception&)
        {
            throw this->argument_parse_error(str);
        }
    }

    void append_repeatable(const std::string& str) override
    {
        try
        {
            append_value<T>(str);
        }
        catch (const std::bad_alloc&)
        {
            throw;
        }
        catch (const std::exception&)
        {
            throw this->argument_parse_error(str);
        }
    }

  private:
    template <typename Q>
    typename std::enable_if<!is_appendable<Q>::value, void>::type assign_value(const std::string& str)
    {
        this->value = parse_value<Q>(str);
    }

    template <typename Q>
    typename std::enable_if<is_appendable<Q>::value, void>::type assign_value(const std::string& str)
    {
        this->value.clear();
        this->value.push_back(parse_value<typename Q::value_type>(str));
    }

    template <typename Q>
    typename std::enable_if<is_appendable<Q>::value, void>::type append_value(const std::string& str)
    {
        this->value.push_back(parse_value<typename Q::value_type>(str));
    }

    template <typename Q>
    typename std::enable_if<!is_appendable<Q>::value, void>::type append_value(const std::string&)
    {
        throw std::runtime_error("Argument '--" + this->long_opt +
                                 "' is marked repeatable but its type does not support push_back");
    }
};

inline bool is_presence_flag(const ArgumentBase& argument)
{
    return argument.arg_type == ArgType::Flag && !argument.is_helparg && !argument.is_versionarg &&
           typeid(argument) == typeid(Argument<bool>);
}

struct ArgumentConstraintValidator;

}  // namespace detail

#ifndef ARGUMENTS_PARSER_API_TYPES_DEFINED
#define ARGUMENTS_PARSER_API_TYPES_DEFINED
template <typename T>
class Range
{
    friend struct detail::ArgumentConstraintValidator;

    T min_value, max_value;
    BoundType type;

  public:
    Range() : min_value(), max_value(), type(BoundType::Closed) {}
    Range(T min, T max, BoundType t = BoundType::Closed) : min_value(min), max_value(max), type(t) {}

    bool check(const T& v) const
    {
        switch (type)
        {
            case BoundType::Closed:
                return v >= min_value && v <= max_value;
            case BoundType::Open:
                return v > min_value && v < max_value;
            case BoundType::LeftOpen:
                return v > min_value && v <= max_value;
            case BoundType::RightOpen:
                return v >= min_value && v < max_value;
        }
        return false;
    }

    std::string desc() const
    {
        std::string left = (type == BoundType::Closed || type == BoundType::RightOpen) ? "[" : "(";
        std::string right = (type == BoundType::Closed || type == BoundType::LeftOpen) ? "]" : ")";
        return " Range: " + left + detail::format_value(min_value) + ", " +
               detail::format_value(max_value) + right;
    }
};

template <typename T>
struct Choices
{
    std::vector<T> values;
    bool check(const T& v) const { return std::find(values.begin(), values.end(), v) != values.end(); }

    std::string desc() const
    {
        std::string s = " Choices: {";
        for (size_t i = 0; i < values.size(); ++i)
        {
            s += detail::format_value(values[i]);
            if (i + 1 < values.size())
            {
                s += ", ";
            }
        }
        s += "}";
        return s;
    }
};

// Distinguish between explicit 0 and construct T(), analogous to std::optional
template <typename T>
class Expected
{
  private:
    bool is_explicit;
    T value;

  public:
    Expected() : is_explicit(false), value() {}
    Expected(const T& v) : is_explicit(true), value(v) {}
    template <typename Text,
              typename std::enable_if<std::is_convertible<const Text&, const char*>::value &&
                                          std::is_constructible<T, const char*>::value, int>::type = 0>
    Expected(const Text& text) : is_explicit(true), value(default_from_text(text, std::is_same<T, bool>())) {}

    bool has_value() const { return is_explicit; }
    T get() const { return value; }

  private:
    static const char* default_from_text(const char* text, std::false_type)
    {
        if (!text)
            throw std::runtime_error("A text default cannot be null.");
        return text;
    }

    static bool default_from_text(const char* text, std::true_type)
    {
        return detail::parse_value<bool>(default_from_text(text, std::false_type()));
    }
};
#endif

namespace detail
{

struct ArgumentConstraintValidator
{
    template <typename Constraint>
    static void validate(const Constraint&)
    {
    }

    template <typename T>
    static void validate(const Range<T>& range)
    {
        if (!(range.min_value <= range.max_value) ||
            (range.type != BoundType::Closed && !(range.min_value < range.max_value)))
            throw std::runtime_error("Range constraint has empty or reversed bounds.");
        if (!contains_finite_value(range, std::is_floating_point<T>{}))
            throw std::runtime_error("Range constraint has no finite value.");
        if (range.type == BoundType::Open && !has_interior_value(range.min_value, range.max_value))
            throw std::runtime_error("Open range constraint has no representable value.");
    }

    template <typename T>
    static void validate(const Choices<T>& choices)
    {
        if (choices.values.empty())
            throw std::runtime_error("Choices constraint must contain at least one value.");
        if (!contains_finite_value(choices, std::is_floating_point<T>{}))
            throw std::runtime_error("Choices constraint must contain at least one finite value.");
    }

  private:
    template <typename Constraint>
    static bool contains_finite_value(const Constraint&, std::false_type)
    {
        return true;
    }

    template <typename T>
    static bool contains_finite_value(const Range<T>& range, std::true_type)
    {
        return (std::isfinite(range.min_value) && std::isfinite(range.max_value)) ||
               range.check(std::numeric_limits<T>::lowest()) ||
               range.check((std::numeric_limits<T>::max)());
    }

    template <typename T>
    static bool contains_finite_value(const Choices<T>& choices, std::true_type)
    {
        return std::any_of(choices.values.begin(), choices.values.end(), [](T value) { return std::isfinite(value); });
    }

    template <typename T>
    static typename std::enable_if<std::is_integral<T>::value, bool>::type
    has_interior_value(const T& lower, const T& upper)
    {
        return lower + 1 < upper;
    }

    template <typename T>
    static typename std::enable_if<std::is_floating_point<T>::value, bool>::type
    has_interior_value(const T& lower, const T& upper)
    {
        return std::nextafter(lower, upper) < upper;
    }

    template <typename T>
    static typename std::enable_if<!std::is_arithmetic<T>::value, bool>::type
    has_interior_value(const T&, const T&)
    {
        return true;
    }
};

using ArgumentMap = std::unordered_map<std::string, std::unique_ptr<ArgumentBase>>;
using ShortOptionMap = std::unordered_map<char, std::string>;

// Count UTF-8 code points in a valid name. Zero indicates an invalid or empty name.
inline std::size_t argument_name_length(const std::string& name)
{
    std::size_t length = 0;
    for (std::size_t index = 0; index < name.size(); ++length)
    {
        const auto lead = static_cast<unsigned char>(name[index++]);
        if (lead <= ' ' || lead == '=' || lead == 0x7f)
            return 0;
        if (lead < 0x80)
            continue;

        unsigned int width = 2;
        if (lead >= 0xf0)
            width = 4;
        else if (lead >= 0xe0)
            width = 3;
        if (lead < 0xc2 || lead > 0xf4 || width - 1 > name.size() - index)
            return 0;

        std::uint32_t code_point = lead & (0x7f >> width);
        for (unsigned int offset = 1; offset < width; ++offset)
        {
            const auto byte = static_cast<unsigned char>(name[index++]);
            if ((byte & 0xc0) != 0x80)
                return 0;
            code_point = (code_point << 6) | (byte & 0x3f);
        }

        // Exclude C1 controls, overlong encodings, surrogates and out-of-range code points.
        const std::uint32_t minimum[] = {0xa0, 0x800, 0x10000};
        if (code_point < minimum[width - 2] || code_point > 0x10ffff ||
            (code_point >= 0xd800 && code_point <= 0xdfff))
            return 0;
    }
    return length;
}

inline void validate_argument_format(char short_opt, const std::string& long_opt, ArgType type)
{
    if (long_opt.empty())
        throw std::runtime_error("Long option cannot be empty.");
    const auto length = argument_name_length(long_opt);
    if (long_opt.front() == '-' || length == 0)
        throw std::runtime_error("Invalid long option name.");
    if (length == 1 && !is_positional_type(type))
        throw std::runtime_error("Long option names must contain at least two characters.");

    if (short_opt == '\0')
        return;

    const auto character = static_cast<unsigned char>(short_opt);
    if (short_opt == '-' || short_opt == '=' || !std::isprint(character) || std::isspace(character))
        throw std::runtime_error("Invalid short option name.");
}

inline void validate_argument_availability(const ArgumentMap& arguments, const ShortOptionMap& short_options,
                                           char short_opt, const std::string& long_opt)
{
    if (short_opt != '\0' && short_options.count(short_opt))
        throw std::runtime_error("Short option '" + std::string(1, short_opt) + "' already exists.");
    if (arguments.count(long_opt))
        throw std::runtime_error("Long option '" + long_opt + "' already exists.");
}

inline void validate_short_option_compatibility(char short_opt, const std::string& long_opt, ArgType type)
{
    if (is_positional_type(type) && short_opt != '\0')
        throw std::runtime_error("Positional argument '" + long_opt + "' cannot have a short option.");
    if (is_numeric_value_prefix(short_opt))
        throw std::runtime_error("Short option '-" + std::string(1, short_opt) + "' conflicts with numeric values.");
}

inline void validate_positional_order(const ArgumentMap& arguments, const std::vector<std::string>& positionals,
                                      const std::string& long_opt, bool required)
{
    if (required)
    {
        for (const auto& name : positionals)
        {
            if (!arguments.at(name)->required)
                throw std::runtime_error("Required positional argument '" + long_opt +
                                         "' cannot follow optional positional argument '" + name + "'.");
        }
    }
    if (positionals.empty())
        return;

    const auto& previous = *arguments.at(positionals.back());
    if (previous.is_variadic)
        throw std::runtime_error("Cannot register positional argument '" + long_opt +
                                 "' after variadic positional argument '" + previous.long_opt + "'.");
    if (previous.deprecated)
        throw std::runtime_error("Cannot register positional argument '" + long_opt +
                                 "' after deprecated positional argument '" + previous.long_opt + "'.");
}

template <typename T>
void validate_argument_type(const ArgumentBase& argument, const std::string& name, ArgType type, bool repeatable)
{
    if (type == ArgType::Flag && argument.get_type() != typeid(bool))
        throw std::runtime_error("Flag argument '--" + name + "' must use bool.");
    if (repeatable && !is_appendable<T>::value)
        throw std::runtime_error("Repeatable argument '" + name + "' must use a sequence type.");
}

inline void insert_argument(ArgumentMap& arguments, ShortOptionMap& short_options,
                            std::vector<std::string>& order, std::vector<std::string>& positionals,
                            std::unique_ptr<ArgumentBase> argument)
{
    const char short_opt = argument->short_opt;
    const bool is_positional = is_positional_type(argument->arg_type);
    const auto positional_count = positionals.size();
    const auto entry = arguments.emplace(argument->long_opt, std::move(argument)).first;
    const std::string& name = entry->first;

    try
    {
        if (short_opt != '\0')
            short_options.emplace(short_opt, name);
        if (is_positional)
            positionals.push_back(name);
        order.push_back(name);
    }
    catch (...)
    {
        if (positionals.size() != positional_count)
            positionals.pop_back();
        if (short_opt != '\0')
            short_options.erase(short_opt);
        arguments.erase(entry);
        throw;
    }
}

enum class ParseResult
{
    Success,
    HelpRequested,
    VersionRequested
};

inline void validate_argv(int argc, char* const argv[])
{
    if (argc <= 0 || argv == nullptr || argv[0] == nullptr)
        throw std::runtime_error("Invalid argc/argv passed to parse_args.");

    for (int index = 0; index < argc; ++index)
    {
        if (argv[index] == nullptr)
            throw std::runtime_error("Invalid null argument in argv.");
    }
}

inline void deprecate_argument(ArgumentBase& argument, const std::vector<std::string>& positionals)
{
    if (argument.required)
    {
        const char* prefix = is_positional_type(argument.arg_type) ? "" : "--";
        throw std::runtime_error(std::string("Required argument '") + prefix + argument.long_opt +
                                 "' cannot be deprecated.");
    }
    if (is_positional_type(argument.arg_type) && !positionals.empty() && positionals.back() != argument.long_opt)
        throw std::runtime_error("Only the final positional argument can be deprecated.");
    argument.deprecated = true;
}

inline void validate_argument_occurrence(const ArgumentBase& argument)
{
    if (argument.deprecated)
    {
        const char* prefix = is_positional_type(argument.arg_type) ? "" : "--";
        throw std::runtime_error(std::string("Argument '") + prefix + argument.long_opt +
                                 "' is deprecated and cannot be used.");
    }
    if (argument.was_parsed && !argument.is_repeatable)
        throw std::runtime_error("Argument '--" + argument.long_opt + "' was provided more than once.");
}

inline void print_argument_description(std::ostream& out, const ArgumentBase& argument)
{
    if (argument.deprecated)
        out << "[Deprecated] ";
    out << argument.help;
    if (argument.has_default && argument.arg_type != ArgType::Flag)
        out << " (default: " << argument.format_default_value() << ")";
}

inline std::vector<std::string> argument_display_order(const ArgumentMap& arguments,
                                                      const std::vector<std::string>& order)
{
    auto display_order = order;
    std::stable_partition(display_order.begin(), display_order.end(), [&](const std::string& name) {
        return !arguments.at(name)->is_helparg;
    });
    return display_order;
}

inline ArgumentBase* find_long_option(const ArgumentMap& arguments, const std::string& name)
{
    const auto it = arguments.find(name);
    if (it == arguments.end() || is_positional_type(it->second->arg_type))
        return nullptr;
    return it->second.get();
}

inline ArgumentBase* find_short_option(const ArgumentMap& arguments, const ShortOptionMap& short_to_long,
                                       char name)
{
    const auto it = short_to_long.find(name);
    return it == short_to_long.end() ? nullptr : arguments.at(it->second).get();
}

template <typename T>
T get_argument_value(ArgumentBase* argument, const std::string& key)
{
    if (!argument)
        throw std::runtime_error("Argument not found: " + key);
    if (argument->get_type() != typeid(T))
    {
        using ValueType = typename std::remove_cv<T>::type;
        const std::string types = "expected " + TypeName<ValueType>::name() + ", got " + argument->display_type();
        if (is_positional_type(argument->arg_type))
            throw std::runtime_error("Type mismatch for positional argument '" + key + "': " + types + ".");
        throw std::runtime_error("Argument type mismatch: " + key + ", " + types);
    }

    void* value = argument->was_parsed && is_presence_flag(*argument)
                      ? &argument->was_parsed : argument->get_value();
    if (!value)
        throw std::runtime_error("Argument value is null: " + key);
    return *static_cast<T*>(value);
}

template <typename T>
T get_argument_value(const ArgumentMap& arguments, const ShortOptionMap& short_options, char short_opt)
{
    return get_argument_value<T>(find_short_option(arguments, short_options, short_opt), std::string("-") + short_opt);
}

template <typename T>
T get_argument_value(const ArgumentMap& arguments, const ShortOptionMap& short_options, const std::string& name)
{
    const auto it = arguments.find(name);
    if (it == arguments.end() && name.size() == 1)
        return get_argument_value<T>(arguments, short_options, name.front());

    auto* argument = it != arguments.end() ? it->second.get() : nullptr;
    const auto type = argument ? argument->arg_type : ArgType::Option;
    return get_argument_value<T>(argument, format_argument_name(type, name));
}

inline bool is_registered_option_token(const ArgumentMap& arguments, const ShortOptionMap& short_to_long,
                                       const std::string& token)
{
    if (is_long_option_token(token))
    {
        const auto equals = token.find('=');
        const auto name = token.substr(2, equals == std::string::npos ? equals : equals - 2);
        return find_long_option(arguments, name) != nullptr;
    }
    return is_short_option_token(token) && short_to_long.find(token[1]) != short_to_long.end();
}

struct OptionParseResult
{
    ParseResult result = ParseResult::Success;
    std::vector<std::string> positional_values;
};

class OptionParser
{
  public:
    OptionParser(int argc, char* const argv[], const ArgumentMap& arguments, const ShortOptionMap& short_to_long)
        : argc_(argc), argv_(argv), arguments_(arguments), short_to_long_(short_to_long)
    {
    }

    OptionParseResult parse()
    {
        OptionParseResult parsed;
        for (; index_ < argc_; ++index_)
        {
            const std::string token = argv_[index_];
            if (token == "--")
            {
                parsed.positional_values.insert(parsed.positional_values.end(), argv_ + index_ + 1, argv_ + argc_);
                break;
            }
            if (is_long_option_token(token))
                parsed.result = parse_long_option(token);
            else if (is_short_option_token(token))
                parsed.result = parse_short_options(token);
            else
                parsed.positional_values.push_back(token);

            if (parsed.result != ParseResult::Success)
                break;
        }
        return parsed;
    }

  private:
    ParseResult parse_long_option(const std::string& token)
    {
        const auto equals = token.find('=');
        const auto spelling = token.substr(0, equals);
        auto* argument = find_long_option(arguments_, spelling.substr(2));
        if (!argument)
            throw std::runtime_error("Unknown argument: " + spelling);
        const char* value = equals == std::string::npos ? nullptr : token.c_str() + equals + 1;
        return parse_option(*argument, spelling, value);
    }

    ParseResult parse_short_options(const std::string& token)
    {
        auto* argument = find_short_option(arguments_, short_to_long_, token[1]);
        if (!argument)
            throw std::runtime_error(std::string("Unknown argument: -") + token[1]);

        if (token.size() == 2 || argument->arg_type != ArgType::Flag)
        {
            const char* value = token.size() > 2 ? token.c_str() + 2 : nullptr;
            return parse_option(*argument, token.substr(0, 2), value);
        }

        for (size_t i = 1; i < token.size(); ++i)
        {
            const std::string spelling = std::string("-") + token[i];
            auto* flag = i == 1 ? argument : find_short_option(arguments_, short_to_long_, token[i]);
            if (!flag)
                throw std::runtime_error("Unknown short flag: " + spelling);
            if (flag->arg_type != ArgType::Flag)
                throw std::runtime_error("Only flag arguments can be merged: " + spelling);
            const auto result = parse_option(*flag, spelling);
            if (result != ParseResult::Success)
                return result;
        }
        return ParseResult::Success;
    }

    ParseResult parse_option(ArgumentBase& argument, const std::string& spelling, const char* inline_value = nullptr)
    {
        validate_argument_occurrence(argument);
        const bool is_flag = argument.arg_type == ArgType::Flag;
        const bool is_help = argument.is_helparg;
        const bool is_version = argument.is_versionarg;
        if (is_flag || (is_long_option_token(spelling) && (is_help || is_version)))
        {
            if (inline_value)
                throw std::runtime_error("Flag argument " + spelling + " does not accept a value");
            if (is_help || is_version)
            {
                argument.was_parsed = true;
                return is_help ? ParseResult::HelpRequested : ParseResult::VersionRequested;
            }
            if (!is_presence_flag(argument))
                argument.from_string(format_value(true));
        }
        else
        {
            const std::string value = inline_value ? inline_value : parse_option_argument(argument, spelling);
            if (argument.is_repeatable)
                argument.append_repeatable(value);
            else
                argument.from_string(value);
        }
        argument.was_parsed = true;
        return ParseResult::Success;
    }

    const char* parse_option_argument(const ArgumentBase& argument, const std::string& spelling)
    {
        if (index_ + 1 >= argc_)
            throw std::runtime_error("Argument " + spelling + " requires a value");
        const char* next = argv_[index_ + 1];
        if (std::strcmp(next, "--") == 0 ||
            (!accepts_option_token_as_value(argument.display_type()) &&
             is_registered_option_token(arguments_, short_to_long_, next)))
            throw std::runtime_error("Argument '" + spelling + "' requires a value before '" + next + "'.");
        ++index_;
        return next;
    }

    int argc_;
    char* const* argv_;
    const ArgumentMap& arguments_;
    const ShortOptionMap& short_to_long_;
    int index_ = 1;
};

inline void validate_positional_count(const ArgumentMap& arguments, const std::vector<std::string>& names,
                                      const std::vector<std::string>& values)
{
    if (values.size() > names.size() && (names.empty() || !arguments.at(names.back())->is_variadic))
        throw std::runtime_error("Unexpected positional argument: " + values[names.size()]);
}

inline void parse_positionals(const ArgumentMap& arguments, const std::vector<std::string>& names,
                              const std::vector<std::string>& values)
{
    for (size_t i = 0; i < names.size() && i < values.size(); ++i)
    {
        auto& argument = *arguments.at(names[i]);
        validate_argument_occurrence(argument);
        if (argument.is_variadic)
        {
            for (size_t j = i; j < values.size(); ++j)
                argument.append_repeatable(values[j]);
            argument.was_parsed = true;
            break;
        }
        argument.from_string(values[i]);
        argument.was_parsed = true;
    }
}

inline void validate_required_arguments(const ArgumentMap& arguments)
{
    for (const auto& entry : arguments)
    {
        const auto& argument = *entry.second;
        if (argument.required && !argument.was_parsed)
            throw std::runtime_error("Required argument missing: " + entry.first);
    }
}

}  // namespace detail

#endif  // ARGUMENTS_PARSER_SHARED_DEFINITIONS_INCLUDED

class ArgumentParser
{
    using ParseResult = detail::ParseResult;

    // Implementation detail aliases — not part of the public API
    using ArgumentBase = detail::ArgumentBase;
    template <typename T, typename U = void>
    using Argument = detail::Argument<T, U>;
    template <typename T>
    using TypeName = detail::TypeName<T>;

  public:
    ArgumentParser(const std::string& program_name, const std::string& description)
        : program_name_(program_name), description_(description)
    {
    }
    ArgumentParser(const std::string& description = "") : description_(description) {}

    template <typename T>
    void add_argument(const char short_opt, const std::string& long_opt, ArgType type, const std::string& help,
                      const Expected<T>& expected = Expected<T>(), bool required = false, bool is_help_option = false,
                      bool is_repeatable = false)
    {
        std::unique_ptr<ArgumentBase> argument(new Argument<T>(expected.get()));
        register_argument(std::move(argument), short_opt, long_opt, type, help, expected, required, is_help_option,
                          is_repeatable);
    }

    template <typename T, typename U>
    void add_argument(const char short_opt, const std::string& long_opt, ArgType type, const std::string& help,
                      const Expected<T>& expected = Expected<T>(), const U& constraint = U(), bool required = false)
    {
        detail::ArgumentConstraintValidator::validate(constraint);
        if (expected.has_value() && !constraint.check(expected.get()))
        {
            throw std::runtime_error("Invalid default value '" + detail::format_value(expected.get()) +
                                     "' for argument '--" + long_opt + "': expected " + detail::TypeName<T>::name() +
                                     " " + detail::format_constraint(constraint.desc()) + ".");
        }
        std::unique_ptr<ArgumentBase> argument(new Argument<T, U>(expected.get(), constraint));
        register_argument(std::move(argument), short_opt, long_opt, type, help + constraint.desc(), expected,
                          required);
    }

    template <typename T>
    void add_positional(const std::string& long_opt, const std::string& help, bool required = false)
    {
        add_argument<T>('\0', long_opt, ArgType::Positional, help, Expected<T>(), required);
    }

    // Variadic positional: absorbs all remaining positional values into a vector<T>.
    // Must be registered last; only one variadic positional is allowed.
    template <typename T>
    void add_positional_variadic(const std::string& long_opt, const std::string& help, bool required = false)
    {
        for (const auto& name : positionals_)
        {
            if (arguments_.count(name) && arguments_.at(name)->is_variadic)
                throw std::runtime_error("Only one variadic positional is allowed; '" + name +
                                         "' is already variadic.");
        }
        add_argument<std::vector<T>>('\0', long_opt, ArgType::Positional, help, Expected<std::vector<T>>(), required,
                                     false, true);
        arguments_[long_opt]->is_variadic = true;
    }

    template <typename T>
    void add_required(const char short_opt, const std::string& long_opt, const std::string& help)
    {
        add_argument<T>(short_opt, long_opt, ArgType::Option, help, Expected<T>(), true);
    }

    template <typename T>
    void add_required(const std::string& long_opt, const std::string& help)
    {
        add_argument<T>('\0', long_opt, ArgType::Option, help, Expected<T>(), true);
    }

    template <typename T>
    void add_optional(const char short_opt, const std::string& long_opt, const std::string& help,
                      const Expected<T>& expected)
    {
        add_argument<T>(short_opt, long_opt, ArgType::Option, help, expected);
    }

    template <typename T>
    void add_optional(const char short_opt, const std::string& long_opt, const std::string& help)
    {
        add_argument<T>(short_opt, long_opt, ArgType::Option, help, Expected<T>());
    }

    template <typename T>
    void add_optional(const std::string& long_opt, const std::string& help, const Expected<T>& expected)
    {
        add_argument<T>('\0', long_opt, ArgType::Option, help, expected);
    }

    template <typename T>
    void add_optional(const std::string& long_opt, const std::string& help)
    {
        add_argument<T>('\0', long_opt, ArgType::Option, help, Expected<T>());
    }

    template <typename T, typename U>
    void add_optional(const char short_opt, const std::string& long_opt, const std::string& help,
                      const Expected<T>& expected, const U& constraint)
    {
        add_argument<T, U>(short_opt, long_opt, ArgType::Option, help, expected, constraint);
    }

    template <typename T, typename U>
    void add_optional(const std::string& long_opt, const std::string& help, const Expected<T>& expected,
                      const U& constraint)
    {
        add_argument<T, U>('\0', long_opt, ArgType::Option, help, expected, constraint);
    }

    void add_flag(const char short_opt, const std::string& long_opt, const std::string& help)
    {
        add_argument<bool>(short_opt, long_opt, ArgType::Flag, help, Expected<bool>());
    }

    void add_flag(const std::string& long_opt, const std::string& help)
    {
        add_argument<bool>('\0', long_opt, ArgType::Flag, help, Expected<bool>());
    }

    template <typename T>
    void add_repeatable(const char short_opt, const std::string& long_opt, const std::string& help,
                        bool required = false)
    {
        add_argument<std::vector<T>>(short_opt, long_opt, ArgType::Option, help, Expected<std::vector<T>>(), required,
                                     false, true);
    }

    template <typename T>
    void add_repeatable(const std::string& long_opt, const std::string& help, bool required = false)
    {
        add_argument<std::vector<T>>('\0', long_opt, ArgType::Option, help, Expected<std::vector<T>>(), required,
                                     false, true);
    }

    void add_help(char short_opt = 'h', const std::string& long_opt = "help",
                  const std::string& help = "Show help message")
    {
        add_argument<bool>(short_opt, long_opt, ArgType::Flag, help, Expected<bool>(), false, true);
    }

    void add_version(char short_opt = 'V', const std::string& long_opt = "version",
                     const std::string& help = "Show version information")
    {
        add_flag(short_opt, long_opt, help);
        arguments_.at(long_opt)->is_versionarg = true;
    }

    bool was_set(const std::string& name) const
    {
        auto it = arguments_.find(name);
        return it != arguments_.end() && it->second->was_parsed;
    }

    bool was_set(const char short_opt) const
    {
        auto it = short_to_long_.find(short_opt);
        if (it == short_to_long_.end())
        {
            return false;
        }
        return was_set(it->second);
    }

    template <typename T>
    T get(const std::string& name) const
    {
        return detail::get_argument_value<T>(arguments_, short_to_long_, name);
    }

    template <typename T>
    T get(const char short_opt) const
    {
        return detail::get_argument_value<T>(arguments_, short_to_long_, short_opt);
    }

    /// Parses command-line arguments.
    ///
    /// Returns true when normal parsing succeeds. Returns false after help or
    /// version output has been handled. Invalid arguments throw an exception.
#if __cplusplus >= 201703L || (defined(_MSVC_LANG) && _MSVC_LANG >= 201703L)
    [[nodiscard]]
#endif
    bool parse_args(int argc, char* const argv[])
    {
        switch (parse_command_line(argc, argv))
        {
            case ParseResult::Success:
                return true;

            case ParseResult::HelpRequested:
                print_help();
                return false;

            case ParseResult::VersionRequested:
                print_version();
                return false;
        }

        throw std::logic_error("Unhandled parse result");
    }

  private:
    ParseResult parse_command_line(int argc, char* const argv[])
    {
        detail::validate_argv(argc, argv);
        if (program_name_.empty())
            program_name_ = argv[0];

        for (auto& pair : arguments_)
            pair.second->reset();

        if (argc < 2 && !has_required_arguments() && has_help_option())
            return ParseResult::HelpRequested;

        const auto parsed = detail::OptionParser(argc, argv, arguments_, short_to_long_).parse();
        if (parsed.result != ParseResult::Success)
            return parsed.result;

        detail::validate_positional_count(arguments_, positionals_, parsed.positional_values);
        detail::parse_positionals(arguments_, positionals_, parsed.positional_values);
        detail::validate_required_arguments(arguments_);
        return ParseResult::Success;
    }

  public:
    void print_help(std::ostream& out = std::cout) const
    {
        detail::StreamStateGuard stream_state(out);
        out << program_name_ << ": " << description_ << "\n";
        if (!version_.empty())
            out << "Version: " << version_ << "\n";
        out << "Usage: " << program_name_ << " [options]";
        for (const auto& name : positionals_)
        {
            const bool variadic = arguments_.count(name) && arguments_.at(name)->is_variadic;
            const bool required = arguments_.at(name)->required;
            out << (required ? " <" : " [") << name << (variadic ? "..." : "")
                      << (required ? ">" : "]");
        }
        out << "\n\n";
        print_argument_sections(out);
        if (!note_.empty())
        {
            out << note_ << "\n\n";
        }
    }

    void print_version(std::ostream& out = std::cout) const
    {
        detail::StreamStateGuard stream_state(out);
        out << program_name_ << " " << version_ << "\n";
    }

    bool exists(const std::string& name) const { return arguments_.find(name) != arguments_.end(); }

    bool exists(const char short_opt) const
    {
        if (short_opt == '\0')
        {
            return false;
        }
        return short_to_long_.find(short_opt) != short_to_long_.end();
    }

    void set_program_name(const std::string& name) { program_name_ = name; }

    std::string get_program_name() const { return program_name_; }

    void set_description(const std::string& description) { description_ = description; }

    std::string get_description() const { return description_; }

    void set_version(const std::string& version) { version_ = version; }

    std::string get_version() const { return version_; }

    bool deprecate(const std::string& long_opt)
    {
        auto it = arguments_.find(long_opt);
        if (it != arguments_.end())
        {
            detail::deprecate_argument(*it->second, positionals_);
            return true;
        }
        return false;
    }

    bool deprecate(char short_opt)
    {
        auto it = short_to_long_.find(short_opt);
        if (it == short_to_long_.end())
            return false;
        return deprecate(it->second);
    }

    bool is_deprecated() const
    {
        for (const auto& pair : arguments_)
        {
            if (pair.second->deprecated)
                return true;
        }
        return false;
    }

    void footnote(const std::string& note) { note_ = note; }

  private:
    bool has_required_arguments() const
    {
        for (const auto& pair : arguments_)
        {
            if (pair.second->required)
            {
                return true;
            }
        }
        return false;
    }

    bool has_help_option() const
    {
        for (const auto& pair : arguments_)
        {
            if (pair.second->is_helparg)
                return true;
        }
        return false;
    }

    // Single-pass help printer: emits Required section then Optional section
    void print_argument_sections(std::ostream& out) const
    {
        const auto display_order = detail::argument_display_order(arguments_, order_);

        // Compute column widths across all non-positional arguments (one pass)
        size_t opt_w = 0, type_w = 0;
        for (const auto& name : display_order)
        {
            const ArgumentBase* arg = arguments_.at(name).get();
            if (detail::is_positional_type(arg->arg_type))
                continue;
            opt_w = std::max(opt_w, arg->long_opt.length());
            std::string type_label = arg->label_type();
            type_w = std::max(type_w, type_label.length());
        }

        // Emit each section using the pre-built display_order
        for (int pass = 0; pass < 2; ++pass)
        {
            bool show_required = (pass == 0);
            const char* section_title = show_required ? "Required arguments" : "Optional arguments";

            // Check if this section has any entries
            bool has_any = false;
            for (const auto& name : display_order)
            {
                const ArgumentBase* arg = arguments_.at(name).get();
                if (!detail::is_positional_type(arg->arg_type) && arg->required == show_required)
                {
                    has_any = true;
                    break;
                }
            }
            if (!has_any)
            {
                continue;
            }

            out << section_title << ":\n";
            for (const auto& name : display_order)
            {
                const ArgumentBase* arg = arguments_.at(name).get();
                if (detail::is_positional_type(arg->arg_type) || arg->required != show_required)
                    continue;

                out << "  ";
                if (arg->short_opt != '\0')
                    out << "-" << arg->short_opt << ", ";
                else
                    out << "    ";

                out << "--" << std::setw(detail::stream_width(opt_w)) << std::left << arg->long_opt << "    ";
                out << std::setw(detail::stream_width(type_w)) << std::left << arg->label_type() << "    ";

                detail::print_argument_description(out, *arg);

                out << "\n";
            }
            out << "\n";
        }

        if (!positionals_.empty())
        {
            size_t name_width = 0;
            size_t type_width = 0;
            for (const auto& name : positionals_)
            {
                const ArgumentBase* argument = arguments_.at(name).get();
                name_width = std::max(name_width, name.length() + (argument->is_variadic ? 3U : 0U));
                type_width = std::max(type_width, argument->display_type().length());
            }

            out << "Positional arguments:\n";
            for (const auto& name : positionals_)
            {
                const ArgumentBase* argument = arguments_.at(name).get();
                const std::string display_name = name + (argument->is_variadic ? "..." : "");
                out << "  " << std::setw(detail::stream_width(name_width)) << std::left << display_name << "    "
                    << std::setw(detail::stream_width(type_width)) << std::left << argument->display_type() << "    ";
                detail::print_argument_description(out, *argument);
                out << "\n";
            }
            out << "\n";
        }
    }

    template <typename T>
    void register_argument(std::unique_ptr<ArgumentBase> arg, const char short_opt, const std::string& long_opt,
                           ArgType type, const std::string& help, const Expected<T>& expected, bool required = false,
                           bool is_help_option = false, bool is_repeatable = false)
    {
        detail::validate_argument_format(short_opt, long_opt, type);
        detail::validate_short_option_compatibility(short_opt, long_opt, type);
        detail::validate_argument_availability(arguments_, short_to_long_, short_opt, long_opt);
        if (type == ArgType::Flag && required)
            throw std::runtime_error("Flag argument '--" + long_opt + "' cannot be required.");

        const bool is_positional = detail::is_positional_type(type);
        if (is_positional)
            detail::validate_positional_order(arguments_, positionals_, long_opt, required);

        detail::validate_argument_type<T>(*arg, long_opt, type, is_repeatable);

        arg->short_opt = short_opt;
        arg->long_opt = long_opt;
        arg->help = help;
        arg->arg_type = type;
        arg->required = required;
        arg->has_default = expected.has_value();
        arg->was_parsed = false;
        arg->is_helparg = is_help_option;
        arg->is_repeatable = is_repeatable;
        detail::insert_argument(arguments_, short_to_long_, order_, positionals_, std::move(arg));
    }

    std::string program_name_;
    std::string description_;
    std::string version_;
    std::string note_;
    std::unordered_map<std::string, std::unique_ptr<ArgumentBase>> arguments_;
    std::unordered_map<char, std::string> short_to_long_;  // short opt -> long opt index
    std::vector<std::string> order_;
    std::vector<std::string> positionals_;
};
