// Copyright 2026 Talon Status Contributors. SPDX-License-Identifier: Apache-2.0
#ifndef TALON_INTERNAL_MESSAGE_H_
#define TALON_INTERNAL_MESSAGE_H_

#include <cstddef>
#include <limits>
#include <locale>
#include <ostream>
#include <sstream>
#include <string>
#include <type_traits>
#include <utility>

#include "talon/config.h"
#if TALON_STATUS_INTERNAL_LANGUAGE >= 201703L
#include <string_view>
#endif

namespace talon {
namespace internal {

template <typename T>
class IsStreamInsertable {
  template <typename U>
  static auto Test(int)
      -> decltype(std::declval<std::ostream&>() << std::declval<const U&>(),
                  std::true_type());
  template <typename>
  static std::false_type Test(...);

 public:
  static const bool value = decltype(Test<T>(0))::value;
};

inline const char* NonNullText(const char* value) noexcept {
  return value == nullptr ? "(null)" : value;
}

// Keep array bounds until after the first NUL search. A full fixed-width
// field need not have a terminator anywhere in its storage.
template <std::size_t N>
std::size_t TextLength(const char (&text)[N]) noexcept {
  const char* end = std::char_traits<char>::find(text, N, '\0');
  const std::size_t length =
      end == nullptr ? N : static_cast<std::size_t>(end - text);
  // Make the bound visible to GCC 12 LTO even after find becomes memchr.
  return length < N ? length : N;
}

template <std::size_t N>
void AppendMessage(std::ostream& stream, const char (&text)[N]) {
  // Preserve width, fill and alignment set by earlier stream manipulators.
#if TALON_STATUS_INTERNAL_LANGUAGE >= 201703L
  stream << std::string_view(text, TextLength(text));
#else
  if (TextLength(text) == N) {
    stream << std::string(text, N);
  } else {
    stream << text;
  }
#endif
}

namespace message_stream {
// Compete at the point of insertion. A custom inserter wins over conversion
// to const char*, while conversion-only wrappers still get null handling.
inline std::ostream& operator<<(std::ostream& stream, const char* value) {
  return std::operator<<(stream, NonNullText(value));
}
}  // namespace message_stream

inline void AppendMessage(std::ostream& stream, std::nullptr_t) {
  stream << "(null)";
}
inline void AppendMessage(std::ostream& stream, signed char value) {
  stream << static_cast<int>(value);
}
inline void AppendMessage(std::ostream& stream, unsigned char value) {
  stream << static_cast<unsigned int>(value);
}
template <typename T>
void AppendMessage(std::ostream& stream, const T& value) {
  // ostream treats byte pointers as NUL-terminated text. Never scan an
  // unbounded binary buffer or bypass a user's custom insertion operator.
  typedef typename std::decay<T>::type Value;
  typedef typename std::remove_pointer<Value>::type Pointee;
  typedef typename std::remove_cv<Pointee>::type Element;
  static_assert(!std::is_pointer<Value>::value ||
                    (!std::is_same<Element, signed char>::value &&
                     !std::is_same<Element, unsigned char>::value),
                "Talon byte buffers require an explicit length");
  static_assert(IsStreamInsertable<T>::value,
                "Talon message arguments must support stream insertion");
  using message_stream::operator<<;
  stream << value;
}

inline std::string MakeMessage() { return std::string(); }

// Keep ostream formatting for any pack containing custom types, manipulators or
// floating-point values. Their formatting can affect subsequent arguments.
template <typename T>
struct IsDirectMessageArg {
  typedef typename std::decay<T>::type Value;
  static const bool value =
      (std::is_integral<Value>::value && !std::is_same<Value, wchar_t>::value &&
       !std::is_same<Value, char16_t>::value &&
       !std::is_same<Value, char32_t>::value
#if defined(__cpp_char8_t)
       && !std::is_same<Value, char8_t>::value
#endif
       ) ||
      std::is_same<Value, std::string>::value ||
      std::is_same<Value, char*>::value ||
      std::is_same<Value, const char*>::value ||
      std::is_same<Value, std::nullptr_t>::value
#if TALON_STATUS_INTERNAL_LANGUAGE >= 201703L
      || std::is_same<Value, std::string_view>::value
#endif
      ;
};

template <typename... Args>
struct AreDirectMessageArgs : std::true_type {};
template <typename First, typename... Rest>
struct AreDirectMessageArgs<First, Rest...>
    : std::integral_constant<bool, IsDirectMessageArg<First>::value &&
                                       AreDirectMessageArgs<Rest...>::value> {};

inline void AppendDirect(std::string& output, const std::string& value) {
  output.append(value);
}
template <std::size_t N>
void AppendDirect(std::string& output, const char (&text)[N]) {
  output.append(text, TextLength(text));
}
template <typename T>
typename std::enable_if<std::is_convertible<const T&, const char*>::value &&
                        std::extent<T>::value == 0>::type
AppendDirect(std::string& output, const T& value) {
  output.append(NonNullText(value));
}
inline void AppendDirect(std::string& output, std::nullptr_t) {
  output.append("(null)");
}
inline void AppendDirect(std::string& output, char value) {
  output.push_back(value);
}
inline void AppendDirect(std::string& output, bool value) {
  output.push_back(value ? '1' : '0');
}
#if TALON_STATUS_INTERNAL_LANGUAGE >= 201703L
inline void AppendDirect(std::string& output, std::string_view value) {
  if (!value.empty()) output.append(value.data(), value.size());
}
#endif

template <typename T>
bool IsNegative(T value, std::true_type) noexcept {
  return value < 0;
}
template <typename T>
bool IsNegative(T, std::false_type) noexcept {
  return false;
}
template <typename T>
typename std::enable_if<std::is_integral<T>::value &&
                        !std::is_same<T, char>::value &&
                        !std::is_same<T, bool>::value>::type
AppendDirect(std::string& output, T value) {
  typedef typename std::make_unsigned<T>::type Unsigned;
  Unsigned magnitude = static_cast<Unsigned>(value);
  const bool negative = IsNegative(value, std::is_signed<T>());
  // Unsigned subtraction handles the minimum signed value without overflow.
  if (negative) magnitude = static_cast<Unsigned>(Unsigned(0) - magnitude);
  // One more digit than digits10, a sign, and a spare byte; independent of
  // CHAR_BIT and the platform's integer widths.
  char digits[std::numeric_limits<Unsigned>::digits10 + 3];
  std::size_t position = sizeof(digits);
  do {
    digits[--position] = static_cast<char>('0' + magnitude % 10);
    magnitude = static_cast<Unsigned>(magnitude / 10);
  } while (magnitude != 0);
  if (negative) digits[--position] = '-';
  output.append(digits + position, sizeof(digits) - position);
}

template <typename... Args>
std::string MakeMessageImpl(std::true_type, const Args&... args) {
  std::string output;
  const int sequence[] = {0, (internal::AppendDirect(output, args), 0)...};
  (void)sequence;
  return output;
}

template <typename... Args>
std::string MakeMessageImpl(std::false_type, const Args&... args) {
  std::ostringstream stream;
  stream.imbue(std::locale::classic());
  // List-initialization sequences stream insertion in argument order in C++11.
#if TALON_STATUS_INTERNAL_HAS_EXCEPTIONS
  stream.exceptions(std::ios::badbit | std::ios::failbit);
  const int sequence[] = {0, (internal::AppendMessage(stream, args), 0)...};
#else
  // Even a caller built with -fno-exceptions can link to a throwing iostream
  // implementation. Stop at the first failed insertion and discard the prefix.
  const int sequence[] = {
      0, (stream.fail() ? 0 : (internal::AppendMessage(stream, args), 0))...};
  if (stream.fail()) return "(format error)";
#endif
  (void)sequence;
  return stream.str();
}

template <typename... Args>
std::string MakeMessage(const Args&... args) {
  return internal::MakeMessageImpl(AreDirectMessageArgs<Args...>(), args...);
}

}  // namespace internal
}  // namespace talon

#endif  // TALON_INTERNAL_MESSAGE_H_
