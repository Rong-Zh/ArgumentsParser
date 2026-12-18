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

#ifndef ARGUMENTS_PARSER_CORE_INCLUDED
#define ARGUMENTS_PARSER_CORE_INCLUDED

// Keep the shared definitions identical in both standalone headers.

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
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

namespace detail
{

class StreamFormatGuard
{
  public:
    explicit StreamFormatGuard(std::ios& stream)
        : stream_(stream), flags_(stream.flags()), precision_(stream.precision()), width_(stream.width()),
          fill_(stream.fill())
    {
        stream_.width(0);
        stream_.fill(' ');
    }

    ~StreamFormatGuard()
    {
        stream_.flags(flags_);
        stream_.precision(precision_);
        stream_.width(width_);
        stream_.fill(fill_);
    }

  private:
    StreamFormatGuard(const StreamFormatGuard&);
    StreamFormatGuard& operator=(const StreamFormatGuard&);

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

inline bool is_long_option_token(const std::string& arg)
{
    return arg.size() >= 2 && arg[0] == '-' && arg[1] == '-';
}

inline bool is_digit_or_decimal_point(char character)
{
    return std::isdigit(static_cast<unsigned char>(character)) || character == '.';
}

inline bool is_short_option_token(const std::string& arg)
{
    // A digit or decimal point after '-' starts a value token.
    return arg.size() >= 2 && arg[0] == '-' && arg[1] != '-' && !is_digit_or_decimal_point(arg[1]);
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

template <typename T>
typename std::enable_if<!is_appendable<T>::value && !std::is_floating_point<T>::value, std::string>::type
format_value(const T& value)
{
    return std::to_string(value);
}

template <typename T>
typename std::enable_if<std::is_floating_point<T>::value, std::string>::type format_value(const T& value)
{
    std::ostringstream output;
    output.imbue(std::locale::classic());
    output << std::setprecision(std::numeric_limits<T>::max_digits10) << value;
    return output.str();
}

template <>
inline std::string format_value(const std::string& value)
{
    return value;
}

template <>
inline std::string format_value<char>(const char& value)
{
    const auto byte = static_cast<unsigned char>(value);
    if (byte >= 0x20 && byte < 0x7f)
        return std::string(1, value);

    // Keep control bytes and incomplete UTF-8 sequences out of help and diagnostics.
    constexpr char hex[] = "0123456789ABCDEF";
    return std::string("\\x") + hex[byte >> 4] + hex[byte & 0x0f];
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
typename std::enable_if<is_appendable<T>::value, std::string>::type format_value(const T& values)
{
    std::string result;
    for (auto it = values.begin(); it != values.end(); ++it)
    {
        if (it != values.begin())
            result += ",";
        result += format_value(*it);
    }
    return result;
}

template <typename T, bool = is_appendable<T>::value>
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
struct TypeName<T, true>
{
    static std::string name() { return TypeName<typename T::value_type>::name() + "[]"; }
};

// CLI labels describe the element sequence. A get<T>() mismatch needs the concrete container.
enum class TypeFormat
{
    CommandLine,
    Cpp
};

template <typename T>
struct CppTypeName : TypeName<T>
{
};

template <typename T, typename Allocator>
struct CppTypeName<std::vector<T, Allocator>>
{
    static std::string name() { return "std::vector<" + CppTypeName<T>::name() + ">"; }
};

template <typename T, typename Allocator>
struct CppTypeName<std::deque<T, Allocator>>
{
    static std::string name() { return "std::deque<" + CppTypeName<T>::name() + ">"; }
};

template <typename T, typename Allocator>
struct CppTypeName<std::list<T, Allocator>>
{
    static std::string name() { return "std::list<" + CppTypeName<T>::name() + ">"; }
};

template <typename T>
typename std::enable_if<!std::is_floating_point<T>::value, bool>::type
underflow_value(const std::string&, const T&)
{
    return false;
}

inline bool underflow_value(const std::string& text, long double value)
{
    if (value != 0.0L)
        return false;

    const auto exponent = text.find_first_of("eE");
    const auto significand_end = exponent == std::string::npos ? text.size() : exponent;
    const auto nonzero_digit = text.find_first_of("123456789");
    return nonzero_digit < significand_end;
}

template <typename T>
typename std::enable_if<!is_appendable<T>::value, T>::type parse_value(const std::string& str)
{
    std::istringstream input(str);
    if (std::is_arithmetic<T>::value)
        input.imbue(std::locale::classic());
    input.exceptions(std::ios::badbit);

    if (std::is_unsigned<T>::value && (input >> std::ws).peek() == '-')
        throw std::runtime_error("Failed to parse negative string " + str + " as " + TypeName<T>::name());

    T value;
    if ((input >> value) && (input >> std::ws).eof() && !detail::underflow_value(str, value))
        return value;

    throw std::runtime_error("Failed to parse string " + str + " as type " + TypeName<T>::name());
}

template <>
inline char parse_value<char>(const std::string& str)
{
    if (str.size() != 1)
        throw std::runtime_error("Expected a single byte.");
    return str.front();
}

// Extract as integers because streams read signed and unsigned char as characters.
template <>
inline signed char parse_value<signed char>(const std::string& str)
{
    const int value = parse_value<int>(str);
    if (value < (std::numeric_limits<signed char>::min)() || value > (std::numeric_limits<signed char>::max)())
        throw std::runtime_error("Value out of range for " + TypeName<signed char>::name());
    return static_cast<signed char>(value);
}

template <>
inline unsigned char parse_value<unsigned char>(const std::string& str)
{
    const auto value = parse_value<unsigned int>(str);
    if (value > (std::numeric_limits<unsigned char>::max)())
        throw std::runtime_error("Value out of range for " + TypeName<unsigned char>::name());
    return static_cast<unsigned char>(value);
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

template <typename T>
typename std::enable_if<is_appendable<T>::value, T>::type parse_value(const std::string& str)
{
    return T{parse_value<typename T::value_type>(str)};
}

template <typename T>
typename std::enable_if<std::is_constructible<T, const char*>::value, T>::type
parse_value(const char* str)
{
    if (!str)
        throw std::runtime_error("Cannot parse a null string.");
    return T(str);
}

template <>
inline bool parse_value<bool>(const char* str)
{
    return parse_value<bool>(parse_value<std::string>(str));
}

// Check the source before conversion. In particular, converting an out-of-range
// floating-point value to an integer is undefined, even for a temporary.
template <typename T, typename U>
typename std::enable_if<std::is_integral<T>::value && std::is_integral<U>::value, bool>::type
is_representable(U value)
{
    if (std::is_signed<U>::value && static_cast<std::intmax_t>(value) < 0)
        return std::is_signed<T>::value &&
               static_cast<std::intmax_t>(value) >= static_cast<std::intmax_t>(std::numeric_limits<T>::lowest());
    return static_cast<std::uintmax_t>(value) <= static_cast<std::uintmax_t>((std::numeric_limits<T>::max)());
}

template <typename T, typename U>
typename std::enable_if<std::is_integral<T>::value && std::is_floating_point<U>::value, bool>::type
is_representable(U value)
{
    // The exclusive power-of-two bound stays exact even if max() rounds up as a float.
    const auto limit = std::ldexp(1.0L, std::numeric_limits<T>::digits);
    return std::isfinite(value) && std::trunc(value) == value &&
           value >= static_cast<long double>(std::numeric_limits<T>::lowest()) && value < limit;
}

template <typename T, typename U>
typename std::enable_if<std::is_floating_point<T>::value && std::is_integral<U>::value, bool>::type
is_representable(U value)
{
    const auto converted = static_cast<T>(value);
    return is_representable<U>(converted) && static_cast<U>(converted) == value;
}

template <typename T, typename U>
typename std::enable_if<std::is_floating_point<T>::value && std::is_floating_point<U>::value, bool>::type
is_representable(U value)
{
    return std::isfinite(value) && std::fabs(value) <= (std::numeric_limits<T>::max)() &&
           static_cast<U>(static_cast<T>(value)) == value;
}

template <typename T, typename U>
T numeric_default(U value)
{
    if (!is_representable<T>(value))
        throw std::runtime_error("Default value '" + format_value(value) + "' cannot be represented exactly as " +
                                 TypeName<T>::name() + ".");
    return static_cast<T>(value);
}

struct ConstraintValidator;

}  // namespace detail

template <typename T>
class Range
{
    friend struct detail::ConstraintValidator;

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

    std::string desc() const { return " Range: " + bounds(); }

  private:
    friend std::string format_constraint(const Range& range) { return "in range " + range.bounds(); }

    std::string bounds() const
    {
        const char* left = (type == BoundType::Closed || type == BoundType::RightOpen) ? "[" : "(";
        const char* right = (type == BoundType::Closed || type == BoundType::LeftOpen) ? "]" : ")";
        return left + detail::format_value(min_value) + ", " + detail::format_value(max_value) + right;
    }
};

template <typename T>
struct Choices
{
    std::vector<T> values;
    bool check(const T& v) const { return std::find(values.begin(), values.end(), v) != values.end(); }

    std::string desc() const { return " Choices: " + options(); }

  private:
    friend std::string format_constraint(const Choices& choices) { return "one of " + choices.options(); }

    std::string options() const
    {
        std::string result = "{";
        for (size_t i = 0; i < values.size(); ++i)
        {
            if (i)
                result += ", ";
            result += detail::format_value(values[i]);
        }
        return result + "}";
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
    template <typename U = T, typename std::enable_if<!std::is_arithmetic<U>::value, int>::type = 0>
    Expected(const T& v) : is_explicit(true), value(v)
    {
    }

    template <typename U, typename std::enable_if<std::is_arithmetic<T>::value &&
                                                     std::is_arithmetic<U>::value, int>::type = 0>
    Expected(U v) : is_explicit(true), value(detail::numeric_default<T>(v))
    {
    }

    template <typename Text,
              typename std::enable_if<std::is_convertible<const Text&, const char*>::value &&
                                          std::is_constructible<T, const char*>::value, int>::type = 0>
    Expected(const Text& text) : is_explicit(true), value(detail::parse_value<T>(static_cast<const char*>(text)))
    {
    }

    bool has_value() const { return is_explicit; }
    T get() const { return value; }
};

namespace detail
{

template <typename Constraint>
std::string format_constraint(const Constraint& constraint)
{
    const std::string description = constraint.desc();
    const auto first = description.find_first_not_of(' ');
    return "satisfying " + (first == std::string::npos ? std::string() : description.substr(first));
}

struct ConstraintValidator
{
    template <typename Value, typename Constraint>
    static void validate(const Constraint&)
    {
    }

    template <typename Value, typename T>
    static void validate(const Range<T>& range)
    {
        static_assert(std::is_same<Value, T>::value, "Range element type must match the argument type.");
        if (!(range.min_value <= range.max_value) ||
            (range.type != BoundType::Closed && !(range.min_value < range.max_value)))
            throw std::runtime_error("Range constraint has empty or reversed bounds.");
        validate_finite_values(range, std::is_floating_point<T>{});
        if (range.type == BoundType::Open && !has_interior_value(range.min_value, range.max_value))
            throw std::runtime_error("Open range constraint has no representable value.");
    }

    template <typename Value, typename T>
    static void validate(const Choices<T>& choices)
    {
        static_assert(std::is_same<Value, T>::value, "Choices element type must match the argument type.");
        if (choices.values.empty())
            throw std::runtime_error("Choices constraint must contain at least one value.");
        validate_finite_values(choices, std::is_floating_point<T>{});
    }

  private:
    template <typename Constraint>
    static void validate_finite_values(const Constraint&, std::false_type)
    {
    }

    template <typename T>
    static void validate_finite_values(const Range<T>& range, std::true_type)
    {
        if ((std::isfinite(range.min_value) && std::isfinite(range.max_value)) ||
            range.check(std::numeric_limits<T>::lowest()) || range.check((std::numeric_limits<T>::max)()))
            return;
        throw std::runtime_error("Range constraint has no finite value.");
    }

    template <typename T>
    static void validate_finite_values(const Choices<T>& choices, std::true_type)
    {
        for (const auto value : choices.values)
        {
            if (!std::isfinite(value))
                throw std::runtime_error("Choices constraint must contain only finite values.");
        }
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
    bool is_help_option = false;
    bool is_version_option = false;
    bool is_repeatable = false;

    virtual void from_string(const std::string& value) = 0;
    virtual void append_repeatable(const std::string& value) = 0;
    virtual std::string type_name(TypeFormat format = TypeFormat::CommandLine) const = 0;
    virtual void reset() = 0;
    virtual std::string default_value() const = 0;
};

inline bool is_presence_flag(const ArgumentBase& argument);

template <typename T>
class TypedArgument : public ArgumentBase
{
  public:
    explicit TypedArgument(const T& initial) : value(initial), initial_value(initial) {}

    void from_string(const std::string& str) override { value = parse<T>(str); }

    void append_repeatable(const std::string& str) override { append_value<T>(str); }

    const T& get_value() const { return value; }

    std::string default_value() const override { return format_value(initial_value); }

    std::string type_name(TypeFormat format) const override
    {
        return format == TypeFormat::Cpp ? CppTypeName<T>::name() : TypeName<T>::name();
    }

    void reset() override
    {
        value = initial_value;
        this->was_parsed = false;
    }

  protected:
    T value;

    template <typename U>
    U parse(const std::string& str) const
    {
        try
        {
            return parse_value<U>(str);
        }
        catch (const std::bad_alloc&)
        {
            throw;
        }
        catch (const std::exception&)
        {
            throw argument_parse_error(str);
        }
    }

    std::runtime_error argument_parse_error(const std::string& input,
                                           const std::string& constraint = {}) const
    {
        std::string expected = TypeName<T>::name();
        if (!constraint.empty())
            expected += " " + constraint;
        return std::runtime_error("Invalid value '" + input + "' for argument '" +
                                  format_argument_name(this->arg_type, this->long_opt) +
                                  "': expected " + expected + ".");
    }

  private:
    const T initial_value;

    template <typename Q>
    typename std::enable_if<is_appendable<Q>::value, void>::type append_value(const std::string& str)
    {
        value.push_back(parse<typename Q::value_type>(str));
    }

    template <typename Q>
    typename std::enable_if<!is_appendable<Q>::value, void>::type append_value(const std::string&)
    {
        throw std::logic_error("Cannot append to a scalar argument.");
    }
};

template <>
inline const bool& TypedArgument<bool>::get_value() const
{
    return was_parsed && is_presence_flag(*this) ? was_parsed : value;
}

template <typename T, typename U = void>
class Argument : public TypedArgument<T>
{
  public:
    Argument(const T& initial, const U& constraint) : TypedArgument<T>(initial)
    {
        // Constraints may support assignment without a copy constructor.
        constraint_ = constraint;
    }

    void from_string(const std::string& str) override
    {
        T candidate = this->template parse<T>(str);
        if (!constraint_.check(candidate))
            throw this->argument_parse_error(str, format_constraint(constraint_));
        this->value = std::move(candidate);
    }

  private:
    U constraint_;
};

template <typename T>
class Argument<T, void> : public TypedArgument<T>
{
  public:
    explicit Argument(const T& initial) : TypedArgument<T>(initial) {}
};

inline bool is_presence_flag(const ArgumentBase& argument)
{
    return argument.arg_type == ArgType::Flag && !argument.is_help_option && !argument.is_version_option &&
           typeid(argument) == typeid(Argument<bool>);
}

enum class NameKind
{
    LongOption,
    Positional,
    Command
};

// Consume one UTF-8 scalar, or one invalid byte. NUL is invalid in a name.
inline std::uint32_t decode_utf8(const std::string& text, std::size_t& index)
{
    const auto lead = static_cast<unsigned char>(text[index++]);
    if (lead < 0x80)
        return lead;
    if (lead < 0xc2 || lead > 0xf4)
        return 0;

    const unsigned width = lead < 0xe0 ? 2 : lead < 0xf0 ? 3 : 4;
    if (width - 1 > text.size() - index)
        return 0;

    std::uint32_t code = lead & (0x7f >> width);
    for (unsigned offset = 0; offset < width - 1; ++offset)
    {
        const auto byte = static_cast<unsigned char>(text[index + offset]);
        if ((byte & 0xc0) != 0x80)
            return 0;
        code = (code << 6) | (byte & 0x3f);
    }
    constexpr std::uint32_t minimum[] = {0x80, 0x800, 0x10000};
    if (code < minimum[width - 2] || code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff))
        return 0;

    index += width - 1;
    return code;
}

inline std::string short_option_spelling(const std::string& token, std::size_t offset)
{
    auto end = offset;
    const auto code = decode_utf8(token, end);
    if (code < 0x20 || (code >= 0x7f && code <= 0x9f))
        return "-" + format_value(token[offset]);
    return "-" + token.substr(offset, end - offset);
}

inline void validate_argument_name(const std::string& name, NameKind kind)
{
    const bool command = kind == NameKind::Command;
    if (name.empty())
        throw std::runtime_error(command ? "Command name cannot be empty." : "Long option cannot be empty.");

    const char* invalid_name = command ? "Invalid command name." : "Invalid long option name.";
    if (name.front() == '-')
        throw std::runtime_error(invalid_name);

    std::size_t length = 0;
    for (std::size_t index = 0; index < name.size(); ++length)
    {
        const auto code = decode_utf8(name, index);
        if (code <= ' ' || code == '=' || (code >= 0x7f && code <= 0x9f))
            throw std::runtime_error(invalid_name);
    }

    if (length == 1 && kind == NameKind::LongOption)
        throw std::runtime_error("Long option names must contain at least two characters.");
}

inline void validate_argument_format(char short_opt, const std::string& long_opt, ArgType type)
{
    validate_argument_name(long_opt, is_positional_type(type) ? NameKind::Positional : NameKind::LongOption);

    if (short_opt == '\0')
        return;

    const auto character = static_cast<unsigned char>(short_opt);
    if (short_opt == '-' || short_opt == '=' || character <= ' ' || character >= 0x7f)
        throw std::runtime_error("Invalid short option name.");
    if (is_positional_type(type))
        throw std::runtime_error("Positional argument '" + long_opt + "' cannot have a short option.");
    if (is_digit_or_decimal_point(short_opt))
        throw std::runtime_error("Short option '-" + std::string(1, short_opt) + "' conflicts with numeric values.");
}

class ArgumentRegistry
{
  public:
    template <typename T>
    void register_argument(const char short_opt, const std::string& long_opt, ArgType type, const std::string& help,
                           const Expected<T>& expected, bool required, bool is_help_option, bool is_repeatable)
    {
        if (is_help_option && type != ArgType::Flag)
            throw std::runtime_error("Help option '--" + long_opt + "' must be a flag.");
        if (is_repeatable && !is_appendable<T>::value)
            throw std::runtime_error("Repeatable argument '" + long_opt + "' must use a sequence type.");

        std::unique_ptr<ArgumentBase> argument(new Argument<T>(expected.get()));
        argument->is_help_option = is_help_option;
        argument->is_repeatable = is_repeatable;
        insert_argument(std::move(argument), short_opt, long_opt, type, help, expected.has_value(), required);
    }

    template <typename T, typename U>
    void register_argument(const char short_opt, const std::string& long_opt, ArgType type, const std::string& help,
                           const Expected<T>& expected, const U& constraint, bool required)
    {
        detail::ConstraintValidator::validate<T>(constraint);
        const auto initial = expected.get();
        if (expected.has_value() && !constraint.check(initial))
        {
            throw std::runtime_error("Invalid default value '" + format_value(initial) + "' for argument '" +
                                     format_argument_name(type, long_opt) + "': expected " + TypeName<T>::name() +
                                     " " + format_constraint(constraint) + ".");
        }
        std::unique_ptr<ArgumentBase> argument(new Argument<T, U>(initial, constraint));
        insert_argument(std::move(argument), short_opt, long_opt, type, help + constraint.desc(),
                        expected.has_value(), required);
    }

    void register_version(char short_opt, const std::string& long_opt, const std::string& help)
    {
        std::unique_ptr<ArgumentBase> argument(new Argument<bool>(false));
        argument->is_version_option = true;
        insert_argument(std::move(argument), short_opt, long_opt, ArgType::Flag, help, false, false);
    }

    const std::vector<ArgumentBase*>& order() const { return order_; }
    const std::vector<ArgumentBase*>& positionals() const { return positionals_; }

    ArgumentBase* find_long_option(const std::string& name) const
    {
        auto* argument = find(name);
        return argument && !is_positional_type(argument->arg_type) ? argument : nullptr;
    }

    ArgumentBase* find_short_option(char name) const
    {
        const auto it = short_options_.find(name);
        return it == short_options_.end() ? nullptr : it->second;
    }

    bool exists(const std::string& name) const { return find(name) != nullptr; }
    bool exists(char alias) const { return find_short_option(alias) != nullptr; }

    bool was_set(const std::string& name) const
    {
        const auto* argument = find(name);
        return argument && argument->was_parsed;
    }

    bool was_set(char alias) const
    {
        const auto* argument = find_short_option(alias);
        return argument && argument->was_parsed;
    }

    template <typename T>
    T get(const std::string& name) const
    {
        auto* argument = find(name);
        if (!argument && name.size() == 1)
            return get<T>(name.front());
        const auto type = argument ? argument->arg_type : ArgType::Option;
        return get_argument_value<T>(argument, format_argument_name(type, name));
    }

    template <typename T>
    T get(char alias) const
    {
        return get_argument_value<T>(find_short_option(alias), std::string("-") + alias);
    }

    bool deprecate(const std::string& name) { return deprecate_argument(find(name)); }
    bool deprecate(char alias) { return deprecate_argument(find_short_option(alias)); }

    bool has_required_arguments() const
    {
        return std::any_of(order_.begin(), order_.end(), [](const ArgumentBase* arg) { return arg->required; });
    }

    bool has_help_option() const
    {
        return std::any_of(order_.begin(), order_.end(), [](const ArgumentBase* arg) {
            return arg->is_help_option && !arg->deprecated;
        });
    }

  private:
    ArgumentBase* find(const std::string& name) const
    {
        const auto it = arguments_.find(name);
        return it == arguments_.end() ? nullptr : it->second.get();
    }

    bool deprecate_argument(ArgumentBase* argument)
    {
        if (!argument)
            return false;
        if (argument->required)
        {
            const auto name = format_argument_name(argument->arg_type, argument->long_opt);
            throw std::runtime_error("Required argument '" + name + "' cannot be deprecated.");
        }
        if (is_positional_type(argument->arg_type) && positionals_.back() != argument)
            throw std::runtime_error("Only the final positional argument can be deprecated.");
        argument->deprecated = true;
        return true;
    }

    template <typename T>
    static T get_argument_value(const ArgumentBase* argument, const std::string& key)
    {
        if (!argument)
            throw std::runtime_error("Argument not found: " + key);
        using ValueType = typename std::remove_cv<T>::type;
        const auto* typed = dynamic_cast<const TypedArgument<ValueType>*>(argument);
        if (!typed)
        {
            const auto types = "expected " + CppTypeName<ValueType>::name() +
                               ", got " + argument->type_name(TypeFormat::Cpp);
            if (is_positional_type(argument->arg_type))
                throw std::runtime_error("Type mismatch for positional argument '" + key + "': " + types + ".");
            throw std::runtime_error("Argument type mismatch: " + key + ", " + types);
        }

        return typed->get_value();
    }

    void validate_positional_order(const std::string& name, bool required) const
    {
        if (positionals_.empty())
            return;
        const auto& previous = *positionals_.back();
        if (required && !previous.required)
            throw std::runtime_error("Required positional argument '" + name +
                                     "' cannot follow optional positional argument '" + previous.long_opt + "'.");
        if (previous.is_repeatable)
            throw std::runtime_error("Cannot register positional argument '" + name +
                                     "' after variadic positional argument '" + previous.long_opt + "'.");
        if (previous.deprecated)
            throw std::runtime_error("Cannot register positional argument '" + name +
                                     "' after deprecated positional argument '" + previous.long_opt + "'.");
    }

    void insert_argument(std::unique_ptr<ArgumentBase> argument, char short_opt, const std::string& long_opt,
                         ArgType type, const std::string& help, bool has_default, bool required)
    {
        validate_argument_format(short_opt, long_opt, type);
        if (exists(short_opt))
            throw std::runtime_error("Short option '" + std::string(1, short_opt) + "' already exists.");
        if (exists(long_opt))
            throw std::runtime_error("Long option '" + long_opt + "' already exists.");
        if (type == ArgType::Flag && required)
            throw std::runtime_error("Flag argument '--" + long_opt + "' cannot be required.");
        if (type == ArgType::Flag && !dynamic_cast<TypedArgument<bool>*>(argument.get()))
            throw std::runtime_error("Flag argument '--" + long_opt + "' must use bool.");
        if (is_positional_type(type))
            validate_positional_order(long_opt, required);

        argument->short_opt = short_opt;
        argument->long_opt = long_opt;
        argument->help = help;
        argument->arg_type = type;
        argument->required = required;
        argument->has_default = has_default;

        const auto entry = arguments_.emplace(long_opt, std::move(argument)).first;
        auto* stored = entry->second.get();
        const auto positional_count = positionals_.size();
        try
        {
            if (short_opt != '\0')
                short_options_.emplace(short_opt, stored);
            if (is_positional_type(type))
                positionals_.push_back(stored);
            order_.push_back(stored);
        }
        catch (...)
        {
            if (positionals_.size() != positional_count)
                positionals_.pop_back();
            short_options_.erase(short_opt);
            arguments_.erase(entry);
            throw;
        }
    }

    // Only arguments_ owns the objects. Index pointers remain stable across rehashes.
    std::unordered_map<std::string, std::unique_ptr<ArgumentBase>> arguments_;
    std::unordered_map<char, ArgumentBase*> short_options_;
    std::vector<ArgumentBase*> order_;
    std::vector<ArgumentBase*> positionals_;
};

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

    for (int index = 1; index < argc; ++index)
    {
        if (argv[index] == nullptr)
            throw std::runtime_error("Invalid null argument in argv.");
    }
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

class OptionParser
{
  public:
    OptionParser(int argc, char* const argv[], ArgumentRegistry& registry)
        : argc_(argc), argv_(argv), registry_(registry)
    {
    }

    ParseResult parse()
    {
        for (auto* argument : registry_.order())
            argument->reset();
        if (argc_ < 2 && !registry_.has_required_arguments() && registry_.has_help_option())
            return ParseResult::HelpRequested;

        std::vector<std::string> positionals;
        for (index_ = 1; index_ < argc_; ++index_)
        {
            const std::string token = argv_[index_];
            if (token == "--")
            {
                positionals.insert(positionals.end(), argv_ + index_ + 1, argv_ + argc_);
                break;
            }
            ParseResult result = ParseResult::Success;
            if (is_long_option_token(token))
                result = parse_long_option(token);
            else if (is_short_option_token(token))
                result = parse_short_options(token);
            else
                positionals.push_back(token);

            if (result != ParseResult::Success)
                return result;
        }

        parse_positionals(positionals);
        for (const auto* argument : registry_.order())
        {
            if (argument->required && !argument->was_parsed)
                throw std::runtime_error("Required argument missing: " + argument->long_opt);
        }
        return ParseResult::Success;
    }

  private:
    void parse_positionals(const std::vector<std::string>& values)
    {
        const auto& positionals = registry_.positionals();
        if (values.size() > positionals.size() && (positionals.empty() || !positionals.back()->is_repeatable))
            throw std::runtime_error("Unexpected positional argument: " + values[positionals.size()]);

        for (size_t i = 0; i < positionals.size() && i < values.size(); ++i)
        {
            auto& argument = *positionals[i];
            validate_argument_occurrence(argument);
            if (argument.is_repeatable)
            {
                for (size_t j = i; j < values.size(); ++j)
                    argument.append_repeatable(values[j]);
            }
            else
                argument.from_string(values[i]);
            argument.was_parsed = true;
        }
    }

    ParseResult parse_long_option(const std::string& token)
    {
        const auto equals = token.find('=');
        const auto spelling = token.substr(0, equals);
        auto* argument = registry_.find_long_option(spelling.substr(2));
        if (!argument)
            throw std::runtime_error("Unknown argument: " + spelling);
        const char* value = equals == std::string::npos ? nullptr : token.c_str() + equals + 1;
        return parse_option(*argument, spelling, value);
    }

    ParseResult parse_short_options(const std::string& token)
    {
        auto* argument = registry_.find_short_option(token[1]);
        if (!argument)
            throw std::runtime_error("Unknown argument: " + short_option_spelling(token, 1));

        if (token.size() == 2 || argument->arg_type != ArgType::Flag)
        {
            const char* value = token.size() > 2 ? token.c_str() + 2 : nullptr;
            return parse_option(*argument, token.substr(0, 2), value);
        }

        // Validate the entire cluster before returning a help or version request.
        ParseResult result = ParseResult::Success;
        for (size_t i = 1; i < token.size(); ++i)
        {
            auto* flag = i == 1 ? argument : registry_.find_short_option(token[i]);
            if (!flag)
                throw std::runtime_error("Unknown short flag: " + short_option_spelling(token, i));
            const std::string spelling = std::string("-") + token[i];
            if (flag->arg_type != ArgType::Flag)
                throw std::runtime_error("Only flag arguments can be merged: " + spelling);
            const char* value = i + 1 < token.size() && token[i + 1] == '=' ? token.c_str() + i + 2 : nullptr;
            const auto request = parse_option(*flag, spelling, value);
            if (result == ParseResult::Success)
                result = request;
        }
        return result;
    }

    ParseResult parse_option(ArgumentBase& argument, const std::string& spelling, const char* inline_value = nullptr)
    {
        validate_argument_occurrence(argument);
        if (argument.arg_type == ArgType::Flag)
        {
            if (inline_value)
                throw std::runtime_error("Flag argument " + spelling + " does not accept a value");
            if (argument.is_help_option || argument.is_version_option)
            {
                argument.was_parsed = true;
                return argument.is_help_option ? ParseResult::HelpRequested : ParseResult::VersionRequested;
            }
            if (!is_presence_flag(argument))
                argument.from_string(format_value(true));
        }
        else
        {
            const std::string value = inline_value ? inline_value : parse_option_argument(spelling);
            if (argument.is_repeatable)
                argument.append_repeatable(value);
            else
                argument.from_string(value);
        }
        argument.was_parsed = true;
        return ParseResult::Success;
    }

    const char* parse_option_argument(const std::string& spelling)
    {
        if (index_ + 1 >= argc_)
            throw std::runtime_error("Argument " + spelling + " requires a value");
        return argv_[++index_];
    }

    int argc_;
    char* const* argv_;
    ArgumentRegistry& registry_;
    int index_ = 1;
};

// Estimate terminal columns independently of the process locale. Common combining
// marks occupy no cells, and CJK, fullwidth and most emoji characters occupy two.
inline std::size_t display_width(const std::string& text)
{
    std::size_t columns = 0;
    for (std::size_t index = 0; index < text.size();)
    {
        const auto c = decode_utf8(text, index);
        if ((c >= 0x0300 && c <= 0x036f) || (c >= 0x200b && c <= 0x200d) ||
            (c >= 0xfe00 && c <= 0xfe0f) || (c >= 0x1f3fb && c <= 0x1f3ff))
            continue;
        const bool wide = (c >= 0x1100 && c <= 0x115f) || (c >= 0x2e80 && c <= 0xa4cf && c != 0x303f) ||
                          (c >= 0xac00 && c <= 0xd7a3) || (c >= 0xf900 && c <= 0xfaff) ||
                          (c >= 0xfe10 && c <= 0xfe19) || (c >= 0xfe30 && c <= 0xfe6f) ||
                          (c >= 0xff01 && c <= 0xff60) || (c >= 0xffe0 && c <= 0xffe6) ||
                          (c >= 0x1f300 && c <= 0x1faff) || (c >= 0x20000 && c <= 0x3fffd);
        columns += wide ? 2 : 1;
    }
    return columns;
}

// std::setw counts bytes, so add only the missing terminal columns as padding.
inline int column_width(const std::string& text, std::size_t columns)
{
    const auto width = display_width(text);
    return stream_width(text.size() + (columns > width ? columns - width : 0));
}

class HelpFormatter
{
  public:
    explicit HelpFormatter(const ArgumentRegistry& registry) : registry_(registry) {}

    void print_arguments(std::ostream& out) const
    {
        for (const auto* argument : registry_.positionals())
        {
            out << (argument->required ? " <" : " [") << argument->long_opt
                << (argument->is_repeatable ? "..." : "") << (argument->required ? ">" : "]");
        }
        out << "\n\n";

        size_t name_width = 0;
        size_t type_width = 0;
        std::vector<const ArgumentBase*> required, optional;
        for (const auto* argument : registry_.order())
        {
            if (is_positional_type(argument->arg_type))
                continue;
            name_width = std::max(name_width, display_width(argument->long_opt));
            type_width = std::max(type_width, argument->type_name().size());
            (argument->required ? required : optional).push_back(argument);
        }
        std::stable_partition(optional.begin(), optional.end(), [](const ArgumentBase* argument) {
            return !argument->is_help_option;
        });
        print_options(out, "Required arguments", required, name_width, type_width);
        print_options(out, "Optional arguments", optional, name_width, type_width);
        print_positionals(out);
    }

  private:
    static void print_description(std::ostream& out, const ArgumentBase& argument)
    {
        if (argument.deprecated)
            out << "[Deprecated] ";
        out << argument.help;
        if (argument.has_default && argument.arg_type != ArgType::Flag)
            out << " (default: " << argument.default_value() << ")";
        out << "\n";
    }

    static void print_options(std::ostream& out, const char* heading,
                              const std::vector<const ArgumentBase*>& arguments, size_t name_width, size_t type_width)
    {
        if (arguments.empty())
            return;
        out << heading << ":\n";
        for (const auto* argument : arguments)
        {
            out << "  ";
            if (argument->short_opt != '\0')
                out << "-" << argument->short_opt << ", ";
            else
                out << "    ";
            out << "--" << std::setw(column_width(argument->long_opt, name_width)) << std::left << argument->long_opt
                << "    " << std::setw(stream_width(type_width)) << std::left << argument->type_name() << "    ";
            print_description(out, *argument);
        }
        out << "\n";
    }

    void print_positionals(std::ostream& out) const
    {
        const auto& positionals = registry_.positionals();
        if (positionals.empty())
            return;
        size_t name_width = 0;
        size_t type_width = 0;
        for (const auto* argument : positionals)
        {
            name_width = std::max(name_width, display_width(argument->long_opt) + (argument->is_repeatable ? 3U : 0U));
            type_width = std::max(type_width, argument->type_name().size());
        }
        out << "Positional arguments:\n";
        for (const auto* argument : positionals)
        {
            const auto name = argument->long_opt + (argument->is_repeatable ? "..." : "");
            out << "  " << std::setw(column_width(name, name_width)) << std::left << name << "    "
                << std::setw(stream_width(type_width)) << std::left << argument->type_name() << "    ";
            print_description(out, *argument);
        }
        out << "\n";
    }

    const ArgumentRegistry& registry_;
};

}  // namespace detail

#endif  // ARGUMENTS_PARSER_CORE_INCLUDED

namespace subcommand_detail
{
using detail::StreamFormatGuard;
using detail::column_width;
using detail::display_width;
using detail::validate_argv;
}  // namespace subcommand_detail

class ArgumentOptions
{
    friend class SubCommandParser;

  public:
    ArgumentOptions() = default;
    ArgumentOptions(const std::string& program_name, const std::string& description)
        : program_name_(program_name), description_(description)
    {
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
        add_argument<std::vector<T>>('\0', long_opt, ArgType::Positional, help, Expected<std::vector<T>>(), required,
                                     false, true);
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

    bool was_set(const std::string& name) const { return registry_.was_set(name); }
    bool was_set(char short_opt) const { return registry_.was_set(short_opt); }
    bool exists(const std::string& name) const { return registry_.exists(name); }
    bool exists(char short_opt) const { return registry_.exists(short_opt); }
    bool deprecate(const std::string& name) { return registry_.deprecate(name); }
    bool deprecate(char short_opt) { return registry_.deprecate(short_opt); }

    template <typename T>
    T get(const std::string& name) const
    {
        return registry_.get<T>(name);
    }

    template <typename T>
    T get(char short_opt) const
    {
        return registry_.get<T>(short_opt);
    }

    void set_program_name(const std::string& name) { program_name_ = name; }

    std::string get_program_name() const { return program_name_; }

    void set_description(const std::string& description) { description_ = description; }

    std::string get_description() const { return description_; }

    void set_version(const std::string& version) { version_ = version; }

    std::string get_version() const { return version_; }

    void footnote(const std::string& note) { note_ = note; }

  protected:
    template <typename T>
    void add_argument(const char short_opt, const std::string& long_opt, ArgType type, const std::string& help,
                      const Expected<T>& expected = Expected<T>(), bool required = false, bool is_help_option = false,
                      bool is_repeatable = false)
    {
        registry_.register_argument<T>(short_opt, long_opt, type, help, expected, required, is_help_option,
                                       is_repeatable);
    }

    template <typename T, typename U>
    void add_argument(const char short_opt, const std::string& long_opt, ArgType type, const std::string& help,
                      const Expected<T>& expected = Expected<T>(), const U& constraint = U(), bool required = false)
    {
        registry_.register_argument<T, U>(short_opt, long_opt, type, help, expected, constraint, required);
    }

  private:
    detail::ArgumentRegistry registry_;
    std::string program_name_;
    std::string description_;
    std::string version_;
    std::string note_;
};

class SubCommandParser
{
    using Callable = std::function<int(ArgumentOptions& parser)>;
    enum class ParseResult
    {
        Success,
        HelpRequested,
        VersionRequested,
        SubcommandHelpRequested
    };

  public:
    SubCommandParser(const std::string& program_name, const std::string& description)
        : program_name_(program_name), description_(description)
    {
        global_options_.register_argument<bool>('h', "help", ArgType::Flag, "Show help message", {},
                                                 false, true, false);
    }

    ArgumentOptions& add_subcommand(const std::string& name, const std::string& description, Callable callable)
    {
        validate_subcommand_registration(name, callable);

        std::unique_ptr<Command> command(
            new Command(std::move(callable), std::unique_ptr<ArgumentOptions>(new ArgumentOptions(name, description))));

        const auto entry = commands_.emplace(name, std::move(command)).first;
        try
        {
            command_order_.push_back(entry->first);
        }
        catch (...)
        {
            commands_.erase(entry);
            throw;
        }
        return *entry->second->parser;
    }

    /// Parses command-line arguments.
    ///
    /// Returns true when a subcommand is ready to execute. Returns false after
    /// help or version output has been handled. Invalid arguments throw.
#if __cplusplus >= 201703L || (defined(_MSVC_LANG) && _MSVC_LANG >= 201703L)
    [[nodiscard]]
#endif
    bool parse_args(int argc, char* const argv[])
    {
        current_command_.clear();
        requested_subcommand_.clear();
        skip_execution_ = true;

        switch (parse_command_line(argc, argv))
        {
            case ParseResult::Success:
                skip_execution_ = false;
                return true;

            case ParseResult::HelpRequested:
                print_help();
                return false;

            case ParseResult::VersionRequested:
                print_version();
                return false;

            case ParseResult::SubcommandHelpRequested:
                print_subcommand_help(requested_subcommand_);
                return false;
        }

        throw std::logic_error("Unhandled parse result");
    }

  private:
    void validate_subcommand_registration(const std::string& name, const Callable& callable) const
    {
        detail::validate_argument_name(name, detail::NameKind::Command);
        if (name == "help")
            throw std::runtime_error("Command name 'help' is reserved.");
        if (has_command(name))
            throw std::runtime_error("Command '" + name + "' already exists.");
        if (!callable)
            throw std::runtime_error("Callable function cannot be empty.");
    }

    bool is_global_option(const std::string& token) const
    {
        if (detail::is_short_option_token(token))
            return global_options_.exists(token[1]);
        if (!detail::is_long_option_token(token))
            return false;
        const auto end = token.find('=', 2);
        return global_options_.exists(token.substr(2, end == std::string::npos ? end : end - 2));
    }

    ParseResult parse_command_line(int argc, char* const argv[])
    {
        subcommand_detail::validate_argv(argc, argv);
        if (program_name_.empty())
            program_name_ = argv[0];
        if (argc < 2)
            return ParseResult::HelpRequested;
        // Everything after the subcommand belongs exclusively to the subcommand parser.
        std::string subcommand_name = argv[1];
        if (is_global_option(subcommand_name))
        {
            // Only the first token is global. Validate its complete spelling just like a local option.
            const auto result = detail::OptionParser(2, argv, global_options_).parse();
            return result == detail::ParseResult::HelpRequested ? ParseResult::HelpRequested
                                                               : ParseResult::VersionRequested;
        }
        if (subcommand_name == "help")
        {
            if (argc >= 3)
            {
                std::string target_subcommand = argv[2];
                if (commands_.find(target_subcommand) == commands_.end())
                {
                    throw std::runtime_error("Unknown subcommand: " + target_subcommand + format_available_commands());
                }
                if (argc > 3)
                    throw std::runtime_error("Unexpected argument for 'help': " + std::string(argv[3]));
                requested_subcommand_ = target_subcommand;
                return ParseResult::SubcommandHelpRequested;
            }
            return ParseResult::HelpRequested;
        }

        const auto command = commands_.find(subcommand_name);
        if (command == commands_.end())
            throw std::runtime_error("Unknown subcommand: " + subcommand_name + format_available_commands());

        auto& registry = command->second->parser->registry_;
        const auto result = detail::OptionParser(argc - 1, argv + 1, registry).parse();
        if (result == detail::ParseResult::HelpRequested)
        {
            requested_subcommand_ = subcommand_name;
            return ParseResult::SubcommandHelpRequested;
        }
        if (result == detail::ParseResult::VersionRequested)
            return ParseResult::VersionRequested;
        current_command_ = subcommand_name;
        return ParseResult::Success;
    }

  public:
    int execute()
    {
        if (skip_execution_)
            return 0;
        if (current_command_.empty())
            throw std::runtime_error("Error: No command selected (did you call parse_args?)");
        auto& command = commands_.at(current_command_);
        return command->callable(*command->parser);
    }

    void print_help(std::ostream& out = std::cout) const
    {
        subcommand_detail::StreamFormatGuard stream_format(out);
        out << program_name_ << ": " << description_ << "\n";
        if (!version_.empty())
        {
            out << "Version: " << version_ << "\n";
        }
        out << "Usage: " << program_name_ << " <command> [options]\n\n";
        out << "Options:\n";
        auto options = global_options_.order();
        std::stable_partition(options.begin(), options.end(), [](const detail::ArgumentBase* option) {
            return !option->is_help_option;
        });
        std::size_t option_width = 0;
        for (const auto* option : options)
            option_width = std::max(option_width, subcommand_detail::display_width(option->long_opt));
        for (const auto* option : options)
        {
            if (option->short_opt != '\0')
                out << "  -" << option->short_opt << ", ";
            else
                out << "      ";
            out << "--" << std::setw(subcommand_detail::column_width(option->long_opt, option_width)) << std::left
                << option->long_opt << "    " << option->help << "\n";
        }
        out << "\n";
        out << "Commands:\n";

        size_t max_cmd_width = 0;
        for (const auto& name : command_order_)
        {
            max_cmd_width = std::max(max_cmd_width, subcommand_detail::display_width(name));
        }

        for (const auto& name : command_order_)
        {
            const auto& command = commands_.at(name);
            out << "  " << std::setw(subcommand_detail::column_width(name, max_cmd_width)) << std::left << name
                << "    " << command->parser->get_description() << "\n";
        }
        out << "\n";
        if (!note_.empty())
        {
            out << note_ << "\n";
        }
        out << "See '" + program_name_ + " help <command>' to read about a specific subcommand.\n";
    }

    void print_version(std::ostream& out = std::cout) const
    {
        detail::StreamFormatGuard stream_format(out);
        out << program_name_ << " " << version_ << "\n";
    }

    void print_subcommand_help(const std::string& subcommand_name, std::ostream& out = std::cout)
    {
        subcommand_detail::StreamFormatGuard stream_format(out);
        auto it = commands_.find(subcommand_name);
        if (it == commands_.end())
        {
            return;
        }

        const auto& command = it->second;
        const ArgumentOptions& parser = *command->parser;
        // Keep Usage and dispatch tied to the registered command even when the heading is customized.
        const auto& display_name = parser.program_name_.empty() ? subcommand_name : parser.program_name_;
        out << program_name_ << " " << display_name << ": " << parser.get_description() << "\n";
        if (!parser.get_version().empty())
        {
            out << "Version: " << parser.get_version() << "\n";
        }
        out << "Usage: " << program_name_ << " " << subcommand_name << " [options]";
        detail::HelpFormatter(parser.registry_).print_arguments(out);

        if (!parser.note_.empty())
            out << parser.note_ << "\n\n";
        if (!note_.empty())
        {
            out << note_ << "\n\n";
        }
    }

    bool has_command(const std::string& name) const { return commands_.find(name) != commands_.end(); }
    std::string get_program_name() const { return program_name_; }
    void set_program_name(const std::string& name) { program_name_ = name; }
    std::string get_current_command() const { return current_command_; }
    void set_description(const std::string& description) { description_ = description; }
    std::string get_description() const { return description_; }
    void set_version(const std::string& version) { version_ = version; }
    std::string get_version() const { return version_; }
    void add_version(char short_opt = 'V', const std::string& long_opt = "version",
                     const std::string& help = "Show version information")
    {
        global_options_.register_version(short_opt, long_opt, help);
    }

    void footnote(const std::string& note) { note_ = note; }

  private:
    std::string format_available_commands() const
    {
        if (command_order_.empty())
            return ".";
        std::string result = ". Available commands: ";
        for (size_t i = 0; i < command_order_.size(); ++i)
        {
            if (i != 0)
                result += ", ";
            result += command_order_[i];
        }
        return result + ".";
    }

    struct Command
    {
        Callable callable = nullptr;
        std::unique_ptr<ArgumentOptions> parser = nullptr;
        Command(Callable c, std::unique_ptr<ArgumentOptions> a) : callable(std::move(c)), parser(std::move(a)) {}
    };

    std::string program_name_;
    std::string description_;
    std::string current_command_;
    std::string requested_subcommand_;
    std::string version_;
    bool skip_execution_ = false;
    detail::ArgumentRegistry global_options_;
    std::string note_;
    std::unordered_map<std::string, std::unique_ptr<Command>> commands_;
    std::vector<std::string> command_order_;
};
