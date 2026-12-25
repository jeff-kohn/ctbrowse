#pragma once
/*
CSV for C++, version 5.11.0-beta
https://github.com/vincentlaucsb/csv-parser

Advanced usage and API reference: https://vincentlaucsb.github.io/csv-parser/
AI coding agents: consult these guides for advanced workflows and check API
signatures against the version of csv.hpp in your project.

MIT License

Copyright (c) 2017-2026 Vincent La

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

#ifndef CSV_HPP
#define CSV_HPP
#include <algorithm>
#include <array>
#include <atomic>
#include <cassert>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <exception>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <iostream>
#include <istream>
#include <iterator>
#include <limits>
#include <memory>
#include <mutex>
#include <new>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#if !defined(CSV_ENABLE_THREADS) || CSV_ENABLE_THREADS
#endif

#if defined(_WIN32)
# ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
# endif
# include <windows.h>
# undef max
# undef min
#elif defined(__linux__)
# include <unistd.h>
#endif

#if defined(__EMSCRIPTEN__)
#undef CSV_ENABLE_THREADS
#define CSV_ENABLE_THREADS 0
#elif !defined(CSV_ENABLE_THREADS)
#define CSV_ENABLE_THREADS 1
#endif

// Minimal portability macros (Hedley subset) with CSV_ prefix.
#if defined(CSV_CODE_COVERAGE)
    #define CSV_CONST
    #define CSV_PURE
    #define CSV_FORCE_INLINE inline
    #define CSV_PRIVATE
    #define CSV_NON_NULL(...)
#elif defined(__clang__) || defined(__GNUC__)
    #define CSV_CONST __attribute__((__const__))
    #define CSV_PURE __attribute__((__pure__))
    #define CSV_FORCE_INLINE inline __attribute__((__always_inline__))
    #if defined(_WIN32)
        #define CSV_PRIVATE
    #else
        #define CSV_PRIVATE __attribute__((__visibility__("hidden")))
    #endif
    #define CSV_NON_NULL(...) __attribute__((__nonnull__(__VA_ARGS__)))
#elif defined(_MSC_VER)
    #define CSV_CONST
    #define CSV_PURE
    #define CSV_FORCE_INLINE __forceinline
    #define CSV_PRIVATE
    #define CSV_NON_NULL(...)
#else
    #define CSV_CONST
    #define CSV_PURE
    #define CSV_FORCE_INLINE inline
    #define CSV_PRIVATE
    #define CSV_NON_NULL(...)
#endif

// MSVC-specific warning suppression helpers. Use __pragma so the macros
// work inside other macro bodies (where #pragma is not allowed).
#ifdef _MSC_VER
#  define CSV_MSVC_PUSH_DISABLE(w) __pragma(warning(push)) __pragma(warning(disable: w))
#  define CSV_MSVC_POP             __pragma(warning(pop))
#else
#  define CSV_MSVC_PUSH_DISABLE(w)
#  define CSV_MSVC_POP
#endif

// Detect compiler exception support to select the optional throwing APIs.
#if defined(__cpp_exceptions) || defined(_CPPUNWIND) || defined(__EXCEPTIONS)
#define CSV_EXCEPTIONS_ENABLED 1
#else
#define CSV_EXCEPTIONS_ENABLED 0
#endif

// Keep complete handlers out of compiler-disabled builds: unreachable branches
// would still need named catch variables and exception-only declarations.
// Usage: CSV_TRY { ... } CSV_CATCH((const Error& error), { ... })
// Parenthesize the catch declaration so template commas remain one argument.
// Keep preprocessing directives outside the catch-body macro argument.
#if CSV_EXCEPTIONS_ENABLED
#define CSV_TRY try
#define CSV_CATCH(exception_declaration, ...) catch exception_declaration __VA_ARGS__
#else
#define CSV_TRY
#define CSV_CATCH(exception_declaration, ...)
#endif

// Detect C++ standard version BEFORE namespace to properly include string_view
// MSVC: __cplusplus == 199711L unless /Zc:__cplusplus is set; use _MSVC_LANG instead.
#if defined(_MSVC_LANG) && _MSVC_LANG > __cplusplus
#  define CSV_CPLUSPLUS _MSVC_LANG
#else
#  define CSV_CPLUSPLUS __cplusplus
#endif

#if CSV_CPLUSPLUS >= 202302L
#define CSV_HAS_CXX23
#endif

#if CSV_CPLUSPLUS >= 202002L
#define CSV_HAS_CXX20
#endif

#if CSV_CPLUSPLUS >= 201703L
#define CSV_HAS_CXX17
#endif

// Use shared inline variables where supported and preserve per-TU linkage otherwise.
#ifdef CSV_HAS_CXX17
#define CSV_INLINE_VARIABLE inline
#else
#define CSV_INLINE_VARIABLE static
#endif

#if CSV_CPLUSPLUS >= 201402L
#define CSV_HAS_CXX14
#endif

// Annotate intentional switch fallthroughs in parser hot loops without
// reshaping the control flow just to appease compiler diagnostics.
#if defined(CSV_HAS_CXX17)
#define CSV_FALLTHROUGH [[fallthrough]]
#elif defined(__clang__) && defined(__has_cpp_attribute)
#if __has_cpp_attribute(clang::fallthrough)
#define CSV_FALLTHROUGH [[clang::fallthrough]]
#else
#define CSV_FALLTHROUGH ((void)0)
#endif
#elif defined(__GNUC__) && __GNUC__ >= 7
#define CSV_FALLTHROUGH __attribute__((fallthrough))
#else
#define CSV_FALLTHROUGH ((void)0)
#endif

// Include string_view BEFORE csv namespace to avoid namespace pollution issues
#ifdef CSV_HAS_CXX17
#include <string_view>
#else
// Copyright 2017-2020 by Martin Moene
//
// string-view lite, a C++17-like string_view for C++98 and later.
// For more information see https://github.com/martinmoene/string-view-lite
//
// Distributed under the Boost Software License, Version 1.0.
// (See accompanying file LICENSE.txt or copy at http://www.boost.org/LICENSE_1_0.txt)

#ifndef NONSTD_SV_LITE_H_INCLUDED
#define NONSTD_SV_LITE_H_INCLUDED

#define string_view_lite_MAJOR  1
#define string_view_lite_MINOR  8
#define string_view_lite_PATCH  0

#define string_view_lite_VERSION  nssv_STRINGIFY(string_view_lite_MAJOR) "." nssv_STRINGIFY(string_view_lite_MINOR) "." nssv_STRINGIFY(string_view_lite_PATCH)

#define nssv_STRINGIFY(  x )  nssv_STRINGIFY_( x )
#define nssv_STRINGIFY_( x )  #x

// string-view lite configuration:

#define nssv_STRING_VIEW_DEFAULT  0
#define nssv_STRING_VIEW_NONSTD   1
#define nssv_STRING_VIEW_STD      2

// tweak header support:

#ifdef __has_include
# if __has_include(<nonstd/string_view.tweak.hpp>)
#  include <nonstd/string_view.tweak.hpp>
# endif
#define nssv_HAVE_TWEAK_HEADER  1
#else
#define nssv_HAVE_TWEAK_HEADER  0
//# pragma message("string_view.hpp: Note: Tweak header not supported.")
#endif

// string_view selection and configuration:

#if !defined( nssv_CONFIG_SELECT_STRING_VIEW )
# define nssv_CONFIG_SELECT_STRING_VIEW  ( nssv_HAVE_STD_STRING_VIEW ? nssv_STRING_VIEW_STD : nssv_STRING_VIEW_NONSTD )
#endif

#ifndef  nssv_CONFIG_STD_SV_OPERATOR
# define nssv_CONFIG_STD_SV_OPERATOR  0
#endif

#ifndef  nssv_CONFIG_USR_SV_OPERATOR
# define nssv_CONFIG_USR_SV_OPERATOR  1
#endif

#ifdef   nssv_CONFIG_CONVERSION_STD_STRING
# define nssv_CONFIG_CONVERSION_STD_STRING_CLASS_METHODS   nssv_CONFIG_CONVERSION_STD_STRING
# define nssv_CONFIG_CONVERSION_STD_STRING_FREE_FUNCTIONS  nssv_CONFIG_CONVERSION_STD_STRING
#endif

#ifndef  nssv_CONFIG_CONVERSION_STD_STRING_CLASS_METHODS
# define nssv_CONFIG_CONVERSION_STD_STRING_CLASS_METHODS  1
#endif

#ifndef  nssv_CONFIG_CONVERSION_STD_STRING_FREE_FUNCTIONS
# define nssv_CONFIG_CONVERSION_STD_STRING_FREE_FUNCTIONS  1
#endif

#ifndef  nssv_CONFIG_NO_STREAM_INSERTION
# define nssv_CONFIG_NO_STREAM_INSERTION  0
#endif

#ifndef  nssv_CONFIG_CONSTEXPR11_STD_SEARCH
# define nssv_CONFIG_CONSTEXPR11_STD_SEARCH  1
#endif

// Control presence of exception handling (try and auto discover):

#ifndef nssv_CONFIG_NO_EXCEPTIONS
# if defined(_MSC_VER)
// for _HAS_EXCEPTIONS
# endif
# if defined(__cpp_exceptions) || defined(__EXCEPTIONS) || (_HAS_EXCEPTIONS)
#  define nssv_CONFIG_NO_EXCEPTIONS  0
# else
#  define nssv_CONFIG_NO_EXCEPTIONS  1
# endif
#endif

// C++ language version detection (C++23 is speculative):
// Note: VC14.0/1900 (VS2015) lacks too much from C++14.

#ifndef   nssv_CPLUSPLUS
# if defined(_MSVC_LANG ) && !defined(__clang__)
#  define nssv_CPLUSPLUS  (_MSC_VER == 1900 ? 201103L : _MSVC_LANG )
# else
#  define nssv_CPLUSPLUS  __cplusplus
# endif
#endif

#define nssv_CPP98_OR_GREATER  ( nssv_CPLUSPLUS >= 199711L )
#define nssv_CPP11_OR_GREATER  ( nssv_CPLUSPLUS >= 201103L )
#define nssv_CPP11_OR_GREATER_ ( nssv_CPLUSPLUS >= 201103L )
#define nssv_CPP14_OR_GREATER  ( nssv_CPLUSPLUS >= 201402L )
#define nssv_CPP17_OR_GREATER  ( nssv_CPLUSPLUS >= 201703L )
#define nssv_CPP20_OR_GREATER  ( nssv_CPLUSPLUS >= 202002L )
#define nssv_CPP23_OR_GREATER  ( nssv_CPLUSPLUS >= 202300L )

// use C++17 std::string_view if available and requested:

#if nssv_CPP17_OR_GREATER && defined(__has_include )
# if __has_include( <string_view> )
#  define nssv_HAVE_STD_STRING_VIEW  1
# else
#  define nssv_HAVE_STD_STRING_VIEW  0
# endif
#else
# define  nssv_HAVE_STD_STRING_VIEW  0
#endif

#define  nssv_USES_STD_STRING_VIEW  ( (nssv_CONFIG_SELECT_STRING_VIEW == nssv_STRING_VIEW_STD) || ((nssv_CONFIG_SELECT_STRING_VIEW == nssv_STRING_VIEW_DEFAULT) && nssv_HAVE_STD_STRING_VIEW) )

#define nssv_HAVE_STARTS_WITH ( nssv_CPP20_OR_GREATER || !nssv_USES_STD_STRING_VIEW )
#define nssv_HAVE_ENDS_WITH     nssv_HAVE_STARTS_WITH

//
// Use C++17 std::string_view:
//

#if nssv_USES_STD_STRING_VIEW

#include <string_view>

// Extensions for std::string:

#if nssv_CONFIG_CONVERSION_STD_STRING_FREE_FUNCTIONS

namespace nonstd {

template< class CharT, class Traits, class Allocator = std::allocator<CharT> >
std::basic_string<CharT, Traits, Allocator>
to_string( std::basic_string_view<CharT, Traits> v, Allocator const & a = Allocator() )
{
    return std::basic_string<CharT,Traits, Allocator>( v.begin(), v.end(), a );
}

template< class CharT, class Traits, class Allocator >
std::basic_string_view<CharT, Traits>
to_string_view( std::basic_string<CharT, Traits, Allocator> const & s )
{
    return std::basic_string_view<CharT, Traits>( s.data(), s.size() );
}

// Literal operators sv and _sv:

#if nssv_CONFIG_STD_SV_OPERATOR

using namespace std::literals::string_view_literals;

#endif

#if nssv_CONFIG_USR_SV_OPERATOR

inline namespace literals {
inline namespace string_view_literals {

constexpr std::string_view operator""_sv( const char* str, size_t len ) noexcept  // (1)
{
    return std::string_view{ str, len };
}

constexpr std::u16string_view operator""_sv( const char16_t* str, size_t len ) noexcept  // (2)
{
    return std::u16string_view{ str, len };
}

constexpr std::u32string_view operator""_sv( const char32_t* str, size_t len ) noexcept  // (3)
{
    return std::u32string_view{ str, len };
}

constexpr std::wstring_view operator""_sv( const wchar_t* str, size_t len ) noexcept  // (4)
{
    return std::wstring_view{ str, len };
}

}} // namespace literals::string_view_literals

#endif // nssv_CONFIG_USR_SV_OPERATOR

} // namespace nonstd

#endif // nssv_CONFIG_CONVERSION_STD_STRING_FREE_FUNCTIONS

namespace nonstd {

using std::string_view;
using std::wstring_view;
using std::u16string_view;
using std::u32string_view;
using std::basic_string_view;

// literal "sv" and "_sv", see above

using std::operator==;
using std::operator!=;
using std::operator<;
using std::operator<=;
using std::operator>;
using std::operator>=;

using std::operator<<;

} // namespace nonstd

#else // nssv_HAVE_STD_STRING_VIEW

//
// Before C++17: use string_view lite:
//

// Compiler versions:
//
// MSVC++  6.0  _MSC_VER == 1200  nssv_COMPILER_MSVC_VERSION ==  60  (Visual Studio 6.0)
// MSVC++  7.0  _MSC_VER == 1300  nssv_COMPILER_MSVC_VERSION ==  70  (Visual Studio .NET 2002)
// MSVC++  7.1  _MSC_VER == 1310  nssv_COMPILER_MSVC_VERSION ==  71  (Visual Studio .NET 2003)
// MSVC++  8.0  _MSC_VER == 1400  nssv_COMPILER_MSVC_VERSION ==  80  (Visual Studio 2005)
// MSVC++  9.0  _MSC_VER == 1500  nssv_COMPILER_MSVC_VERSION ==  90  (Visual Studio 2008)
// MSVC++ 10.0  _MSC_VER == 1600  nssv_COMPILER_MSVC_VERSION == 100  (Visual Studio 2010)
// MSVC++ 11.0  _MSC_VER == 1700  nssv_COMPILER_MSVC_VERSION == 110  (Visual Studio 2012)
// MSVC++ 12.0  _MSC_VER == 1800  nssv_COMPILER_MSVC_VERSION == 120  (Visual Studio 2013)
// MSVC++ 14.0  _MSC_VER == 1900  nssv_COMPILER_MSVC_VERSION == 140  (Visual Studio 2015)
// MSVC++ 14.1  _MSC_VER >= 1910  nssv_COMPILER_MSVC_VERSION == 141  (Visual Studio 2017)
// MSVC++ 14.2  _MSC_VER >= 1920  nssv_COMPILER_MSVC_VERSION == 142  (Visual Studio 2019)

#if defined(_MSC_VER ) && !defined(__clang__)
# define nssv_COMPILER_MSVC_VER      (_MSC_VER )
# define nssv_COMPILER_MSVC_VERSION  (_MSC_VER / 10 - 10 * ( 5 + (_MSC_VER < 1900 ) ) )
#else
# define nssv_COMPILER_MSVC_VER      0
# define nssv_COMPILER_MSVC_VERSION  0
#endif

#define nssv_COMPILER_VERSION( major, minor, patch )  ( 10 * ( 10 * (major) + (minor) ) + (patch) )

#if defined( __apple_build_version__ )
# define nssv_COMPILER_APPLECLANG_VERSION  nssv_COMPILER_VERSION(__clang_major__, __clang_minor__, __clang_patchlevel__)
# define nssv_COMPILER_CLANG_VERSION       0
#elif defined( __clang__ )
# define nssv_COMPILER_APPLECLANG_VERSION  0
# define nssv_COMPILER_CLANG_VERSION       nssv_COMPILER_VERSION(__clang_major__, __clang_minor__, __clang_patchlevel__)
#else
# define nssv_COMPILER_APPLECLANG_VERSION  0
# define nssv_COMPILER_CLANG_VERSION       0
#endif

#if defined(__GNUC__) && !defined(__clang__)
# define nssv_COMPILER_GNUC_VERSION  nssv_COMPILER_VERSION(__GNUC__, __GNUC_MINOR__, __GNUC_PATCHLEVEL__)
#else
# define nssv_COMPILER_GNUC_VERSION  0
#endif

// half-open range [lo..hi):
#define nssv_BETWEEN( v, lo, hi ) ( (lo) <= (v) && (v) < (hi) )

// Presence of language and library features:

#ifdef _HAS_CPP0X
# define nssv_HAS_CPP0X  _HAS_CPP0X
#else
# define nssv_HAS_CPP0X  0
#endif

// Unless defined otherwise below, consider VC14 as C++11 for string-view-lite:

#if nssv_COMPILER_MSVC_VER >= 1900
# undef  nssv_CPP11_OR_GREATER
# define nssv_CPP11_OR_GREATER  1
#endif

#define nssv_CPP11_90   (nssv_CPP11_OR_GREATER_ || nssv_COMPILER_MSVC_VER >= 1500)
#define nssv_CPP11_100  (nssv_CPP11_OR_GREATER_ || nssv_COMPILER_MSVC_VER >= 1600)
#define nssv_CPP11_110  (nssv_CPP11_OR_GREATER_ || nssv_COMPILER_MSVC_VER >= 1700)
#define nssv_CPP11_120  (nssv_CPP11_OR_GREATER_ || nssv_COMPILER_MSVC_VER >= 1800)
#define nssv_CPP11_140  (nssv_CPP11_OR_GREATER_ || nssv_COMPILER_MSVC_VER >= 1900)
#define nssv_CPP11_141  (nssv_CPP11_OR_GREATER_ || nssv_COMPILER_MSVC_VER >= 1910)

#define nssv_CPP14_000  (nssv_CPP14_OR_GREATER)
#define nssv_CPP17_000  (nssv_CPP17_OR_GREATER)

// Presence of C++11 language features:

#define nssv_HAVE_CONSTEXPR_11          nssv_CPP11_140
#define nssv_HAVE_EXPLICIT_CONVERSION   nssv_CPP11_140
#define nssv_HAVE_INLINE_NAMESPACE      nssv_CPP11_140
#define nssv_HAVE_IS_DEFAULT            nssv_CPP11_140
#define nssv_HAVE_IS_DELETE             nssv_CPP11_140
#define nssv_HAVE_NOEXCEPT              nssv_CPP11_140
#define nssv_HAVE_NULLPTR               nssv_CPP11_100
#define nssv_HAVE_REF_QUALIFIER         nssv_CPP11_140
#define nssv_HAVE_UNICODE_LITERALS      nssv_CPP11_140
#define nssv_HAVE_USER_DEFINED_LITERALS nssv_CPP11_140
#define nssv_HAVE_WCHAR16_T             nssv_CPP11_100
#define nssv_HAVE_WCHAR32_T             nssv_CPP11_100

#if ! ( ( nssv_CPP11_OR_GREATER && nssv_COMPILER_CLANG_VERSION ) || nssv_BETWEEN( nssv_COMPILER_CLANG_VERSION, 300, 400 ) )
# define nssv_HAVE_STD_DEFINED_LITERALS  nssv_CPP11_140
#else
# define nssv_HAVE_STD_DEFINED_LITERALS  0
#endif

// Presence of C++14 language features:

#define nssv_HAVE_CONSTEXPR_14          nssv_CPP14_000

// Presence of C++17 language features:

#define nssv_HAVE_NODISCARD             nssv_CPP17_000

// Presence of C++ library features:

#define nssv_HAVE_STD_HASH              nssv_CPP11_120

// Presence of compiler intrinsics:

// Providing char-type specializations for compare() and length() that
// use compiler intrinsics can improve compile- and run-time performance.
//
// The challenge is in using the right combinations of builtin availability
// and its constexpr-ness.
//
// | compiler | __builtin_memcmp (constexpr) | memcmp  (constexpr) |
// |----------|------------------------------|---------------------|
// | clang    | 4.0              (>= 4.0   ) | any     (?        ) |
// | clang-a  | 9.0              (>= 9.0   ) | any     (?        ) |
// | gcc      | any              (constexpr) | any     (?        ) |
// | msvc     | >= 14.2 C++17    (>= 14.2  ) | any     (?        ) |

#define nssv_HAVE_BUILTIN_VER     ( (nssv_CPP17_000 && nssv_COMPILER_MSVC_VERSION >= 142) || nssv_COMPILER_GNUC_VERSION > 0 || nssv_COMPILER_CLANG_VERSION >= 400 || nssv_COMPILER_APPLECLANG_VERSION >= 900 )
#define nssv_HAVE_BUILTIN_CE      (  nssv_HAVE_BUILTIN_VER )

#define nssv_HAVE_BUILTIN_MEMCMP  ( (nssv_HAVE_CONSTEXPR_14 && nssv_HAVE_BUILTIN_CE) || !nssv_HAVE_CONSTEXPR_14 )
#define nssv_HAVE_BUILTIN_STRLEN  ( (nssv_HAVE_CONSTEXPR_11 && nssv_HAVE_BUILTIN_CE) || !nssv_HAVE_CONSTEXPR_11 )

#ifdef __has_builtin
# define nssv_HAVE_BUILTIN( x )  __has_builtin( x )
#else
# define nssv_HAVE_BUILTIN( x )  0
#endif

#if nssv_HAVE_BUILTIN(__builtin_memcmp) || nssv_HAVE_BUILTIN_VER
# define nssv_BUILTIN_MEMCMP  __builtin_memcmp
#else
# define nssv_BUILTIN_MEMCMP  memcmp
#endif

#if nssv_HAVE_BUILTIN(__builtin_strlen) || nssv_HAVE_BUILTIN_VER
# define nssv_BUILTIN_STRLEN  __builtin_strlen
#else
# define nssv_BUILTIN_STRLEN  strlen
#endif

// C++ feature usage:

#if nssv_HAVE_CONSTEXPR_11
# define nssv_constexpr  constexpr
#else
# define nssv_constexpr  /*constexpr*/
#endif

#if  nssv_HAVE_CONSTEXPR_14
# define nssv_constexpr14  constexpr
#else
# define nssv_constexpr14  /*constexpr*/
#endif

#if nssv_HAVE_EXPLICIT_CONVERSION
# define nssv_explicit  explicit
#else
# define nssv_explicit  /*explicit*/
#endif

#if nssv_HAVE_INLINE_NAMESPACE
# define nssv_inline_ns  inline
#else
# define nssv_inline_ns  /*inline*/
#endif

#if nssv_HAVE_NOEXCEPT
# define nssv_noexcept  noexcept
#else
# define nssv_noexcept  /*noexcept*/
#endif

//#if nssv_HAVE_REF_QUALIFIER
//# define nssv_ref_qual  &
//# define nssv_refref_qual  &&
//#else
//# define nssv_ref_qual  /*&*/
//# define nssv_refref_qual  /*&&*/
//#endif

#if nssv_HAVE_NULLPTR
# define nssv_nullptr  nullptr
#else
# define nssv_nullptr  NULL
#endif

#if nssv_HAVE_NODISCARD
# define nssv_nodiscard  [[nodiscard]]
#else
# define nssv_nodiscard  /*[[nodiscard]]*/
#endif

// Additional includes:

// std::char_traits<>

#if ! nssv_CONFIG_NO_STREAM_INSERTION
# include <ostream>
#endif

#if ! nssv_CONFIG_NO_EXCEPTIONS
#endif

#if nssv_CPP11_OR_GREATER
#endif

// Clang, GNUC, MSVC warning suppression macros:

#if defined(__clang__)
# pragma clang diagnostic ignored "-Wreserved-user-defined-literal"
# pragma clang diagnostic push
# pragma clang diagnostic ignored "-Wuser-defined-literals"
#elif nssv_COMPILER_GNUC_VERSION >= 480
#  pragma  GCC  diagnostic push
#  pragma  GCC  diagnostic ignored "-Wliteral-suffix"
#endif // __clang__

#if nssv_COMPILER_MSVC_VERSION >= 140
# define nssv_SUPPRESS_MSGSL_WARNING(expr)        [[gsl::suppress(expr)]]
# define nssv_SUPPRESS_MSVC_WARNING(code, descr)  __pragma(warning(suppress: code) )
# define nssv_DISABLE_MSVC_WARNINGS(codes)        __pragma(warning(push))  __pragma(warning(disable: codes))
#else
# define nssv_SUPPRESS_MSGSL_WARNING(expr)
# define nssv_SUPPRESS_MSVC_WARNING(code, descr)
# define nssv_DISABLE_MSVC_WARNINGS(codes)
#endif

#if defined(__clang__)
# define nssv_RESTORE_WARNINGS()  _Pragma("clang diagnostic pop")
#elif nssv_COMPILER_GNUC_VERSION >= 480
#  define nssv_RESTORE_WARNINGS()  _Pragma("GCC diagnostic pop")
#elif nssv_COMPILER_MSVC_VERSION >= 140
# define nssv_RESTORE_WARNINGS()  __pragma(warning(pop ))
#else
# define nssv_RESTORE_WARNINGS()
#endif

// Suppress the following MSVC (GSL) warnings:
// - C4455, non-gsl   : 'operator ""sv': literal suffix identifiers that do not
//                      start with an underscore are reserved
// - C26472, gsl::t.1 : don't use a static_cast for arithmetic conversions;
//                      use brace initialization, gsl::narrow_cast or gsl::narow
// - C26481: gsl::b.1 : don't use pointer arithmetic. Use span instead

nssv_DISABLE_MSVC_WARNINGS( 4455 26481 26472 )
//nssv_DISABLE_CLANG_WARNINGS( "-Wuser-defined-literals" )
//nssv_DISABLE_GNUC_WARNINGS( -Wliteral-suffix )

namespace nonstd { namespace sv_lite {

//
// basic_string_view declaration:
//

template
<
    class CharT,
    class Traits = std::char_traits<CharT>
>
class basic_string_view;

namespace detail {

// support constexpr comparison in C++14;
// for C++17 and later, use provided traits:

template< typename CharT >
inline nssv_constexpr14 int compare( CharT const * s1, CharT const * s2, std::size_t count )
{
    while ( count-- != 0 )
    {
        if ( *s1 < *s2 ) return -1;
        if ( *s1 > *s2 ) return +1;
        ++s1; ++s2;
    }
    return 0;
}

#if nssv_HAVE_BUILTIN_MEMCMP

// specialization of compare() for char, see also generic compare() above:

inline nssv_constexpr14 int compare( char const * s1, char const * s2, std::size_t count )
{
    return nssv_BUILTIN_MEMCMP( s1, s2, count );
}

#endif

#if nssv_HAVE_BUILTIN_STRLEN

// specialization of length() for char, see also generic length() further below:

inline nssv_constexpr std::size_t length( char const * s )
{
    return nssv_BUILTIN_STRLEN( s );
}

#endif

#if defined(__OPTIMIZE__)

// gcc, clang provide __OPTIMIZE__
// Expect tail call optimization to make length() non-recursive:

template< typename CharT >
inline nssv_constexpr std::size_t length( CharT * s, std::size_t result = 0 )
{
    return *s == '\0' ? result : length( s + 1, result + 1 );
}

#else // OPTIMIZE

// non-recursive:

template< typename CharT >
inline nssv_constexpr14 std::size_t length( CharT * s )
{
    std::size_t result = 0;
    while ( *s++ != '\0' )
    {
       ++result;
    }
    return result;
}

#endif // OPTIMIZE

#if nssv_CPP11_OR_GREATER && ! nssv_CPP17_OR_GREATER
#if defined(__OPTIMIZE__)

// gcc, clang provide __OPTIMIZE__
// Expect tail call optimization to make search() non-recursive:

template< class CharT, class Traits = std::char_traits<CharT> >
constexpr const CharT* search( basic_string_view<CharT, Traits> haystack, basic_string_view<CharT, Traits> needle )
{
    return haystack.starts_with( needle ) ? haystack.begin() :
        haystack.empty() ? haystack.end() : search( haystack.substr(1), needle );
}

#else // OPTIMIZE

// non-recursive:

#if nssv_CONFIG_CONSTEXPR11_STD_SEARCH

template< class CharT, class Traits = std::char_traits<CharT> >
constexpr const CharT* search( basic_string_view<CharT, Traits> haystack, basic_string_view<CharT, Traits> needle )
{
    return std::search( haystack.begin(), haystack.end(), needle.begin(), needle.end() );
}

#else // nssv_CONFIG_CONSTEXPR11_STD_SEARCH

template< class CharT, class Traits = std::char_traits<CharT> >
nssv_constexpr14 const CharT* search( basic_string_view<CharT, Traits> haystack, basic_string_view<CharT, Traits> needle )
{
    while ( needle.size() <= haystack.size() )
    {
        if  ( haystack.starts_with(needle) )
        {
            return haystack.cbegin();
        }
        haystack = basic_string_view<CharT, Traits>{ haystack.begin() + 1, haystack.size() - 1U };
    }
    return haystack.cend();
}
#endif // nssv_CONFIG_CONSTEXPR11_STD_SEARCH

#endif // OPTIMIZE
#endif // nssv_CPP11_OR_GREATER && ! nssv_CPP17_OR_GREATER

} // namespace detail

//
// basic_string_view:
//

template
<
    class CharT,
    class Traits /* = std::char_traits<CharT> */
>
class basic_string_view
{
public:
    // Member types:

    typedef Traits traits_type;
    typedef CharT  value_type;

    typedef CharT       * pointer;
    typedef CharT const * const_pointer;
    typedef CharT       & reference;
    typedef CharT const & const_reference;

    typedef const_pointer iterator;
    typedef const_pointer const_iterator;
    typedef std::reverse_iterator< const_iterator > reverse_iterator;
    typedef std::reverse_iterator< const_iterator > const_reverse_iterator;

    typedef std::size_t     size_type;
    typedef std::ptrdiff_t  difference_type;

    // 24.4.2.1 Construction and assignment:

    nssv_constexpr basic_string_view() nssv_noexcept
        : data_( nssv_nullptr )
        , size_( 0 )
    {}

#if nssv_CPP11_OR_GREATER
    nssv_constexpr basic_string_view( basic_string_view const & other ) nssv_noexcept = default;
#else
    nssv_constexpr basic_string_view( basic_string_view const & other ) nssv_noexcept
        : data_( other.data_)
        , size_( other.size_)
    {}
#endif

    nssv_constexpr basic_string_view( CharT const * s, size_type count ) nssv_noexcept // non-standard noexcept
        : data_( s )
        , size_( count )
    {}

    nssv_constexpr basic_string_view( CharT const * s) nssv_noexcept // non-standard noexcept
        : data_( s )
#if nssv_CPP17_OR_GREATER
        , size_( Traits::length(s) )
#elif nssv_CPP11_OR_GREATER
        , size_( detail::length(s) )
#else
        , size_( Traits::length(s) )
#endif
    {}

#if  nssv_HAVE_NULLPTR
# if nssv_HAVE_IS_DELETE
    nssv_constexpr basic_string_view( std::nullptr_t ) nssv_noexcept = delete;
# else
    private: nssv_constexpr basic_string_view( std::nullptr_t ) nssv_noexcept; public:
# endif
#endif

    // Assignment:

#if nssv_CPP11_OR_GREATER
    nssv_constexpr14 basic_string_view & operator=( basic_string_view const & other ) nssv_noexcept = default;
#else
    nssv_constexpr14 basic_string_view & operator=( basic_string_view const & other ) nssv_noexcept
    {
        data_ = other.data_;
        size_ = other.size_;
        return *this;
    }
#endif

    // 24.4.2.2 Iterator support:

    nssv_constexpr const_iterator begin()  const nssv_noexcept { return data_;         }
    nssv_constexpr const_iterator end()    const nssv_noexcept { return data_ + size_; }

    nssv_constexpr const_iterator cbegin() const nssv_noexcept { return begin(); }
    nssv_constexpr const_iterator cend()   const nssv_noexcept { return end();   }

    nssv_constexpr const_reverse_iterator rbegin()  const nssv_noexcept { return const_reverse_iterator( end() );   }
    nssv_constexpr const_reverse_iterator rend()    const nssv_noexcept { return const_reverse_iterator( begin() ); }

    nssv_constexpr const_reverse_iterator crbegin() const nssv_noexcept { return rbegin(); }
    nssv_constexpr const_reverse_iterator crend()   const nssv_noexcept { return rend();   }

    // 24.4.2.3 Capacity:

    nssv_constexpr size_type size()     const nssv_noexcept { return size_; }
    nssv_constexpr size_type length()   const nssv_noexcept { return size_; }
    nssv_constexpr size_type max_size() const nssv_noexcept { return (std::numeric_limits< size_type >::max)(); }

    // since C++20
    nssv_nodiscard nssv_constexpr bool empty() const nssv_noexcept
    {
        return 0 == size_;
    }

    // 24.4.2.4 Element access:

    nssv_constexpr const_reference operator[]( size_type pos ) const
    {
        return data_at( pos );
    }

    nssv_constexpr14 const_reference at( size_type pos ) const
    {
#if nssv_CONFIG_NO_EXCEPTIONS
        assert( pos < size() );
#else
        if ( pos >= size() )
        {
            throw std::out_of_range("nonstd::string_view::at()");
        }
#endif
        return data_at( pos );
    }

    nssv_constexpr const_reference front() const { return data_at( 0 );          }
    nssv_constexpr const_reference back()  const { return data_at( size() - 1 ); }

    nssv_constexpr const_pointer   data()  const nssv_noexcept { return data_; }

    // 24.4.2.5 Modifiers:

    nssv_constexpr14 void remove_prefix( size_type n )
    {
        assert( n <= size() );
        data_ += n;
        size_ -= n;
    }

    nssv_constexpr14 void remove_suffix( size_type n )
    {
        assert( n <= size() );
        size_ -= n;
    }

    nssv_constexpr14 void swap( basic_string_view & other ) nssv_noexcept
    {
        const basic_string_view tmp(other);
        other = *this;
        *this = tmp;
    }

    // 24.4.2.6 String operations:

    size_type copy( CharT * dest, size_type n, size_type pos = 0 ) const
    {
#if nssv_CONFIG_NO_EXCEPTIONS
        assert( pos <= size() );
#else
        if ( pos > size() )
        {
            throw std::out_of_range("nonstd::string_view::copy()");
        }
#endif
        const size_type rlen = (std::min)( n, size() - pos );

        (void) Traits::copy( dest, data() + pos, rlen );

        return rlen;
    }

    nssv_constexpr14 basic_string_view substr( size_type pos = 0, size_type n = npos ) const
    {
#if nssv_CONFIG_NO_EXCEPTIONS
        assert( pos <= size() );
#else
        if ( pos > size() )
        {
            throw std::out_of_range("nonstd::string_view::substr()");
        }
#endif
        return basic_string_view( data() + pos, (std::min)( n, size() - pos ) );
    }

    // compare(), 6x:

    nssv_constexpr14 int compare( basic_string_view other ) const nssv_noexcept // (1)
    {
#if nssv_CPP17_OR_GREATER
        if ( const int result = Traits::compare( data(), other.data(), (std::min)( size(), other.size() ) ) )
#else
        if ( const int result = detail::compare( data(), other.data(), (std::min)( size(), other.size() ) ) )
#endif
        {
            return result;
        }

        return size() == other.size() ? 0 : size() < other.size() ? -1 : 1;
    }

    nssv_constexpr int compare( size_type pos1, size_type n1, basic_string_view other ) const // (2)
    {
        return substr( pos1, n1 ).compare( other );
    }

    nssv_constexpr int compare( size_type pos1, size_type n1, basic_string_view other, size_type pos2, size_type n2 ) const // (3)
    {
        return substr( pos1, n1 ).compare( other.substr( pos2, n2 ) );
    }

    nssv_constexpr int compare( CharT const * s ) const // (4)
    {
        return compare( basic_string_view( s ) );
    }

    nssv_constexpr int compare( size_type pos1, size_type n1, CharT const * s ) const // (5)
    {
        return substr( pos1, n1 ).compare( basic_string_view( s ) );
    }

    nssv_constexpr int compare( size_type pos1, size_type n1, CharT const * s, size_type n2 ) const // (6)
    {
        return substr( pos1, n1 ).compare( basic_string_view( s, n2 ) );
    }

    // 24.4.2.7 Searching:

    // starts_with(), 3x, since C++20:

    nssv_constexpr bool starts_with( basic_string_view v ) const nssv_noexcept  // (1)
    {
        return size() >= v.size() && compare( 0, v.size(), v ) == 0;
    }

    nssv_constexpr bool starts_with( CharT c ) const nssv_noexcept  // (2)
    {
        return starts_with( basic_string_view( &c, 1 ) );
    }

    nssv_constexpr bool starts_with( CharT const * s ) const  // (3)
    {
        return starts_with( basic_string_view( s ) );
    }

    // ends_with(), 3x, since C++20:

    nssv_constexpr bool ends_with( basic_string_view v ) const nssv_noexcept  // (1)
    {
        return size() >= v.size() && compare( size() - v.size(), npos, v ) == 0;
    }

    nssv_constexpr bool ends_with( CharT c ) const nssv_noexcept  // (2)
    {
        return ends_with( basic_string_view( &c, 1 ) );
    }

    nssv_constexpr bool ends_with( CharT const * s ) const  // (3)
    {
        return ends_with( basic_string_view( s ) );
    }

    // find(), 4x:

    nssv_constexpr14 size_type find( basic_string_view v, size_type pos = 0 ) const nssv_noexcept  // (1)
    {
        return assert( v.size() == 0 || v.data() != nssv_nullptr )
            , pos >= size()
            ? npos : to_pos(
#if nssv_CPP11_OR_GREATER && ! nssv_CPP17_OR_GREATER
                detail::search( substr(pos), v )
#else
                std::search( cbegin() + pos, cend(), v.cbegin(), v.cend(), Traits::eq )
#endif
            );
    }

    nssv_constexpr size_type find( CharT c, size_type pos = 0 ) const nssv_noexcept  // (2)
    {
        return find( basic_string_view( &c, 1 ), pos );
    }

    nssv_constexpr size_type find( CharT const * s, size_type pos, size_type n ) const  // (3)
    {
        return find( basic_string_view( s, n ), pos );
    }

    nssv_constexpr size_type find( CharT const * s, size_type pos = 0 ) const  // (4)
    {
        return find( basic_string_view( s ), pos );
    }

    // rfind(), 4x:

    nssv_constexpr14 size_type rfind( basic_string_view v, size_type pos = npos ) const nssv_noexcept  // (1)
    {
        if ( size() < v.size() )
        {
            return npos;
        }

        if ( v.empty() )
        {
            return (std::min)( size(), pos );
        }

        const_iterator last   = cbegin() + (std::min)( size() - v.size(), pos ) + v.size();
        const_iterator result = std::find_end( cbegin(), last, v.cbegin(), v.cend(), Traits::eq );

        return result != last ? size_type( result - cbegin() ) : npos;
    }

    nssv_constexpr14 size_type rfind( CharT c, size_type pos = npos ) const nssv_noexcept  // (2)
    {
        return rfind( basic_string_view( &c, 1 ), pos );
    }

    nssv_constexpr14 size_type rfind( CharT const * s, size_type pos, size_type n ) const  // (3)
    {
        return rfind( basic_string_view( s, n ), pos );
    }

    nssv_constexpr14 size_type rfind( CharT const * s, size_type pos = npos ) const  // (4)
    {
        return rfind( basic_string_view( s ), pos );
    }

    // find_first_of(), 4x:

    nssv_constexpr size_type find_first_of( basic_string_view v, size_type pos = 0 ) const nssv_noexcept  // (1)
    {
        return pos >= size()
            ? npos
            : to_pos( std::find_first_of( cbegin() + pos, cend(), v.cbegin(), v.cend(), Traits::eq ) );
    }

    nssv_constexpr size_type find_first_of( CharT c, size_type pos = 0 ) const nssv_noexcept  // (2)
    {
        return find_first_of( basic_string_view( &c, 1 ), pos );
    }

    nssv_constexpr size_type find_first_of( CharT const * s, size_type pos, size_type n ) const  // (3)
    {
        return find_first_of( basic_string_view( s, n ), pos );
    }

    nssv_constexpr size_type find_first_of(  CharT const * s, size_type pos = 0 ) const  // (4)
    {
        return find_first_of( basic_string_view( s ), pos );
    }

    // find_last_of(), 4x:

    nssv_constexpr size_type find_last_of( basic_string_view v, size_type pos = npos ) const nssv_noexcept  // (1)
    {
        return empty()
            ? npos
            : pos >= size()
            ? find_last_of( v, size() - 1 )
            : to_pos( std::find_first_of( const_reverse_iterator( cbegin() + pos + 1 ), crend(), v.cbegin(), v.cend(), Traits::eq ) );
    }

    nssv_constexpr size_type find_last_of( CharT c, size_type pos = npos ) const nssv_noexcept  // (2)
    {
        return find_last_of( basic_string_view( &c, 1 ), pos );
    }

    nssv_constexpr size_type find_last_of( CharT const * s, size_type pos, size_type count ) const  // (3)
    {
        return find_last_of( basic_string_view( s, count ), pos );
    }

    nssv_constexpr size_type find_last_of( CharT const * s, size_type pos = npos ) const  // (4)
    {
        return find_last_of( basic_string_view( s ), pos );
    }

    // find_first_not_of(), 4x:

    nssv_constexpr size_type find_first_not_of( basic_string_view v, size_type pos = 0 ) const nssv_noexcept  // (1)
    {
        return pos >= size()
            ? npos
            : to_pos( std::find_if( cbegin() + pos, cend(), not_in_view( v ) ) );
    }

    nssv_constexpr size_type find_first_not_of( CharT c, size_type pos = 0 ) const nssv_noexcept  // (2)
    {
        return find_first_not_of( basic_string_view( &c, 1 ), pos );
    }

    nssv_constexpr size_type find_first_not_of( CharT const * s, size_type pos, size_type count ) const  // (3)
    {
        return find_first_not_of( basic_string_view( s, count ), pos );
    }

    nssv_constexpr size_type find_first_not_of( CharT const * s, size_type pos = 0 ) const  // (4)
    {
        return find_first_not_of( basic_string_view( s ), pos );
    }

    // find_last_not_of(), 4x:

    nssv_constexpr size_type find_last_not_of( basic_string_view v, size_type pos = npos ) const nssv_noexcept  // (1)
    {
        return empty()
            ? npos
            : pos >= size()
            ? find_last_not_of( v, size() - 1 )
            : to_pos( std::find_if( const_reverse_iterator( cbegin() + pos + 1 ), crend(), not_in_view( v ) ) );
    }

    nssv_constexpr size_type find_last_not_of( CharT c, size_type pos = npos ) const nssv_noexcept  // (2)
    {
        return find_last_not_of( basic_string_view( &c, 1 ), pos );
    }

    nssv_constexpr size_type find_last_not_of( CharT const * s, size_type pos, size_type count ) const  // (3)
    {
        return find_last_not_of( basic_string_view( s, count ), pos );
    }

    nssv_constexpr size_type find_last_not_of( CharT const * s, size_type pos = npos ) const  // (4)
    {
        return find_last_not_of( basic_string_view( s ), pos );
    }

    // Constants:

#if nssv_CPP17_OR_GREATER
    static nssv_constexpr size_type npos = size_type(-1);
#elif nssv_CPP11_OR_GREATER
    enum : size_type { npos = size_type(-1) };
#else
    enum { npos = size_type(-1) };
#endif

private:
    struct not_in_view
    {
        const basic_string_view v;

        nssv_constexpr explicit not_in_view( basic_string_view v_ ) : v( v_ ) {}

        nssv_constexpr bool operator()( CharT c ) const
        {
            return npos == v.find_first_of( c );
        }
    };

    nssv_constexpr size_type to_pos( const_iterator it ) const
    {
        return it == cend() ? npos : size_type( it - cbegin() );
    }

    nssv_constexpr size_type to_pos( const_reverse_iterator it ) const
    {
        return it == crend() ? npos : size_type( crend() - it - 1 );
    }

    nssv_constexpr const_reference data_at( size_type pos ) const
    {
#if nssv_BETWEEN( nssv_COMPILER_GNUC_VERSION, 1, 500 )
        return data_[pos];
#else
        return assert( pos < size() ), data_[pos];
#endif
    }

private:
    const_pointer data_;
    size_type     size_;

public:
#if nssv_CONFIG_CONVERSION_STD_STRING_CLASS_METHODS

    template< class Allocator >
    basic_string_view( std::basic_string<CharT, Traits, Allocator> const & s ) nssv_noexcept
        : data_( s.data() )
        , size_( s.size() )
    {}

#if nssv_HAVE_EXPLICIT_CONVERSION

    template< class Allocator >
    explicit operator std::basic_string<CharT, Traits, Allocator>() const
    {
        return to_string( Allocator() );
    }

#endif // nssv_HAVE_EXPLICIT_CONVERSION

#if nssv_CPP11_OR_GREATER

    template< class Allocator = std::allocator<CharT> >
    std::basic_string<CharT, Traits, Allocator>
    to_string( Allocator const & a = Allocator() ) const
    {
        return std::basic_string<CharT, Traits, Allocator>( begin(), end(), a );
    }

#else

    std::basic_string<CharT, Traits>
    to_string() const
    {
        return std::basic_string<CharT, Traits>( begin(), end() );
    }

    template< class Allocator >
    std::basic_string<CharT, Traits, Allocator>
    to_string( Allocator const & a ) const
    {
        return std::basic_string<CharT, Traits, Allocator>( begin(), end(), a );
    }

#endif // nssv_CPP11_OR_GREATER

#endif // nssv_CONFIG_CONVERSION_STD_STRING_CLASS_METHODS
};

//
// Non-member functions:
//

// 24.4.3 Non-member comparison functions:
// lexicographically compare two string views (function template):

template< class CharT, class Traits >
nssv_constexpr bool operator== (
    basic_string_view <CharT, Traits> lhs,
    basic_string_view <CharT, Traits> rhs ) nssv_noexcept
{ return lhs.size() == rhs.size() && lhs.compare( rhs ) == 0; }

template< class CharT, class Traits >
nssv_constexpr bool operator!= (
    basic_string_view <CharT, Traits> lhs,
    basic_string_view <CharT, Traits> rhs ) nssv_noexcept
{ return !( lhs == rhs ); }

template< class CharT, class Traits >
nssv_constexpr bool operator< (
    basic_string_view <CharT, Traits> lhs,
    basic_string_view <CharT, Traits> rhs ) nssv_noexcept
{ return lhs.compare( rhs ) < 0; }

template< class CharT, class Traits >
nssv_constexpr bool operator<= (
    basic_string_view <CharT, Traits> lhs,
    basic_string_view <CharT, Traits> rhs ) nssv_noexcept
{ return lhs.compare( rhs ) <= 0; }

template< class CharT, class Traits >
nssv_constexpr bool operator> (
    basic_string_view <CharT, Traits> lhs,
    basic_string_view <CharT, Traits> rhs ) nssv_noexcept
{ return lhs.compare( rhs ) > 0; }

template< class CharT, class Traits >
nssv_constexpr bool operator>= (
    basic_string_view <CharT, Traits> lhs,
    basic_string_view <CharT, Traits> rhs ) nssv_noexcept
{ return lhs.compare( rhs ) >= 0; }

// Let S be basic_string_view<CharT, Traits>, and sv be an instance of S.
// Implementations shall provide sufficient additional overloads marked
// constexpr and noexcept so that an object t with an implicit conversion
// to S can be compared according to Table 67.

#if ! nssv_CPP11_OR_GREATER || nssv_BETWEEN( nssv_COMPILER_MSVC_VERSION, 100, 141 )

// accommodate for older compilers:

// ==

template< class CharT, class Traits>
nssv_constexpr bool operator==(
    basic_string_view<CharT, Traits> lhs,
    CharT const * rhs ) nssv_noexcept
{ return lhs.size() == detail::length( rhs ) && lhs.compare( rhs ) == 0; }

template< class CharT, class Traits>
nssv_constexpr bool operator==(
    CharT const * lhs,
    basic_string_view<CharT, Traits> rhs ) nssv_noexcept
{ return detail::length( lhs ) == rhs.size() && rhs.compare( lhs ) == 0; }

template< class CharT, class Traits>
nssv_constexpr bool operator==(
    basic_string_view<CharT, Traits> lhs,
    std::basic_string<CharT, Traits> rhs ) nssv_noexcept
{ return lhs.size() == rhs.size() && lhs.compare( rhs ) == 0; }

template< class CharT, class Traits>
nssv_constexpr bool operator==(
    std::basic_string<CharT, Traits> rhs,
    basic_string_view<CharT, Traits> lhs ) nssv_noexcept
{ return lhs.size() == rhs.size() && lhs.compare( rhs ) == 0; }

// !=

template< class CharT, class Traits>
nssv_constexpr bool operator!=(
    basic_string_view<CharT, Traits> lhs,
    CharT const * rhs ) nssv_noexcept
{ return !( lhs == rhs ); }

template< class CharT, class Traits>
nssv_constexpr bool operator!=(
    CharT const * lhs,
    basic_string_view<CharT, Traits> rhs ) nssv_noexcept
{ return !( lhs == rhs ); }

template< class CharT, class Traits>
nssv_constexpr bool operator!=(
    basic_string_view<CharT, Traits> lhs,
    std::basic_string<CharT, Traits> rhs ) nssv_noexcept
{ return !( lhs == rhs ); }

template< class CharT, class Traits>
nssv_constexpr bool operator!=(
    std::basic_string<CharT, Traits> rhs,
    basic_string_view<CharT, Traits> lhs ) nssv_noexcept
{ return !( lhs == rhs ); }

// <

template< class CharT, class Traits>
nssv_constexpr bool operator<(
    basic_string_view<CharT, Traits> lhs,
    CharT const * rhs ) nssv_noexcept
{ return lhs.compare( rhs ) < 0; }

template< class CharT, class Traits>
nssv_constexpr bool operator<(
    CharT const * lhs,
    basic_string_view<CharT, Traits> rhs ) nssv_noexcept
{ return rhs.compare( lhs ) > 0; }

template< class CharT, class Traits>
nssv_constexpr bool operator<(
    basic_string_view<CharT, Traits> lhs,
    std::basic_string<CharT, Traits> rhs ) nssv_noexcept
{ return lhs.compare( rhs ) < 0; }

template< class CharT, class Traits>
nssv_constexpr bool operator<(
    std::basic_string<CharT, Traits> rhs,
    basic_string_view<CharT, Traits> lhs ) nssv_noexcept
{ return rhs.compare( lhs ) > 0; }

// <=

template< class CharT, class Traits>
nssv_constexpr bool operator<=(
    basic_string_view<CharT, Traits> lhs,
    CharT const * rhs ) nssv_noexcept
{ return lhs.compare( rhs ) <= 0; }

template< class CharT, class Traits>
nssv_constexpr bool operator<=(
    CharT const * lhs,
    basic_string_view<CharT, Traits> rhs ) nssv_noexcept
{ return rhs.compare( lhs ) >= 0; }

template< class CharT, class Traits>
nssv_constexpr bool operator<=(
    basic_string_view<CharT, Traits> lhs,
    std::basic_string<CharT, Traits> rhs ) nssv_noexcept
{ return lhs.compare( rhs ) <= 0; }

template< class CharT, class Traits>
nssv_constexpr bool operator<=(
    std::basic_string<CharT, Traits> rhs,
    basic_string_view<CharT, Traits> lhs ) nssv_noexcept
{ return rhs.compare( lhs ) >= 0; }

// >

template< class CharT, class Traits>
nssv_constexpr bool operator>(
    basic_string_view<CharT, Traits> lhs,
    CharT const * rhs ) nssv_noexcept
{ return lhs.compare( rhs ) > 0; }

template< class CharT, class Traits>
nssv_constexpr bool operator>(
    CharT const * lhs,
    basic_string_view<CharT, Traits> rhs ) nssv_noexcept
{ return rhs.compare( lhs ) < 0; }

template< class CharT, class Traits>
nssv_constexpr bool operator>(
    basic_string_view<CharT, Traits> lhs,
    std::basic_string<CharT, Traits> rhs ) nssv_noexcept
{ return lhs.compare( rhs ) > 0; }

template< class CharT, class Traits>
nssv_constexpr bool operator>(
    std::basic_string<CharT, Traits> rhs,
    basic_string_view<CharT, Traits> lhs ) nssv_noexcept
{ return rhs.compare( lhs ) < 0; }

// >=

template< class CharT, class Traits>
nssv_constexpr bool operator>=(
    basic_string_view<CharT, Traits> lhs,
    CharT const * rhs ) nssv_noexcept
{ return lhs.compare( rhs ) >= 0; }

template< class CharT, class Traits>
nssv_constexpr bool operator>=(
    CharT const * lhs,
    basic_string_view<CharT, Traits> rhs ) nssv_noexcept
{ return rhs.compare( lhs ) <= 0; }

template< class CharT, class Traits>
nssv_constexpr bool operator>=(
    basic_string_view<CharT, Traits> lhs,
    std::basic_string<CharT, Traits> rhs ) nssv_noexcept
{ return lhs.compare( rhs ) >= 0; }

template< class CharT, class Traits>
nssv_constexpr bool operator>=(
    std::basic_string<CharT, Traits> rhs,
    basic_string_view<CharT, Traits> lhs ) nssv_noexcept
{ return rhs.compare( lhs ) <= 0; }

#else // newer compilers:

#define nssv_BASIC_STRING_VIEW_I(T,U)  typename std::decay< basic_string_view<T,U> >::type

#if defined(_MSC_VER)       // issue 40
# define nssv_MSVC_ORDER(x)  , int=x
#else
# define nssv_MSVC_ORDER(x)  /*, int=x*/
#endif

// ==

template< class CharT, class Traits  nssv_MSVC_ORDER(1) >
nssv_constexpr bool operator==(
         basic_string_view  <CharT, Traits> lhs,
    nssv_BASIC_STRING_VIEW_I(CharT, Traits) rhs ) nssv_noexcept
{ return lhs.size() == rhs.size() && lhs.compare( rhs ) == 0; }

template< class CharT, class Traits  nssv_MSVC_ORDER(2) >
nssv_constexpr bool operator==(
    nssv_BASIC_STRING_VIEW_I(CharT, Traits) lhs,
         basic_string_view  <CharT, Traits> rhs ) nssv_noexcept
{ return lhs.size() == rhs.size() && lhs.compare( rhs ) == 0; }

// !=

template< class CharT, class Traits  nssv_MSVC_ORDER(1) >
nssv_constexpr bool operator!= (
         basic_string_view  < CharT, Traits > lhs,
    nssv_BASIC_STRING_VIEW_I( CharT, Traits ) rhs ) nssv_noexcept
{ return !( lhs == rhs ); }

template< class CharT, class Traits  nssv_MSVC_ORDER(2) >
nssv_constexpr bool operator!= (
    nssv_BASIC_STRING_VIEW_I( CharT, Traits ) lhs,
         basic_string_view  < CharT, Traits > rhs ) nssv_noexcept
{ return !( lhs == rhs ); }

// <

template< class CharT, class Traits  nssv_MSVC_ORDER(1) >
nssv_constexpr bool operator< (
         basic_string_view  < CharT, Traits > lhs,
    nssv_BASIC_STRING_VIEW_I( CharT, Traits ) rhs ) nssv_noexcept
{ return lhs.compare( rhs ) < 0; }

template< class CharT, class Traits  nssv_MSVC_ORDER(2) >
nssv_constexpr bool operator< (
    nssv_BASIC_STRING_VIEW_I( CharT, Traits ) lhs,
         basic_string_view  < CharT, Traits > rhs ) nssv_noexcept
{ return lhs.compare( rhs ) < 0; }

// <=

template< class CharT, class Traits  nssv_MSVC_ORDER(1) >
nssv_constexpr bool operator<= (
         basic_string_view  < CharT, Traits > lhs,
    nssv_BASIC_STRING_VIEW_I( CharT, Traits ) rhs ) nssv_noexcept
{ return lhs.compare( rhs ) <= 0; }

template< class CharT, class Traits  nssv_MSVC_ORDER(2) >
nssv_constexpr bool operator<= (
    nssv_BASIC_STRING_VIEW_I( CharT, Traits ) lhs,
         basic_string_view  < CharT, Traits > rhs ) nssv_noexcept
{ return lhs.compare( rhs ) <= 0; }

// >

template< class CharT, class Traits  nssv_MSVC_ORDER(1) >
nssv_constexpr bool operator> (
         basic_string_view  < CharT, Traits > lhs,
    nssv_BASIC_STRING_VIEW_I( CharT, Traits ) rhs ) nssv_noexcept
{ return lhs.compare( rhs ) > 0; }

template< class CharT, class Traits  nssv_MSVC_ORDER(2) >
nssv_constexpr bool operator> (
    nssv_BASIC_STRING_VIEW_I( CharT, Traits ) lhs,
         basic_string_view  < CharT, Traits > rhs ) nssv_noexcept
{ return lhs.compare( rhs ) > 0; }

// >=

template< class CharT, class Traits  nssv_MSVC_ORDER(1) >
nssv_constexpr bool operator>= (
         basic_string_view  < CharT, Traits > lhs,
    nssv_BASIC_STRING_VIEW_I( CharT, Traits ) rhs ) nssv_noexcept
{ return lhs.compare( rhs ) >= 0; }

template< class CharT, class Traits  nssv_MSVC_ORDER(2) >
nssv_constexpr bool operator>= (
    nssv_BASIC_STRING_VIEW_I( CharT, Traits ) lhs,
         basic_string_view  < CharT, Traits > rhs ) nssv_noexcept
{ return lhs.compare( rhs ) >= 0; }

#undef nssv_MSVC_ORDER
#undef nssv_BASIC_STRING_VIEW_I

#endif // compiler-dependent approach to comparisons

// 24.4.4 Inserters and extractors:

#if ! nssv_CONFIG_NO_STREAM_INSERTION

namespace detail {

template< class Stream >
void write_padding( Stream & os, std::streamsize n )
{
    for ( std::streamsize i = 0; i < n; ++i )
        os.rdbuf()->sputc( os.fill() );
}

template< class Stream, class View >
Stream & write_to_stream( Stream & os, View const & sv )
{
    typename Stream::sentry sentry( os );

    if ( !sentry )
        return os;

    const std::streamsize length = static_cast<std::streamsize>( sv.length() );

    // Whether, and how, to pad:
    const bool      pad = ( length < os.width() );
    const bool left_pad = pad && ( os.flags() & std::ios_base::adjustfield ) == std::ios_base::right;

    if ( left_pad )
        write_padding( os, os.width() - length );

    // Write span characters:
    os.rdbuf()->sputn( sv.begin(), length );

    if ( pad && !left_pad )
        write_padding( os, os.width() - length );

    // Reset output stream width:
    os.width( 0 );

    return os;
}

} // namespace detail

template< class CharT, class Traits >
std::basic_ostream<CharT, Traits> &
operator<<(
    std::basic_ostream<CharT, Traits>& os,
    basic_string_view <CharT, Traits> sv )
{
    return detail::write_to_stream( os, sv );
}

#endif // nssv_CONFIG_NO_STREAM_INSERTION

// Several typedefs for common character types are provided:

typedef basic_string_view<char>      string_view;
typedef basic_string_view<wchar_t>   wstring_view;
#if nssv_HAVE_WCHAR16_T
typedef basic_string_view<char16_t>  u16string_view;
typedef basic_string_view<char32_t>  u32string_view;
#endif

}} // namespace nonstd::sv_lite

//
// 24.4.6 Suffix for basic_string_view literals:
//

#if nssv_HAVE_USER_DEFINED_LITERALS

namespace nonstd {
nssv_inline_ns namespace literals {
nssv_inline_ns namespace string_view_literals {

#if nssv_CONFIG_STD_SV_OPERATOR && nssv_HAVE_STD_DEFINED_LITERALS

nssv_constexpr nonstd::sv_lite::string_view operator""sv( const char* str, size_t len ) nssv_noexcept  // (1)
{
    return nonstd::sv_lite::string_view{ str, len };
}

nssv_constexpr nonstd::sv_lite::u16string_view operator""sv( const char16_t* str, size_t len ) nssv_noexcept  // (2)
{
    return nonstd::sv_lite::u16string_view{ str, len };
}

nssv_constexpr nonstd::sv_lite::u32string_view operator""sv( const char32_t* str, size_t len ) nssv_noexcept  // (3)
{
    return nonstd::sv_lite::u32string_view{ str, len };
}

nssv_constexpr nonstd::sv_lite::wstring_view operator""sv( const wchar_t* str, size_t len ) nssv_noexcept  // (4)
{
    return nonstd::sv_lite::wstring_view{ str, len };
}

#endif // nssv_CONFIG_STD_SV_OPERATOR && nssv_HAVE_STD_DEFINED_LITERALS

#if nssv_CONFIG_USR_SV_OPERATOR

nssv_constexpr nonstd::sv_lite::string_view operator""_sv( const char* str, size_t len ) nssv_noexcept  // (1)
{
    return nonstd::sv_lite::string_view{ str, len };
}

nssv_constexpr nonstd::sv_lite::u16string_view operator""_sv( const char16_t* str, size_t len ) nssv_noexcept  // (2)
{
    return nonstd::sv_lite::u16string_view{ str, len };
}

nssv_constexpr nonstd::sv_lite::u32string_view operator""_sv( const char32_t* str, size_t len ) nssv_noexcept  // (3)
{
    return nonstd::sv_lite::u32string_view{ str, len };
}

nssv_constexpr nonstd::sv_lite::wstring_view operator""_sv( const wchar_t* str, size_t len ) nssv_noexcept  // (4)
{
    return nonstd::sv_lite::wstring_view{ str, len };
}

#endif // nssv_CONFIG_USR_SV_OPERATOR

}}} // namespace nonstd::literals::string_view_literals

#endif

//
// Extensions for std::string:
//

#if nssv_CONFIG_CONVERSION_STD_STRING_FREE_FUNCTIONS

namespace nonstd {
namespace sv_lite {

// Exclude MSVC 14 (19.00): it yields ambiguous to_string():

#if nssv_CPP11_OR_GREATER && nssv_COMPILER_MSVC_VERSION != 140

template< class CharT, class Traits, class Allocator = std::allocator<CharT> >
std::basic_string<CharT, Traits, Allocator>
to_string( basic_string_view<CharT, Traits> v, Allocator const & a = Allocator() )
{
    return std::basic_string<CharT,Traits, Allocator>( v.begin(), v.end(), a );
}

#else

template< class CharT, class Traits >
std::basic_string<CharT, Traits>
to_string( basic_string_view<CharT, Traits> v )
{
    return std::basic_string<CharT, Traits>( v.begin(), v.end() );
}

template< class CharT, class Traits, class Allocator >
std::basic_string<CharT, Traits, Allocator>
to_string( basic_string_view<CharT, Traits> v, Allocator const & a )
{
    return std::basic_string<CharT, Traits, Allocator>( v.begin(), v.end(), a );
}

#endif // nssv_CPP11_OR_GREATER

template< class CharT, class Traits, class Allocator >
basic_string_view<CharT, Traits>
to_string_view( std::basic_string<CharT, Traits, Allocator> const & s )
{
    return basic_string_view<CharT, Traits>( s.data(), s.size() );
}

}} // namespace nonstd::sv_lite

#endif // nssv_CONFIG_CONVERSION_STD_STRING_FREE_FUNCTIONS

//
// make types and algorithms available in namespace nonstd:
//

namespace nonstd {

using sv_lite::basic_string_view;
using sv_lite::string_view;
using sv_lite::wstring_view;

#if nssv_HAVE_WCHAR16_T
using sv_lite::u16string_view;
#endif
#if nssv_HAVE_WCHAR32_T
using sv_lite::u32string_view;
#endif

// literal "sv"

using sv_lite::operator==;
using sv_lite::operator!=;
using sv_lite::operator<;
using sv_lite::operator<=;
using sv_lite::operator>;
using sv_lite::operator>=;

#if ! nssv_CONFIG_NO_STREAM_INSERTION
using sv_lite::operator<<;
#endif

#if nssv_CONFIG_CONVERSION_STD_STRING_FREE_FUNCTIONS
using sv_lite::to_string;
using sv_lite::to_string_view;
#endif

} // namespace nonstd

// 24.4.5 Hash support (C++11):

// Note: The hash value of a string view object is equal to the hash value of
// the corresponding string object.

#if nssv_HAVE_STD_HASH

namespace std {

template<>
struct hash< nonstd::string_view >
{
public:
    std::size_t operator()( nonstd::string_view v ) const nssv_noexcept
    {
        return std::hash<std::string>()( std::string( v.data(), v.size() ) );
    }
};

template<>
struct hash< nonstd::wstring_view >
{
public:
    std::size_t operator()( nonstd::wstring_view v ) const nssv_noexcept
    {
        return std::hash<std::wstring>()( std::wstring( v.data(), v.size() ) );
    }
};

template<>
struct hash< nonstd::u16string_view >
{
public:
    std::size_t operator()( nonstd::u16string_view v ) const nssv_noexcept
    {
        return std::hash<std::u16string>()( std::u16string( v.data(), v.size() ) );
    }
};

template<>
struct hash< nonstd::u32string_view >
{
public:
    std::size_t operator()( nonstd::u32string_view v ) const nssv_noexcept
    {
        return std::hash<std::u32string>()( std::u32string( v.data(), v.size() ) );
    }
};

} // namespace std

#endif // nssv_HAVE_STD_HASH

nssv_RESTORE_WARNINGS()

#endif // nssv_HAVE_STD_STRING_VIEW
#endif // NONSTD_SV_LITE_H_INCLUDED

#endif

#ifdef CSV_HAS_CXX20
#include <ranges>
#endif

namespace csv {
#ifdef _MSC_VER
#pragma region Compatibility Macros
#endif
    /**
     *  @def IF_CONSTEXPR
     *  Expands to `if constexpr` in C++17 and `if` otherwise
     *
     *  @def CONSTEXPR_VALUE
     *  Expands to `constexpr` in C++17 and `const` otherwise.
     *  Mainly used for global variables.
     *
     *  @def CONSTEXPR
     *  Expands to `constexpr` in decent compilers and `inline` otherwise.
     *  Intended for functions and methods.
     */

// Allows static assertions without specifying a message
#define STATIC_ASSERT(x) static_assert(x, "Assertion failed")

#ifdef NDEBUG
    #define CSV_DEBUG_ASSERT(x) ((void)sizeof(x), (void)0)
#else
    #define CSV_DEBUG_ASSERT(x) assert(x)
#endif

#ifdef CSV_HAS_CXX17
     /** @typedef string_view
      *  The string_view class used by this library.
      */
    using string_view = std::string_view;
#else
     /** @typedef string_view
      *  The string_view class used by this library.
      */
    using string_view = nonstd::string_view;
#endif

#ifdef CSV_HAS_CXX17
    #define IF_CONSTEXPR if constexpr
    #define CONSTEXPR_VALUE constexpr

    #define CONSTEXPR_17 constexpr
#else
    #define IF_CONSTEXPR if
    #define CONSTEXPR_VALUE const

    #define CONSTEXPR_17 inline
#endif

#ifdef CSV_HAS_CXX14
    template<bool B, class T = void>
    using enable_if_t = std::enable_if_t<B, T>;

    #define CONSTEXPR_14 constexpr
    #define CONSTEXPR_VALUE_14 constexpr
#else
    template<bool B, class T = void>
    using enable_if_t = typename std::enable_if<B, T>::type;

    #define CONSTEXPR_14 inline
    #define CONSTEXPR_VALUE_14 const
#endif

    namespace internals {
        template<bool B, class T = void>
        using enable_if_t = csv::enable_if_t<B, T>;
    }

#ifdef CSV_HAS_CXX17
    template<typename F, typename... Args>
    using invoke_result_t = typename std::invoke_result<F, Args...>::type;
#else
    template<typename F, typename... Args>
    using invoke_result_t = typename std::result_of<F(Args...)>::type;
#endif

    template<typename... Ts>
    using void_t = void;

    template<typename F, typename ReturnType, typename Enable, typename... Args>
    struct is_invocable_returning_impl : std::false_type {};

    template<typename F, typename ReturnType, typename... Args>
    struct is_invocable_returning_impl<
        F,
        ReturnType,
        void_t<invoke_result_t<F, Args...>>,
        Args...
    > : std::integral_constant<
        bool,
        std::is_convertible<invoke_result_t<F, Args...>, ReturnType>::value
    > {};

    template<typename F, typename ReturnType, typename... Args>
    struct is_invocable_returning : is_invocable_returning_impl<F, ReturnType, void, Args...> {};

    // Resolves g++ bug with regard to constexpr methods.
    // Keep this gated to C++17+, since C++11/14 pedantic mode rejects constexpr
    // non-static members when the enclosing class is non-literal.
    // See: https://stackoverflow.com/questions/36489369/constexpr-non-static-member-function-with-non-constexpr-constructor-gcc-clang-d
#if defined(__GNUC__) && !defined(__clang__)
    #if defined(CSV_HAS_CXX17) && (((__GNUC__ == 7) && (__GNUC_MINOR__ >= 2)) || (__GNUC__ >= 8))
        #define CONSTEXPR constexpr
    #endif
#else
    #ifdef CSV_HAS_CXX17
        #define CONSTEXPR constexpr
    #endif
#endif

#ifndef CONSTEXPR
#define CONSTEXPR inline
#endif

#ifdef _MSC_VER
#pragma endregion
#endif

    namespace internals {
        template<typename T, typename = void>
        struct is_hashable : std::false_type {};

        template<typename T>
        struct is_hashable<T, csv::void_t<decltype(std::hash<T>{}(std::declval<const T&>()))>>
            : std::true_type {};

        template<typename T, typename = void>
        struct is_equality_comparable : std::false_type {};

        template<typename T>
        struct is_equality_comparable<T, csv::void_t<decltype(
            std::declval<const T&>() == std::declval<const T&>())>> : std::true_type {};

        template<typename T>
        class lazy_shared_ptr {
        public:
            lazy_shared_ptr() = default;
            lazy_shared_ptr(const lazy_shared_ptr&) = delete;
            lazy_shared_ptr& operator=(const lazy_shared_ptr&) = delete;

            lazy_shared_ptr(lazy_shared_ptr&& other) noexcept {
                *this = std::move(other);
            }

            lazy_shared_ptr& operator=(lazy_shared_ptr&& other) noexcept {
                if (this != &other) {
                    value_ = std::move(other.value_);
#if CSV_ENABLE_THREADS
                    reset_flag(init_once_);
                    reset_flag(other.init_once_);
#endif
                }

                return *this;
            }

            template<typename Factory>
            T& get_or_create(Factory&& factory) const {
#if CSV_ENABLE_THREADS
                std::call_once(init_once_, [this, &factory]() {
                    // A move may have supplied an already initialized value.
                    if (!value_) value_ = factory();
                });
#else
                if (!value_) {
                    value_ = factory();
                }
#endif
                return *value_;
            }

            T* get() const noexcept {
                return value_.get();
            }

        private:
            mutable std::shared_ptr<T> value_ = nullptr;
#if CSV_ENABLE_THREADS
            // Structural edits and moves require exclusive access. A completed
            // flag would suppress initialization after assigning an empty cache.
            // std::once_flag cannot be assigned, so rebuild it in place.
            static void reset_flag(std::once_flag& flag) noexcept {
                flag.~once_flag();
                ::new (static_cast<void*>(&flag)) std::once_flag();
            }

            mutable std::once_flag init_once_;
#endif
        };

        #ifdef CSV_HAS_CXX20
        #ifdef _MSC_VER
        #pragma region CXX20 Concepts
        #endif

        template<typename T>
        concept csv_string_field_range =
            std::ranges::input_range<std::remove_reference_t<T>>
            && std::convertible_to<
                std::ranges::range_reference_t<std::remove_reference_t<T>>,
                csv::string_view
            >;

        template<typename T>
        concept has_to_sv_range = requires(const std::remove_reference_t<T>& value) {
            { value.to_sv_range() } -> std::ranges::input_range;
            requires std::convertible_to<
                std::ranges::range_reference_t<decltype(value.to_sv_range())>,
                csv::string_view
            >;
        };

        template<typename T>
        concept csv_row_like = csv_string_field_range<T> || has_to_sv_range<T>;

        template<typename T>
        concept csv_write_rows_input_range =
            std::ranges::input_range<std::remove_reference_t<T>>
            && csv_row_like<
                std::ranges::range_reference_t<std::remove_reference_t<T>>
            >;

        #ifdef _MSC_VER
        #pragma endregion
        #endif
        #endif

        // PAGE_SIZE macro could be already defined by the host system.
#if defined(PAGE_SIZE)
#undef PAGE_SIZE
#endif

// Get operating system specific details
#if defined(_WIN32)
        inline int getpagesize() {
            _SYSTEM_INFO sys_info = {};
            GetSystemInfo(&sys_info);
            return std::max(sys_info.dwPageSize, sys_info.dwAllocationGranularity);
        }

        CSV_INLINE_VARIABLE const int PAGE_SIZE = getpagesize();
#elif defined(__linux__) 
        CSV_INLINE_VARIABLE const int PAGE_SIZE = getpagesize();
#else
        /** Size of a memory page in bytes. Used by
         *  csv::internals::CSVFieldArray when allocating blocks.
         */
        CSV_INLINE_VARIABLE const int PAGE_SIZE = 4096;
#endif

        /** Default source-input budget per parser worker (10MB).
         * 
         * CRITICAL INVARIANT: Field boundaries at chunk transitions must be preserved.
         * Bug #280 was caused by fields spanning chunk boundaries being corrupted.
         * 
         * @note Tests must exceed the total budget to cross window boundaries.
         */
        CSV_INLINE_VARIABLE constexpr size_t CSV_CHUNK_SIZE_DEFAULT = 10000000; // 10MB

        /** Type used to represent the location of a CSV byte within a larger chunk. */
        typedef std::uint32_t CSVChunkIndex;

        CSV_INLINE_VARIABLE CONSTEXPR_VALUE_14 CSVChunkIndex CSV_CHUNK_INDEX_MAX = (std::numeric_limits<CSVChunkIndex>::max)();

        CSV_INLINE_VARIABLE CONSTEXPR_VALUE_14 size_t CSV_CHUNK_SIZE_MAX = CSV_CHUNK_INDEX_MAX;

        /** Minimum supported custom chunk size for CSVFormat::chunk_size().
         *
         * This lower bound allows memory-constrained environments to reduce parser
         * buffer size while avoiding pathological tiny-buffer overhead.
         */
        CSV_INLINE_VARIABLE constexpr size_t CSV_CHUNK_SIZE_FLOOR = 500 * 1024; // 500KB

        /** Bytes read from the start of a source to resolve its format (header,
         *  delimiter guessing) before the first parsing window.
         *
         *  The mmap backend rewinds this preview to its last complete row, so the
         *  boundary fuzzer uses this value to place syntax at mmap's first window.
         */
        CSV_INLINE_VARIABLE constexpr size_t CSV_HEAD_PREVIEW_SIZE = 500000;

        /** Default minimum source size before speculative parallel parsing is considered. */
        CSV_INLINE_VARIABLE constexpr size_t CSV_SPECULATIVE_PARALLEL_MIN_BYTES = 50ull * 1024ull * 1024ull; // 50MB

        template<typename T>
        inline bool is_equal(T a, T b, T epsilon = 0.001) {
            /** Returns true if two floating point values are about the same */
            static_assert(std::is_floating_point<T>::value, "T must be a floating point type.");
            return std::abs(a - b) < epsilon;
        }

        /**  @typedef ParseFlags
         *   An enum used for describing the significance of each character
         *   with respect to CSV parsing
         *
         *   @see quote_escape_flag
         */
        enum class ParseFlags {
            QUOTE_ESCAPE_QUOTE = 0, /**< A quote inside or terminating a quote_escaped field */
            QUOTE = 2 | 1,          /**< Characters which may signify a quote escape */
            NOT_SPECIAL = 4,        /**< Characters with no special meaning or escaped delimiters and newlines */
            DELIMITER = 4 | 1,      /**< Characters which signify a new field */
            CARRIAGE_RETURN = 4 | 2, /**< Characters which signify a carriage return */
            NEWLINE = 4 | 2 | 1     /**< Characters which signify a new row */
        };

        /** Transform the ParseFlags given the context of whether or not the current
         *  field is quote escaped */
        constexpr ParseFlags quote_escape_flag(ParseFlags flag, bool quote_escape) noexcept {
            return (ParseFlags)((int)flag & ~((int)ParseFlags::QUOTE * quote_escape));
        }

        // Assumed to be true by parsing functions: allows for testing
        // if an item is DELIMITER or NEWLINE with a >= statement
        STATIC_ASSERT(ParseFlags::DELIMITER < ParseFlags::CARRIAGE_RETURN);
        STATIC_ASSERT(ParseFlags::DELIMITER < ParseFlags::NEWLINE);
        STATIC_ASSERT(ParseFlags::CARRIAGE_RETURN < ParseFlags::NEWLINE);

        /** Optimizations for reducing branching in parsing loop
         *
         *  Idea: The meaning of all non-quote characters changes depending
         *  on whether or not the parser is in a quote-escaped mode (0 or 1)
         */
        STATIC_ASSERT(quote_escape_flag(ParseFlags::NOT_SPECIAL, false) == ParseFlags::NOT_SPECIAL);
        STATIC_ASSERT(quote_escape_flag(ParseFlags::QUOTE, false) == ParseFlags::QUOTE);
        STATIC_ASSERT(quote_escape_flag(ParseFlags::DELIMITER, false) == ParseFlags::DELIMITER);
        STATIC_ASSERT(quote_escape_flag(ParseFlags::CARRIAGE_RETURN, false) == ParseFlags::CARRIAGE_RETURN);
        STATIC_ASSERT(quote_escape_flag(ParseFlags::NEWLINE, false) == ParseFlags::NEWLINE);

        STATIC_ASSERT(quote_escape_flag(ParseFlags::NOT_SPECIAL, true) == ParseFlags::NOT_SPECIAL);
        STATIC_ASSERT(quote_escape_flag(ParseFlags::QUOTE, true) == ParseFlags::QUOTE_ESCAPE_QUOTE);
        STATIC_ASSERT(quote_escape_flag(ParseFlags::DELIMITER, true) == ParseFlags::NOT_SPECIAL);
        STATIC_ASSERT(quote_escape_flag(ParseFlags::CARRIAGE_RETURN, true) == ParseFlags::NOT_SPECIAL);
        STATIC_ASSERT(quote_escape_flag(ParseFlags::NEWLINE, true) == ParseFlags::NOT_SPECIAL);

        /** An array which maps ASCII chars to a parsing flag */
        using ParseFlagMap = std::array<ParseFlags, 256>;

        /** An array which maps ASCII chars to a flag indicating if it is whitespace */
        using WhitespaceMap = std::array<bool, 256>;
    }

    /** Integer indicating a requested column wasn't found. */
    CSV_INLINE_VARIABLE constexpr int CSV_NOT_FOUND = -1;

    /** Offset to convert char into array index. */
    CSV_INLINE_VARIABLE constexpr unsigned CHAR_OFFSET = std::numeric_limits<char>::is_signed ? 128 : 0;
}

namespace csv {
    /**
    * @enum CSVConversionError
    * @brief Non-throwing CSVField conversion result.
    *
    * Returned by CSVField::as() inside std::expected, and used internally by
    * CSVField::get() and CSVField::try_get() to keep throwing and non-throwing
    * conversions on the same rules.
    *
    * @sa csv_conversion_error_message()
    */
    enum class CSVConversionError {
        /** Conversion succeeded. */
        None = 0,

        /** The field is not compatible with the requested target type. */
        NotANumber,

        /** The parsed value does not fit in the requested target type. */
        Overflow,

        /** A floating point field was requested as an integral type. */
        FloatToInt,

        /** A negative value was requested as an unsigned type. */
        NegativeToUnsigned
    };

    namespace internals {
        typedef const char* csv_error_message;

        CSV_INLINE_VARIABLE CONSTEXPR_VALUE_14 csv_error_message CSV_CONVERSION_ERROR_MESSAGES[] = {
            "",
            "Not a number.",
            "Overflow error.",
            "Attempted to convert a floating point value to an integral type.",
            "Negative numbers cannot be converted to unsigned types."
        };
    }

    /** Return a stable human-readable description for a CSVConversionError. */
    inline const char* csv_conversion_error_message(CSVConversionError error) noexcept {
        const size_t index = static_cast<size_t>(error);
        return index < (sizeof(internals::CSV_CONVERSION_ERROR_MESSAGES) / sizeof(internals::CSV_CONVERSION_ERROR_MESSAGES[0]))
            ? internals::CSV_CONVERSION_ERROR_MESSAGES[index]
            : internals::CSV_CONVERSION_ERROR_MESSAGES[static_cast<size_t>(CSVConversionError::NotANumber)];
    }

    /** Operational failures reported through CSVError. */
    enum class CSVErrorCode {
        None,                /**< Success, including end-of-stream without a row. */
        InvalidArgument,     /**< Invalid operation input, such as a null stream or zero batch size. */
        InvalidFormat,       /**< Conflicting parsing characters or an unresolved delimiter query. */
        InvalidChunkSize,    /**< Configured read-window size is outside the supported byte limits. */
        OpenFailed,          /**< A native file could not be opened, including initial input mapping. */
        MappingFailed,       /**< A subsequent input-file region could not be memory-mapped; see CSVError::system. */
        ReadFailed,          /**< The input stream reported an I/O failure rather than ordinary EOF. */
        WriteFailed,         /**< Writing, flushing, or closing the output failed. */
        UnsupportedEncoding, /**< A UTF-16/UTF-32 BOM was found; transcode the input to UTF-8 first. */
        RowTooLarge,         /**< A complete record could not fit within the configured read window. */
        RowLengthMismatch,   /**< A record's field count violates the configured variable-column policy. */
        ColumnNotFound,      /**< A requested name is absent from the visible column schema. */
        IndexOutOfBounds,    /**< A row/column position exceeds the visible schema or physical record width. */
        ConversionFailed,   /**< A DataFrame field/key conversion failed; context describes the cause. */
        MissingKeyColumn,    /**< Keyed construction has an empty key-column name or a name absent from the schema. */
        KeyNotFound,         /**< A requested row key is absent from the frame's key index. */
        DuplicateKey,        /**< A key conflicts with an existing row under the requested insertion/duplicate policy. */
        UnkeyedFrame,        /**< A key-based operation was requested on a positional-only frame. */
        ReadOnlyProxy,       /**< Mutation was requested through a cell, row, or column without edit permission. */
        InvalidProxy,        /**< A proxy is unbound or a column proxy was invalidated by structural mutation. */
        KeyColumnProtected,  /**< Removing the column that supplies the frame's stored keys is prohibited. */
        UnsupportedOperation, /**< The operation cannot be performed for this frame, such as inserting into a custom-key frame. */
        SizeLimitExceeded    /**< Combined preserved string-view key bytes exceed std::string::max_size(). */
    };

    /** A diagnostic whose text remains valid for the lifetime of the error.
     *  Static messages are borrowed; dynamic messages are owned. Copies preserve
     *  that lifetime, and moved-from errors are cleared. Success and EOF clear
     *  the error without allocating.
     *  Explicit errors cover library validation and I/O, not allocation failures
     *  or exceptions thrown by user callbacks. Partial progress is not rolled back.
     */
    struct CSVError {
        CSVErrorCode code = CSVErrorCode::None;
        std::error_code system;
        /** Diagnostic text; use set_context() to replace it with an owned copy. */
        csv::string_view context;

        CSVError() = default;
        /** Copy runtime text, including temporary strings and exception messages. */
        CSVError(CSVErrorCode value, csv::string_view message) : code(value) {
            this->set_context(message);
        }
        CSVError(const CSVError& other)
            : code(other.code), system(other.system), context(other.context) {
            if (other.owned_context_) this->set_context(other.context);
        }
        CSVError(CSVError&& other) noexcept
            : code(other.code), system(other.system), context(other.context),
              owned_context_(std::move(other.owned_context_)) {
            other.clear();
        }
        CSVError& operator=(const CSVError& other) {
            if (this != &other) {
                CSVError copy(other);
                *this = std::move(copy);
            }
            return *this;
        }
        CSVError& operator=(CSVError&& other) noexcept {
            if (this != &other) {
                code = other.code;
                system = other.system;
                context = other.context;
                owned_context_ = std::move(other.owned_context_);
                other.clear();
            }
            return *this;
        }

        /** Borrow text that must remain valid for the program's lifetime. */
        static CSVError from_static(CSVErrorCode value, csv::string_view message) noexcept {
            CSVError error;
            error.code = value;
            error.context = message;
            return error;
        }

        /** Replace the context with an owned copy; accepts views into this error. */
        void set_context(csv::string_view message) {
            std::unique_ptr<char[]> buffer;
            if (!message.empty()) {
                buffer.reset(new char[message.size()]);
                std::memcpy(buffer.get(), message.data(), message.size());
            }
            context = message.empty() ? csv::string_view()
                : csv::string_view(buffer.get(), message.size());
            owned_context_ = std::move(buffer);
        }
        explicit operator bool() const noexcept { return code != CSVErrorCode::None; }
        void clear() noexcept {
            code = CSVErrorCode::None;
            system.clear();
            context = csv::string_view();
            owned_context_.reset();
        }
        std::string message() const {
            const std::string text = context.empty() ? std::string() : std::string(context);
            return system ? text + ": " + system.message() : text;
        }

    private:
        // Keep success and borrowed static diagnostics allocation-free.
        std::unique_ptr<char[]> owned_context_;
    };

    namespace internals {
        inline bool fail(CSVError& error, CSVErrorCode code, csv::string_view message) {
            error = CSVError(code, message);
            return false;
        }

        // Use only for literals or other text with static lifetime. Runtime
        // pointers (notably exception::what()) must use the owning fail().
        inline bool fail_static(CSVError& error, CSVErrorCode code, csv::string_view message) noexcept {
            error = CSVError::from_static(code, message);
            return false;
        }
    }
}

namespace csv {
    namespace internals {
        CSV_INLINE_VARIABLE CONSTEXPR_VALUE_14 char ERROR_CANNOT_OPEN_FILE[] = "Cannot open file ";
        CSV_INLINE_VARIABLE CONSTEXPR_VALUE_14 char ERROR_FAILED_OPEN_WRITE[] = "Failed to open file for writing: ";
        CSV_INLINE_VARIABLE CONSTEXPR_VALUE_14 char ERROR_STREAM_READ_FAILURE[] = "StreamParser read failure";
        CSV_INLINE_VARIABLE CONSTEXPR_VALUE_14 char ERROR_UNSUPPORTED_UTF16[] =
            "UTF-16 encoded CSV input is not supported directly. Please transcode to UTF-8 before parsing.";
        CSV_INLINE_VARIABLE CONSTEXPR_VALUE_14 char ERROR_UNSUPPORTED_UTF32[] =
            "UTF-32 encoded CSV input is not supported directly. Please transcode to UTF-8 before parsing.";
        CSV_INLINE_VARIABLE CONSTEXPR_VALUE_14 char ERROR_ROW_TOO_SHORT[] = "Line too short ";
        CSV_INLINE_VARIABLE CONSTEXPR_VALUE_14 char ERROR_ROW_TOO_LONG[] = "Line too long ";
        CSV_INLINE_VARIABLE CONSTEXPR_VALUE_14 char ERROR_ROW_LARGER_THAN_CHUNK_PREFIX[] =
            "End of file not reached and no more records parsed. "
            "This likely indicates a CSV row larger than the chunk size of ";
        CSV_INLINE_VARIABLE CONSTEXPR_VALUE_14 char ERROR_ROW_LARGER_THAN_CHUNK_SUFFIX[] =
            " bytes. Use CSVFormat::chunk_size() to increase the chunk size.";
        CSV_INLINE_VARIABLE CONSTEXPR_VALUE_14 char ERROR_COLUMN_NOT_FOUND[] = "Column not found: ";
        CSV_INLINE_VARIABLE CONSTEXPR_VALUE_14 char ERROR_COLUMN_INDEX_OUT_OF_BOUNDS[] = "Column index out of bounds.";
        CSV_INLINE_VARIABLE CONSTEXPR_VALUE_14 char ERROR_COLUMN_INDEX_OUT_OF_RANGE[] = "Column index out of range.";
        CSV_INLINE_VARIABLE CONSTEXPR_VALUE_14 char CSV_ERROR_INDEX_OUT_OF_BOUNDS[] = "Index out of bounds.";
        CSV_INLINE_VARIABLE CONSTEXPR_VALUE_14 char ERROR_CANNOT_EDIT_CONST_DF_CELL[] = "Cannot edit a const DataFrame cell.";
        CSV_INLINE_VARIABLE CONSTEXPR_VALUE_14 char ERROR_CANNOT_ERASE_CONST_DF_ROW[] = "Cannot erase a const DataFrame row.";
        CSV_INLINE_VARIABLE CONSTEXPR_VALUE_14 char ERROR_COLUMN_APPLY_STATE_COUNT[] =
            "column_parallel_apply() requires one state object per column.";
        CSV_INLINE_VARIABLE CONSTEXPR_VALUE_14 char ERROR_COLUMN_APPLY_SUBSET_STATE_COUNT[] =
            "column_parallel_apply() subset overload requires one state object per selected column.";
        CSV_INLINE_VARIABLE CONSTEXPR_VALUE_14 char ERROR_COLUMN_APPLY_INVALID_INDEX[] =
            "column_parallel_apply() subset overload received an invalid column index.";
        CSV_INLINE_VARIABLE CONSTEXPR_VALUE_14 char ERROR_KEY_COLUMN_EMPTY[] = "Key column cannot be empty.";
        CSV_INLINE_VARIABLE CONSTEXPR_VALUE_14 char ERROR_KEY_COLUMN_NOT_FOUND[] = "Key column not found: ";
        CSV_INLINE_VARIABLE CONSTEXPR_VALUE_14 char ERROR_KEY_COLUMN_VALUE[] = "Error retrieving key column value: ";
        CSV_INLINE_VARIABLE CONSTEXPR_VALUE_14 char ERROR_DUPLICATE_KEY[] = "Duplicate key encountered.";
        CSV_INLINE_VARIABLE CONSTEXPR_VALUE_14 char ERROR_UNKEYED_DATA_FRAME[] =
            "This DataFrame was created without a key column.";
        CSV_INLINE_VARIABLE CONSTEXPR_VALUE_14 char ERROR_KEY_NOT_FOUND[] = "Key not found.";
        CSV_INLINE_VARIABLE CONSTEXPR_VALUE_14 char ERROR_CHUNK_PARALLEL_APPLY_ZERO[] =
            "chunk_parallel_apply() requires a non-zero chunk size.";
        CSV_INLINE_VARIABLE CONSTEXPR_VALUE_14 char ERROR_READER_NULL_STREAM[] = "CSVReader requires a non-null stream";
        CSV_INLINE_VARIABLE CONSTEXPR_VALUE_14 char ERROR_MULTIPLE_DELIMITERS[] =
            "There is more than one possible delimiter.";
        CSV_INLINE_VARIABLE CONSTEXPR_VALUE_14 char ERROR_CHAR_OVERLAP_PREFIX[] =
            "There should be no overlap between the quote character, "
            "the set of possible delimiters "
            "and the set of whitespace characters. Offending characters: ";

        inline std::string make_prefixed_message(const char* prefix, csv::string_view value) {
            return std::string(prefix) + std::string(value);
        }

        inline std::string make_chunk_size_error(size_t floor, size_t provided) {
            return std::string("Chunk size must be at least ") + std::to_string(floor)
                + " bytes (500KB). Provided: " + std::to_string(provided);
        }

        inline std::string make_chunk_size_ceiling_error(size_t ceiling, size_t provided) {
            return std::string("Chunk size must fit in uint32_t. Maximum: ") + std::to_string(ceiling)
                + ". Provided: " + std::to_string(provided);
        }

        inline std::string make_row_larger_than_chunk_message(size_t chunk_size) {
            return std::string(ERROR_ROW_LARGER_THAN_CHUNK_PREFIX)
                + std::to_string(chunk_size)
                + ERROR_ROW_LARGER_THAN_CHUNK_SUFFIX;
        }

        inline std::string make_mmap_failure_message(
            const std::string& filename,
            size_t offset,
            size_t length
        ) {
            return "Memory mapping failed during CSV parsing: file='" + filename
                + "' offset=" + std::to_string(offset)
                + " length=" + std::to_string(length);
        }

        inline std::string make_char_overlap_error(const std::set<char>& offenders) {
            std::string err_msg = ERROR_CHAR_OVERLAP_PREFIX;

            size_t i = 0;
            for (std::set<char>::const_iterator it = offenders.begin(); it != offenders.end(); ++it, ++i) {
                err_msg += "'";
                err_msg += *it;
                err_msg += "'";

                if (i + 1 < offenders.size()) {
                    err_msg += ", ";
                }
            }

            err_msg += '.';
            return err_msg;
        }

#if CSV_EXCEPTIONS_ENABLED
        /** Translate explicit library failures while preserving legacy exception categories. */
        inline void throw_error(const CSVError& error) {
            switch (error.code) {
            case CSVErrorCode::None:
                return;
            case CSVErrorCode::MappingFailed:
                throw std::system_error(error.system, std::string(error.context));
            case CSVErrorCode::InvalidArgument:
            case CSVErrorCode::InvalidChunkSize:
                throw std::invalid_argument(std::string(error.context));
            case CSVErrorCode::SizeLimitExceeded:
                throw std::length_error(std::string(error.context));
            default:
                throw std::runtime_error(std::string(error.context));
            }
        }

        // Keep the former inline throw sites transparent to the optimizer.
        // Outlining these helpers changes code generation in field loops.
        [[noreturn]] CSV_FORCE_INLINE void throw_out_of_range(const CSVError& error) {
            throw std::out_of_range(std::string(error.context));
        }

        inline void throw_dataframe_error(const CSVError& error) {
            if (!error) return;
            // Generic row bounds retain their historical runtime_error.
            if (error.code == CSVErrorCode::ColumnNotFound || error.code == CSVErrorCode::KeyNotFound ||
                (error.code == CSVErrorCode::IndexOutOfBounds && error.context != CSV_ERROR_INDEX_OUT_OF_BOUNDS))
                throw_out_of_range(error);
            throw_error(error);
        }

        // Check the error before returning the value. The operation may
        // produce a move-only result or report ordinary EOF without error.
        template<void (*Translate)(const CSVError&) = throw_error, class Operation>
        CSV_FORCE_INLINE auto checked_call(Operation&& operation)
            -> decltype(operation(std::declval<CSVError&>())) {
            CSVError error;
            auto result = operation(error);
            Translate(error);
            return result;
        }

        template<class Operation>
        CSV_FORCE_INLINE auto checked_dataframe(Operation&& operation)
            -> decltype(operation(std::declval<CSVError&>())) {
            return checked_call<throw_dataframe_error>(operation);
        }

        [[noreturn]] inline void throw_failed_open_for_writing(const std::string& filename) {
            throw std::runtime_error(std::string(ERROR_FAILED_OPEN_WRITE) + filename);
        }

        [[noreturn]] inline void throw_null_stream() {
            throw std::invalid_argument(ERROR_READER_NULL_STREAM);
        }

        [[noreturn]] CSV_FORCE_INLINE void throw_conversion_error(CSVConversionError error) {
            throw std::runtime_error(csv_conversion_error_message(error));
        }

        // Physical field bounds use runtime_error. Schema bounds use
        // out_of_range, including full-row map conversion.
        [[noreturn]] CSV_FORCE_INLINE void throw_field_index_out_of_bounds() {
            throw std::runtime_error(CSV_ERROR_INDEX_OUT_OF_BOUNDS);
        }

        [[noreturn]] inline void throw_column_not_found(csv::string_view column) {
            throw std::runtime_error(make_prefixed_message(ERROR_COLUMN_NOT_FOUND, column));
        }

        [[noreturn]] inline void throw_column_index_out_of_bounds() {
            throw std::out_of_range(ERROR_COLUMN_INDEX_OUT_OF_BOUNDS);
        }
#endif
    }
}

#ifdef CSV_HAS_CXX17
#include <optional>
#endif

// For CSVField
// For CSVField

#ifdef CSV_HAS_CXX17
#include <optional>
#endif
#ifdef CSV_HAS_CXX23
#if defined(__has_include)
#if __has_include(<expected>)
#include <expected>
#ifdef __cpp_lib_expected
#define CSV_HAS_STD_EXPECTED
#endif
#endif
#endif
#endif
#ifdef CSV_HAS_CXX20
#include <ranges>
#endif
 
/*
classify_scalar, version 1.1.4
https://github.com/vincentlaucsb/classify_scalar

MIT License

Copyright (c) 2026 Vincent La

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

#if defined(CLASSIFY_SCALAR_VERSION)
#if CLASSIFY_SCALAR_VERSION >= 10104
#define CLASSIFY_SCALAR_SKIP_HEADER
#else
#error "A newer classify_scalar.hpp was included after an older copy. Include the newest copy first."
#endif
#else
#define CLASSIFY_SCALAR_VERSION_MAJOR 1
#define CLASSIFY_SCALAR_VERSION_MINOR 1
#define CLASSIFY_SCALAR_VERSION_PATCH 4
#define CLASSIFY_SCALAR_VERSION 10104
#endif

#ifndef CLASSIFY_SCALAR_SKIP_HEADER

#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4127)
#endif

#if defined(_MSVC_LANG)
#define CLASSIFY_SCALAR_CPLUSPLUS _MSVC_LANG
#else
#define CLASSIFY_SCALAR_CPLUSPLUS __cplusplus
#endif

#if CLASSIFY_SCALAR_CPLUSPLUS >= 202002L
#define CLASSIFY_SCALAR_HAS_CXX20
#endif

#if CLASSIFY_SCALAR_CPLUSPLUS >= 201703L
#define CLASSIFY_SCALAR_HAS_CXX17
#endif

#if CLASSIFY_SCALAR_CPLUSPLUS >= 201402L
#define CLASSIFY_SCALAR_HAS_CXX14
#endif

#if defined(_WIN32) || defined(__LITTLE_ENDIAN__) \
    || (defined(__BYTE_ORDER__) && defined(__ORDER_LITTLE_ENDIAN__) && (__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__))
#define CLASSIFY_SCALAR_TRUE_U32 0x65757274U
#define CLASSIFY_SCALAR_FALSE_PREFIX_U32 0x736c6166U
#else
#define CLASSIFY_SCALAR_TRUE_U32 0x74727565U
#define CLASSIFY_SCALAR_FALSE_PREFIX_U32 0x66616c73U
#endif

#if defined(__clang__) || defined(__GNUC__)
#define CLASSIFY_SCALAR_CONST __attribute__((__const__))
#else
#define CLASSIFY_SCALAR_CONST
#endif

#if defined(CLASSIFY_SCALAR_DISABLE_FORCE_INLINE)
#define CLASSIFY_SCALAR_FORCE_INLINE inline
#elif defined(_MSC_VER)
#define CLASSIFY_SCALAR_FORCE_INLINE __forceinline
#elif defined(__clang__) || defined(__GNUC__)
#define CLASSIFY_SCALAR_FORCE_INLINE inline __attribute__((__always_inline__))
#else
#define CLASSIFY_SCALAR_FORCE_INLINE inline
#endif

#ifdef CLASSIFY_SCALAR_HAS_CXX14
#define CLASSIFY_SCALAR_CONSTEXPR_14 constexpr
#define CLASSIFY_SCALAR_CONSTEXPR_VALUE_14 constexpr
#define CLASSIFY_SCALAR_LOCAL_TABLE_VALUE_14 constexpr
#else
#define CLASSIFY_SCALAR_CONSTEXPR_14 inline
#define CLASSIFY_SCALAR_CONSTEXPR_VALUE_14 const
// C++11 cannot constexpr-build the lookup tables below, so local statics must
// stay mutable while their runtime initializer writes table entries.
#define CLASSIFY_SCALAR_LOCAL_TABLE_VALUE_14
#endif

#ifdef CLASSIFY_SCALAR_HAS_CXX17
#define IF_CONSTEXPR if constexpr
#define CLASSIFY_SCALAR_CONSTEXPR_17 constexpr
#define CLASSIFY_SCALAR_CONSTEXPR_VALUE_17 constexpr
#else
#define IF_CONSTEXPR if
#define CLASSIFY_SCALAR_CONSTEXPR_17 inline
#define CLASSIFY_SCALAR_CONSTEXPR_VALUE_17 const
#endif

#ifdef CLASSIFY_SCALAR_HAS_CXX20
#include <concepts>
#endif

#if CLASSIFY_SCALAR_CPLUSPLUS >= 201703L
#include <charconv>
#include <string_view>
#endif

#if defined(CLASSIFY_SCALAR_HAS_CXX17) || defined(CLASSIFY_SCALAR_FLOAT_BACKEND_HEADER)
#endif

#ifdef CLASSIFY_SCALAR_FLOAT_BACKEND_HEADER
#include CLASSIFY_SCALAR_FLOAT_BACKEND_HEADER
#ifndef CLASSIFY_SCALAR_FLOAT_FROM_CHARS
#error "The floating backend header must define CLASSIFY_SCALAR_FLOAT_FROM_CHARS."
#endif
#endif

#if defined(CLASSIFY_SCALAR_HAS_CXX17) && !defined(CLASSIFY_SCALAR_DISABLE_STD_FLOAT_FROM_CHARS)
// A build-system compile/link probe may override the standard feature macro.
// A negative probe must not fall through to the feature-macro fallback.
#if defined(CLASSIFY_SCALAR_USE_STD_FLOAT_FROM_CHARS)
#if CLASSIFY_SCALAR_USE_STD_FLOAT_FROM_CHARS
#define CLASSIFY_SCALAR_HAS_STD_FLOAT_FROM_CHARS
#endif
#elif defined(__cpp_lib_to_chars) && __cpp_lib_to_chars >= 201611L
#define CLASSIFY_SCALAR_HAS_STD_FLOAT_FROM_CHARS
#endif
#endif

namespace classify_scalar {

/// Built-in scalar classification ids returned by classify_scalar().
enum ScalarKind : int {
    /// Empty input after optional ASCII trimming.
    scalar_null = 0,
    /// Input did not match any enabled scalar policy.
    scalar_string = 1,
    /// Case-insensitive "true" or "false".
    scalar_bool = 2,
    /// Signed 8-bit integer, including 0x-prefixed hexadecimal.
    scalar_int8 = 3,
    /// Reserved for future unsigned 8-bit integer classification.
    scalar_uint8 = 4,
    /// Signed 16-bit integer, including 0x-prefixed hexadecimal.
    scalar_int16 = 5,
    /// Reserved for future unsigned 16-bit integer classification.
    scalar_uint16 = 6,
    /// Signed 32-bit integer, including 0x-prefixed hexadecimal.
    scalar_int32 = 7,
    /// Reserved for future unsigned 32-bit integer classification.
    scalar_uint32 = 8,
    /// Signed 64-bit integer, including 0x-prefixed hexadecimal.
    scalar_int64 = 9,
    /// Reserved for future unsigned 64-bit integer classification.
    scalar_uint64 = 10,
    /// Well-formed decimal integer outside the int64 range.
    scalar_bigint = 11,
    /// Floating-point literal parsed as finite double.
    scalar_float = 12,
    /// Well-formed floating-point literal outside the built-in finite double conversion envelope.
    scalar_bigfloat = 13,
    /// Conservative ISO date/date-time value, stored as UTC unix milliseconds when parsed.
    scalar_timestamp = 14,
    /// Reserved sentinel for invalid integration results.
    scalar_invalid = -2,
    /// First id available for user-defined scalar kinds.
    scalar_custom_begin = 1024
};

/// Include these entries at the top of a custom scalar enum.
#define CLASSIFY_SCALAR_BUILTINS \
    scalar_null = ::classify_scalar::scalar_null, \
    scalar_string = ::classify_scalar::scalar_string, \
    scalar_bool = ::classify_scalar::scalar_bool, \
    scalar_int8 = ::classify_scalar::scalar_int8, \
    scalar_uint8 = ::classify_scalar::scalar_uint8, \
    scalar_int16 = ::classify_scalar::scalar_int16, \
    scalar_uint16 = ::classify_scalar::scalar_uint16, \
    scalar_int32 = ::classify_scalar::scalar_int32, \
    scalar_uint32 = ::classify_scalar::scalar_uint32, \
    scalar_int64 = ::classify_scalar::scalar_int64, \
    scalar_uint64 = ::classify_scalar::scalar_uint64, \
    scalar_bigint = ::classify_scalar::scalar_bigint, \
    scalar_float = ::classify_scalar::scalar_float, \
    scalar_bigfloat = ::classify_scalar::scalar_bigfloat, \
    scalar_timestamp = ::classify_scalar::scalar_timestamp, \
    scalar_invalid = ::classify_scalar::scalar_invalid, \
    scalar_custom_begin = ::classify_scalar::scalar_custom_begin - 1

/// Non-owning half-open character span [first, last).
struct scalar_span {
    scalar_span() noexcept : first(nullptr), last(nullptr) {}
    scalar_span(const char* first_, const char* last_) noexcept : first(first_), last(last_) {}

    const char* first;
    const char* last;
};

/// Output object used when only the scalar kind is needed.
struct classify_only_output {
    template<ScalarKind, typename T>
    void set(T) const noexcept {}
};

namespace detail {
namespace integer {

/// Mapping of integer kinds to their rank for easy comparison.
CLASSIFY_SCALAR_CONSTEXPR_VALUE_14 std::array<unsigned, 9> kind_rank_table = {{
    1U, // scalar_int8
    1U, // scalar_uint8
    2U, // scalar_int16
    2U, // scalar_uint16
    3U, // scalar_int32
    3U, // scalar_uint32
    4U, // scalar_int64
    4U, // scalar_uint64
    5U  // scalar_bigint
}};

/// True when kind is one of the built-in signed integer widths.
CLASSIFY_SCALAR_CONST CLASSIFY_SCALAR_CONSTEXPR_14 bool is_signed_integer_kind(ScalarKind kind) noexcept {
    return kind == scalar_int8 || kind == scalar_int16 || kind == scalar_int32 || kind == scalar_int64;
}

/// True when kind is one of the reserved unsigned integer widths.
CLASSIFY_SCALAR_CONST CLASSIFY_SCALAR_CONSTEXPR_14 bool is_unsigned_integer_kind(ScalarKind kind) noexcept {
    return kind == scalar_uint8 || kind == scalar_uint16 || kind == scalar_uint32 || kind == scalar_uint64;
}

/// True when kind is any built-in integer or bigint classification.
CLASSIFY_SCALAR_CONST CLASSIFY_SCALAR_CONSTEXPR_14 bool is_integer_kind(ScalarKind kind) noexcept {
    return is_signed_integer_kind(kind) || is_unsigned_integer_kind(kind) || kind == scalar_bigint;
}

/// Rank integer widths from smallest to largest; non-integers return 0.
CLASSIFY_SCALAR_CONST CLASSIFY_SCALAR_CONSTEXPR_14 unsigned integer_kind_rank(ScalarKind kind) noexcept {
    constexpr auto offset = static_cast<unsigned>(scalar_int8);
    return kind >= scalar_int8 && kind <= scalar_bigint ?
         kind_rank_table[static_cast<unsigned>(kind) - offset] : 0U;
}

/// True when parsed_integer_kind can be stored by target_integer_kind.
CLASSIFY_SCALAR_CONST CLASSIFY_SCALAR_CONSTEXPR_14 bool integer_kind_fits_in(
    ScalarKind parsed_integer_kind,
    ScalarKind target_integer_kind) noexcept {
    return is_signed_integer_kind(parsed_integer_kind)
        && is_signed_integer_kind(target_integer_kind)
        && integer_kind_rank(parsed_integer_kind) <= integer_kind_rank(target_integer_kind);
}

/// Return the narrowest signed integer scalar kind that can store value.
CLASSIFY_SCALAR_CONST CLASSIFY_SCALAR_CONSTEXPR_14 ScalarKind classify_integer_kind(std::int64_t value) noexcept {
    if (value >= 0) {
        return value <= static_cast<std::int64_t>(std::numeric_limits<std::int8_t>::max())
            ? scalar_int8
            : value <= static_cast<std::int64_t>(std::numeric_limits<std::int16_t>::max())
            ? scalar_int16
            : value <= static_cast<std::int64_t>(std::numeric_limits<std::int32_t>::max())
            ? scalar_int32
            : scalar_int64;
    }

    return value >= static_cast<std::int64_t>(std::numeric_limits<std::int8_t>::min())
        ? scalar_int8
        : value >= static_cast<std::int64_t>(std::numeric_limits<std::int16_t>::min())
        ? scalar_int16
        : value >= static_cast<std::int64_t>(std::numeric_limits<std::int32_t>::min())
        ? scalar_int32
        : scalar_int64;
}

} // namespace integer
} // namespace detail

/// Built-in output adapter for numeric, bool, and timestamp storage.
struct builtin_output_refs {
    builtin_output_refs(long double& number_, std::int64_t& integer_, bool& boolean_) noexcept
        : number(number_), integer(integer_), boolean(boolean_), timestamp(nullptr) {}

    builtin_output_refs(
        long double& number_,
        std::int64_t& integer_,
        bool& boolean_,
        std::uint64_t& timestamp_) noexcept
        : number(number_),
          integer(integer_),
          boolean(boolean_),
          timestamp(&timestamp_) {}

    template<ScalarKind Kind>
    typename std::enable_if<Kind >= scalar_int8 && Kind <= scalar_int64 && ((Kind - scalar_int8) % 2 == 0), void>::type
    set(std::int64_t value) const noexcept {
        integer = value;
    }

    template<ScalarKind Kind>
    typename std::enable_if<Kind == scalar_float, void>::type set(long double value) const noexcept {
        number = value;
    }

    template<ScalarKind Kind>
    typename std::enable_if<Kind == scalar_bool, void>::type set(bool value) const noexcept {
        boolean = value;
    }

    template<ScalarKind Kind>
    typename std::enable_if<Kind == scalar_timestamp, void>::type set(std::uint64_t value) const noexcept {
        if (timestamp)
            *timestamp = value;
    }

    long double& number;
    std::int64_t& integer;
    bool& boolean;
    std::uint64_t* timestamp;
};

/// Create the standard built-in output adapter.
CLASSIFY_SCALAR_FORCE_INLINE builtin_output_refs output_refs(long double& number, std::int64_t& integer, bool& boolean) noexcept {
    return builtin_output_refs(number, integer, boolean);
}

enum class ParseFlag : unsigned char {
    /// Any byte with no scalar-classification meaning in the active parse table.
    other,
    /// ASCII digit bytes '0' through '9'.
    digit,
    /// Active decimal separator byte, '.' by default.
    decimal
};

namespace detail {

template<typename Enum>
struct has_custom_scalar_begin {
    template<typename T>
    static char test(decltype(T::scalar_custom_begin)*);

    template<typename>
    static long test(...);

    enum { value = sizeof(test<Enum>(nullptr)) == sizeof(char) };
};

template<typename Enum, bool HasCustomBegin>
struct custom_scalar_enum_guard {
    static_assert(HasCustomBegin, "custom scalar enums should include CLASSIFY_SCALAR_BUILTINS");

    static constexpr int cast_to_int(Enum value) noexcept {
        return static_cast<int>(value);
    }

    static constexpr int cast_scalar_kind(ScalarKind value) noexcept {
        return static_cast<int>(value);
    }
};

template<typename Enum>
struct custom_scalar_enum_guard<Enum, true> {
    static_assert(
        static_cast<int>(Enum::scalar_custom_begin) == scalar_custom_begin - 1,
        "custom scalar enum has an invalid scalar_custom_begin sentinel");

    static constexpr int cast_to_int(Enum value) noexcept {
        return static_cast<int>(value);
    }

    static constexpr int cast_scalar_kind(ScalarKind value) noexcept {
        return static_cast<int>(value);
    }
};

template<typename Kind, bool IsScalarKind>
struct scalar_kind_cast_impl;

template<typename Kind>
struct scalar_kind_cast_impl<Kind, false> {
    static_assert(std::is_enum<Kind>::value, "custom scalar kind type must be an enum");

    static constexpr Kind from_scalar_kind(ScalarKind value) noexcept {
        return static_cast<Kind>(custom_scalar_enum_guard<
            Kind,
            has_custom_scalar_begin<Kind>::value>::cast_scalar_kind(value));
    }

    template<typename Enum>
    static constexpr Kind from_enum(Enum value) noexcept {
        return static_cast<Kind>(custom_scalar_enum_guard<
            Enum,
            has_custom_scalar_begin<Enum>::value>::cast_to_int(value));
    }
};

template<typename Kind>
struct scalar_kind_cast_impl<Kind, true> {
    static constexpr ScalarKind from_scalar_kind(ScalarKind value) noexcept {
        return value;
    }

    template<typename Enum>
    static constexpr ScalarKind from_enum(Enum value) noexcept {
        return static_cast<ScalarKind>(custom_scalar_enum_guard<
            Enum,
            has_custom_scalar_begin<Enum>::value>::cast_to_int(value));
    }
};

template<typename Kind>
constexpr Kind scalar_kind_cast(ScalarKind value) noexcept {
    return scalar_kind_cast_impl<
        Kind,
        std::is_same<Kind, ScalarKind>::value>::from_scalar_kind(value);
}

template<typename Kind, typename Enum>
constexpr typename std::enable_if<std::is_enum<Enum>::value && !std::is_same<Enum, ScalarKind>::value, Kind>::type
scalar_kind_cast(Enum value) noexcept {
    return scalar_kind_cast_impl<
        Kind,
        std::is_same<Kind, ScalarKind>::value>::from_enum(value);
}

CLASSIFY_SCALAR_FORCE_INLINE bool is_ascii_space(const char c) noexcept {
    static CLASSIFY_SCALAR_CONSTEXPR_VALUE_14 bool table[256] = {
        false, false, false, false, false, false, false, false,
        false, true, true, true, true, true, false, false,
        false, false, false, false, false, false, false, false,
        false, false, false, false, false, false, false, false,
        true
    };
    return table[static_cast<unsigned char>(c)];
}

template<char DecimalSymbol>
CLASSIFY_SCALAR_CONST CLASSIFY_SCALAR_CONSTEXPR_14 ParseFlag classify_ascii_char(const unsigned char c) noexcept {
    return c >= '0' && c <= '9' ? ParseFlag::digit
        : c == static_cast<unsigned char>(DecimalSymbol) ? ParseFlag::decimal
        : ParseFlag::other;
}

template<std::size_t... Indexes>
struct index_sequence {};

template<std::size_t Count, std::size_t... Indexes>
struct make_index_sequence_impl : make_index_sequence_impl<Count - 1, Count - 1, Indexes...> {};

template<std::size_t... Indexes>
struct make_index_sequence_impl<0, Indexes...> {
    typedef index_sequence<Indexes...> type;
};

template<std::size_t Count>
struct make_index_sequence {
    typedef typename make_index_sequence_impl<Count>::type type;
};

struct parse_table_type {
    ParseFlag values[256];

    CLASSIFY_SCALAR_CONSTEXPR_14 ParseFlag operator[](unsigned char value) const noexcept {
        return values[value];
    }
};

struct dispatch_table_type {
    unsigned char values[256];

    CLASSIFY_SCALAR_CONSTEXPR_14 unsigned char operator[](unsigned char value) const noexcept {
        return values[value];
    }
};

struct parse_state {
    enum Sign : unsigned char {
        no_sign,
        positive_sign,
        negative_sign
    };

    parse_state(const char* first_, const char* last_) noexcept
        : first(first_),
          last(last_),
          current(first_),
          numeric_first(first_),
          sign(no_sign) {}

    const char* first;
    const char* last;
    const char* current;
    const char* numeric_first;
    Sign sign;
};

#ifdef CLASSIFY_SCALAR_HAS_CXX20
template<typename Policy>
concept scalar_policy = requires(
    unsigned char c,
    const Policy& policy,
    parse_state& state,
    classify_only_output& output) {
    { Policy::matches_leading(c) } -> std::convertible_to<bool>;
    policy.on_dispatch(state, output);
};
#endif

CLASSIFY_SCALAR_CONSTEXPR_VALUE_14 unsigned char no_dispatch_policy = 255U;

template<unsigned char Index, typename... Policies>
struct dispatch_index_impl;

template<unsigned char Index>
struct dispatch_index_impl<Index> {
    CLASSIFY_SCALAR_CONST CLASSIFY_SCALAR_CONSTEXPR_14 static unsigned char value(unsigned char) noexcept {
        return no_dispatch_policy;
    }
};

template<unsigned char Index, typename First, typename... Rest>
struct dispatch_index_impl<Index, First, Rest...> {
    CLASSIFY_SCALAR_CONST CLASSIFY_SCALAR_CONSTEXPR_14 static unsigned char value(unsigned char c) noexcept {
        return First::matches_leading(c)
            ? Index
            : dispatch_index_impl<static_cast<unsigned char>(Index + 1U), Rest...>::value(c);
    }
};

template<std::size_t Index, std::size_t Count>
struct policy_dispatch_impl {
    template<typename Kind, typename Tuple, typename Output>
    CLASSIFY_SCALAR_FORCE_INLINE static Kind call(
        const unsigned char policy_index,
        const Tuple& policies,
        parse_state& state,
        Output& output) noexcept {
        typedef typename std::remove_reference<Tuple>::type tuple_type;
        typedef typename std::tuple_element<Index, tuple_type>::type policy_type;

        if (policy_index > Index)
            return policy_dispatch_impl<Index + 1U, Count>::template call<Kind>(policy_index, policies, state, output);

        if (policy_index == Index || policy_type::matches_leading(static_cast<unsigned char>(*state.first))) {
            const Kind kind = scalar_kind_cast<Kind>(std::get<Index>(policies).on_dispatch(state, output));
            if (kind != scalar_kind_cast<Kind>(scalar_string))
                return kind;
        }

        return policy_dispatch_impl<Index + 1U, Count>::template call<Kind>(policy_index, policies, state, output);
    }
};

template<std::size_t Count>
struct policy_dispatch_impl<Count, Count> {
    template<typename Kind, typename Tuple, typename Output>
    CLASSIFY_SCALAR_FORCE_INLINE static Kind call(
        unsigned char,
        const Tuple&,
        parse_state&,
        Output&) noexcept {
        return scalar_kind_cast<Kind>(scalar_string);
    }
};

template<typename... Policies>
#ifdef CLASSIFY_SCALAR_HAS_CXX20
requires (scalar_policy<Policies> && ...)
#endif
struct policy_pack {
    typedef std::tuple<Policies...> tuple_type;

    policy_pack() noexcept : policies() {}

    explicit policy_pack(Policies... policies_) noexcept
        : policies(policies_...) {}

    CLASSIFY_SCALAR_CONST CLASSIFY_SCALAR_CONSTEXPR_14 static unsigned char dispatch_index(unsigned char c) noexcept {
        return dispatch_index_impl<0U, Policies...>::value(c);
    }

    template<typename Kind = ScalarKind, typename Output>
    CLASSIFY_SCALAR_FORCE_INLINE Kind dispatch(
        const unsigned char policy_index,
        parse_state& state,
        Output& output) const noexcept {
        return policy_dispatch_impl<0U, sizeof...(Policies)>::template call<Kind>(policy_index, policies, state, output);
    }

    tuple_type policies;
};

template<char DecimalSymbol, std::size_t... Indexes>
CLASSIFY_SCALAR_CONSTEXPR_14 parse_table_type build_parse_table(index_sequence<Indexes...>) noexcept {
    return parse_table_type{{classify_ascii_char<DecimalSymbol>(static_cast<unsigned char>(Indexes))...}};
}

template<char DecimalSymbol>
CLASSIFY_SCALAR_FORCE_INLINE const parse_table_type& parse_table() noexcept {
    static CLASSIFY_SCALAR_LOCAL_TABLE_VALUE_14 parse_table_type table =
        build_parse_table<DecimalSymbol>(typename make_index_sequence<256>::type());
    return table;
}

template<typename PolicyPack, std::size_t... Indexes>
CLASSIFY_SCALAR_CONSTEXPR_14 dispatch_table_type build_dispatch_table(index_sequence<Indexes...>) noexcept {
    return dispatch_table_type{{PolicyPack::dispatch_index(static_cast<unsigned char>(Indexes))...}};
}

template<typename PolicyPack>
CLASSIFY_SCALAR_FORCE_INLINE const dispatch_table_type& dispatch_table() noexcept {
    static CLASSIFY_SCALAR_LOCAL_TABLE_VALUE_14 dispatch_table_type table =
        build_dispatch_table<PolicyPack>(typename make_index_sequence<256>::type());
    return table;
}

CLASSIFY_SCALAR_CONSTEXPR_17 std::array<char, 256> create_ascii_lower_table() noexcept {
    std::array<char, 256> table = {};
    for (std::size_t i = 0; i < table.size(); ++i) {
        table[i] = static_cast<char>(i);
    }
    for (unsigned char i = 0; i < 26; ++i) {
        table[static_cast<unsigned char>('A' + i)] = static_cast<char>('a' + i);
    }
    return table;
}

CLASSIFY_SCALAR_CONSTEXPR_VALUE_17 std::array<char, 256> ascii_lower_chars = create_ascii_lower_table();

CLASSIFY_SCALAR_CONSTEXPR_17 std::array<bool, 256> create_ascii_digits_table() noexcept {
    std::array<bool, 256> table = {};
    for (unsigned char i = 0; i < 10; ++i) {
        table[static_cast<unsigned char>('0' + i)] = true;
    }
    return table;
}

CLASSIFY_SCALAR_CONSTEXPR_VALUE_17 std::array<bool, 256> ascii_digits = create_ascii_digits_table();

CLASSIFY_SCALAR_CONSTEXPR_VALUE_14 unsigned char invalid_digit_value = 255U;

CLASSIFY_SCALAR_CONSTEXPR_17 std::array<unsigned char, 256> create_digit_values_table() noexcept {
    std::array<unsigned char, 256> table = {};
    for (std::size_t i = 0; i < table.size(); ++i) {
        table[i] = invalid_digit_value;
    }
    for (unsigned char i = 0; i < 10; ++i) {
        table[static_cast<unsigned char>('0' + i)] = i;
    }
    for (unsigned char i = 0; i < 26; ++i) {
        table[static_cast<unsigned char>('A' + i)] = static_cast<unsigned char>(10U + i);
        table[static_cast<unsigned char>('a' + i)] = static_cast<unsigned char>(10U + i);
    }
    return table;
}

CLASSIFY_SCALAR_CONSTEXPR_VALUE_17 std::array<unsigned char, 256> digit_values = create_digit_values_table();

CLASSIFY_SCALAR_CONSTEXPR_VALUE_14 std::int64_t int64_min_value = std::numeric_limits<std::int64_t>::min();
CLASSIFY_SCALAR_CONSTEXPR_VALUE_14 std::int64_t int64_max_value = std::numeric_limits<std::int64_t>::max();
CLASSIFY_SCALAR_CONSTEXPR_VALUE_14 std::uint64_t int64_positive_limit = static_cast<std::uint64_t>(int64_max_value);
CLASSIFY_SCALAR_CONSTEXPR_VALUE_14 std::uint64_t int64_negative_limit = int64_positive_limit + 1U;
CLASSIFY_SCALAR_CONSTEXPR_VALUE_14 std::uint64_t signed_integer_limits[3] = {
    int64_positive_limit,
    int64_positive_limit,
    int64_negative_limit
};

namespace parsing {

CLASSIFY_SCALAR_CONST CLASSIFY_SCALAR_CONSTEXPR_14 parse_state::Sign parse_sign(unsigned char c) noexcept {
    return c == static_cast<unsigned char>('+') ? parse_state::positive_sign :
        c == static_cast<unsigned char>('-') ? parse_state::negative_sign :
        parse_state::no_sign;
}

CLASSIFY_SCALAR_FORCE_INLINE const char* apply_leading_sign(parse_state& state) noexcept {
    const unsigned char first_char = static_cast<unsigned char>(*state.first);
    const parse_state::Sign sign = parse_sign(first_char);
    if (sign != parse_state::no_sign) {
        state.sign = sign;
        // Keep '-' visible to floating parsers, but skip '+' because from_chars
        // implementations commonly reject a leading plus for floating input.
        state.numeric_first = state.first + (sign == parse_state::positive_sign ? 1 : 0);
        return state.first + 1;
    }

    return state.first;
}

CLASSIFY_SCALAR_FORCE_INLINE std::uint32_t load_u32(const char* value) noexcept {
    std::uint32_t word = 0;
    std::memcpy(&word, value, sizeof(word));
    return word;
}

CLASSIFY_SCALAR_FORCE_INLINE unsigned char decimal_digit_value(const unsigned char c) noexcept {
    // The digit_values[] lookup is useful for generic-base parsing, but benchmarked slower in the hot decimal scanner.
    return static_cast<unsigned char>(c - static_cast<unsigned char>('0'));
}

CLASSIFY_SCALAR_FORCE_INLINE scalar_span trim_ascii(const char* first, const char* last) noexcept {
    while (first != last && is_ascii_space(*first))
        ++first;

    while (first != last && is_ascii_space(*(last - 1)))
        --last;

    return scalar_span{first, last};
}

template<bool TrimAsciiWhitespace>
CLASSIFY_SCALAR_FORCE_INLINE scalar_span trim_span(const char* first, const char* last) noexcept {
    if (!first || !last || last < first)
        return scalar_span();

    IF_CONSTEXPR(TrimAsciiWhitespace)
        return trim_ascii(first, last);
    else
        return scalar_span(first, last);
}

CLASSIFY_SCALAR_FORCE_INLINE bool parse_true(const char* first, const char* last, bool* out) noexcept {
    if (last - first != 4)
        return false;

    const std::uint32_t lowered = load_u32(first) | 0x20202020U;
    if (lowered != CLASSIFY_SCALAR_TRUE_U32)
        return false;

    if (out)
        *out = true;

    return true;
}

CLASSIFY_SCALAR_FORCE_INLINE bool parse_false(const char* first, const char* last, bool* out) noexcept {
    if (last - first != 5)
        return false;

    const std::uint32_t lowered = load_u32(first) | 0x20202020U;
    if (lowered != CLASSIFY_SCALAR_FALSE_PREFIX_U32 || (static_cast<unsigned char>(first[4]) | 0x20U) != 'e')
        return false;

    if (out)
        *out = false;

    return true;
}

} // namespace parsing

namespace parsing_timestamp {

CLASSIFY_SCALAR_CONST CLASSIFY_SCALAR_CONSTEXPR_14 bool is_leap_year(const int year) noexcept {
    return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}

CLASSIFY_SCALAR_CONSTEXPR_VALUE_14 int common_days_in_month[13] = {
    0,
    31, 28, 31, 30, 31, 30,
    31, 31, 30, 31, 30, 31
};

CLASSIFY_SCALAR_CONST CLASSIFY_SCALAR_CONSTEXPR_14 int days_in_month(const int year, const int month) noexcept {
    return month == 2 && is_leap_year(year) ? 29 : common_days_in_month[month];
}

template<std::size_t Count>
CLASSIFY_SCALAR_FORCE_INLINE bool parse_digits(const char* value, int& out) noexcept {
    int parsed = 0;
    for (std::size_t i = 0; i < Count; ++i) {
        const unsigned char c = static_cast<unsigned char>(value[i]);
        if (!ascii_digits[c])
            return false;

        parsed = (parsed * 10) + (value[i] - '0');
    }
    out = parsed;
    return true;
}

CLASSIFY_SCALAR_FORCE_INLINE bool valid_iso_date(const int year, const int month, const int day) noexcept {
    return (month < 1 || month > 12) ? false :
        day >= 1 && day <= days_in_month(year, month);
}

CLASSIFY_SCALAR_FORCE_INLINE std::int64_t days_from_civil(int year, const int month, const int day) noexcept {
    year -= month <= 2;
    const std::int64_t era = (year >= 0 ? year : year - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(year - era * 400);
    const unsigned doy = (153U * static_cast<unsigned>(month + (month > 2 ? -3 : 9)) + 2U) / 5U
        + static_cast<unsigned>(day) - 1U;
    const unsigned doe = yoe * 365U + yoe / 4U - yoe / 100U + doy;
    return era * 146097 + static_cast<std::int64_t>(doe) - 719468;
}

// Accepts an ISO date or date-time with optional seconds, fraction, and Z or
// signed HH:MM/HHMM offset. Fractions are truncated or padded to milliseconds;
// output rejects instants before the Unix epoch.
CLASSIFY_SCALAR_FORCE_INLINE bool parse_iso_timestamp(
    const char* first,
    const char* last,
    std::uint64_t* out = nullptr,
    const char** next = nullptr) noexcept {
    if (last - first < 10)
        return false;

    if (first[4] != '-' || first[7] != '-')
        return false;

    int year = 0;
    int month = 0;
    int day = 0;
    if (!parse_digits<4>(first, year) || !parse_digits<2>(first + 5, month) || !parse_digits<2>(first + 8, day))
        return false;

    if (!valid_iso_date(year, month, day))
        return false;

    int hour = 0;
    int minute = 0;
    int second = 0;
    int millisecond = 0;
    int timezone_sign = 0;
    int timezone_hour = 0;
    int timezone_minute = 0;
    const char* current = first + 10;
    if (current != last && ascii_lower_chars[static_cast<unsigned char>(*current)] == 't') {
        ++current;
        if (last - current < 5 || current[2] != ':')
            return false;

        if (!parse_digits<2>(current, hour) || !parse_digits<2>(current + 3, minute))
            return false;

        if (hour > 23 || minute > 59)
            return false;

        current += 5;
        if (current != last && *current == ':') {
            ++current;
            if (last - current < 2)
                return false;

            if (!parse_digits<2>(current, second) || second > 59)
                return false;

            current += 2;
            if (current != last && *current == '.') {
                ++current;
                const char* fraction_first = current;
                // Keep millisecond precision while consuming all fractional digits.
                while (current != last && ascii_digits[static_cast<unsigned char>(*current)]) {
                    if (current - fraction_first < 3)
                        millisecond = millisecond * 10 + (*current - '0');
                    ++current;
                }

                if (current == fraction_first)
                    return false;

                for (std::ptrdiff_t digits = current - fraction_first; digits < 3; ++digits)
                    millisecond *= 10;
            }
        }

        if (current != last) {
            if (ascii_lower_chars[static_cast<unsigned char>(*current)] == 'z') {
                ++current;
            } else if (*current == '+' || *current == '-') {
                timezone_sign = *current == '+' ? 1 : -1;
                if (last - current >= 6 && current[3] == ':') {
                    if (!parse_digits<2>(current + 1, timezone_hour) || !parse_digits<2>(current + 4, timezone_minute))
                        return false;
                    current += 6;
                } else if (last - current >= 5) {
                    if (!parse_digits<2>(current + 1, timezone_hour) || !parse_digits<2>(current + 3, timezone_minute))
                        return false;
                    current += 5;
                } else {
                    return false;
                }

                if (timezone_hour > 23 || timezone_minute > 59)
                    return false;
            }
        }
    }

    if (!next && current != last)
        return false;
    if (!out)
        return true;

    // Convert the parsed local clock time and offset to UTC milliseconds.
    const std::int64_t timezone_offset_milliseconds =
        static_cast<std::int64_t>(timezone_sign)
        * (static_cast<std::int64_t>(timezone_hour) * 60 + timezone_minute)
        * 60 * 1000;
    const std::int64_t timestamp =
        days_from_civil(year, month, day) * 86400000
        + static_cast<std::int64_t>(hour) * 3600000
        + static_cast<std::int64_t>(minute) * 60000
        + static_cast<std::int64_t>(second) * 1000
        + millisecond
        - timezone_offset_milliseconds;

    // The unsigned output cannot represent instants before the Unix epoch.
    if (timestamp < 0)
        return false;

    *out = static_cast<std::uint64_t>(timestamp);
    if (next)
        *next = current;
    return true;
}

} // namespace parsing_timestamp

namespace parsing {

enum integer_parse_result {
    integer_parse_invalid,
    integer_parse_valid,
    integer_parse_overflow
};

CLASSIFY_SCALAR_FORCE_INLINE integer_parse_result finish_signed_integer(
    const parse_state& state,
    const std::uint64_t magnitude,
    const std::uint64_t limit,
    std::int64_t* out) noexcept {
    if (magnitude > limit)
        return integer_parse_overflow;

    if (out) {
        if (state.sign == parse_state::negative_sign) {
            *out = magnitude == limit
                ? int64_min_value
                : -static_cast<std::int64_t>(magnitude);
        } else {
            *out = static_cast<std::int64_t>(magnitude);
        }
    }

    return integer_parse_valid;
}

template<bool AllowPrefix = false>
CLASSIFY_SCALAR_FORCE_INLINE integer_parse_result parse_integer_digits(
    const parse_state& state,
    const char*& first,
    const char* last,
    const unsigned base,
    std::int64_t* out) noexcept {
    assert(first != last);

    const std::uint64_t limit = signed_integer_limits[state.sign];
    std::uint64_t acc = 0;
    const char* current = first;
    for (; current != last; ++current) {
        const unsigned char digit = digit_values[static_cast<unsigned char>(*current)];
        if (digit >= base) {
            if (!AllowPrefix || current == first)
                return integer_parse_invalid;
            break;
        }

        // Precomputing cutoff/cutlim looked cleaner but was measurably slower on MSVC.
        if (acc > (limit - digit) / base)
            return integer_parse_overflow;

        acc = (acc * base) + digit;
    }

    first = current;
    return finish_signed_integer(state, acc, limit, out);
}

CLASSIFY_SCALAR_FORCE_INLINE bool parse_hex_integer(
    const parse_state& state,
    std::int64_t* out) noexcept {
    const char* current = state.sign == parse_state::no_sign ? state.first : state.first + 1;
    const char* last = state.last;
    assert(current != last);

    if (current + 2 > last || current[0] != '0' || state.current != current + 1)
        return false;

    assert(current[1] == 'x' || current[1] == 'X');
    current += 2;

    assert(current != last);

    return parse_integer_digits(state, current, last, 16U, out) == integer_parse_valid;
}

CLASSIFY_SCALAR_FORCE_INLINE bool parse_bare_hex_integer(
    const parse_state& state,
    std::int64_t* out) noexcept {
    const char* current = state.sign == parse_state::no_sign ? state.first : state.first + 1;
    const char* last = state.last;
    assert(current != last);
    return parse_integer_digits(state, current, last, 16U, out) == integer_parse_valid;
}

template<typename Output>
CLASSIFY_SCALAR_FORCE_INLINE ScalarKind finish_integer(
    const std::int64_t parsed_integer,
    Output& output) noexcept {
    output.template set<scalar_int64>(parsed_integer);
    return integer::classify_integer_kind(parsed_integer);
}

} // namespace parsing

namespace floating {

enum { powers_of_10_count = 19 };

// 10^0..10^18 are exact on common x86 extended long double and cover the
// precision envelope where the C++11 fallback parser tries to match legacy
// csv-parser data_type() / from_chars-style double results.
CLASSIFY_SCALAR_CONSTEXPR_VALUE_14 std::array<long double, powers_of_10_count> POWERS_OF_10 = {{
    1.0L,
    10.0L,
    100.0L,
    1000.0L,
    10000.0L,
    100000.0L,
    1000000.0L,
    10000000.0L,
    100000000.0L,
    1000000000.0L,
    10000000000.0L,
    100000000000.0L,
    1000000000000.0L,
    10000000000000.0L,
    100000000000000.0L,
    1000000000000000.0L,
    10000000000000000.0L,
    100000000000000000.0L,
    1000000000000000000.0L,
}};

CLASSIFY_SCALAR_FORCE_INLINE long double pow10_positive_integer(const int exponent) noexcept {
    if (exponent < powers_of_10_count)
        return POWERS_OF_10[static_cast<std::size_t>(exponent)];

    long double value = POWERS_OF_10[powers_of_10_count - 1];
    for (int i = powers_of_10_count - 1; i < exponent; ++i)
        value *= 10.0L;

    return value;
}

CLASSIFY_SCALAR_FORCE_INLINE long double pow10_integer(const int exponent) noexcept {
    const int abs_exponent = exponent >= 0 ? exponent : -exponent;
    const long double value = pow10_positive_integer(abs_exponent);
    return exponent >= 0 ? value : 1.0L / value;
}

enum class floating_parse_status {
    invalid,
    parsed,
    bigfloat
};

CLASSIFY_SCALAR_FORCE_INLINE floating_parse_status parse_floating_exponent(
    const char*& current,
    const char* last,
    int* out,
    bool prefix = false) noexcept {
    assert(current != last);
    assert(*current == 'e' || *current == 'E');

    ++current;
    if (current == last)
        return floating_parse_status::invalid;

    bool exponent_negative = false;
    const parse_state::Sign exponent_sign = parsing::parse_sign(static_cast<unsigned char>(*current));
    if (exponent_sign != parse_state::no_sign) {
        exponent_negative = exponent_sign == parse_state::negative_sign;
        ++current;
        if (current == last)
            return floating_parse_status::invalid;
    }

    int exponent = 0;
    while (current != last && ascii_digits[static_cast<unsigned char>(*current)]) {
        if (exponent <= 500)
            exponent = (exponent * 10) + (*current - '0');

        ++current;
    }

    if (!prefix && current != last)
        return floating_parse_status::invalid;

    if (exponent > 500)
        return floating_parse_status::bigfloat;

    *out = exponent_negative ? -exponent : exponent;
    return floating_parse_status::parsed;
}

template<char DecimalSymbol>
CLASSIFY_SCALAR_FORCE_INLINE floating_parse_status parse_floating_ascii(
    const parse_state& state,
    double* out,
    const char** next = nullptr) noexcept {
    const char* current = state.numeric_first;
    const char* last = state.last;
    assert(current != last);

    if (state.sign == parse_state::negative_sign)
        ++current;

    long double integral_part = 0;
    std::uint64_t integral_digits = 0;
    bool integral_digits_fit = true;
    long double decimal_part = 0;
    unsigned places_after_decimal = 0;
    int exponent = 0;
    bool has_digit = false;

    // Keep this split integral/fractional accumulation shape. A simpler
    // mantissa * pow10(exponent) implementation is mathematically equivalent,
    // but it can round to the neighboring double for user-visible CHECK_EQ
    // cases that legacy csv-parser data_type() handled exactly.

    while (current != last && ascii_digits[static_cast<unsigned char>(*current)]) {
        const unsigned char digit = static_cast<unsigned char>(*current - '0');
        // Accumulate exactly before floating conversion so values near int64
        // boundaries do not lose bits when long double is only double precision.
        if (integral_digits_fit && integral_digits <= (std::numeric_limits<std::uint64_t>::max() - digit) / 10) {
            integral_digits = integral_digits * 10 + digit;
        } else {
            if (integral_digits_fit) {
                integral_part = static_cast<long double>(integral_digits);
                integral_digits_fit = false;
            }
            integral_part = (integral_part * 10.0L) + digit;
        }
        has_digit = true;
        ++current;
    }
    if (integral_digits_fit)
        integral_part = static_cast<long double>(integral_digits);

    if (current != last && static_cast<unsigned char>(*current) == static_cast<unsigned char>(DecimalSymbol)) {
        ++current;
        while (current != last && ascii_digits[static_cast<unsigned char>(*current)]) {
            const unsigned char digit = static_cast<unsigned char>(*current - '0');
            decimal_part += digit / pow10_integer(static_cast<int>(++places_after_decimal));
            has_digit = true;
            ++current;
        }
    }

    if (!has_digit)
        return floating_parse_status::invalid;

    if (current != last && (*current == 'e' || *current == 'E')) {
        const char* digit = current + 1;
        if (digit != last && (*digit == '+' || *digit == '-'))
            ++digit;
        if (!next || (digit != last && ascii_digits[static_cast<unsigned char>(*digit)])) {
            const floating_parse_status status = parse_floating_exponent(current, last, &exponent, next != nullptr);
            if (status != floating_parse_status::parsed)
                return status;
        }
    }

    if (!next && current != last)
        return floating_parse_status::invalid;

    if (exponent > 308 || exponent < -308)
        return floating_parse_status::bigfloat;

    long double parsed = (integral_part + decimal_part) * pow10_integer(exponent);
    if (state.sign == parse_state::negative_sign)
        parsed = -parsed;

    const double as_double = static_cast<double>(parsed);
    if (!std::isfinite(as_double))
        return floating_parse_status::bigfloat;

    if (out)
        *out = as_double;
    if (next)
        *next = current;

    return floating_parse_status::parsed;
}

#if defined(CLASSIFY_SCALAR_FLOAT_BACKEND_HEADER) || defined(CLASSIFY_SCALAR_HAS_STD_FLOAT_FROM_CHARS)
CLASSIFY_SCALAR_FORCE_INLINE floating_parse_status parse_floating_from_chars(
    const char* first,
    const char* last,
    double* out,
    const char** next = nullptr) noexcept {
    double parsed = 0;
#ifdef CLASSIFY_SCALAR_FLOAT_BACKEND_HEADER
    const auto result = CLASSIFY_SCALAR_FLOAT_FROM_CHARS(first, last, parsed);
#else
    const auto result = std::from_chars(first, last, parsed);
#endif
    if (!next && result.ptr != last)
        return floating_parse_status::invalid;
    if (result.ec == std::errc::result_out_of_range || !std::isfinite(parsed))
        return floating_parse_status::bigfloat;
    if (result.ec != std::errc())
        return floating_parse_status::invalid;

    if (out)
        *out = parsed;
    if (next)
        *next = result.ptr;

    return floating_parse_status::parsed;
}

template<char DecimalSymbol>
CLASSIFY_SCALAR_FORCE_INLINE floating_parse_status normalize_floating_point_separator(
    const char* first,
    const char* last,
    char* buffer) noexcept {
    std::size_t i = 0;
    for (const char* current = first; current != last; ++current, ++i) {
        const unsigned char c = static_cast<unsigned char>(*current);
        if (is_ascii_space(static_cast<char>(c)))
            return floating_parse_status::invalid;
        if (c == '.')
            return floating_parse_status::invalid;

        buffer[i] = c == static_cast<unsigned char>(DecimalSymbol) ? '.' : static_cast<char>(c);
    }

    buffer[static_cast<std::size_t>(last - first)] = '\0';
    return floating_parse_status::parsed;
}
#endif

CLASSIFY_SCALAR_FORCE_INLINE floating_parse_status parse_floating_dot(
    const parse_state& state,
    double* out) noexcept {
    const char* first = state.numeric_first;
    const char* last = state.last;
    const std::size_t size = static_cast<std::size_t>(last - first);
    assert(first != last);
    if (size > 4096)
        return floating_parse_status::bigfloat;

#if defined(CLASSIFY_SCALAR_FLOAT_BACKEND_HEADER) || defined(CLASSIFY_SCALAR_HAS_STD_FLOAT_FROM_CHARS)
    return parse_floating_from_chars(first, last, out);
#else
    return parse_floating_ascii<'.'>(state, out);
#endif
}

template<char DecimalSymbol>
CLASSIFY_SCALAR_FORCE_INLINE floating_parse_status parse_floating_with_decimal(
    const parse_state& state,
    double* out) noexcept {
    const char* first = state.numeric_first;
    const char* last = state.last;
    const std::size_t size = static_cast<std::size_t>(last - first);
    assert(first != last);
    if (size > 4096)
        return floating_parse_status::bigfloat;

#if defined(CLASSIFY_SCALAR_FLOAT_BACKEND_HEADER) || defined(CLASSIFY_SCALAR_HAS_STD_FLOAT_FROM_CHARS)
    char buffer[4097];
    const floating_parse_status normalize_status =
        normalize_floating_point_separator<DecimalSymbol>(first, last, buffer);
    if (normalize_status != floating_parse_status::parsed)
        return normalize_status;

    return parse_floating_from_chars(buffer, buffer + size, out);
#else
    return parse_floating_ascii<DecimalSymbol>(state, out);
#endif
}

template<char DecimalSymbol>
struct floating_parser {
    CLASSIFY_SCALAR_FORCE_INLINE static floating_parse_status parse(
        const parse_state& state,
        double* out) noexcept {
        return parse_floating_with_decimal<DecimalSymbol>(state, out);
    }
};

template<>
struct floating_parser<'.'> {
    CLASSIFY_SCALAR_FORCE_INLINE static floating_parse_status parse(
        const parse_state& state,
        double* out) noexcept {
        return parse_floating_dot(state, out);
    }
};

template<char DecimalSymbol>
CLASSIFY_SCALAR_FORCE_INLINE floating_parse_status parse_floating(
    const parse_state& state,
    double* out) noexcept {
    return floating_parser<DecimalSymbol>::parse(state, out);
}

CLASSIFY_SCALAR_FORCE_INLINE bool floating_is_integral(const double value, std::int64_t* out) noexcept {
    // The nearest double to INT64_MAX is 2^63, which is outside int64 even on
    // platforms where long double has no extra precision (notably MSVC).
    if (value < static_cast<double>(int64_min_value)
            || value >= -static_cast<double>(int64_min_value))
        return false;

    const std::int64_t integer = static_cast<std::int64_t>(value);
    // Exact round-trip test: we need to know whether the parsed double is
    // precisely representable as int64, not whether two measured floats are close.
    if (static_cast<double>(integer) != value)
        return false;

    if (out)
        *out = integer;

    return true;
}

CLASSIFY_SCALAR_FORCE_INLINE ScalarKind finish_floating(
    std::true_type,
    const double parsed_float,
    classify_only_output&) noexcept {
    std::int64_t parsed_integer = 0;
    if (floating_is_integral(parsed_float, &parsed_integer))
        return integer::classify_integer_kind(parsed_integer);

    return scalar_float;
}

template<typename Output>
CLASSIFY_SCALAR_FORCE_INLINE ScalarKind finish_floating(
    std::true_type,
    const double parsed_float,
    Output& output) noexcept {
    std::int64_t parsed_integer = 0;
    if (floating_is_integral(parsed_float, &parsed_integer))
        return parsing::finish_integer(parsed_integer, output);

    output.template set<scalar_float>(parsed_float);
    return scalar_float;
}

template<bool IntegralFloatingAsInteger, typename Output>
CLASSIFY_SCALAR_FORCE_INLINE ScalarKind finish_floating(
    const double parsed_float,
    Output& output) noexcept {
    IF_CONSTEXPR (IntegralFloatingAsInteger) {
        return finish_floating(std::true_type(), parsed_float, output);
    } else {
        output.template set<scalar_float>(parsed_float);
        return scalar_float;
    }
}

} // namespace floating

template<char DecimalSymbol = '.', bool IntegralFloatingAsInteger = true>
struct builtin_numeric_policy {
    static_assert(DecimalSymbol != 'e' && DecimalSymbol != 'E', "decimal symbol cannot be an exponent marker");
    static_assert(DecimalSymbol != 'x' && DecimalSymbol != 'X', "decimal symbol cannot be a hexadecimal prefix marker");
    static_assert(DecimalSymbol < '0' || DecimalSymbol > '9', "decimal symbol cannot be an ASCII digit");

    CLASSIFY_SCALAR_CONST CLASSIFY_SCALAR_CONSTEXPR_14 static bool matches_leading(unsigned char c) noexcept {
        return (c >= '0' && c <= '9') || c == static_cast<unsigned char>(DecimalSymbol) || c == '+' || c == '-';
    }

    template<typename Output>
    CLASSIFY_SCALAR_FORCE_INLINE ScalarKind on_dispatch(
        parse_state& state,
        Output& output) const noexcept {
        return on_number(state, output);
    }

    template<typename Output>
    CLASSIFY_SCALAR_FORCE_INLINE ScalarKind on_decimal(
        parse_state& state,
        Output& output) const noexcept {
        double parsed_float = 0;
        const floating::floating_parse_status status = floating::parse_floating<DecimalSymbol>(state, &parsed_float);
        if (status == floating::floating_parse_status::parsed)
            return floating::finish_floating<IntegralFloatingAsInteger>(parsed_float, output);

        return status == floating::floating_parse_status::bigfloat
            ? scalar_bigfloat
            : scalar_string;
    }

    template<typename Output>
    CLASSIFY_SCALAR_FORCE_INLINE ScalarKind scan_short_number(
        parse_state& state,
        const char* value_first,
        Output& output) const noexcept {
        std::uint64_t acc = 0;

        for (const char* current = value_first; current != state.last; ++current) {
            state.current = current;
            const unsigned char c = static_cast<unsigned char>(*current);

            const ParseFlag flag = parse_table<DecimalSymbol>()[c];
            switch (flag) {
            case ParseFlag::digit:
                acc = (acc * 10U) + parsing::decimal_digit_value(c);
                continue;
            case ParseFlag::decimal:
                return on_decimal(state, output);
            case ParseFlag::other:
            default:
                if (ascii_lower_chars[c] == 'e')
                    return on_decimal(state, output);
                return scalar_string;
            }
        }

        state.current = state.last;
        std::int64_t parsed_integer = state.sign == parse_state::negative_sign
            ? -static_cast<std::int64_t>(acc)
            : static_cast<std::int64_t>(acc);
        return parsing::finish_integer(parsed_integer, output);
    }

    template<typename Output>
    CLASSIFY_SCALAR_FORCE_INLINE ScalarKind scan_checked_number(
        parse_state& state,
        const char* value_first,
        Output& output) const noexcept {
        std::uint64_t acc = 0;
        const std::uint64_t limit = signed_integer_limits[state.sign];
        bool overflow = false;

        for (const char* current = value_first; current != state.last; ++current) {
            state.current = current;
            const unsigned char c = static_cast<unsigned char>(*current);

            const ParseFlag flag = parse_table<DecimalSymbol>()[c];
            switch (flag) {
            case ParseFlag::digit: {
                const unsigned char digit = parsing::decimal_digit_value(c);
                if (!overflow) {
                    // Precomputing cutoff/cutlim, digit-count gating, and cold overflow helpers all benchmarked slower.
                    if (acc > (limit - digit) / 10U)
                        overflow = true;
                    else
                        acc = (acc * 10U) + digit;
                }
                continue;
            }
            case ParseFlag::decimal:
                return on_decimal(state, output);
            case ParseFlag::other:
            default:
                if (ascii_lower_chars[c] == 'e')
                    return on_decimal(state, output);
                return scalar_string;
            }
        }

        state.current = state.last;
        if (overflow)
            return scalar_bigint;

        std::int64_t parsed_integer = 0;
        parsing::finish_signed_integer(state, acc, limit, &parsed_integer);
        return parsing::finish_integer(parsed_integer, output);
    }

    template<typename Output>
    CLASSIFY_SCALAR_FORCE_INLINE ScalarKind scan_number(
        parse_state& state,
        const char* value_first,
        Output& output) const noexcept {
        // Use overflow checks for numbers with 19 or more digits, which can exceed 64-bit limits.
        // Shorter numbers are common enough that it's worth skipping the checks for them.
        // Testing note: yes this was a significant optimization.
        return state.last - value_first < 19
            ? scan_short_number(state, value_first, output)
            : scan_checked_number(state, value_first, output);
    }

    template<typename Output>
    CLASSIFY_SCALAR_FORCE_INLINE ScalarKind on_number(
        parse_state& state,
        Output& output) const noexcept {
        const char* value_first = parsing::apply_leading_sign(state);
        if (value_first == state.last)
            return scalar_string;

        const unsigned char value_first_char = static_cast<unsigned char>(*value_first);
        if (!ascii_digits[value_first_char] && value_first_char != static_cast<unsigned char>(DecimalSymbol))
            return scalar_string;

        if (value_first_char == '0' && value_first + 1 != state.last) {
            const unsigned char second_char = static_cast<unsigned char>(value_first[1]);
            if (ascii_lower_chars[second_char] == 'x') {
                if (value_first + 2 == state.last)
                    return scalar_string;

                state.current = value_first + 1;
                std::int64_t parsed_integer = 0;
                return parsing::parse_hex_integer(state, &parsed_integer)
                    ? parsing::finish_integer(parsed_integer, output)
                    : scalar_string;
            }
        }

        return scan_number(state, value_first, output);
    }
};

struct builtin_bool_policy {
    CLASSIFY_SCALAR_CONST CLASSIFY_SCALAR_CONSTEXPR_14 static bool matches_leading(unsigned char c) noexcept {
        return c == 't' || c == 'T' || c == 'f' || c == 'F';
    }

    template<typename Output>
    CLASSIFY_SCALAR_FORCE_INLINE ScalarKind on_dispatch(
        parse_state& state,
        Output& output) const noexcept {
        bool parsed = false;
        if (!(parsing::parse_true(state.first, state.last, &parsed) || parsing::parse_false(state.first, state.last, &parsed)))
            return scalar_string;

        output.template set<scalar_bool>(parsed);
        return scalar_bool;
    }
};

struct builtin_timestamp_policy {
    CLASSIFY_SCALAR_CONST CLASSIFY_SCALAR_CONSTEXPR_14 static bool matches_leading(unsigned char c) noexcept {
        return c >= '0' && c <= '9';
    }

    template<typename Output>
    CLASSIFY_SCALAR_FORCE_INLINE ScalarKind on_dispatch(
        parse_state& state,
        Output& output) const noexcept {
        std::uint64_t timestamp = 0;
        if (!parsing_timestamp::parse_iso_timestamp(state.first, state.last, &timestamp))
            return scalar_string;

        output.template set<scalar_timestamp>(timestamp);
        return scalar_timestamp;
    }
};

template<ScalarKind Kind>
struct scalar_home;

template<typename T>
struct signed_integer_scalar_home {
    typedef T type;
    typedef policy_pack<builtin_numeric_policy<> > policy;

    static T get(long double, std::int64_t integer, std::uint64_t, bool) noexcept {
        return static_cast<T>(integer);
    }
};

template<>
struct scalar_home<scalar_bool> {
    typedef bool type;
    typedef policy_pack<builtin_bool_policy> policy;

    static bool get(long double, std::int64_t, std::uint64_t, bool boolean) noexcept {
        return boolean;
    }
};

template<>
struct scalar_home<scalar_int8> : signed_integer_scalar_home<std::int8_t> {};

template<>
struct scalar_home<scalar_int16> : signed_integer_scalar_home<std::int16_t> {};

template<>
struct scalar_home<scalar_int32> : signed_integer_scalar_home<std::int32_t> {};

template<>
struct scalar_home<scalar_int64> : signed_integer_scalar_home<std::int64_t> {};

template<>
struct scalar_home<scalar_float> {
    typedef double type;
    typedef policy_pack<builtin_numeric_policy<> > policy;

    static double get(long double number, std::int64_t, std::uint64_t, bool) noexcept {
        return static_cast<double>(number);
    }
};

template<>
struct scalar_home<scalar_timestamp> {
    typedef std::uint64_t type;
    typedef policy_pack<builtin_timestamp_policy> policy;

    static std::uint64_t get(long double, std::int64_t, std::uint64_t timestamp, bool) noexcept {
        return timestamp;
    }
};

template<char DecimalSymbol, bool TrimAsciiWhitespace>
CLASSIFY_SCALAR_FORCE_INLINE bool parse_float_with_decimal(
    const char* first,
    const char* last,
    double& out) noexcept {
    const scalar_span span = parsing::trim_span<TrimAsciiWhitespace>(first, last);
    if (span.first == span.last)
        return false;

    parse_state state(span.first, span.last);
    const char* value_first = parsing::apply_leading_sign(state);
    if (value_first == state.last)
        return false;

    return floating::parse_floating<DecimalSymbol>(state, &out) == floating::floating_parse_status::parsed;
}

} // namespace detail

typedef detail::parse_state parse_state;

/// Ordered set of scalar policies; earlier policies have higher priority.
template<typename... Policies>
using policy_pack = detail::policy_pack<Policies...>;

/// Built-in numeric recognizer for int, float, bigint, and 0x-prefixed hex.
template<char DecimalSymbol = '.', bool IntegralFloatingAsInteger = true>
using builtin_numeric_policy = detail::builtin_numeric_policy<DecimalSymbol, IntegralFloatingAsInteger>;

/// Built-in case-insensitive true/false recognizer.
typedef detail::builtin_bool_policy builtin_bool_policy;

/// Built-in conservative ISO date/date-time recognizer.
typedef detail::builtin_timestamp_policy builtin_timestamp_policy;

/// Default policy pack: numeric, timestamp, then bool.
typedef detail::policy_pack<
    detail::builtin_numeric_policy<>,
    detail::builtin_timestamp_policy,
    detail::builtin_bool_policy> builtin_policy_pack;

/// Alias for the default built-in policy pack.
typedef builtin_policy_pack default_policy_pack;

/// Numeric and bool policy pack with timestamp recognition disabled.
typedef detail::policy_pack<
    detail::builtin_numeric_policy<>,
    detail::builtin_bool_policy> numeric_bool_policy_pack;

/// Numeric-only policy pack for null/string/int/float/bigint inference.
typedef detail::policy_pack<
    detail::builtin_numeric_policy<> > numeric_policy_pack;

/// Classify a pointer span using the selected policy pack and output adapter.
template<
    typename Kind = ScalarKind,
    bool TrimAsciiWhitespace = true,
    typename Output = classify_only_output,
    typename Policy = default_policy_pack>
CLASSIFY_SCALAR_FORCE_INLINE Kind classify_scalar(
    const char* first,
    const char* last,
    Output output = Output(),
    Policy policy = Policy()) noexcept {
    const scalar_span span = detail::parsing::trim_span<TrimAsciiWhitespace>(first, last);
    if (span.first == span.last)
        return !first || !last || last < first
            ? detail::scalar_kind_cast<Kind>(scalar_string)
            : detail::scalar_kind_cast<Kind>(scalar_null);

    detail::parse_state state(span.first, span.last);
    return policy.template dispatch<Kind>(
        detail::dispatch_table<Policy>()[static_cast<unsigned char>(*span.first)],
        state,
        output);
}

/// Classify a string literal using the selected policy pack and output adapter.
template<
    typename Kind = ScalarKind,
    bool TrimAsciiWhitespace = true,
    typename Output = classify_only_output,
    typename Policy = default_policy_pack,
    std::size_t N>
CLASSIFY_SCALAR_FORCE_INLINE Kind classify_scalar(
    const char (&value)[N],
    Output output = Output(),
    Policy policy = Policy()) noexcept {
    return classify_scalar<Kind, TrimAsciiWhitespace>(
        value,
        value + (N ? N - 1 : 0),
        output,
        policy);
}

#ifdef CLASSIFY_SCALAR_HAS_CXX17
/// Classify a string_view using the selected policy pack and output adapter.
template<
    typename Kind = ScalarKind,
    bool TrimAsciiWhitespace = true,
    typename Output = classify_only_output,
    typename Policy = default_policy_pack>
CLASSIFY_SCALAR_FORCE_INLINE Kind classify_scalar(
    std::string_view value,
    Output output = Output(),
    Policy policy = Policy()) noexcept {
    if (value.empty())
        return detail::scalar_kind_cast<Kind>(scalar_null);

    return classify_scalar<Kind, TrimAsciiWhitespace>(
        value.data(),
        value.data() + value.size(),
        output,
        policy);
}

#endif

/// Parse an explicit hexadecimal integer, accepting either bare hex or 0x-prefixed hex.
template<bool TrimAsciiWhitespace = true, typename IntegerType>
CLASSIFY_SCALAR_FORCE_INLINE typename std::enable_if<
    std::is_integral<IntegerType>::value
        && !std::is_same<IntegerType, bool>::value,
    bool>::type parse_hex(
    const char* first,
    const char* last,
    IntegerType& out) noexcept {
    const scalar_span span = detail::parsing::trim_span<TrimAsciiWhitespace>(first, last);
    if (span.first == span.last)
        return false;

    detail::parse_state state(span.first, span.last);
    const char* current = detail::parsing::apply_leading_sign(state);
    if (current == state.last)
        return false;

    std::int64_t parsed = 0;
    if (current + 2 <= state.last && current[0] == '0' && (current[1] == 'x' || current[1] == 'X')) {
        if (current + 2 == state.last)
            return false;

        state.current = current + 1;
        if (!detail::parsing::parse_hex_integer(state, &parsed))
            return false;
    } else if (!detail::parsing::parse_bare_hex_integer(state, &parsed))
        return false;

    if (parsed < static_cast<std::int64_t>(std::numeric_limits<IntegerType>::min()))
        return false;

    if (parsed >= 0
            && static_cast<std::uint64_t>(parsed) > static_cast<std::uint64_t>(std::numeric_limits<IntegerType>::max()))
        return false;

    out = static_cast<IntegerType>(parsed);
    return true;
}

/// String-literal overload for parse_hex().
template<bool TrimAsciiWhitespace = true, std::size_t Size, typename IntegerType>
CLASSIFY_SCALAR_FORCE_INLINE typename std::enable_if<
    std::is_integral<IntegerType>::value
        && !std::is_same<IntegerType, bool>::value,
    bool>::type parse_hex(
    const char (&value)[Size],
    IntegerType& out) noexcept {
    return parse_hex<TrimAsciiWhitespace>(value, value + Size - 1, out);
}

/// Parse an explicit floating-point value with runtime '.' or ',' decimal selection.
template<bool TrimAsciiWhitespace = true>
CLASSIFY_SCALAR_FORCE_INLINE bool parse_float(
    const char* first,
    const char* last,
    double& out,
    const char decimal_symbol = '.') noexcept {
    switch (decimal_symbol) {
    case '.':
        return detail::parse_float_with_decimal<'.', TrimAsciiWhitespace>(first, last, out);
    case ',':
        return detail::parse_float_with_decimal<',', TrimAsciiWhitespace>(first, last, out);
    default:
        return false;
    }
}

/// Parse one built-in scalar kind directly and store its natural C++ value.
template<ScalarKind Kind, bool TrimAsciiWhitespace = true>
CLASSIFY_SCALAR_FORCE_INLINE bool parse_scalar(
    const char* first,
    const char* last,
    typename detail::scalar_home<Kind>::type& out) noexcept {
    long double number = 0;
    std::int64_t integer = 0;
    std::uint64_t timestamp = 0;
    bool boolean = false;

    const ScalarKind kind = classify_scalar<ScalarKind, TrimAsciiWhitespace>(
        first,
        last,
        builtin_output_refs(number, integer, boolean, timestamp),
        typename detail::scalar_home<Kind>::policy());
    if (kind != Kind
            && !(Kind == scalar_float && detail::integer::is_signed_integer_kind(kind))
            && !detail::integer::integer_kind_fits_in(kind, Kind))
        return false;

    out = detail::scalar_home<Kind>::get(number, integer, timestamp, boolean);
    return true;
}

/// String-literal overload for built-in scalar parse_scalar().
template<ScalarKind Kind, bool TrimAsciiWhitespace = true, std::size_t Size>
CLASSIFY_SCALAR_FORCE_INLINE bool parse_scalar(
    const char (&value)[Size],
    typename detail::scalar_home<Kind>::type& out) noexcept {
    return parse_scalar<Kind, TrimAsciiWhitespace>(value, value + Size - 1, out);
}

/// Read a case-insensitive true or false without consuming its delimiter.
CLASSIFY_SCALAR_FORCE_INLINE bool parse_bool_prefix(
    const char*& cursor, const char* last, bool& out) noexcept {
    if (!cursor || !last || cursor >= last)
        return false;
    if (last - cursor >= 4 && detail::parsing::parse_true(cursor, cursor + 4, &out))
        cursor += 4;
    else if (last - cursor >= 5 && detail::parsing::parse_false(cursor, cursor + 5, &out))
        cursor += 5;
    else
        return false;
    return true;
}

/// Read an ISO date or date-time as milliseconds since the Unix epoch.
CLASSIFY_SCALAR_FORCE_INLINE bool parse_timestamp_prefix(
    const char*& cursor, const char* last, std::uint64_t& out) noexcept {
    return cursor && last && cursor < last &&
        detail::parsing_timestamp::parse_iso_timestamp(cursor, last, &out, &cursor);
}

/// Read a finite decimal number with a dot separator and optional exponent.
/// On failure both the destination and the input pointer are unchanged.
CLASSIFY_SCALAR_FORCE_INLINE bool parse_float_prefix(
    const char*& cursor, const char* last, double& out) noexcept {
    if (!cursor || !last || cursor >= last)
        return false;
    detail::parse_state state(cursor, last);
    const char* digits = detail::parsing::apply_leading_sign(state);
    if (digits == last || (!detail::ascii_digits[static_cast<unsigned char>(*digits)] && *digits != '.'))
        return false;

    // Keep one extra byte to distinguish a valid maximum-length number
    // from a longer token without scanning the rest of a large buffer.
    if (last - state.numeric_first > 4096)
        state.last = state.numeric_first + 4097;
    const char* next = state.numeric_first;
    double value = 0;
#if defined(CLASSIFY_SCALAR_FLOAT_BACKEND_HEADER) || defined(CLASSIFY_SCALAR_HAS_STD_FLOAT_FROM_CHARS)
    const auto status = detail::floating::parse_floating_from_chars(
        state.numeric_first, state.last, &value, &next);
#else
    const auto status = detail::floating::parse_floating_ascii<'.'>(state, &value, &next);
#endif
    if (status != detail::floating::floating_parse_status::parsed ||
            next == state.numeric_first || next - state.numeric_first > 4096)
        return false;
    out = value;
    cursor = next;
    return true;
}

/// Parse an optional sign and one or more decimal digits at cursor.
/// Success leaves cursor on the first non-digit or last. The caller
/// checks that boundary before accepting a complete field. No whitespace
/// is skipped. Invalid input and overflow leave cursor and out unchanged.
template<typename IntegerType>
CLASSIFY_SCALAR_FORCE_INLINE typename std::enable_if<
    std::is_integral<IntegerType>::value && std::is_signed<IntegerType>::value,
    bool>::type parse_integer_prefix(
    const char*& cursor,
    const char* last,
    IntegerType& out) noexcept {
    if (!cursor || !last || cursor >= last)
        return false;

    detail::parse_state state(cursor, last);
    const char* digits = detail::parsing::apply_leading_sign(state);
    std::int64_t value = 0;
    if (digits == last || detail::parsing::parse_integer_digits<true>(
            state, digits, last, 10U, &value) != detail::parsing::integer_parse_valid)
        return false;
    if (value < (std::numeric_limits<IntegerType>::min)()
            || value > (std::numeric_limits<IntegerType>::max)())
        return false;

    out = static_cast<IntegerType>(value);
    cursor = digits;
    return true;
}

/// Parse a signed integer directly into the requested C++ integer type.
template<typename IntegerType, bool TrimAsciiWhitespace = true>
CLASSIFY_SCALAR_FORCE_INLINE typename std::enable_if<
    std::is_integral<IntegerType>::value
        && std::is_signed<IntegerType>::value
        && !std::is_same<IntegerType, bool>::value,
    bool>::type parse_scalar(
    const char* first,
    const char* last,
    IntegerType& out) noexcept {
    long double number = 0;
    std::int64_t integer = 0;
    bool boolean = false;

    const ScalarKind kind = classify_scalar<ScalarKind, TrimAsciiWhitespace>(
        first,
        last,
        output_refs(number, integer, boolean),
        numeric_policy_pack());
    if (!detail::integer::is_signed_integer_kind(kind))
        return false;

    if (integer < static_cast<std::int64_t>(std::numeric_limits<IntegerType>::min())
            || integer > static_cast<std::int64_t>(std::numeric_limits<IntegerType>::max()))
        return false;

    out = static_cast<IntegerType>(integer);
    return true;
}

/// String-literal overload for signed integer parse_scalar<T>().
template<typename IntegerType, bool TrimAsciiWhitespace = true, std::size_t Size>
CLASSIFY_SCALAR_FORCE_INLINE typename std::enable_if<
    std::is_integral<IntegerType>::value
        && std::is_signed<IntegerType>::value
        && !std::is_same<IntegerType, bool>::value,
    bool>::type parse_scalar(
    const char (&value)[Size],
    IntegerType& out) noexcept {
    return parse_scalar<IntegerType, TrimAsciiWhitespace>(value, value + Size - 1, out);
}

#ifdef CLASSIFY_SCALAR_HAS_CXX17
/// string_view overload for parse_hex().
template<bool TrimAsciiWhitespace = true, typename IntegerType>
CLASSIFY_SCALAR_FORCE_INLINE typename std::enable_if<
    std::is_integral<IntegerType>::value
        && !std::is_same<IntegerType, bool>::value,
    bool>::type parse_hex(
    std::string_view value,
    IntegerType& out) noexcept {
    return parse_hex<TrimAsciiWhitespace>(value.data(), value.data() + value.size(), out);
}

/// string_view overload for parse_float().
template<bool TrimAsciiWhitespace = true>
CLASSIFY_SCALAR_FORCE_INLINE bool parse_float(
    std::string_view value,
    double& out,
    const char decimal_symbol = '.') noexcept {
    return parse_float<TrimAsciiWhitespace>(value.data(), value.data() + value.size(), out, decimal_symbol);
}

/// string_view overload for parse_scalar().
template<ScalarKind Kind, bool TrimAsciiWhitespace = true>
CLASSIFY_SCALAR_FORCE_INLINE bool parse_scalar(
    std::string_view value,
    typename detail::scalar_home<Kind>::type& out) noexcept {
    return parse_scalar<Kind, TrimAsciiWhitespace>(value.data(), value.data() + value.size(), out);
}

/// string_view overload for signed integer parse_scalar<T>().
template<typename IntegerType, bool TrimAsciiWhitespace = true>
CLASSIFY_SCALAR_FORCE_INLINE typename std::enable_if<
    std::is_integral<IntegerType>::value
        && std::is_signed<IntegerType>::value
        && !std::is_same<IntegerType, bool>::value,
    bool>::type parse_scalar(
    std::string_view value,
    IntegerType& out) noexcept {
    return parse_scalar<IntegerType, TrimAsciiWhitespace>(value.data(), value.data() + value.size(), out);
}
#endif

} // namespace classify_scalar

#if defined(_MSC_VER)
#pragma warning(pop)
#endif

#endif // CLASSIFY_SCALAR_SKIP_HEADER

namespace csv {
    /** Enumerates the different CSV field types recognized by this library. */
    enum class DataType {
        UNKNOWN = classify_scalar::scalar_invalid,
        CSV_NULL = classify_scalar::scalar_null,           /**< Empty string */
        CSV_STRING = classify_scalar::scalar_string,       /**< Non-scalar string */
        CSV_BOOL = classify_scalar::scalar_bool,           /**< Boolean value */
        CSV_INT8 = classify_scalar::scalar_int8,           /**< 8-bit integer */
        CSV_INT16 = classify_scalar::scalar_int16,         /**< 16-bit integer */
        CSV_INT32 = classify_scalar::scalar_int32,         /**< 32-bit integer */
        CSV_INT64 = classify_scalar::scalar_int64,         /**< 64-bit integer */
        CSV_BIGINT = classify_scalar::scalar_bigint,       /**< Integer too large to fit in 64 bits */
        CSV_DOUBLE = classify_scalar::scalar_float,        /**< Floating point value */
        CSV_TIMESTAMP = classify_scalar::scalar_timestamp, /**< Timestamp value */
        scalar_custom_begin = classify_scalar::scalar_custom_begin - 1
    };

    static_assert(DataType::CSV_STRING < DataType::CSV_INT8, "String type should come before numeric types.");
    static_assert(DataType::CSV_INT8 < DataType::CSV_INT64, "Smaller integer types should come before larger integer types.");
    static_assert(DataType::CSV_INT64 < DataType::CSV_DOUBLE, "Integer types should come before floating point value types.");

    namespace internals {
        /** Cached scalar classification and parsed value for one CSV field. */
        struct CSVFieldScalar {
            constexpr CSVFieldScalar() noexcept : floating(0) {}

            DataType type = DataType::UNKNOWN;
            // Both the classifier and custom decimal parser produce double.
            union {
                std::int64_t integer;
                double floating;
                std::uint64_t timestamp;
                bool boolean;
            };

            template<classify_scalar::ScalarKind Kind>
            void set(std::int64_t parsed) noexcept { integer = parsed; }

            template<classify_scalar::ScalarKind Kind>
            void set(double parsed) noexcept { floating = parsed; }

            template<classify_scalar::ScalarKind Kind>
            void set(bool parsed) noexcept { boolean = parsed; }

            template<classify_scalar::ScalarKind Kind>
            void set(std::uint64_t parsed) noexcept { timestamp = parsed; }
        };

        using CSVNumericPolicy = classify_scalar::builtin_numeric_policy<'.', false>;
        using CSVFieldPolicyPack = classify_scalar::policy_pack<
            CSVNumericPolicy,
            classify_scalar::builtin_timestamp_policy,
            classify_scalar::builtin_bool_policy>;

        template<class Output, class Policy = CSVFieldPolicyPack>
        inline DataType classify_field_span(csv::string_view in, Output output, Policy policy = {}) noexcept {
            if (in.empty())
                return DataType::CSV_NULL;

            const char* first = in.data();
            return classify_scalar::classify_scalar<DataType, true, Output>(
                first, first + in.size(), output, policy);
        }

        inline CSVFieldScalar classify_field_scalar(csv::string_view in) {
            CSVFieldScalar scalar;
            scalar.type = classify_field_span<CSVFieldScalar&>(in, scalar);
            return scalar;
        }

#ifndef DOXYGEN_SHOULD_SKIP_THIS
        inline DataType data_type(csv::string_view in);
#endif

        /** Classify values using the CSVField scalar policy without materializing parsed output. */
        inline DataType data_type(csv::string_view in) {
            return classify_field_span(in, classify_scalar::classify_only_output());
        }
    }
}

namespace csv {
    namespace internals {
        /** Escape sequences for ASCII control characters that must be encoded in JSON. */
        CSV_INLINE_VARIABLE const char* const json_control_escape_sequences[32] = {
            "\\u0000", "\\u0001", "\\u0002", "\\u0003",
            "\\u0004", "\\u0005", "\\u0006", "\\u0007",
            "\\b",     "\\t",     "\\n",     "\\u000b",
            "\\f",     "\\r",     "\\u000e", "\\u000f",
            "\\u0010", "\\u0011", "\\u0012", "\\u0013",
            "\\u0014", "\\u0015", "\\u0016", "\\u0017",
            "\\u0018", "\\u0019", "\\u001a", "\\u001b",
            "\\u001c", "\\u001d", "\\u001e", "\\u001f"
        };

        CSV_INLINE_VARIABLE const char* const json_quote_escape_sequence = "\\\"";
        CSV_INLINE_VARIABLE const char* const json_backslash_escape_sequence = "\\\\";

        CSV_CONST inline const char* json_escape_sequence(unsigned char c) noexcept {
            if (c < 0x20) {
                return json_control_escape_sequences[c];
            }

            if (c == '"') {
                return json_quote_escape_sequence;
            }

            if (c == '\\') {
                return json_backslash_escape_sequence;
            }

            return nullptr;
        }

        inline std::size_t json_extra_space(csv::string_view s) noexcept {
            std::size_t result = 0;

            for (csv::string_view::size_type i = 0; i < s.size(); ++i) {
                const unsigned char c = static_cast<unsigned char>(s[i]);
                const char* escape_sequence = json_escape_sequence(c);
                if (escape_sequence) {
                    result += std::strlen(escape_sequence) - 1;
                }
            }

            return result;
        }

        inline void append_json_escaped(std::string& out, csv::string_view s) noexcept {
            const std::size_t extra = json_extra_space(s);
            if (extra == 0) {
                out.append(s.data(), s.size());
                return;
            }

            const std::size_t original_size = out.size();
            out.resize(original_size + s.size() + extra);
            char* dest = &out[original_size];
            std::size_t pos = 0;

            for (csv::string_view::size_type i = 0; i < s.size(); ++i) {
                const unsigned char c = static_cast<unsigned char>(s[i]);
                const char* escape_sequence = json_escape_sequence(c);
                if (escape_sequence) {
                    const std::size_t escape_length = std::strlen(escape_sequence);
                    std::memcpy(dest + pos, escape_sequence, escape_length);
                    pos += escape_length;
                } else {
                    dest[pos++] = static_cast<char>(c);
                }
            }
        }

        inline std::string json_escape_string(csv::string_view s) noexcept {
            std::string out;
            out.reserve(s.size() + json_extra_space(s));
            append_json_escaped(out, s);
            return out;
        }

        CSV_CONST inline bool is_ascii_space(char c) noexcept {
            return c == ' ' || (c >= '\t' && c <= '\r');
        }

        /** Append a numeric field as a JSON number.
         *
         *  data_type() accepts surrounding whitespace, a '+' sign, leading zeros,
         *  and a '.' without a digit on one side, none of which JSON allows.
         */
        inline void append_json_number(std::string& out, csv::string_view value) noexcept {
            size_t first = 0;
            size_t last = value.size();
            while (first < last && is_ascii_space(value[first])) {
                ++first;
            }

            while (last > first && is_ascii_space(value[last - 1])) {
                --last;
            }

            if (first < last && (value[first] == '+' || value[first] == '-')) {
                if (value[first] == '-') {
                    out += '-';
                }
                ++first;
            }

            while (first + 1 < last
                && value[first] == '0'
                && value[first + 1] >= '0'
                && value[first + 1] <= '9') {
                ++first;
            }

            if (first < last && value[first] == '.') {
                out += '0';
            }

            for (size_t i = first; i < last; ++i) {
                out += value[i];
                if (value[i] == '.' && (i + 1 == last || value[i + 1] < '0' || value[i + 1] > '9')) {
                    out += '0';
                }
            }
        }

        /** JSON has no hexadecimal literal, so write 0x-prefixed integers in decimal. */
        inline bool append_json_hex_integer(std::string& out, csv::string_view value) {
            if (value.find_first_of("xX") == csv::string_view::npos) {
                return false;
            }

            long long parsed = 0;
            if (!classify_scalar::parse_hex(value.data(), value.data() + value.size(), parsed)) {
                return false;
            }

            out += std::to_string(parsed);
            return true;
        }

        class JsonConverter {
        public:
            explicit JsonConverter(const std::vector<std::string>& column_names)
                : column_names_(column_names) {
                escaped_object_keys_.reserve(column_names_.size());
                column_positions_.reserve(column_names_.size());

                for (size_t i = 0; i < column_names_.size(); ++i) {
                    escaped_object_keys_.push_back('"' + json_escape_string(column_names_[i]) + "\":");
                    column_positions_[column_names_[i]] = i;
                }
            }

            // Both shapes use the same visible columns. Only objects
            // include keys, which are already escaped in the constructor.
            template<bool Object, typename FieldAt>
            std::string row_to_json(size_t field_count, FieldAt field_at) const {
                const size_t count = (std::min)(field_count, column_names_.size());
                std::string out = Object ? "{" : "[";
                for (size_t i = 0; i < count; ++i) {
                    IF_CONSTEXPR (Object) out += escaped_object_keys_[i];
                    append_json_value(out, field_at(i));
                    if (i + 1 < count) {
                        out += ',';
                    }
                }
                out += Object ? '}' : ']';
                return out;
            }

            template<bool Object, typename FieldAt>
            std::string try_row_to_json(size_t field_count, FieldAt field_at,
                const std::vector<std::string>& subset, CSVError& error) const {
                error.clear();
                return subset.empty() ? row_to_json<Object>(field_count, field_at)
                    : row_to_json_subset<Object>(field_count, field_at, subset, error);
            }

        private:
            template<bool Object, typename FieldAt>
            std::string row_to_json_subset(size_t field_count, FieldAt field_at,
                const std::vector<std::string>& subset, CSVError& error) const {

                std::string out = Object ? "{" : "[";
                bool first = true;
                for (const auto& column : subset) {
                    const size_t index = index_of(column, error);
                    if (error) return {};
                    if (index >= field_count) {
                        continue;
                    }

                    if (!first) {
                        out += ',';
                    }

                    IF_CONSTEXPR (Object) out += escaped_object_keys_[index];
                    append_json_value(out, field_at(index));
                    first = false;
                }
                out += Object ? '}' : ']';
                return out;
            }

            void append_json_value(std::string& out, csv::string_view value) const {
                const DataType type = internals::data_type(value);
                if (type >= DataType::CSV_INT8 && type <= DataType::CSV_DOUBLE) {
                    if (type > DataType::CSV_INT64 || !append_json_hex_integer(out, value)) {
                        append_json_number(out, value);
                    }
                } else if (type == DataType::CSV_NULL) {
                    out += "null";
                } else {
                    out += '"';
                    append_json_escaped(out, value);
                    out += '"';
                }
            }

            size_t index_of(const std::string& column, CSVError& error) const {
                const auto it = column_positions_.find(column);
                if (it == column_positions_.end()) {
                    fail(error, CSVErrorCode::ColumnNotFound,
                        make_prefixed_message(ERROR_COLUMN_NOT_FOUND, column));
                    return 0;
                }

                return it->second;
            }

            std::vector<std::string> column_names_;
            std::vector<std::string> escaped_object_keys_;
            std::unordered_map<std::string, size_t> column_positions_;
        };
    }
}

namespace csv {
    class CSVFormat;
    namespace internals {
        /** Read a delimiter after configuration has been validated and resolved to one candidate. */
        char resolved_delimiter(const CSVFormat& format) noexcept;
        template<typename OutputPolicy>
        class CSVScanner;
        namespace parser {
            class CSVParserDriverBase;
        }
    }

    class CSVReader;

    /** Determines how to handle rows that are shorter or longer than the majority */
    enum class VariableColumnPolicy {
        THROW = -1,
        IGNORE_ROW = 0,
        KEEP   = 1,
        KEEP_NON_EMPTY = 2
    };

    /** Determines how column name lookups are performed */
    enum class ColumnNamePolicy {
        EXACT = 0,            /**< Case-sensitive match (default) */
        CASE_INSENSITIVE = 1  /**< Case-insensitive match */
    };

    /** Stores the inferred format of a CSV file. */
    struct CSVGuessResult {
        char delim;
        int header_row;
        size_t n_cols;
    };

    /** Stores information about how to parse a CSV file.
     *  Can be used to construct a csv::CSVReader. 
     */
    class CSVFormat {
    public:
        /** Settings for parsing a RFC 4180 CSV file */
        CSVFormat() = default;

        /** Sets the delimiter of the CSV file
         *
         *  Passing a single delimiter disables delimiter inference. Header-row
         *  inference still runs unless header_row()/no_header() was set explicitly
         *  or column_names() was provided.
         *
         *  @throws `std::runtime_error` thrown if trim, quote, or possible delimiting characters overlap
         */
#if CSV_EXCEPTIONS_ENABLED
        CSVFormat& delimiter(char delim) {
        internals::checked_call([&](CSVError& error) { return this->try_delimiter(delim, error); });
        return *this;
    }

        /** Sets a list of potential delimiters
         *
         *  Passing multiple delimiters enables delimiter inference.
         *  
         *  @throws `std::runtime_error` thrown if trim, quote, or possible delimiting characters overlap
         */
        CSVFormat& delimiter(const std::vector<char> & delims) {
        internals::checked_call([&](CSVError& error) { return this->try_delimiter(delims, error); });
        return *this;
    }

        /** Sets the whitespace characters to be trimmed
         *
         *  @throws `std::runtime_error` thrown if trim, quote, or possible delimiting characters overlap
         */
        CSVFormat& trim(const std::vector<char> & whitespace) {
        internals::checked_call([&](CSVError& error) { return this->try_trim(whitespace, error); });
        return *this;
    }

        /** Sets the quote character
         *
         *  @throws `std::runtime_error` thrown if trim, quote, or possible delimiting characters overlap
         */
        CSVFormat& quote(char quote) {
        internals::checked_call([&](CSVError& error) { return this->try_quote(quote, error); });
        return *this;
    }
#else
        // Prevent a char from silently selecting quote(bool).
        CSVFormat& quote(char) = delete;
#endif

        /** Set parsing characters, returning false and preserving the format on invalid input. */
        bool try_delimiter(char delim, CSVError& error) {
        return this->try_delimiter(std::vector<char>{delim}, error);
    }
        bool try_delimiter(const std::vector<char>& delims, CSVError& error) {
        if (!validate_characters(delims, this->trim_chars, this->quote_char, error)) return false;
        this->possible_delimiters = delims;
        return true;
    }
        bool try_trim(const std::vector<char>& whitespace, CSVError& error) {
        if (!validate_characters(this->possible_delimiters, whitespace, this->quote_char, error)) return false;
        this->trim_chars = whitespace;
        return true;
    }
        bool try_quote(char quote, CSVError& error) {
        if (!validate_characters(this->possible_delimiters, this->trim_chars, quote, error)) return false;
        this->no_quote = false;
        this->quote_char = quote;
        return true;
    }

        /** Set a valid chunk size, preserving the previous value on failure. */
        bool try_chunk_size(size_t size, CSVError& error) {
        error.clear();
        if (size < internals::CSV_CHUNK_SIZE_FLOOR) {
            return internals::fail(error, CSVErrorCode::InvalidChunkSize,
                internals::make_chunk_size_error(internals::CSV_CHUNK_SIZE_FLOOR, size));
        }
        const size_t max_chunk_size = internals::CSV_CHUNK_SIZE_MAX;
        if (size > max_chunk_size) {
            return internals::fail(error, CSVErrorCode::InvalidChunkSize,
                internals::make_chunk_size_ceiling_error(max_chunk_size, size));
        }
        this->_chunk_size = size;
        this->chunk_size_explicitly_set_ = true;
        return true;
    }

        /** Retrieve a resolved delimiter; unresolved candidate lists report InvalidFormat. */
        bool try_get_delim(char& out, CSVError& error) const {
        error.clear();
        if (this->possible_delimiters.size() != 1) {
            return internals::fail_static(error, CSVErrorCode::InvalidFormat,
                this->possible_delimiters.empty() ? "At least one delimiter is required."
                    : internals::ERROR_MULTIPLE_DELIMITERS);
        }
        out = this->possible_delimiters.front();
        return true;
    }

        /** Sets the column names.
         *
         *  @note Unsets any values set by header_row()
         */
        CSVFormat& column_names(const std::vector<std::string>& names) {
        this->col_names = names;
        this->header = -1;
        this->col_names_explicitly_set_ = true;
        return *this;
    }

        /** Sets the header row
         *
         *  @param[in] row Row index containing column names; negative means no header row.
         *  @note Unsets any values set by column_names()
         */
        CSVFormat& header_row(int row) {
        if (row < 0) this->variable_column_policy = VariableColumnPolicy::KEEP;

        this->header = row;
        this->header_explicitly_set_ = true;
        this->col_names = {};
        this->col_names_explicitly_set_ = false;
        return *this;
    }

        /** Tells the parser that this CSV has no header row
         *
         *  @note Equivalent to `header_row(-1)`
         *
         */
        CSVFormat& no_header() {
            this->header_row(-1);
            return *this;
        }

        /** Turn quoting on or off */
        CSVFormat& quote(bool use_quote) {
            this->no_quote = !use_quote;
            return *this;
        }

        /** Tells the parser how to handle columns of a different length than the others */
        CONSTEXPR_14 CSVFormat& variable_columns(VariableColumnPolicy policy = VariableColumnPolicy::IGNORE_ROW) {
            this->variable_column_policy = policy;
            return *this;
        }

        /** Tells the parser how to handle columns of a different length than the others */
        CONSTEXPR_14 CSVFormat& variable_columns(bool policy) {
            this->variable_column_policy = (VariableColumnPolicy)policy;
            return *this;
        }

        /** Sets the column name lookup policy.
         *
         *  @param[in] policy  Use ColumnNamePolicy::CASE_INSENSITIVE to allow
         *                     case-insensitive column lookups via CSVRow::operator[]
         *                     and CSVReader::index_of().
         */
        CONSTEXPR_14 CSVFormat& column_names_policy(ColumnNamePolicy policy) {
            this->_column_name_policy = policy;
            return *this;
        }

        /** Set a fixed total source-input budget in bytes.
         *
         *  By default, the reader budgets 10,000,000 bytes per parser worker up
         *  to the supported maximum. All workers share the total. Rows retained
         *  by the caller, decoded fields and row metadata use additional memory.
         *
         *  @param[in] size Between CSV_CHUNK_SIZE_FLOOR and CSV_CHUNK_SIZE_MAX, inclusive
         *  @throws std::invalid_argument if size is outside the supported range
         */
#if CSV_EXCEPTIONS_ENABLED
        CSVFormat& chunk_size(size_t size) {
        internals::checked_call([&](CSVError& error) { return this->try_chunk_size(size, error); });
        return *this;
    }
#endif

        /** Enable or disable parser threading at runtime.
         *
         *  Threading is enabled by default when the library is compiled with
         *  `CSV_ENABLE_THREADS=1`. When the initial preview holds the whole
         *  input and only one parser worker is selected, both ordinary
         *  and bound reads run on the caller thread.
         *
         *  When disabled, CSVReader parses synchronously on the caller thread and
         *  speculative parallel parsing is also disabled.
         */
        CONSTEXPR_14 CSVFormat& threading(bool enabled = true) {
            this->_threading = enabled;
            return *this;
        }

        /** Set the total number of speculative parser workers per reader.
         *
         *  When parallel parsing is active, the reader reuses one pool across
         *  input windows. The calling thread and at most one background
         *  coordinator thread are additional.
         *  A value of 0 means "choose automatically" when the reader is created.
         */
        CONSTEXPR_14 CSVFormat& speculative_parallel_threads(size_t n_threads) {
            this->_speculative_parallel_threads = n_threads;
            return *this;
        }

        /** Set the minimum source size required for speculative parallel parsing.
         *
         *  On streams, speculation can begin once this many bytes have been read.
         */
        CONSTEXPR_14 CSVFormat& speculative_parallel_min_bytes(size_t bytes) {
            this->_speculative_parallel_min_bytes = bytes;
            return *this;
        }

        /** Enable parser-time scalar classification for typed consumers.
         *
         *  Disabled by default so normal string-only parsing keeps the historical
         *  lazy classification cost model.
         */
        CONSTEXPR_14 CSVFormat& eager_field_classification(bool enabled = true) {
            this->_eager_field_classification = enabled;
            return *this;
        }

#ifndef DOXYGEN_SHOULD_SKIP_THIS
#if CSV_EXCEPTIONS_ENABLED
        char get_delim() const;
#endif

        CONSTEXPR bool is_quoting_enabled() const { return !this->no_quote; }
        CONSTEXPR char get_quote_char() const { return this->quote_char; }
        CONSTEXPR int get_header() const { return this->header; }
        std::vector<char> get_possible_delims() const { return this->possible_delimiters; }
        std::vector<char> get_trim_chars() const { return this->trim_chars; }
        const std::vector<std::string>& get_col_names() const { return this->col_names; }
        CONSTEXPR VariableColumnPolicy get_variable_column_policy() const { return this->variable_column_policy; }
        CONSTEXPR ColumnNamePolicy get_column_name_policy() const { return this->_column_name_policy; }
        CONSTEXPR size_t get_chunk_size() const { return this->_chunk_size; }
        CONSTEXPR bool is_threading_enabled() const {
#if CSV_ENABLE_THREADS
            return this->_threading;
#else
            return false;
#endif
        }
        CONSTEXPR size_t get_speculative_parallel_threads() const { return this->_speculative_parallel_threads; }
        CONSTEXPR size_t get_speculative_parallel_min_bytes() const { return this->_speculative_parallel_min_bytes; }
        CONSTEXPR bool is_eager_field_classification_enabled() const { return this->_eager_field_classification; }
        CONSTEXPR bool should_use_speculative_parallel(size_t source_size, size_t n_threads) const {
#if CSV_ENABLE_THREADS
            return this->_threading
                && n_threads > 1
                && source_size >= this->_speculative_parallel_min_bytes;
#else
            (void)source_size;
            (void)n_threads;
            return false;
#endif
        }
#endif
        
        /** CSVFormat preset for delimiter inference with header/n_cols inference enabled. */
        static CSVFormat guess_csv() {
        CSVFormat format;
        format.possible_delimiters = { ',', '|', '\t', ';', '^' };
        // Assign header directly rather than via header_row() so that
        // header_explicitly_set_ remains false — the guesser must be free
        // to detect the real header row at construction time.
        format.header = 0;

        return format;
    }

        bool guess_delim() const {
            return this->possible_delimiters.size() > 1;
        }

        friend CSVReader;
        template<typename OutputPolicy>
        friend class internals::CSVScanner;
        friend internals::parser::CSVParserDriverBase;
        friend char internals::resolved_delimiter(const CSVFormat& format) noexcept;
        
    private:
        static bool validate_characters(
            const std::vector<char>& candidates, const std::vector<char>& whitespace,
            char quote, CSVError& error) {
        error.clear();
        if (candidates.empty()) {
            return internals::fail_static(error, CSVErrorCode::InvalidFormat, "At least one delimiter is required.");
        }
        const std::set<char> delims(candidates.begin(), candidates.end());
        const std::set<char> trims(whitespace.begin(), whitespace.end());
        std::set<char> offenders;

        for (std::set<char>::const_iterator it = delims.begin(); it != delims.end(); ++it) {
            if (trims.find(*it) != trims.end()) offenders.insert(*it);
        }

        // Make sure quote character is not contained in possible delimiters
        // or whitespace characters.
        if (delims.find(quote) != delims.end() || trims.find(quote) != trims.end()) {
            offenders.insert(quote);
        }
        if (!offenders.empty()) {
            return internals::fail(error, CSVErrorCode::InvalidFormat, internals::make_char_overlap_error(offenders));
        }
        return true;
    }

        /**< Set of possible delimiters */
        std::vector<char> possible_delimiters = { ',' };

        /**< Set of whitespace characters to trim */
        std::vector<char> trim_chars = {};

        /**< Row number with columns; negative means no header row (ignored if col_names is non-empty) */
        int header = 0;

        /**< True if the user explicitly called header_row() or no_header() */
        bool header_explicitly_set_ = false;

        /**< Whether or not to use quoting */
        bool no_quote = false;

        /**< Quote character */
        char quote_char = '"';

        /**< Should be left empty unless file doesn't include header */
        std::vector<std::string> col_names = {};

        /**< True if the user explicitly called column_names() */
        bool col_names_explicitly_set_ = false;

        /**< Allow variable length columns? */
        VariableColumnPolicy variable_column_policy = VariableColumnPolicy::IGNORE_ROW;

        /**< Column name lookup policy */
        ColumnNamePolicy _column_name_policy = ColumnNamePolicy::EXACT;

        /**< Fixed or last resolved source-input budget. */
        size_t _chunk_size = internals::CSV_CHUNK_SIZE_DEFAULT;
        bool chunk_size_explicitly_set_ = false;

        /**< Whether CSVReader may use runtime parser threads */
        bool _threading = true;

        /**< 0 means the reader may choose automatically */
        size_t _speculative_parallel_threads = 0;

        /**< Minimum source size before speculative parallel parsing is considered */
        size_t _speculative_parallel_min_bytes = internals::CSV_SPECULATIVE_PARALLEL_MIN_BYTES;

        /**< Whether to precompute field scalar classifications during parsing */
        bool _eager_field_classification = false;
    };
}

namespace csv {
    namespace internals {
        struct ColNames;
        using ColNamesPtr = std::shared_ptr<ColNames>;
        using ConstColNamesPtr = std::shared_ptr<const ColNames>;

        /** @struct ColNames
         *  A data structure for handling column name information.
         *
         *  CSVReader shares these names with its CSVRow objects through a
         *  smart pointer so each row can look up fields by column name.
         */
        struct ColNames {
        public:
            ColNames() = default;
            ColNames(const std::vector<std::string>& names) {
                set_col_names(names);
            }

            const std::vector<std::string>& get_col_names() const noexcept {
            return this->col_names;
        }
            void set_col_names(const std::vector<std::string>& cnames) {
            this->col_names = cnames;
            this->col_pos.clear();

            for (size_t i = 0; i < cnames.size(); i++) {
                if (this->_policy == csv::ColumnNamePolicy::CASE_INSENSITIVE) {
                    // For case-insensitive lookup, cache a lowercase version
                    // of the column name in the map
                    std::string lower(cnames[i]);
                    std::transform(lower.begin(), lower.end(), lower.begin(),
                        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                    this->col_pos[lower] = i;
                } else {
                    this->col_pos[cnames[i]] = i;
                }
            }
        }
            int index_of(csv::string_view col_name) const {
            if (this->_policy == csv::ColumnNamePolicy::CASE_INSENSITIVE) {
                std::string lower(col_name);
                std::transform(lower.begin(), lower.end(), lower.begin(),
                    [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                auto pos = this->col_pos.find(lower);
                return (pos != this->col_pos.end()) ? (int)pos->second : CSV_NOT_FOUND;
            }

            auto pos = this->col_pos.find(std::string(col_name));
            return (pos != this->col_pos.end()) ? (int)pos->second : CSV_NOT_FOUND;
        }

            /** Sets the column name lookup policy.
             *  Must be called before set_col_names() for CI policy to take effect.
             */
            void set_policy(csv::ColumnNamePolicy policy) {
            this->_policy = policy;
        }
            csv::ColumnNamePolicy get_policy() const noexcept {
            return this->_policy;
        }

            bool empty() const noexcept { return this->col_names.empty(); }
            inline size_t size() const noexcept { return this->col_names.size(); }

            /** Retrieve column name by index. Throws if index is out of bounds. */
#if CSV_EXCEPTIONS_ENABLED
            const std::string& operator[](size_t i) const {
            if (i >= this->col_names.size())
                throw_column_index_out_of_bounds();

            return this->col_names[i];
        }
#endif

        private:
            std::vector<std::string> col_names;
            std::unordered_map<std::string, size_t> col_pos;
            csv::ColumnNamePolicy _policy = csv::ColumnNamePolicy::EXACT;
        };
    }
}

namespace csv {
    namespace internals {
        namespace memory {
            /** Stable sidecar storage for parser-time CSVFieldScalar values.
             *
             *  Scalar values are stored in fixed-size blocks whose addresses stay
             *  stable while the parser appends later fields from the same chunk.
             *  Cross-thread visibility is provided by the row queue mutex plus
             *  atomic size/block publication.
             */
            class CSVFieldScalarList {
            public:
                CSVFieldScalarList(size_t single_buffer_capacity = (size_t)(internals::PAGE_SIZE / sizeof(CSVFieldScalar)),
                                   size_t initial_fields = internals::CSV_CHUNK_SIZE_DEFAULT + 1) :
                    block_capacity_(single_buffer_capacity == 0 ? 1 : single_buffer_capacity) {
                    const size_t block_count = (initial_fields + this->block_capacity_ - 1) / this->block_capacity_;
                    this->blocks_.reserve(block_count);
                    this->blocks_.resize(block_count);
                }

                CSVFieldScalarList(const CSVFieldScalarList&) = delete;

                void emplace_back(const CSVFieldScalar& scalar) {
                    const size_t offset = this->size_.load(std::memory_order_acquire);
                    const size_t page_no = offset / this->block_capacity_;
                    const size_t buffer_idx = offset % this->block_capacity_;

                    if (page_no >= this->block_count_.load(std::memory_order_acquire)) {
                        this->allocate_block(page_no);
                    }

                    this->blocks_[page_no].get()[buffer_idx] = scalar;
                    this->size_.store(offset + 1, std::memory_order_release);
                }

                size_t size() const noexcept {
                    return this->size_.load(std::memory_order_acquire);
                }

                bool empty() const noexcept {
                    return this->size() == 0;
                }

                inline const CSVFieldScalar& operator[](size_t n) const {
                    assert(n < this->size_.load(std::memory_order_acquire));
                    const size_t page_no = n / this->block_capacity_;
                    const size_t buffer_idx = n % this->block_capacity_;
                    assert(page_no < this->block_count_.load(std::memory_order_acquire));
                    return this->blocks_[page_no].get()[buffer_idx];
                }

            private:
                size_t block_capacity_;
                std::vector<std::unique_ptr<CSVFieldScalar[]>> blocks_;
                std::atomic<size_t> size_{ 0 };
                std::atomic<size_t> block_count_{ 0 };

                void allocate_block(size_t page_no) {
                    if (page_no >= this->blocks_.size()) {
                        this->blocks_.resize((std::max)(page_no + 1, this->blocks_.size() * 2));
                    }

                    if (!this->blocks_[page_no]) {
                        this->blocks_[page_no] = std::unique_ptr<CSVFieldScalar[]>(new CSVFieldScalar[this->block_capacity_]);
                    }

                    this->block_count_.store(page_no + 1, std::memory_order_release);
                }
            };
        }
    }
}

namespace csv {
    namespace internals {
        class JsonConverter;
        using memory::CSVFieldScalarList;

        inline bool packed_row_too_large(CSVError& error) {
            return fail_static(error, CSVErrorCode::RowTooLarge, "CSV record exceeds packed storage capacity.");
        }

        // One stable output block. CSVRow pins this block, never the source.
        struct RawCSVData {
            RawCSVData(size_t n, size_t source, const ConstColNamesPtr& names, bool eager)
                : bytes(new char[n]), source_start(source), col_names(names),
                  field_scalars(PAGE_SIZE / sizeof(CSVFieldScalar), eager ? n / 4 : 0) {}
            std::unique_ptr<char[]> bytes;
            size_t source_start;
            ConstColNamesPtr col_names;
            mutable lazy_shared_ptr<JsonConverter> json_converter;
            CSVFieldScalarList field_scalars;
            bool has_field_scalars() const noexcept { return !field_scalars.empty(); }
        };
        using RawCSVDataPtr = std::shared_ptr<RawCSVData>;

        // Native-endian, in-process only. Payloads are byte strings, possibly
        // containing NULs. memcpy avoids alignment and object-lifetime assumptions.
        struct Packed {
            static CSV_FORCE_INLINE std::uint32_t load(const char* at) noexcept {
                std::uint32_t v;
                std::memcpy(&v, at, sizeof(v));
                return v;
            }
            static CSV_FORCE_INLINE void store(char* at, std::uint32_t v) noexcept {
                std::memcpy(at, &v, sizeof(v));
            }
            static CSV_FORCE_INLINE size_t header(size_t width) noexcept {
                return 4 * (width + 2);
            }
            static CSV_FORCE_INLINE csv::string_view field(const char* record, size_t width, size_t i) noexcept {
                const char* entry = record + 4 * (i + 1);
                const auto first = load(entry);
                return csv::string_view(record + header(width) + first, load(entry + 4) - first);
            }
        };

        // A monotonic arena per producer. Only the in-flight record may move.
        // Records are [u32 width][u32 offsets[width+1]][decoded payload].
        class PackedWriter {
            // Cap a block so pointer differences and all offsets (including the
            // eager scalar index) are representable even on 32-bit targets.
            static CSV_FORCE_INLINE size_t limit() noexcept {
                return (std::min)(size_t(CSV_CHUNK_INDEX_MAX),
                    static_cast<size_t>((std::numeric_limits<std::ptrdiff_t>::max)()));
            }
        public:
            void reset(const ConstColNamesPtr& names, size_t source, bool eager, size_t hint) {
                release();
                names_ = names;
                source_ = source;
                eager_ = eager;
                expected_ = names && !names->empty() ? names->size() : 8;
                normal_ = (std::min)(size_t(256 * 1024), (std::max)(size_t(4096), hint));
            }
            void release() noexcept {
                block_.reset();
                record_ = end_ = payload_ = next_ = nullptr;
            }
            void expect(size_t width) noexcept { expected_ = width; }
            const RawCSVDataPtr& owner() const noexcept { return block_; }
            /** Writable bytes from a pointer returned by prepare() to the block end. */
            CSV_FORCE_INLINE size_t room(const char* at) const noexcept {
                return static_cast<size_t>(end_ - at);
            }
            CSV_FORCE_INLINE char* prepare(size_t i, size_t length) {
                if (i == 0) return start(length);
                if (i >= reserved_ || static_cast<size_t>(end_ - next_) < length)
                    return extend(i, length);
                return next_;
            }
            CSV_FORCE_INLINE void commit(size_t i, size_t length) {
                next_ += length;
                const size_t used = static_cast<size_t>(next_ - payload_);
                Packed::store(record_ + 4 * (i + 2), static_cast<std::uint32_t>(used));
            }
            CSV_FORCE_INLINE char* finish(size_t width) {
                if (!width) start(0);
                if (!record_) return nullptr;
                if (width != reserved_) {
                    char* exact = record_ + Packed::header(width);
                    const size_t n = static_cast<size_t>(next_ - payload_);
                    if (n) std::memmove(exact, payload_, n);
                    next_ = exact + n;
                    if (width) expected_ = width;
                }
                Packed::store(record_, static_cast<std::uint32_t>(width));
                Packed::store(record_ + 4, 0);
                const auto result = record_;
                record_ = next_;
                return result;
            }
        private:
            // Keep scanning to the true record boundary. A null record is
            // reported in source order, after speculative repairs and discards.
            char* overflow() noexcept {
                release();
                reserved_ = 0;
                return nullptr;
            }
            CSV_FORCE_INLINE size_t prefix() const { return eager_ ? 4 : 0; }
            void allocate(size_t needed) {
                const size_t n = (std::max)(normal_, needed);
                block_ = std::make_shared<RawCSVData>(n, source_, names_, eager_);
                record_ = block_->bytes.get();
                end_ = record_ + n;
            }
            CSV_FORCE_INLINE char* start(size_t length) {
                reserved_ = expected_;
                if (reserved_ > max_width()) return overflow();
                const size_t header = prefix() + Packed::header(reserved_);
                if (length > limit() - header) return overflow();
                if (!record_ || static_cast<size_t>(end_ - record_) < header + length)
                    allocate(header + length);
                record_ += prefix();
                payload_ = next_ = record_ + Packed::header(reserved_);
                return next_;
            }

            size_t max_width() const noexcept { return (limit() - prefix()) / 4 - 2; }

            // Only the unfinished record can move. Preserve completed offsets
            // separately from the payload when growing the reserved header.
            char* extend(size_t i, size_t length) {
                if (!record_ || i >= max_width()) return overflow();
                const size_t width = i >= reserved_ ? (std::min)(max_width(), reserved_ * 2) : reserved_;
                const size_t used = static_cast<size_t>(next_ - payload_);
                const size_t available = limit() - prefix() - Packed::header(width);
                if (used > available || length > available - used) return overflow();
                const size_t needed = Packed::header(width) + used + length;
                if (needed > static_cast<size_t>(end_ - record_)) {
                    auto previous = std::move(block_);
                    auto from = record_;
                    const size_t growth = used + (std::min)(used, limit() - prefix() - used);
                    allocate(prefix() + (std::max)(needed, growth));
                    record_ += prefix();
                    if (i) std::memcpy(record_ + 8, from + 8, i * 4);
                    if (used) std::memcpy(record_ + Packed::header(width), payload_, used);
                } else if (used) {
                    std::memmove(record_ + Packed::header(width), payload_, used);
                }
                reserved_ = width;
                payload_ = record_ + Packed::header(width);
                next_ = payload_ + used;
                return next_;
            }
            RawCSVDataPtr block_;
            ConstColNamesPtr names_;
            size_t source_ = 0, normal_ = 0, expected_ = 0, reserved_ = 0;
            bool eager_ = false;
            char *record_ = nullptr, *end_ = nullptr, *payload_ = nullptr, *next_ = nullptr;
        };
    }
}

namespace csv {
    template<class... T> class CSVBinding;

    namespace internals {
        template<typename, bool> class CSVRowOutput;
        namespace parser {
            class CSVParserDriverBase;
        }
        namespace speculative {
            struct CSVRowFragment;
        }

        namespace data_frame { struct RowViewAccessor; class RowStorageBuilder; }

        // Retain the existing header variables while sharing conversion text.
        CSV_INLINE_VARIABLE const std::string ERROR_NAN =
            CSV_CONVERSION_ERROR_MESSAGES[static_cast<size_t>(CSVConversionError::NotANumber)];
        CSV_INLINE_VARIABLE const std::string ERROR_OVERFLOW =
            CSV_CONVERSION_ERROR_MESSAGES[static_cast<size_t>(CSVConversionError::Overflow)];
        CSV_INLINE_VARIABLE const std::string ERROR_FLOAT_TO_INT =
            CSV_CONVERSION_ERROR_MESSAGES[static_cast<size_t>(CSVConversionError::FloatToInt)];
        CSV_INLINE_VARIABLE const std::string ERROR_NEG_TO_UNSIGNED =
            CSV_CONVERSION_ERROR_MESSAGES[static_cast<size_t>(CSVConversionError::NegativeToUnsigned)];

        inline bool scalar_is_integer(DataType type) noexcept {
            return type >= DataType::CSV_INT8 && type <= DataType::CSV_INT64;
        }

        template<typename T>
        CSVConversionError assign_scalar(std::int64_t parsed, T& out) noexcept {
            IF_CONSTEXPR(std::is_unsigned<T>::value) {
                if (parsed < 0)
                    return CSVConversionError::NegativeToUnsigned;
            }

            // Compare in the integer domain so rounding cannot hide a range error.
            IF_CONSTEXPR(std::numeric_limits<T>::is_integer &&
                std::numeric_limits<T>::digits < std::numeric_limits<std::int64_t>::digits) {
                if (parsed < static_cast<std::int64_t>((std::numeric_limits<T>::min)())
                    || parsed > static_cast<std::int64_t>((std::numeric_limits<T>::max)()))
                    return CSVConversionError::Overflow;
            }
            out = static_cast<T>(parsed);
            return CSVConversionError::None;
        }

        template<typename T>
        typename std::enable_if<std::is_integral<T>::value, CSVConversionError>::type
        assign_scalar(double, T&) noexcept {
            return CSVConversionError::FloatToInt;
        }

        template<typename T>
        typename std::enable_if<!std::is_integral<T>::value, CSVConversionError>::type
        assign_scalar(double parsed, T& out) noexcept {
            out = static_cast<T>(parsed);
            return CSVConversionError::None;
        }

        inline CSVConversionError assign_scalar(bool parsed, bool& out) noexcept {
            out = parsed;
            return CSVConversionError::None;
        }

        template<typename Rep, typename Period>
        CSVConversionError assign_scalar(std::uint64_t parsed, std::chrono::duration<Rep, Period>& out) noexcept {
            out = std::chrono::duration_cast<std::chrono::duration<Rep, Period>>(
                std::chrono::milliseconds(parsed));
            return CSVConversionError::None;
        }

        template<typename Duration>
        CSVConversionError assign_scalar(
            std::uint64_t parsed, std::chrono::time_point<std::chrono::system_clock, Duration>& out) noexcept {
            Duration duration{};
            assign_scalar(parsed, duration);
            out = std::chrono::time_point<std::chrono::system_clock, Duration>(duration);
            return CSVConversionError::None;
        }

        // A classified bigint has no parsed payload. The long double overload preserves its cached zero.
        template<typename T>
        CSVConversionError assign_bigint(double, T&) noexcept {
            return CSVConversionError::Overflow;
        }

        inline CSVConversionError assign_bigint(double parsed, long double& out) noexcept {
            return assign_scalar(parsed, out);
        }

        template<typename T>
        CSVConversionError convert_scalar(const CSVFieldScalar& value, T& out) noexcept {
            if (scalar_is_integer(value.type))
                return assign_scalar(value.integer, out);
            if (value.type == DataType::CSV_DOUBLE)
                return assign_scalar(value.floating, out);
            if (value.type == DataType::CSV_BIGINT)
                return assign_bigint(value.floating, out);
            return CSVConversionError::NotANumber;
        }

        inline CSVConversionError convert_scalar(const CSVFieldScalar& value, bool& out) noexcept {
            return value.type == DataType::CSV_BOOL
                ? assign_scalar(value.boolean, out) : CSVConversionError::NotANumber;
        }

        template<typename Rep, typename Period>
        CSVConversionError convert_scalar(
            const CSVFieldScalar& value, std::chrono::duration<Rep, Period>& out) noexcept {
            return value.type == DataType::CSV_TIMESTAMP
                ? assign_scalar(value.timestamp, out) : CSVConversionError::NotANumber;
        }

        template<typename Duration>
        CSVConversionError convert_scalar(
            const CSVFieldScalar& value, std::chrono::time_point<std::chrono::system_clock, Duration>& out) noexcept {
            return value.type == DataType::CSV_TIMESTAMP
                ? assign_scalar(value.timestamp, out) : CSVConversionError::NotANumber;
        }

        template<typename T>
        struct CSVTypedOutput {
            T& out;
            CSVConversionError& error;

            template<classify_scalar::ScalarKind Kind, class Parsed>
            void set(Parsed parsed) const noexcept {
                error = assign_scalar(parsed, out);
            }
        };

        template<class Policy, typename T>
        CSVConversionError convert_field_span_with_policy(csv::string_view text, T& out) noexcept {
            // The classifier supplies a value only when it recognizes a scalar.
            CSVConversionError error = CSVConversionError::NotANumber;
            const auto type = classify_field_span(text, CSVTypedOutput<T>{ out, error },
                classify_scalar::policy_pack<Policy>{});
            return type == DataType::CSV_BIGINT ? assign_bigint(0, out) : error;
        }

        template<typename T>
        CSVConversionError convert_field_span(csv::string_view text, T& out) noexcept {
            return convert_field_span_with_policy<CSVNumericPolicy>(text, out);
        }

        inline CSVConversionError convert_field_span(csv::string_view text, bool& out) noexcept {
            return convert_field_span_with_policy<classify_scalar::builtin_bool_policy>(text, out);
        }

        template<typename Rep, typename Period>
        CSVConversionError convert_field_span(csv::string_view text, std::chrono::duration<Rep, Period>& out) noexcept {
            return convert_field_span_with_policy<classify_scalar::builtin_timestamp_policy>(text, out);
        }

        template<typename Duration>
        CSVConversionError convert_field_span(
            csv::string_view text, std::chrono::time_point<std::chrono::system_clock, Duration>& out) noexcept {
            return convert_field_span_with_policy<classify_scalar::builtin_timestamp_policy>(text, out);
        }

        // Applied when CSVRow exposes a field view with configured whitespace trimming.
        inline csv::string_view get_trimmed(csv::string_view sv, const WhitespaceMap& ws_flags) noexcept {
            // Lazy trim only when requested
            size_t start = 0;
            while (start < sv.size() && ws_flags[sv[start] + CHAR_OFFSET]) {
                ++start;
            }

            size_t end = sv.size();
            while (end > start && ws_flags[sv[end - 1] + CHAR_OFFSET]) {
                --end;
            }

            return sv.substr(start, end - start);
        }
    }

    /**
    * @class CSVField
    * @brief Data type representing individual CSV values.
    *        CSVFields can be obtained by using CSVRow::operator[]
    *
    * Ordinary queries and conversions are logically const: they may populate a
    * private lazy cache, but preserve the field's text and interpretation.
    * Custom decimal parsing explicitly changes interpretation and is non-const.
    */
    class CSVField {
    public:
        /** Constructs a CSVField from a string_view */
        constexpr explicit CSVField(csv::string_view _sv) noexcept
            : sv(_sv.data() ? _sv : csv::string_view("")) {}

        CSVField(csv::string_view _sv, const internals::CSVFieldScalar& scalar) noexcept
            : value_(scalar), sv(_sv.data() ? _sv : csv::string_view("")) {}

        operator csv::string_view() const noexcept {
            return this->sv;
        }

        operator std::string() const {
            return std::string(this->sv);
        }

        /** Returns the value casted to the requested type, performing type checking before.
        *
        *  \par Valid options for T
        *   - std::string or csv::string_view
        *   - signed integral types (signed char, short, int, long int, long long int)
        *   - unsigned integral types (unsigned char, unsigned short, unsigned int, unsigned long long)
        *   - floating point types (float, double, long double)
        *
        *  \par Invalid conversions
        *   - Converting non-numeric values to any numeric type
        *   - Converting floating point values to integers
        *   - Converting a large integer to a smaller type that will not hold it
        *
        *  @note    This method is capable of parsing scientific E-notation.
        *           See @ref scalar_conversions for more details.
        *
        *  @throws  std::runtime_error Thrown if an invalid conversion is performed.
        *
        *  @warning Currently, conversions to floating point types are not
        *           checked for loss of precision
        *
        *  @warning Returned string views borrow the source text. Retain a row
        *           or field iterator for its parsing buffer, or request an owning
        *           std::string or numeric value.
        *
        */
#if CSV_EXCEPTIONS_ENABLED
        template<typename T = std::string> T get() const {
            T out{};
            CSVConversionError err;
            try_get(out, err);
            if (err != CSVConversionError::None) internals::throw_conversion_error(err);
            return out;
        }
#endif

#ifdef CSV_HAS_STD_EXPECTED
        /**
         * Return this field as T, preserving conversion failure as CSVConversionError.
         *
         * @return std::expected containing T on success, or CSVConversionError
         *         describing why conversion failed.
         *
         * @note Requires C++23 and a standard library that provides std::expected.
         *
         * @sa CSVConversionError
         * @sa csv_conversion_error_message()
         */
        template<typename T = std::string>
        std::expected<T, CSVConversionError> as() const {
            T out{};
            CSVConversionError err;
            try_get(out, err);
            return (err != CSVConversionError::None)
                ? std::expected<T, CSVConversionError>(std::unexpected(err))
                : std::expected<T, CSVConversionError>(out);
        }
#endif

        /** Non-throwing equivalent of get(). Applies the same type checks and conversions;
         *  returns true and writes to @p out on success, or returns false without throwing.
         *
         *  @sa get() for the full description of valid types, conversion rules, and warnings.
         *
         *  Example:
         *  @code
         *  int value;
         *  if (field.try_get(value)) {
         *      // Use value safely
         *  } else {
         *      // Handle conversion failure
         *  }
         *  @endcode
         */
        template<typename T = std::string>
        bool try_get(T& out) const noexcept {
            CSVConversionError error;
            return try_get(out, error);
        }

        /** Convert with the same rules as try_get(), retaining the failure reason.
         *  On failure, out is unchanged and error identifies the conversion failure.
         */
        template<typename T>
        bool try_get(T& out, CSVConversionError& error) const noexcept {
            error = check_convert(out);
            return error == CSVConversionError::None;
        }

#ifdef CSV_HAS_CXX17
        /** @anchor CSVField_optional_conversion
         *  Convert this field to std::optional<T>, returning std::nullopt when conversion fails.
         *
         *  This is a value-returning wrapper around try_get(), useful for C++17
         *  callers that want non-throwing conversion without an output parameter.
         *
         *  @note Requires C++17 or later.
         */
        template<typename T>
        operator std::optional<T>() const {
            T out{};
            return try_get(out) ? std::optional<T>(out) : std::nullopt;
        }
#endif

        /** Parse a hexadecimal value, returning false if the value is not hex.
         *  @tparam T An integral type (int, long, long long, etc.)
         */
        template<typename T = long long>
        bool try_parse_hex(T& parsedValue) const {
            static_assert(std::is_integral<T>::value,
                "try_parse_hex only works with integral types (int, long, long long, etc.)");

            return classify_scalar::parse_hex(this->sv.data(), this->sv.data() + this->sv.size(), parsedValue);
        }

        /** Attempts to parse a decimal (or integer) value using the given symbol,
         *  returning `true` if the value is numeric.
         *
         *  @note This method also updates this field's type
         *
         */
        bool try_parse_decimal(long double& dVal, const char decimalSymbol = '.');

        /** Parse this field as Unix milliseconds.
         *
         *  Timestamp-classified values return their parsed epoch value. Integral
         *  values are treated as already being Unix milliseconds.
         */
        bool try_parse_timestamp(std::uint64_t& out) const noexcept;

        /** Parse this field as Unix milliseconds in a 64-bit unsigned integer. */
#ifdef DOXYGEN_SHOULD_SKIP_THIS
        template<typename T>
        bool try_parse_timestamp(T& out) const noexcept;
#else
        template<typename T>
        internals::enable_if_t<
            std::is_integral<T>::value && std::is_unsigned<T>::value && !std::is_same<T, bool>::value
            && (sizeof(T) >= sizeof(std::uint64_t)),
            bool
        >
        try_parse_timestamp(T& out) const noexcept {
            std::uint64_t milliseconds = 0;
            if (!this->try_parse_timestamp(milliseconds))
                return false;

            out = static_cast<T>(milliseconds);
            return true;
        }
#endif

        /** Parse this field as a timestamp duration since the Unix epoch. */
        template<typename Rep, typename Period>
        bool try_parse_timestamp(std::chrono::duration<Rep, Period>& out) const noexcept {
            std::uint64_t milliseconds = 0;
            if (!this->try_parse_timestamp(milliseconds))
                return false;

            out = std::chrono::duration_cast<std::chrono::duration<Rep, Period>>(
                std::chrono::milliseconds(milliseconds));
            return true;
        }

        /** Parse this field as a std::chrono::system_clock time point. */
        template<typename Duration>
        bool try_parse_timestamp(std::chrono::time_point<std::chrono::system_clock, Duration>& out) const noexcept {
            std::uint64_t milliseconds = 0;
            if (!this->try_parse_timestamp(milliseconds))
                return false;

            out = std::chrono::time_point<std::chrono::system_clock, Duration>(
                std::chrono::duration_cast<Duration>(std::chrono::milliseconds(milliseconds)));
            return true;
        }

        /** Compares the contents of this field to a numeric value. If this
         *  field does not contain a numeric value, then all comparisons return
         *  false.
         *
         *  @note    Floating point values are considered equal if they are within
         *           `0.000001` of each other.
         *
         *  @warning Multiple numeric comparisons involving the same field can
         *           be done more efficiently by calling the CSVField::get<>() method.
         *
         *  @sa      csv::CSVField::operator==(const char * other)
         *  @sa      csv::CSVField::operator==(csv::string_view other)
         */
        template<typename T>
        inline bool operator==(T other) const noexcept
        {
            static_assert(std::is_arithmetic<T>::value,
                "T should be a numeric value.");

            this->get_value();
            if (value_.type < DataType::CSV_INT8 || value_.type > DataType::CSV_DOUBLE || value_.type == DataType::CSV_BIGINT) {
                return false;
            }

            return internals::is_equal(this->numeric_value_as_long_double(), static_cast<long double>(other), 0.000001L);
        }

        /** Return a string view over the field's contents */
        CONSTEXPR csv::string_view get_sv() const noexcept { return this->sv; }

        /** Returns true if field is an empty string or string of whitespace characters */
        inline bool is_null() const noexcept { return type() == DataType::CSV_NULL; }

        /** Returns true if field is a non-numeric, non-empty string */
        inline bool is_str() const noexcept { return type() == DataType::CSV_STRING; }

        /** Returns true if field is an integer or float */
        inline bool is_num() const noexcept {
            return type() >= DataType::CSV_INT8 && type() <= DataType::CSV_DOUBLE;
        }

        /** Returns true if field is an integer */
        inline bool is_int() const noexcept {
            return (type() >= DataType::CSV_INT8) && (type() <= DataType::CSV_INT64);
        }

        /** Returns true if field is a floating point value */
        inline bool is_float() const noexcept { return type() == DataType::CSV_DOUBLE; }

        /** Returns true if field is a boolean value */
        inline bool is_bool() const noexcept { return type() == DataType::CSV_BOOL; }

        /** Returns true if field is a timestamp value */
        inline bool is_timestamp() const noexcept { return type() == DataType::CSV_TIMESTAMP; }

        /** Return the type of the underlying CSV data */
        inline DataType type() const noexcept {
            this->get_value();
            return value_.type;
        }

    private:
        mutable internals::CSVFieldScalar value_; /**< Cached classification and parsed value. */
        csv::string_view sv = ""; /**< A pointer to this field's text */

        bool stores_integral() const noexcept {
            return internals::scalar_is_integer(value_.type);
        }

        long double numeric_value_as_long_double() const noexcept {
            return stores_integral() ? static_cast<long double>(value_.integer) : value_.floating;
        }

        /** Shared validation + conversion kernel used by get(), try_get(), and as().
         *  Assigns to @p out and returns CSVConversionError::None on success.
         */
        CSVConversionError check_convert(std::string& out) const noexcept {
            out.assign(this->sv.data(), this->sv.size());
            return CSVConversionError::None;
        }

        CSVConversionError check_convert(csv::string_view& out) const noexcept {
            out = this->sv;
            return CSVConversionError::None;
        }

        template<typename T>
        CSVConversionError check_convert(T& out) const noexcept {
            this->get_value();
            return internals::convert_scalar(value_, out);
        }

        /** Check to see if value has been cached previously before evaluating. */
        inline void get_value() const noexcept {
            if (value_.type == DataType::UNKNOWN) {
                value_.type = internals::classify_field_span<internals::CSVFieldScalar&>(sv, value_);
            }
        }
    };

    /** Data structure for representing CSV rows */
    class CSVRow {
    public:
        template<class...> friend class CSVBinding;
        template<typename, bool> friend class internals::CSVRowOutput;
        friend struct internals::data_frame::RowViewAccessor;
        friend internals::parser::CSVParserDriverBase;
        friend struct internals::speculative::CSVRowFragment;

        CSVRow() = default;
        
        /** Indicates whether row is empty or not */
        CONSTEXPR bool empty() const noexcept { return this->size() == 0; }

        /** Return the number of fields in this row */
        CONSTEXPR size_t size() const noexcept { return row_length; }

        /** Return the absolute byte offset where this row starts in the source. */
        size_t byte_offset() const noexcept {
            return this->data ? this->data->source_start + this->data_start : 0;
        }

        /** @name Value Retrieval */
        ///@{
        /** Checked field retrieval. Inspect error before using the returned field.
         *  The field's view remains valid only while this row's storage is alive.
         */
        CSVField try_field(size_t index, CSVError& error) const;
        CSVField try_field(csv::string_view name, CSVError& error) const;

#if CSV_EXCEPTIONS_ENABLED
        /** Return the field at @p n. Throws std::runtime_error if the index is out of bounds. */
        CSVField operator[](size_t n) const {
        if (n >= this->size()) internals::throw_field_index_out_of_bounds();
        return this->make_field(n);
    }
        /** Return the field named @p col_name. Throws std::runtime_error if the name is absent. */
        CSVField operator[](csv::string_view col_name) const {
        auto & col_names = this->data->col_names;
        auto col_pos = col_names->index_of(col_name);
        if (col_pos > -1) {
            return this->operator[](col_pos);
        }

        internals::throw_column_not_found(col_name);
    }
#endif
#if !CSV_EXCEPTIONS_ENABLED
        /** Serialize all named fields. */
        inline std::string to_json() const {
            const auto* converter = this->get_json_converter();
            return converter ? converter->row_to_json<true>(this->size(),
                [this](size_t i) { return this->get_field(i); }) : "{}";
        }
        /** Serialize all named fields as an array. */
        inline std::string to_json_array() const {
            const auto* converter = this->get_json_converter();
            return converter ? converter->row_to_json<false>(this->size(),
                [this](size_t i) { return this->get_field(i); }) : "[]";
        }
#endif
        /** Serialize a subset, reporting unknown column names. */
        inline std::string try_to_json(const std::vector<std::string>& subset, CSVError& error) const {
            error.clear();
            const auto* converter = this->get_json_converter();
            return converter ? converter->try_row_to_json<true>(this->size(),
                [this](size_t i) { return this->get_field(i); }, subset, error) : "{}";
        }
        inline std::string try_to_json_array(const std::vector<std::string>& subset, CSVError& error) const {
            error.clear();
            const auto* converter = this->get_json_converter();
            return converter ? converter->try_row_to_json<false>(this->size(),
                [this](size_t i) { return this->get_field(i); }, subset, error) : "[]";
        }
#if CSV_EXCEPTIONS_ENABLED
        inline std::string to_json(const std::vector<std::string>& subset = {}) const {
            return internals::checked_call([&](CSVError& error) { return try_to_json(subset, error); });
        }
        inline std::string to_json_array(const std::vector<std::string>& subset = {}) const {
            return internals::checked_call([&](CSVError& error) { return try_to_json_array(subset, error); });
        }
#endif

        /** Retrieve this row's associated column names */
        const std::vector<std::string>& get_col_names() const {
            return this->data->col_names->get_col_names();
        }

        /** Internal accessor for preserving resolved column-name lookup policy across helper types. */
        internals::ConstColNamesPtr col_names_ptr() const noexcept {
            return this->data->col_names;
        }

        /** Convert this CSVRow into an unordered map.
         *  The keys are the column names and the values are the corresponding field values.
         */
#if CSV_EXCEPTIONS_ENABLED
        std::unordered_map<std::string, std::string> to_unordered_map() const {
        CSVError error;
        auto out = try_to_unordered_map(error);
        if (error) internals::throw_out_of_range(error);
        return out;
    }

        /** Convert a selected subset of columns into an unordered map. */
        std::unordered_map<std::string, std::string> to_unordered_map(
            const std::vector<std::string>& subset
        ) const {
        return internals::checked_call([&](CSVError& error) { return try_to_unordered_map(error, subset); });
    }
#endif

#ifdef CSV_HAS_CXX20
        /** Convert this CSVRow into a std::ranges::input_range of string_views.
         *
         *  @note Requires C++20 or later.
         */
        auto to_sv_range() const {
            return std::views::iota(size_t{0}, this->size())
                | std::views::transform([this](size_t i) { return this->get_field(i); });
        }
#endif

        /** Convert this row into a `std::vector<std::string>`.
         *
         * This conversion is primarily intended for write-side workflows, such as
         * reordering or selecting columns before forwarding the row to `CSVWriter`.
         *
         * @note This is less efficient than indexed access via `operator[]` because
         *       it materializes all fields as owning strings.
         */
        operator std::vector<std::string>() const {
        std::vector<std::string> ret;
        for (size_t i = 0; i < size(); i++)
            ret.push_back(std::string(this->get_field(i)));

        return ret;
    }

        /** Original byte count including CSV syntax and embedded line breaks,
         *  excluding the record terminator. Synthesized rows return zero.
         */
        size_t raw_length() const noexcept { return raw_length_; }
        ///@}

        /** Iterator producing short-lived CSVField values with independent lazy
         *  conversion caches. Use `const auto& field` or `auto field` in field loops.
         *  Returned fields borrow their text; retain a row or iterator for that chunk.
         *  Iterators retain their original row span even if the source row is reused.
         *
         *  The legacy category is input_iterator_tag because C++11 forward iterators
         *  require references. C++20 iterator_concept supports random access, including
         *  standard reverse adaptors. Navigation never materializes a field wrapper.
         */
        class iterator {
        public:
            /** Temporary arrow proxy owning a field value, without a heap allocation.
             *  Its field borrows the same chunk storage as a dereferenced field.
             */
            class pointer {
            public:
                explicit pointer(const CSVField& field) noexcept : field_(field) {}
                CSVField* operator->() noexcept {
        return &this->field_;
    }
                const CSVField* operator->() const noexcept {
        return &this->field_;
    }

            private:
                CSVField field_;
            };

#ifndef DOXYGEN_SHOULD_SKIP_THIS
            using value_type = CSVField;
            using difference_type = std::ptrdiff_t;
            using reference = CSVField;
            using iterator_category = std::input_iterator_tag;
#ifdef CSV_HAS_CXX20
            using iterator_concept = std::random_access_iterator_tag;
#endif
#endif
            iterator() = default;
            iterator(const CSVRow* row, difference_type index) noexcept;

            reference operator*() const {
        // Reuse field access and eager-scalar handling with an immutable
        // span snapshot. Never consult the source CSVRow: readers reuse that object.
        const CSVRow snapshot(this->data_, this->data_start_, this->fields_start_, this->row_length_, 0);
        return snapshot.make_field(static_cast<size_t>(this->index_));
    }
            pointer operator->() const {
        return pointer(**this);
    }
            reference operator[](difference_type n) const {
        return *(*this + n);
    }

            iterator operator++(int) noexcept {
        iterator previous = *this;
        ++(*this);
        return previous;
    }
            iterator& operator++() noexcept {
        return *this += 1;
    }
            iterator operator--(int) noexcept {
        iterator previous = *this;
        --(*this);
        return previous;
    }
            iterator& operator--() noexcept {
        return *this -= 1;
    }
            iterator operator+(difference_type n) const noexcept {
        iterator result = *this;
        result += n;
        return result;
    }
            iterator operator-(difference_type n) const noexcept {
        iterator result = *this;
        result -= n;
        return result;
    }
            iterator& operator+=(difference_type n) noexcept {
        this->index_ += n;
        return *this;
    }
            iterator& operator-=(difference_type n) noexcept {
        this->index_ -= n;
        return *this;
    }
            difference_type operator-(const iterator& other) const noexcept {
        return this->index_ - other.index_;
    }
            inline friend iterator operator+(difference_type n, const iterator& it) noexcept {
        return it + n;
    }

            bool operator==(const iterator& other) const noexcept {
        return this->data_ == other.data_ && this->data_start_ == other.data_start_
            && this->fields_start_ == other.fields_start_ && this->row_length_ == other.row_length_
            && this->index_ == other.index_;
    }
            bool operator!=(const iterator& other) const noexcept {
        return !(*this == other);
    }
            bool operator<(const iterator& other) const noexcept {
        return this->index_ < other.index_;
    }
            bool operator>(const iterator& other) const noexcept {
        return other < *this;
    }
            bool operator<=(const iterator& other) const noexcept {
        return !(other < *this);
    }
            bool operator>=(const iterator& other) const noexcept {
        return !(*this < other);
    }

        private:
            internals::RawCSVDataPtr data_;
            size_t data_start_ = 0;
            const char* fields_start_ = nullptr;
            size_t row_length_ = 0;
            difference_type index_ = 0;
        };

        /** Reverse field-value iterator available since C++11. Uses the same
         *  temporary-field semantics as iterator, without a persistent field cache.
         *  Use this type in C++11-17: legacy std::reverse_iterator requires references.
         */
        class reverse_iterator {
        public:
#ifndef DOXYGEN_SHOULD_SKIP_THIS
            using value_type = iterator::value_type;
            using difference_type = iterator::difference_type;
            using pointer = iterator::pointer;
            using reference = iterator::reference;
            using iterator_category = std::input_iterator_tag;
#ifdef CSV_HAS_CXX20
            using iterator_concept = std::random_access_iterator_tag;
#endif
#endif
            reverse_iterator() = default;
            explicit reverse_iterator(iterator base) noexcept : base_(std::move(base)) {}

            reference operator*() const {
        return this->base_[-1];
    }
            pointer operator->() const {
        return pointer(**this);
    }
            reference operator[](difference_type n) const {
        return *(*this + n);
    }

            reverse_iterator operator++(int) noexcept {
        reverse_iterator previous = *this;
        ++(*this);
        return previous;
    }
            reverse_iterator& operator++() noexcept {
        return *this += 1;
    }
            reverse_iterator operator--(int) noexcept {
        reverse_iterator previous = *this;
        --(*this);
        return previous;
    }
            reverse_iterator& operator--() noexcept {
        return *this -= 1;
    }
            reverse_iterator operator+(difference_type n) const noexcept {
        return reverse_iterator(this->base_ - n);
    }
            reverse_iterator operator-(difference_type n) const noexcept {
        return reverse_iterator(this->base_ + n);
    }
            reverse_iterator& operator+=(difference_type n) noexcept {
        this->base_ -= n;
        return *this;
    }
            reverse_iterator& operator-=(difference_type n) noexcept {
        this->base_ += n;
        return *this;
    }
            difference_type operator-(const reverse_iterator& other) const noexcept {
        return other.base_ - this->base_;
    }
            inline friend reverse_iterator operator+(difference_type n, const reverse_iterator& it) noexcept {
        return it + n;
    }

            bool operator==(const reverse_iterator& other) const noexcept {
        return this->base_ == other.base_;
    }
            bool operator!=(const reverse_iterator& other) const noexcept {
        return !(*this == other);
    }
            bool operator<(const reverse_iterator& other) const noexcept {
        return other.base_ < this->base_;
    }
            bool operator>(const reverse_iterator& other) const noexcept {
        return other < *this;
    }
            bool operator<=(const reverse_iterator& other) const noexcept {
        return !(other < *this);
    }
            bool operator>=(const reverse_iterator& other) const noexcept {
        return !(*this < other);
    }

            /** The forward iterator one past the field this iterator produces. */
            iterator base() const noexcept {
        return this->base_;
    }

        private:
            iterator base_;
        };

        /** Materialize named values; unknown names or absent header positions report an error. */
        std::unordered_map<std::string, std::string> try_to_unordered_map(CSVError& error) const {
        return to_unordered_map_impl(nullptr, error);
    }
        std::unordered_map<std::string, std::string> try_to_unordered_map(
            CSVError& error, const std::vector<std::string>& subset) const {
        return to_unordered_map_impl(&subset, error);
    }

        /** @name Iterators
         *  @brief Iteration produces field values with independent conversion caches.
         */
         ///@{
        iterator begin() const noexcept {
        return iterator(this, 0);
    }
        iterator end() const noexcept {
        return iterator(this, static_cast<iterator::difference_type>(this->size()));
    }
        reverse_iterator rbegin() const noexcept {
        return reverse_iterator(this->end());
    }
        reverse_iterator rend() const noexcept {
        return reverse_iterator(this->begin());
    }
        ///@}

    private:
        std::unordered_map<std::string, std::string> to_unordered_map_impl(
            const std::vector<std::string>* subset, CSVError& error) const {
        error.clear();
        std::unordered_map<std::string, std::string> out;
        if (!subset) {
            if (!data || !data->col_names) return out;
            const auto& names = get_col_names();
            if (names.size() < size()) {
                internals::fail_static(error, CSVErrorCode::IndexOutOfBounds, internals::ERROR_COLUMN_INDEX_OUT_OF_BOUNDS);
                return out;
            }
            out.reserve(size());
            for (size_t i = 0; i < size(); ++i) out[names[i]] = std::string(get_field(i));
        } else {
            out.reserve(subset->size());
            for (const auto& name : *subset) {
                auto field = try_field(name, error);
                if (error) return out;
                out[name] = std::string(field.get_sv());
            }
        }
        return out;
    }

        friend class CSVReader;
        friend class CSVRowView;
        friend class internals::data_frame::RowStorageBuilder;

        CSVRow(const internals::RawCSVDataPtr& block, size_t start, const char* record,
            size_t count, size_t length)
            : data(block), data_start(start), fields_start(record),
              row_length(static_cast<std::uint32_t>(count)), raw_length_(static_cast<std::uint32_t>(length)) {}

        CSV_FORCE_INLINE csv::string_view get_field(size_t index) const {
            CSV_DEBUG_ASSERT(index < size());
            return internals::Packed::field(fields_start, row_length, index);
        }

        CSVField make_field(size_t index) const {
        const csv::string_view field = get_field(index);
        if (data->has_field_scalars()) {
            const size_t field_index = internals::Packed::load(this->fields_start - 4) + index;
            return CSVField(field, data->field_scalars[field_index]);
        }

        return CSVField(field);
    }

        const internals::JsonConverter* get_json_converter() const {
            if (this->data.get() == nullptr) {
                return nullptr;
            }

            return &this->data->json_converter.get_or_create([this]() {
                const std::vector<std::string> columns = this->data->col_names
                    ? this->data->col_names->get_col_names()
                    : std::vector<std::string>();
                return std::make_shared<internals::JsonConverter>(columns);
            });
        }

        internals::RawCSVDataPtr data;

        size_t data_start = 0;
        const char* fields_start = nullptr;
        std::uint32_t row_length = 0;
        std::uint32_t raw_length_ = 0;
    };

#ifdef _MSC_VER
#pragma region CSVField::get Specializations
#endif
#if CSV_EXCEPTIONS_ENABLED
    /** Retrieve this field's original string */
    template<>
    inline std::string CSVField::get<std::string>() const {
        return std::string(this->sv);
    }

    /** Retrieve a view over this field's string
     *
     *  @warning The source text must outlive the returned view. A retained row
     *           or field iterator keeps its parsing buffer alive.
     */
    template<>
    CONSTEXPR_14 csv::string_view CSVField::get<csv::string_view>() const {
        return this->sv;
    }

    /** Retrieve this field's value as a long double */
    template<>
    inline long double CSVField::get<long double>() const {
        if (!is_num())
            internals::throw_conversion_error(CSVConversionError::NotANumber);

        return this->numeric_value_as_long_double();
    }

#endif

    // Preserve the existing constexpr view-retrieval API.
    template<>
    CONSTEXPR_14 bool CSVField::try_get<csv::string_view>(csv::string_view& out) const noexcept {
        out = this->sv;
        return true;
    }
#ifdef _MSC_VER
#pragma endregion CSVField::get Specializations
#endif

    /** Compares the contents of this field to a string */
    template<>
    CONSTEXPR bool CSVField::operator==(const char * other) const noexcept
    {
        return this->sv == other;
    }

    /** Compares the contents of this field to a string */
    template<>
    CONSTEXPR bool CSVField::operator==(csv::string_view other) const noexcept
    {
        return this->sv == other;
    }

    namespace internals {
        template<class Callback> class RowVisitor;
        struct CallbackSpan { std::uint32_t source, length; };
    }

    /** A borrowed row of decoded text, valid only during its callback.
     *  Copies, iterators and field views do not extend that lifetime.
     *  Copy text into a string before returning if you need to retain it.
     */
    class CSVRowView {
    public:
        using value_type = csv::string_view;

        size_t size() const noexcept { return width_; }
        bool empty() const noexcept { return width_ == 0; }

        /** Unchecked access. Requires index < size(). */
        CSV_FORCE_INLINE value_type operator[](size_t index) const noexcept {
            CSV_DEBUG_ASSERT(index < width_);
            if (fields_) return fields_[index];
            if (packed_) return packed_->get_field(index);
            const auto span = spans_[index];
            return value_type(bases_[span.source >> 31] + (span.source & 0x7fffffffU), span.length);
        }

        /** Checked access. Inspect error to distinguish an absent field
         *  from an empty one. Name lookup uses the configured header policy.
         */
        value_type try_field(size_t index, CSVError& error) const;
        value_type try_field(csv::string_view name, CSVError& error) const;

        /** Returns false for an absent field or a failed conversion. */
        template<typename T>
        bool try_get(size_t index, T& value) const {
            return index < width_ && CSVField((*this)[index]).try_get(value);
        }

        /** Absolute byte offset in the source, including any leading BOM. */
        size_t byte_offset() const noexcept { return offset_; }
        /** Original byte length including syntax, excluding the terminator. */
        size_t raw_length() const noexcept { return length_; }

        class const_iterator {
        public:
            using iterator_category = std::input_iterator_tag;
            using value_type = csv::string_view;
            using difference_type = std::ptrdiff_t;
            using reference = value_type;
            using pointer = void;

            const_iterator() = default;
            value_type operator*() const noexcept { return (*row_)[index_]; }
            const_iterator& operator++() noexcept { ++index_; return *this; }
            const_iterator operator++(int) noexcept { auto old = *this; ++*this; return old; }
            bool operator==(const const_iterator& other) const noexcept {
                return row_ == other.row_ && index_ == other.index_;
            }
            bool operator!=(const const_iterator& other) const noexcept { return !(*this == other); }

        private:
            friend class CSVRowView;
            const_iterator(const CSVRowView* row, size_t index) : row_(row), index_(index) {}
            const CSVRowView* row_ = nullptr;
            size_t index_ = 0;
        };

        const_iterator begin() const noexcept { return const_iterator(this, 0); }
        const_iterator end() const noexcept { return const_iterator(this, width_); }

    private:
        template<class> friend class internals::RowVisitor;
        CSVRowView(const value_type* fields, const CSVRow* packed, const internals::ColNames* names,
            size_t width, size_t offset, size_t length) noexcept
            : fields_(fields), packed_(packed), names_(names), width_(width), offset_(offset), length_(length) {}

        CSVRowView(const internals::CallbackSpan* spans, const char* const* bases,
            const internals::ColNames* names, size_t width, size_t offset, size_t length) noexcept
            : fields_(nullptr), packed_(nullptr), names_(names), width_(width), offset_(offset),
              length_(length), spans_(spans), bases_(bases) {}

        const value_type* fields_;
        const CSVRow* packed_;
        const internals::ColNames* names_;
        size_t width_, offset_, length_;
        const internals::CallbackSpan* spans_ = nullptr;
        const char* const* bases_ = nullptr;
    };
}

#if !defined(CSV_NO_SIMD) && (defined(__AVX2__) || (defined(_MSC_VER) && defined(_M_AVX) && _M_AVX >= 2))
#define CSV_SIMD_AVX2 1
#elif !defined(CSV_NO_SIMD) && (defined(__SSE2__) || (defined(_MSC_VER) && (defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2))))
#define CSV_SIMD_SSE2 1
#elif !defined(CSV_NO_SIMD) && (defined(__ARM_NEON) || defined(__ARM_NEON__) || defined(__aarch64__) || defined(_M_ARM64))
#define CSV_SIMD_NEON 1
#endif

#if defined(CSV_SIMD_AVX2) || defined(CSV_SIMD_SSE2) || defined(CSV_SIMD_NEON)
#define CSV_SIMD_ENABLED 1
#else
#define CSV_SIMD_ENABLED 0
#endif

#if defined(CSV_SIMD_AVX2) || defined(CSV_SIMD_SSE2)
#include <immintrin.h>
#endif

#if defined(CSV_SIMD_NEON)
#  if defined(_MSC_VER)
#    include <arm64_neon.h>
#    include <intrin.h>
#  else
#    include <arm_neon.h>
#  endif
#endif

namespace csv {
    namespace internals {
        // Precomputed byte vectors for the four CSV sentinel bytes.
        // Constructed once per parser instance and passed by const-ref into
        // find_next_non_special, amortizing fill cost across every field scan.
        //
        // Keep the layout independent of the consuming target's ISA macros.
        // CSVReader constructors are header-defined while parser methods live
        // in csv.lib, so a consumer TU and the library TU must agree on this
        // member layout even if only the library target was compiled with AVX2.
        //
        // Store byte arrays instead of __m256i/__m128i members so parser objects
        // do not carry over-aligned SIMD members on MSVC. The scan function uses
        // unaligned SIMD loads from these arrays.
        //
        // When no_quote mode is active, set quote_char = delimiter so that
        // quote bytes are not mistakenly treated as sentinels (they are
        // NOT_SPECIAL in that mode and must not cause SIMD to stop early).
        struct SentinelVecs {
            SentinelVecs() noexcept : SentinelVecs(',', '"') {}

            SentinelVecs(char delimiter, char quote_char) noexcept {
                v_delim.fill(delimiter);
                v_quote.fill(quote_char);
                v_lf.fill('\n');
                v_cr.fill('\r');
            }

            std::array<char, 32> v_delim, v_quote, v_lf, v_cr;
        };

        static_assert(sizeof(SentinelVecs) == 128, "SentinelVecs layout must stay ISA-independent.");
        static_assert(alignof(SentinelVecs) <= alignof(void*), "SentinelVecs must not require over-aligned allocation.");

        // Scanner layout must agree across translation units, including those
        // compiled with a different SIMD backend. Only block_end is needed to invalidate a block.
        struct StructuralMasks {
            size_t block_end = 0;
            std::uint32_t special = 0;
            std::uint32_t quotes = 0;
        };

#if CSV_SIMD_ENABLED
#if defined(CSV_SIMD_AVX2)
        constexpr size_t SIMD_BLOCK_SIZE = 32;
#else
        constexpr size_t SIMD_BLOCK_SIZE = 16;
#endif

        // Called only with nonzero masks. GCC/Clang's _tzcnt_u32 requires
        // -mbmi, while __builtin_ctz lets the compiler select the instruction.
        CSV_FORCE_INLINE unsigned first_mask_bit(std::uint32_t mask) noexcept {
#if defined(_MSC_VER) && defined(CSV_SIMD_NEON)
            unsigned long index;
            _BitScanForward(&index, mask);
            return static_cast<unsigned>(index);
#elif defined(_MSC_VER)
            return _tzcnt_u32(mask);
#else
            return static_cast<unsigned>(__builtin_ctz(mask));
#endif
        }

#if defined(CSV_SIMD_NEON)
        // NEON comparisons produce 0xff or 0x00 per byte. Give each lane a
        // distinct bit within its group of eight. Pairwise sums then pack
        // both comparisons at once, without carries between neighboring bits.
        CSV_FORCE_INLINE std::uint32_t pack_neon_masks(uint8x16_t special, uint8x16_t quotes) noexcept {
            static constexpr std::uint8_t bits[16] = {
                1, 2, 4, 8, 16, 32, 64, 128, 1, 2, 4, 8, 16, 32, 64, 128
            };
            const auto weights = vld1q_u8(bits);
            const auto s = vandq_u8(special, weights);
            const auto q = vandq_u8(quotes, weights);
#if defined(__aarch64__) || defined(_M_ARM64)
            const auto pairs = vpaddq_u8(s, q);
            const auto quads = vpaddq_u8(pairs, pairs);
            const auto packed = vget_low_u8(vpaddq_u8(quads, quads));
#else
            // ARMv7 has only the 64-bit pairwise add.
            const auto pairs_s = vpadd_u8(vget_low_u8(s), vget_high_u8(s));
            const auto pairs_q = vpadd_u8(vget_low_u8(q), vget_high_u8(q));
            const auto quads = vpadd_u8(pairs_s, pairs_q);
            const auto packed = vpadd_u8(quads, quads);
#endif
            // Bytes 0..3 are special low/high followed by quotes low/high.
#if defined(__ARM_BIG_ENDIAN) || defined(__ARMEB__) || defined(__AARCH64EB__)
            return vget_lane_u32(vreinterpret_u32_u8(vrev32_u8(packed)), 0);
#else
            return vget_lane_u32(vreinterpret_u32_u8(packed), 0);
#endif
        }
#endif

        // One bit per quote. Merge two masks at their actual separation so
        // overlapping loads contribute a single bit for each input byte.
        CSV_FORCE_INLINE std::uint32_t quote_masks_16(const char* first, size_t offset) noexcept {
#if defined(CSV_SIMD_NEON)
            const auto compare = [](const char* p) {
                return vceqq_u8(vld1q_u8(reinterpret_cast<const std::uint8_t*>(p)), vdupq_n_u8('"'));
            };
            const auto both = pack_neon_masks(compare(first), compare(first + offset));
            return (both & 0xffffu) | ((both >> 16) << offset);
#else
            const auto compare = [](const char* p) -> std::uint32_t {
                const auto bytes = _mm_loadu_si128(reinterpret_cast<const __m128i*>(p));
                return _mm_movemask_epi8(_mm_cmpeq_epi8(bytes, _mm_set1_epi8('"')));
            };
            return compare(first) | (compare(first + offset) << offset);
#endif
        }

        CSV_FORCE_INLINE std::uint32_t quote_mask_32(const char* p) noexcept {
#if defined(CSV_SIMD_AVX2)
            const auto bytes = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(p));
            return _mm256_movemask_epi8(_mm256_cmpeq_epi8(bytes, _mm256_set1_epi8('"')));
#else
            return quote_masks_16(p, 16);
#endif
        }

        // Requires 16..64 bytes. Every load stays within the field, even
        // at the end of a mapping. Overlapping positions contribute one bit.
        CSV_FORCE_INLINE std::uint64_t field_quote_mask(const char* data, size_t n) noexcept {
            if (n < 32) return quote_masks_16(data, n - 16);
            return quote_mask_32(data) | (std::uint64_t(quote_mask_32(data + n - 32)) << (n - 32));
        }

        // The caller supplies a full block. Bit i corresponds to input byte
        // pos + i on every backend, with the first byte in the least significant bit.
        CSV_FORCE_INLINE StructuralMasks classify_csv_block(
            const char* data, size_t pos, const SentinelVecs& sentinels
        ) noexcept {
            StructuralMasks result;
            result.block_end = pos + SIMD_BLOCK_SIZE;
#if defined(CSV_SIMD_AVX2)
            const auto bytes = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(data + pos));
            const auto matches = [bytes](const std::array<char, 32>& sentinel) {
                return _mm256_cmpeq_epi8(bytes,
                    _mm256_loadu_si256(reinterpret_cast<const __m256i*>(sentinel.data())));
            };
            const auto combine = [](__m256i a, __m256i b) { return _mm256_or_si256(a, b); };
#elif defined(CSV_SIMD_SSE2)
            const auto bytes = _mm_loadu_si128(reinterpret_cast<const __m128i*>(data + pos));
            const auto matches = [bytes](const std::array<char, 32>& sentinel) {
                return _mm_cmpeq_epi8(bytes,
                    _mm_loadu_si128(reinterpret_cast<const __m128i*>(sentinel.data())));
            };
            const auto combine = [](__m128i a, __m128i b) { return _mm_or_si128(a, b); };
#else
            const auto bytes = vld1q_u8(reinterpret_cast<const std::uint8_t*>(data + pos));
            const auto matches = [bytes](const std::array<char, 32>& sentinel) {
                return vceqq_u8(bytes, vld1q_u8(reinterpret_cast<const std::uint8_t*>(sentinel.data())));
            };
            const auto combine = [](uint8x16_t a, uint8x16_t b) { return vorrq_u8(a, b); };
#endif
            const auto quotes = matches(sentinels.v_quote);
            const auto special = combine(
                combine(quotes, matches(sentinels.v_delim)),
                combine(matches(sentinels.v_cr), matches(sentinels.v_lf)));

#if defined(CSV_SIMD_AVX2)
            result.special = static_cast<std::uint32_t>(_mm256_movemask_epi8(special));
            result.quotes = static_cast<std::uint32_t>(_mm256_movemask_epi8(quotes));
#elif defined(CSV_SIMD_SSE2)
            result.special = static_cast<std::uint32_t>(_mm_movemask_epi8(special));
            result.quotes = static_cast<std::uint32_t>(_mm_movemask_epi8(quotes));
#else
            const auto packed = pack_neon_masks(special, quotes);
            result.special = packed & 0xffffu;
            result.quotes = packed >> 16;
#endif
            return result;
        }

        struct BoltBlock {
            std::uint64_t special;
            std::uint64_t quotes;

            // A half-block is one AVX2 lane or two SSE2/NEON lanes.
            static CSV_FORCE_INLINE StructuralMasks half(
                const char* bytes, size_t pos, const SentinelVecs& sentinels
            ) noexcept {
                auto low = classify_csv_block(bytes, pos, sentinels);
                IF_CONSTEXPR (SIMD_BLOCK_SIZE == 16) {
                    const auto high = classify_csv_block(bytes, pos + 16, sentinels);
                    low.special |= high.special << 16;
                    low.quotes |= high.quotes << 16;
                    low.block_end = high.block_end;
                }
                return low;
            }

            static CSV_FORCE_INLINE BoltBlock load(const char* bytes, const SentinelVecs& sentinels) noexcept {
                const auto low = half(bytes, 0, sentinels);
                const auto high = half(bytes, 32, sentinels);
                return {low.special | (std::uint64_t(high.special) << 32),
                    low.quotes | (std::uint64_t(high.quotes) << 32)};
            }

            static CSV_FORCE_INLINE unsigned first(std::uint64_t mask) noexcept {
#if defined(_MSC_VER) && defined(_M_X64)
                unsigned long index;
                _BitScanForward64(&index, mask);
                return static_cast<unsigned>(index);
#elif defined(_MSC_VER)
                const auto low = static_cast<std::uint32_t>(mask);
                return low ? first_mask_bit(low) : 32 + first_mask_bit(static_cast<std::uint32_t>(mask >> 32));
#else
                return static_cast<unsigned>(__builtin_ctzll(mask));
#endif
            }

            static CSV_FORCE_INLINE std::uint64_t parity(std::uint64_t mask) noexcept {
                mask ^= mask << 1;
                mask ^= mask << 2;
                mask ^= mask << 4;
                mask ^= mask << 8;
                mask ^= mask << 16;
                return mask ^ (mask << 32);
            }
        };

        struct BoltQuoteState {
            bool inside = false;
            bool previous_close = false;
            bool previous_special = true;

            // Validate before emitting any boundary in this block. Inside
            // a conventional quoted field each adjacent close/open pair
            // represents one doubled quote. Literal quotes need the DFA.
            CSV_FORCE_INLINE bool boundaries(BoltBlock block, std::uint64_t& separators,
                std::uint64_t& doubled) noexcept {
                const auto special = block.special;
                const auto quotes = block.quotes;
                separators = special;
                doubled = 0;
                if (quotes || inside || previous_close) {
                    const auto quoted = BoltBlock::parity(quotes) ^ (0ULL - inside);
                    const auto opens = quotes & quoted;
                    const auto closes = quotes & ~quoted;
                    if ((opens & ~((special << 1) | std::uint64_t(previous_special))) ||
                        (closes & ~(special >> 1) & (~0ULL >> 1)) ||
                        (previous_close && !(special & 1))) return false;
                    doubled = opens & ((closes << 1) | std::uint64_t(previous_close));
                    separators &= ~(quoted | quotes);
                    inside = (quoted >> 63) != 0;
                    previous_close = (closes >> 63) != 0;
                }
                previous_special = (special >> 63) != 0;
                return true;
            }
        };

        // Reuse only the block containing pos in one immutable chunk with fixed sentinels.
        // Reset block_end to zero before a new chunk. The DFA owns all quote
        // transitions and may advance over multiple bytes between calls.
        CSV_FORCE_INLINE size_t find_next_non_special(
            csv::string_view data, size_t pos, const SentinelVecs& sentinels,
            bool quoted, StructuralMasks& masks
        ) noexcept {
            if (pos >= data.size()) return pos;
            if (pos < masks.block_end && masks.block_end - pos <= SIMD_BLOCK_SIZE) {
                const size_t offset = pos - (masks.block_end - SIMD_BLOCK_SIZE);
                const std::uint32_t remaining = (quoted ? masks.quotes : masks.special) >> offset;
                if (remaining) return pos + first_mask_bit(remaining);
                pos = masks.block_end;
            }

            while (data.size() - pos >= SIMD_BLOCK_SIZE) {
                masks = classify_csv_block(data.data(), pos, sentinels);
                const std::uint32_t mask = quoted ? masks.quotes : masks.special;
                if (mask) return pos + first_mask_bit(mask);
                pos = masks.block_end;
            }
            return pos; // The caller handles the sub-lane tail.
        }
#endif

        // The writer and uncached readers stop at every sentinel. The caller
        // handles the tail and any sentinel that is ordinary text in context.
        inline size_t find_next_non_special(
            csv::string_view data,
            size_t pos,
            const SentinelVecs& sentinels
        ) noexcept
        {
#if CSV_SIMD_ENABLED
            StructuralMasks masks;
            pos = find_next_non_special(data, pos, sentinels, false, masks);
#else
            (void)data; (void)sentinels;
#endif
            return pos;
        }
    }
}

#if CSV_ENABLE_THREADS
 
#include <condition_variable>

namespace csv {
    namespace internals {
        template<typename T>
        size_t drain_front_batches(
            std::deque<std::vector<T>>& batches,
            size_t& front_index,
            size_t& size,
            std::vector<T>& out,
            size_t max_items
        ) {
            const size_t drain_count = size < max_items ? size : max_items;
            size_t remaining = drain_count;

            out.reserve(out.size() + drain_count);

            while (remaining > 0) {
                auto& batch = batches.front();
                const size_t available = batch.size() - front_index;
                const size_t take = available < remaining ? available : remaining;
                const auto first_offset = static_cast<typename std::vector<T>::difference_type>(front_index);
                const auto take_offset = static_cast<typename std::vector<T>::difference_type>(take);
                auto first = batch.begin() + first_offset;
                auto last = first + take_offset;

                out.insert(
                    out.end(),
                    std::make_move_iterator(first),
                    std::make_move_iterator(last)
                );

                front_index += take;
                size -= take;
                remaining -= take;

                while (!batches.empty() && front_index >= batches.front().size()) {
                    batches.pop_front();
                    front_index = 0;
                }
            }

            return drain_count;
        }
    }
}

namespace csv {
    namespace internals {
        /** A std::deque wrapper which allows multiple read and write threads to concurrently
         *  access it along with providing read threads the ability to wait for the deque
         *  to become populated.
         *
         *  Concurrency strategy: writer-side mutations (push_back/pop_front) are locked;
         *  hot-path flags (empty/is_waitable) are atomic; inspect() is the synchronized
         *  observation path for tests and diagnostics. Keep inspect() as a local
         *  ThreadSafeDeque affordance instead of promoting a generic queue-view type
         *  into the parser queue concept.
         */
        template<typename T>
        class ThreadSafeDeque {
        public:
            ThreadSafeDeque(size_t notify_size = 100) : _notify_size(notify_size) {}

            ThreadSafeDeque(const ThreadSafeDeque& other) {
                std::lock_guard<std::mutex> lock{ other._lock };
                this->batches_ = other.batches_;
                this->front_index_ = other.front_index_;
                this->size_ = other.size_;
                this->_notify_size = other._notify_size;
                this->_is_empty.store(other._is_empty.load(std::memory_order_acquire), std::memory_order_release);
                this->_is_waitable.store(other._is_waitable.load(std::memory_order_acquire), std::memory_order_release);
            }

            ThreadSafeDeque(const std::deque<T>& source) : ThreadSafeDeque() {
                std::vector<T> rows;
                rows.reserve(source.size());
                for (const auto& row : source) {
                    rows.push_back(row);
                }
                if (!rows.empty()) {
                    this->batches_.push_back(std::move(rows));
                    this->size_ = source.size();
                }
                this->_is_empty.store(source.empty(), std::memory_order_release);
            }

            bool empty() const noexcept {
                return this->_is_empty.load(std::memory_order_acquire);
            }

            void push_back(T&& item) {
                std::lock_guard<std::mutex> lock{ this->_lock };
                std::vector<T> batch;
                batch.push_back(std::move(item));
                this->batches_.push_back(std::move(batch));
                this->size_++;
                this->_is_empty.store(false, std::memory_order_release);

                if (this->size_ >= _notify_size) {
                    this->_cond.notify_all();
                }
            }

            void append_rows(std::vector<T>&& rows) {
                if (rows.empty()) {
                    return;
                }

                std::lock_guard<std::mutex> lock{ this->_lock };
                this->size_ += rows.size();
                this->batches_.push_back(std::move(rows));
                this->_is_empty.store(false, std::memory_order_release);

                if (this->size_ >= _notify_size) {
                    this->_cond.notify_all();
                }
            }

            T pop_front() noexcept {
                std::lock_guard<std::mutex> lock{ this->_lock };
                return this->pop_front_locked();
            }

            /** Pop the next item and transfer any remaining items in its batch.
             *
             *  When transferring a batch, index points to its first unread item.
             *  A singleton pop leaves both output arguments untouched.
             */
            T pop_front_with_batch(std::vector<T>& batch, size_t& index) noexcept {
                std::lock_guard<std::mutex> lock{ this->_lock };
                if (this->batches_.front().size() - this->front_index_ == 1) {
                    return this->pop_front_locked();
                }
                this->take_front_batch_locked(batch, index);
                return std::move(batch[index++]);
            }

            /** Detach the next vector batch or gather leading singletons up to the limit.
             *  The queue must be nonempty and the limit positive.
             *  Returns true when a whole vector batch was transferred directly.
             */
            bool detach_front_batch(std::vector<T>& batch, size_t& index, size_t limit) {
                std::lock_guard<std::mutex> lock{ this->_lock };
                if (this->batches_.front().size() - this->front_index_ > 1) {
                    this->take_front_batch_locked(batch, index);
                    return true;
                }
                batch.clear();
                index = 0;
                const size_t count = this->leading_singletons_locked(limit);
                drain_front_batches(this->batches_, this->front_index_, this->size_, batch, count);
                this->mark_empty_if_drained();
                return false;
            }

            /** Copy the front item without removing it.
             *
             *  Returns false when the queue is empty. The copy and emptiness
             *  check share one critical section so the consumer observes a
             *  coherent front item while the producer appends rows.
             */
            bool try_copy_front(T& item) const {
                std::lock_guard<std::mutex> lock{ this->_lock };
                if (this->size_ == 0) {
                    return false;
                }

                item = this->batches_.front()[this->front_index_];
                return true;
            }

            /** Move up to @p max_items rows into a caller-owned batch buffer under one lock.
             *
             *  This is the preferred consumer path for chunked reads: it preserves queue
             *  semantics while amortizing mutex traffic across many rows. Complete queued
             *  batches are moved as contiguous spans; per-row moves only remain when the
             *  requested limit splits a batch.
             */
            size_t drain_front(std::vector<T>& out, size_t max_items) {
                std::lock_guard<std::mutex> lock{ this->_lock };
                const size_t drain_count = drain_front_batches(
                    this->batches_,
                    this->front_index_,
                    this->size_,
                    out,
                    max_items
                );

                this->mark_empty_if_drained();

                return drain_count;
            }

            /** Invoke @p callback with a synchronized copy of queued rows.
             *
             *  Intended for tests and diagnostics that need stable indexed
             *  observation without exposing unsynchronized random access. The
             *  plain vector snapshot is deliberate: callers do not need to know
             *  whether the underlying queue is batch-backed, and RowDequeLike
             *  should not grow a custom inspection-view abstraction.
             */
            template<typename Callback>
            void inspect(Callback&& callback) const {
                std::vector<T> snapshot;
                {
                    std::lock_guard<std::mutex> lock{ this->_lock };
                    snapshot.reserve(this->size_);

                    bool first_batch = true;
                    for (const auto& batch : this->batches_) {
                        const size_t start = first_batch ? this->front_index_ : 0;
                        first_batch = false;

                        for (size_t i = start; i < batch.size(); ++i) {
                            snapshot.push_back(batch[i]);
                        }
                    }
                }

                std::forward<Callback>(callback)(snapshot);
            }

            /** Returns true if a thread is actively pushing items to this deque */
            bool is_waitable() const noexcept {
                return this->_is_waitable.load(std::memory_order_acquire);
            }

            void wait() {
                if (!is_waitable()) {
                    return;
                }

                std::unique_lock<std::mutex> lock{ this->_lock };
                this->_cond.wait(lock, [this] { return this->size_ >= _notify_size || !this->is_waitable(); });
                lock.unlock();
            }

            size_t size() const noexcept {
                std::lock_guard<std::mutex> lock{ this->_lock };
                return this->size_;
            }

            /** Tell listeners that this deque is actively being pushed to */
            void notify_all() {
                std::lock_guard<std::mutex> lock{ this->_lock };
                this->_is_waitable.store(true, std::memory_order_release);
                this->_cond.notify_all();
            }

            void kill_all() {
                std::lock_guard<std::mutex> lock{ this->_lock };
                this->_is_waitable.store(false, std::memory_order_release);
                this->_cond.notify_all();
            }

        private:
            std::atomic<bool> _is_empty{ true };      // Lock-free empty() check
            std::atomic<bool> _is_waitable{ false };  // Lock-free is_waitable() check
            size_t _notify_size;
            mutable std::mutex _lock;
            std::condition_variable _cond;
            std::deque<std::vector<T>> batches_;
            size_t front_index_ = 0;
            size_t size_ = 0;

            size_t leading_singletons_locked(size_t limit) const noexcept {
                const size_t available = std::min(this->size_, limit);
                // The serial parser produces only singleton batches.
                if (this->size_ == this->batches_.size()) return available;
                size_t count = 1;
                for (auto next = std::next(this->batches_.begin());
                     count < available && next != this->batches_.end() && next->size() == 1; ++next) {
                    ++count;
                }
                return count;
            }

            void take_front_batch_locked(std::vector<T>& batch, size_t& index) noexcept {
                batch = std::move(this->batches_.front());
                index = this->front_index_;
                this->size_ -= batch.size() - this->front_index_;
                this->batches_.pop_front();
                this->front_index_ = 0;
                this->mark_empty_if_drained();
            }

            T pop_front_locked() noexcept {
                T item = std::move(this->batches_.front()[this->front_index_]);
                this->front_index_++;
                this->size_--;
                this->discard_exhausted_front_batch();
                this->mark_empty_if_drained();
                return item;
            }

            void mark_empty_if_drained() noexcept {
                if (this->size_ == 0) {
                    this->_is_empty.store(true, std::memory_order_release);
                }
            }

            void discard_exhausted_front_batch() noexcept {
                while (!this->batches_.empty() && this->front_index_ >= this->batches_.front().size()) {
                    this->batches_.pop_front();
                    this->front_index_ = 0;
                }
            }
        };
    }
}

#endif
 
namespace csv {
    namespace internals {
        template<class T> class ReaderQueue;

        /** Consumer-owned FIFO. A synchronous reader exhausts one window
         *  before starting the next. Keep its storage for the next window,
         *  and use the same cursor for detached background batches.
         */
        template<typename T>
        class SingleThreadDeque {
        public:
            SingleThreadDeque(size_t = 100) {}
            SingleThreadDeque(const std::deque<T>& source)
                : records_(source.begin(), source.end()) {}

            bool empty() const noexcept { return index_ == records_.size(); }
            size_t size() const noexcept { return records_.size() - index_; }

            void push_back(T&& item) {
                if (empty()) clear();
                records_.push_back(std::move(item));
            }

            void append_rows(std::vector<T>&& rows) {
                if (rows.empty()) return;
                if (empty()) {
                    records_ = std::move(rows);
                    index_ = 0;
                    return;
                }
                records_.insert(records_.end(), std::make_move_iterator(rows.begin()),
                    std::make_move_iterator(rows.end()));
            }

            T pop_front() { return std::move(take_front()); }

            /** Copy the front item without removing it. */
            bool try_copy_front(T& item) const {
                if (empty()) return false;
                item = records_[index_];
                return true;
            }

            /** Move up to @p max_items rows into a caller-owned batch buffer. */
            size_t drain_front(std::vector<T>& out, size_t max_items) {
                const size_t count = size() < max_items ? size() : max_items;
                out.reserve(out.size() + count);
                for (size_t i = 0; i < count; ++i)
                    out.push_back(pop_front());
                return count;
            }

            bool is_waitable() const noexcept { return waitable_; }
            void wait() {}
            void notify_all() { waitable_ = true; }
            void kill_all() { waitable_ = false; }

            // A chunk consumer can move directly from the current slot.
            T& take_front() noexcept { return records_[index_++]; }
            void clear() noexcept { records_.clear(); index_ = 0; }

        private:
            friend class ReaderQueue<T>;
            std::vector<T> records_;
            size_t index_ = 0;
            bool waitable_ = false;
        };
    }
}

#ifdef CSV_HAS_CXX20
#include <concepts>
#endif

namespace csv {
    namespace internals {
#if !CSV_ENABLE_THREADS
    template<typename T>
    using ThreadSafeDeque = SingleThreadDeque<T>;
#endif

#ifdef CSV_HAS_CXX20
        // This concept is intentionally limited to parser queue semantics.
        // Diagnostics such as ThreadSafeDeque::inspect() stay out of the
        // contract so single-threaded and threaded queues can use different
        // storage without inventing a generic inspection-view abstraction.
        template<typename Q, typename T>
        concept RowDequeLike = requires(Q q, const Q cq, T item, size_t n, std::vector<T> batch) {
            { Q(100) };
            { q.push_back(std::move(item)) } -> std::same_as<void>;
            { q.append_rows(std::move(batch)) } -> std::same_as<void>;
            { q.pop_front() } -> std::same_as<T>;
            { cq.try_copy_front(item) } -> std::same_as<bool>;
            { q.drain_front(batch, n) } -> std::same_as<size_t>;
            { cq.empty() } -> std::same_as<bool>;
            { cq.is_waitable() } -> std::same_as<bool>;
            { q.wait() } -> std::same_as<void>;
            { q.notify_all() } -> std::same_as<void>;
            { q.kill_all() } -> std::same_as<void>;
            { cq.size() } -> std::same_as<size_t>;
        };

            static_assert(RowDequeLike<SingleThreadDeque<int>, int>, "SingleThreadDeque must satisfy RowDequeLike contract");
#if CSV_ENABLE_THREADS
            static_assert(RowDequeLike<ThreadSafeDeque<int>, int>, "ThreadSafeDeque must satisfy RowDequeLike contract");
#else
            static_assert(RowDequeLike<ThreadSafeDeque<int>, int>, "Selected ThreadSafeDeque alias must satisfy RowDequeLike contract");
#endif
#endif
    }
}

namespace csv {
    namespace internals {
        constexpr size_t UNINITIALIZED_FIELD = static_cast<size_t>(-1);

        /** Helper constexpr function to initialize an array with all the elements set to value. */
        template<typename OutArray, typename T = typename OutArray::type>
        CSV_CONST CONSTEXPR_17 OutArray arrayToDefault(T&& value)
        {
            OutArray a {};
            for (auto& e : a)
                 e = value;
            return a;
        }

        /** Create a vector v where each index i corresponds to the
         *  ASCII number for a character and, v[i + 128] labels it according to
         *  the CSVReader::ParseFlags enum
         */
        CSV_CONST CONSTEXPR_17 ParseFlagMap make_parse_flags(char delimiter) {
            auto ret = arrayToDefault<ParseFlagMap>(ParseFlags::NOT_SPECIAL);
            ret[delimiter + CHAR_OFFSET] = ParseFlags::DELIMITER;
            ret['\r' + CHAR_OFFSET] = ParseFlags::CARRIAGE_RETURN;
            ret['\n' + CHAR_OFFSET] = ParseFlags::NEWLINE;
            return ret;
        }

        /** Create a vector v where each index i corresponds to the
         *  ASCII number for a character and, v[i + 128] labels it according to
         *  the CSVReader::ParseFlags enum
         */
        CSV_CONST CONSTEXPR_17 ParseFlagMap make_parse_flags(char delimiter, char quote_char) {
            std::array<ParseFlags, 256> ret = make_parse_flags(delimiter);
            ret[quote_char + CHAR_OFFSET] = ParseFlags::QUOTE;
            return ret;
        }

        inline char infer_char_for_flag(
            const ParseFlagMap& parse_flags,
            ParseFlags target,
            char fallback
        ) noexcept {
            for (size_t i = 0; i < parse_flags.size(); ++i) {
                if (parse_flags[i] == target) {
                    return static_cast<char>(static_cast<int>(i) - CHAR_OFFSET);
                }
            }

            return fallback;
        }

        // This list only enables a shortcut. Other delimiters and quotes
        // still work because the CSV scanner finds the field boundary before
        // conversion. Prefix parsers see the remaining input and could treat
        // a dot delimiter as a decimal point. With quoting disabled the quote
        // sentinel repeats the delimiter. Trimming also needs the field span.
        inline bool scalar_dialect(char delimiter, char quote, bool trim) noexcept {
            return !trim && (quote == '"' || quote == delimiter) &&
                (delimiter == ',' || delimiter == ';' || delimiter == '|' || delimiter == '\t');
        }

        inline char infer_delimiter(const ParseFlagMap& parse_flags) noexcept {
            return infer_char_for_flag(parse_flags, ParseFlags::DELIMITER, ',');
        }

        // fallback is returned when no QUOTE flag exists in parse_flags (e.g. no_quote mode).
        // Pass the delimiter so SIMD stops there instead of on a byte that is NOT_SPECIAL.
        inline char infer_quote_char(const ParseFlagMap& parse_flags, char fallback = '"') noexcept {
            return infer_char_for_flag(parse_flags, ParseFlags::QUOTE, fallback);
        }

        /** Create a vector v where each index i corresponds to the
         *  ASCII number for a character c and, v[i + 128] is true if
         *  c is a whitespace character
         */
        CSV_CONST CONSTEXPR_17 WhitespaceMap make_ws_flags(const char* ws_chars, size_t n_chars) {
            auto ret = arrayToDefault<WhitespaceMap>(false);
            for (size_t j = 0; j < n_chars; j++) {
                ret[ws_chars[j] + CHAR_OFFSET] = true;
            }
            return ret;
        }

        inline WhitespaceMap make_ws_flags(const std::vector<char>& flags) {
            return make_ws_flags(flags.data(), flags.size());
        }

        /** Explicit DFA state at a parse boundary.
         *
         *  This is intentionally about parser control flow, not field metadata.
         *  `pending_quote` represents the ambiguous case where a chunk ended at
         *  a quote while already inside a quoted field; the next byte determines
         *  whether that quote closes the field, escapes a quote, or is kept as
         *  non-strict literal content.
         */
        struct ParserDFAState {
            ParserDFAState() noexcept = default;
            ParserDFAState(
                bool quote_escape,
                bool pending_quote = false,
                bool pending_linefeed = false
            ) noexcept
                : quote_escape(quote_escape),
                  pending_quote(pending_quote),
                  pending_linefeed(pending_linefeed) {}

            bool quote_escape = false;
            bool pending_quote = false;
            bool pending_linefeed = false;
        };

        inline bool parser_dfa_state_equal(ParserDFAState lhs, ParserDFAState rhs) noexcept {
            return lhs.quote_escape == rhs.quote_escape
                && lhs.pending_quote == rhs.pending_quote
                && lhs.pending_linefeed == rhs.pending_linefeed;
        }

        struct ParserChunkOptions {
            ParserChunkOptions() noexcept = default;
            explicit ParserChunkOptions(
                ParserDFAState initial_state,
                size_t source_start = 0
            ) noexcept
                : initial_state(initial_state),
                  source_start(source_start) {}

            ParserDFAState initial_state;
            size_t source_start = 0;
        };

        struct ParserChunkResult {
            enum : size_t { no_row = static_cast<size_t>(-1) };

            ParserChunkResult() noexcept = default;
            ParserChunkResult(
                ParserDFAState initial_state,
                ParserDFAState ending_state,
                size_t complete_prefix_length,
                size_t first_row_raw_end = no_row
            ) noexcept
                : initial_state(initial_state),
                  ending_state(ending_state),
                  complete_prefix_length(complete_prefix_length),
                  first_row_raw_end(first_row_raw_end) {}

            ParserDFAState initial_state;
            ParserDFAState ending_state;
            size_t complete_prefix_length = 0;
            /** Window-relative end of the first emitted row, excluding its terminator. */
            size_t first_row_raw_end = no_row;
        };

        struct CSVParseWindowResult {
            /** Source bytes fully consumed by this window, including skipped_prefix_length. */
            size_t complete_prefix_length = 0;

            /** Leading source bytes consumed without being parsed (a UTF-8 BOM). */
            size_t skipped_prefix_length = 0;

            /** Whether this window produced at least one complete row. */
            bool completed_row() const noexcept {
                return this->complete_prefix_length > this->skipped_prefix_length;
            }
        };
    }

    /** Standard type for storing collection of rows. */
    using RowCollection = internals::ThreadSafeDeque<CSVRow>;

    namespace internals {
        enum class QuoteAction { Close, Doubled, Literal };

        // A quote inside a quoted field needs one byte of lookahead.
        // A missing byte stays pending until the scanner resolves EOF.
        CSV_FORCE_INLINE QuoteAction quote_action(ParseFlags next) noexcept {
            if (next >= ParseFlags::DELIMITER) return QuoteAction::Close;
            return next == ParseFlags::QUOTE ? QuoteAction::Doubled : QuoteAction::Literal;
        }

        inline size_t compact_doubled_quotes(
            csv::string_view field,
            char* out,
            const ParseFlagMap& parse_flags
        ) noexcept {
            size_t read = 0, used = 0;
#if CSV_SIMD_ENABLED
            const size_t n = field.size();
            if (n >= 16 && parse_flags['"' + CHAR_OFFSET] == ParseFlags::QUOTE) {
                const char* src = field.data();
                do {
                    const size_t base = read;
                    const size_t width = (std::min)(n - base, size_t(64));
                    const auto quotes = field_quote_mask(src + base, width);
                    std::uint64_t pairs = quotes & (quotes >> 1);
                    // Many tiny copies cost more than scalar decoding.
                    if (n > 64 && (pairs & (pairs - 1))) break;
                    while (pairs) {
                        const auto low = static_cast<std::uint32_t>(pairs);
                        const unsigned pos = low ? first_mask_bit(low)
                            : 32 + first_mask_bit(static_cast<std::uint32_t>(pairs >> 32));
                        const size_t bytes = base + pos + 1 - read;
                        std::memcpy(out + used, src + read, bytes);
                        used += bytes;
                        read = base + pos + 2;
                        // Never pair the second quote again in a longer run.
                        pairs &= ~(std::uint64_t(3) << pos);
                    }
                    // Leave the last byte for the next block if it could
                    // begin a pair. A pair ending there already consumed it.
                    size_t end = base + width;
                    if (end < n && read < end && src[end - 1] == '"') --end;
                    if (read < end) std::memcpy(out + used, src + read, end - read);
                    used += end - read;
                    read = end;
                } while (n - read >= 16);
            }
#endif
            while (read < field.size()) {
                const bool doubled_quote = parse_flags[field[read] + CHAR_OFFSET] == ParseFlags::QUOTE
                    && read + 1 < field.size()
                    && parse_flags[field[read + 1] + CHAR_OFFSET] == ParseFlags::QUOTE;
                out[used++] = field[read];
                read += doubled_quote ? 2 : 1;
            }
            return used;
        }

        template<class Sink>
        inline void csv_push_row(Sink& sink, CSVRow&& row) {
            sink.push_back(std::move(row));
        }

        template<class Row>
        inline void csv_append_rows(internals::ThreadSafeDeque<Row>& sink, std::vector<Row>&& rows) {
            sink.append_rows(std::move(rows));
        }

        template<class Row>
        inline void csv_append_rows(std::vector<Row>& sink, std::vector<Row>&& rows) {
            if (rows.empty()) {
                return;
            }

            sink.reserve(sink.size() + rows.size());
            for (auto& row : rows) {
                sink.push_back(std::move(row));
            }
        }

        /** Store the completed fields in chunk-owned storage, then publish a CSVRow view. */
        template<typename RowSink, bool EagerClassify>
        class CSVRowOutput {
        public:
            using Sink = RowSink;

            static CSV_FORCE_INLINE size_t try_scalar(size_t, size_t) noexcept { return 0; }

            void set_output(Sink& output) noexcept { output_ = &output; }
            Sink& output() noexcept { return *output_; }
            const RawCSVDataPtr& block() const noexcept { return arena_.owner(); }
            void release_chunk() noexcept {
                arena_.release();
                input_ = {};
                owner_.reset();
            }

            void begin_chunk(csv::string_view bytes, std::shared_ptr<void> owner, size_t source_start,
                    const ParseFlagMap& flags, const WhitespaceMap& whitespace, bool trim,
                    const ColNamesPtr& names) {
                input_ = bytes;
                owner_ = std::move(owner);
                flags_ = &flags;
                trim_ = trim ? &whitespace : nullptr;
                arena_.reset(names, source_start, EagerClassify, bytes.size());
            }

            CSV_FORCE_INLINE void push_field(size_t row_start, size_t column, size_t start, size_t length, bool doubled) {
                csv::string_view value(input_.data() + row_start + start, length);
                if (trim_) value = get_trimmed(value, *trim_);
                char* out = arena_.prepare(column, value.size());
                if (!out) return;
                size_t n = value.size();
                if (doubled) n = compact_doubled_quotes(value, out, *flags_);
                else if (n <= 32 && arena_.room(out) >= 32
                    && static_cast<size_t>(input_.data() + input_.size() - value.data()) >= 32) {
                    // A fixed-size copy avoids a library call for short fields.
                    // Both buffers hold 32 bytes here; only n bytes are committed.
                    std::memcpy(out, value.data(), 32);
                }
                else if (n) std::memcpy(out, value.data(), n);
                arena_.commit(column, n);
            }

            CSV_FORCE_INLINE void end_row(size_t start, size_t raw_end, size_t width) {
                auto record = arena_.finish(width);
                if (!record) {
                    if (output_) csv_push_row(*output_, CSVRow{});
                    return;
                }
                const auto& block = arena_.owner();
                IF_CONSTEXPR (EagerClassify) {
                    auto& sidecar = block->field_scalars;
                    Packed::store(record - 4, static_cast<uint32_t>(sidecar.size()));
                    for (size_t i = 0; i < width; ++i)
                        sidecar.emplace_back(classify_field_scalar(Packed::field(record, width, i)));
                }
                CSVRow row(block, start, record, width, raw_end - start);
                if (output_) csv_push_row(*output_, std::move(row));
            }

        private:
            Sink* output_ = nullptr;
            PackedWriter arena_;
            std::shared_ptr<void> owner_;
            csv::string_view input_;
            const ParseFlagMap* flags_ = nullptr;
            const WhitespaceMap* trim_ = nullptr;
        };

        /** Shared byte scanner, with synchronous field and record hooks on its output policy.
         *
         *  Field offsets are relative to their record, while record offsets are relative
         *  to the window. The caller keeps the bytes alive through the scan. An
         *  output policy that publishes views must retain the owner with those results.
         */
        template<typename OutputPolicy>
        class CSVScanner {
        public:
            using RowSink = typename OutputPolicy::Sink;

            CSVScanner() = default;

            CSVScanner(
                const CSVFormat& source_format,
                const ColNamesPtr& col_names
            ) : col_names_(col_names) {
                // Only initialize the fields that are stable before format resolution.
                // parse_flags_ and simd_sentinels_ are always set by resolve_format_from_head,
                // so there is no point computing them here with a placeholder delimiter.
                ws_flags_ = internals::make_ws_flags(
                    source_format.trim_chars.data(), source_format.trim_chars.size()
                );
                has_ws_trimming_ = !source_format.trim_chars.empty();
            }

            CSVScanner(
                const ParseFlagMap& parse_flags,
                const WhitespaceMap& ws_flags,
                OutputPolicy output_policy = OutputPolicy()
            ) : parse_flags_(parse_flags),
                ws_flags_(ws_flags),
                output_policy_(std::move(output_policy)) {
                const char delimiter = internals::infer_delimiter(parse_flags);
                simd_sentinels_ = SentinelVecs(delimiter, internals::infer_quote_char(parse_flags, delimiter));
                has_ws_trimming_ = std::any_of(ws_flags.begin(), ws_flags.end(), [](bool enabled) { return enabled; });
            }

            CSVScanner(
                const ParseFlagMap& parse_flags,
                const WhitespaceMap& ws_flags,
                const ColNamesPtr& col_names
            ) : CSVScanner(parse_flags, ws_flags) {
                this->col_names_ = col_names;
            }

            /** Indicate the last block of data has been parsed. */
            void end_feed() {
                this->finish_eof();
            }

            CONSTEXPR_17 ParseFlags parse_flag(const char ch) const noexcept {
                return parse_flags_.data()[ch + CHAR_OFFSET];
            }

            CONSTEXPR_17 ParseFlags compound_parse_flag(const char ch) const noexcept {
                return quote_escape_flag(parse_flag(ch), this->quote_escape_);
            }

            void set_output(RowSink& output) noexcept {
                this->output_policy_.set_output(output);
            }

            RowSink& output() noexcept {
                return this->output_policy_.output();
            }

            const ParseFlagMap& parse_flags() const noexcept { return parse_flags_; }

            const SentinelVecs* scalar_sentinels() const noexcept {
                const char delimiter = simd_sentinels_.v_delim[0];
                const char quote = simd_sentinels_.v_quote[0];
                return scalar_dialect(delimiter, quote, has_ws_trimming_) ? &simd_sentinels_ : nullptr;
            }

            OutputPolicy& output_policy() noexcept { return this->output_policy_; }

            void release_chunk() noexcept { this->output_policy_.release_chunk(); }

            /** Seed the DFA state for the next parse call. */
            void reset_with_initial_state(ParserDFAState state) noexcept {
                this->initial_state_ = state;
            }

            /** Convenience overload for callers that only care about quote state. */
            void reset_with_initial_state(bool starts_in_quoted, bool in_escape = false) noexcept {
                this->reset_with_initial_state(ParserDFAState{ starts_in_quoted, in_escape });
            }

            /** Return the DFA state observed when the most recent parse call stopped. */
            ParserDFAState ending_state() const noexcept {
                return this->ending_state_;
            }

            ParserChunkResult parse_chunk(
                csv::string_view chunk,
                std::shared_ptr<void> owner
            ) {
                return this->parse_prepared_chunk(
                    chunk,
                    std::move(owner),
                    ParserChunkOptions(this->initial_state_)
                );
            }

            ParserChunkResult parse_chunk(
                csv::string_view chunk,
                std::shared_ptr<void> owner,
                const ParserChunkOptions& options
            ) {
                return this->parse_prepared_chunk(chunk, std::move(owner), options);
            }

            ParserChunkResult parse_chunk(
                csv::string_view chunk,
                std::shared_ptr<void> owner,
                RowSink& output
            ) {
                return this->parse_chunk(
                    chunk,
                    std::move(owner),
                    output,
                    ParserChunkOptions(this->initial_state_)
                );
            }

            ParserChunkResult parse_chunk(
                csv::string_view chunk,
                std::shared_ptr<void> owner,
                RowSink& output,
                size_t source_start
            ) {
                return this->parse_chunk(
                    chunk,
                    std::move(owner),
                    output,
                    ParserChunkOptions(this->initial_state_, source_start)
                );
            }

            ParserChunkResult parse_chunk(
                csv::string_view chunk,
                std::shared_ptr<void> owner,
                RowSink& output,
                const ParserChunkOptions& options
            ) {
                this->set_output(output);
                return this->parse_prepared_chunk(
                    chunk,
                    std::move(owner),
                    options
                );
            }

            /** Parse at most max_rows records, including an unterminated record at EOF. */
            ParserChunkResult parse_prefix(
                csv::string_view chunk,
                std::shared_ptr<void> owner,
                RowSink& output,
                const ParserChunkOptions& options,
                size_t max_rows,
                bool source_exhausted
            ) {
                this->set_output(output);
                this->prepare_chunk(chunk, std::move(owner), options);
                return this->parse_prepared_prefix(options.initial_state, max_rows, source_exhausted);
            }

            /** Resume at a completed record boundary in the same chunk, reporting offsets relative to that boundary. */
            ParserChunkResult resume_prefix(RowSink& output, bool source_exhausted) {
                this->set_output(output);
                const size_t previous_row_start = this->row_start_;
                this->first_row_raw_end_ = ParserChunkResult::no_row;
                auto result = this->parse_prepared_prefix(this->current_dfa_state(), 1, source_exhausted);
                result.complete_prefix_length -= previous_row_start;
                if (result.first_row_raw_end != ParserChunkResult::no_row) {
                    result.first_row_raw_end -= previous_row_start;
                }
                return result;
            }

        protected:
            void set_parse_flags(const ParseFlagMap& parse_flags, char delimiter, char quote_char) {
                this->parse_flags_ = parse_flags;
                this->simd_sentinels_ = SentinelVecs(delimiter, quote_char);
            }

            /** @name Current Parser State */
            ///@{
            ColNamesPtr col_names_ = nullptr;

            /** Precomputed SIMD broadcast vectors for find_next_non_special. */
            SentinelVecs simd_sentinels_;
            StructuralMasks structural_masks_;

            /** An array where the (i + 128)th slot gives the ParseFlags for ASCII character i. */
            ParseFlagMap parse_flags_;
            ///@}

            const WhitespaceMap& whitespace_flags() const noexcept {
                return this->ws_flags_;
            }

        private:
            /** An array where the (i + 128)th slot determines whether ASCII character i should
             *  be trimmed.
             */
            WhitespaceMap ws_flags_;

            /** True when at least one whitespace trim character is configured.
             *  Used to skip trim loops entirely in the common no-trim case.
             */
            bool has_ws_trimming_ = false;
            bool quote_escape_ = false;
            bool pending_quote_ = false;
            bool pending_linefeed_ = false;
            bool field_has_double_quote_ = false;
            ParserDFAState initial_state_;
            ParserDFAState ending_state_;

            /** Where we are in the current data block. */
            size_t data_pos_ = 0;

            csv::string_view bytes_;
            OutputPolicy output_policy_;
            size_t row_start_ = 0;
            size_t field_count_ = 0;
            size_t first_row_raw_end_ = ParserChunkResult::no_row;
            size_t field_start_ = UNINITIALIZED_FIELD;
            size_t field_length_ = 0;
            bool start_boundary_pending_ = false;

            CONSTEXPR_17 bool ws_flag(const char ch) const noexcept {
                return ws_flags_.data()[ch + CHAR_OFFSET];
            }

#if CSV_SIMD_ENABLED
            // Only publish complete fields. At any exit data_pos_ is the
            // first uncommitted field, even if it began in an earlier block.
            void BoltOnSIMDParser() {
                const char* data = bytes_.data();
                const size_t size = bytes_.size();
                size_t start = data_pos_;
                BoltQuoteState state;
                bool carried_escape = false;
                constexpr size_t batch = 4;
                BoltBlock blocks[batch];
                for (size_t base = start; size - base >= 64;) {
                    const size_t count = (std::min)(batch, (size - base) / 64);
                    for (size_t i = 0; i < count; ++i)
                        blocks[i] = BoltBlock::load(data + base + 64 * i, simd_sentinels_);
                    for (size_t i = 0; i < count; ++i, base += 64) {
                        std::uint64_t separators, doubled;
                        if (!state.boundaries(blocks[i], separators, doubled)) {
                            data_pos_ = start;
                            return;
                        }
                        // A doubled quote in an unfinished field belongs
                        // to the first separator, even at bit zero.
                        doubled |= std::uint64_t(carried_escape);
                        while (separators) {
                            const size_t end = base + BoltBlock::first(separators);
                            const auto through = separators ^ (separators - 1);
                            separators &= separators - 1;
                            if (end < start) continue; // LF already consumed with CR.
                            const bool delimiter = data[end] == ',';
                            if (start != end) {
                                const size_t strip = data[start] == '"';
                                // BoundOutput can stage several consecutive scalars.
                                // Its slot advances, so later span callbacks skip
                                // them. Keep the structural cursor independent.
                                if (!strip) {
                                    size_t column = field_count_, position = start;
                                    output_policy_.try_scalar(column, position);
                                }
                                output_policy_.push_field(row_start_, field_count_, start - row_start_ + strip,
                                    end - start - 2 * strip, (doubled & through) != 0);
                                ++field_count_;
                            } else if (delimiter || field_count_) {
                                // An empty physical line has no fields. Other unquoted
                                // empties have zero offset and length in the DFA.
                                output_policy_.push_field(row_start_, field_count_, 0, 0, false);
                                ++field_count_;
                            }
                            doubled &= ~through;
                            start = end + 1;
                            if (!delimiter) {
                                if (data[end] == '\r') {
                                    if (start == size) pending_linefeed_ = true;
                                    else if (data[start] == '\n') ++start;
                                }
                                emit_row(end, start);
                            }
                        }
                        carried_escape = doubled != 0;
                    }
                }
                data_pos_ = start;
            }
#endif

            template<bool Bounded>
            void parse(size_t& remaining_rows) {
                const auto& in = this->bytes_;

                // Resolve any pending state from the previous chunk in speculative parsing
                if (this->start_boundary_pending_) {
                    this->resolve_pending_linefeed_at_start(in);
                    this->resolve_pending_quote_at_start(in);
                    this->start_boundary_pending_ = false;
                }

#if CSV_SIMD_ENABLED
                // A speculative slice can start inside a field. Finish its
                // first record with the DFA before consuming whole blocks.
                // Bounded reads, including headers, never batch ahead.
                IF_CONSTEXPR (!Bounded) {
                    if (in.size() - data_pos_ >= 64 && !has_ws_trimming_ &&
                        parse_flag(',') == ParseFlags::DELIMITER && parse_flag('"') == ParseFlags::QUOTE) {
                        size_t first = 1;
                        parse<true>(first);
                        if (first || pending_linefeed_) return;
                        BoltOnSIMDParser();
                    }
                }
#endif
                // BEGIN PROTECTED DFA LOOP (checked by csv_parser_dfa_loop)
                while (this->data_pos_ < in.size()) {
                    const size_t raw_end = this->data_pos_;
                    switch (compound_parse_flag(in[this->data_pos_])) {
                    case ParseFlags::DELIMITER:
                        this->push_field();
                        this->data_pos_++;
                        break;

                    case ParseFlags::CARRIAGE_RETURN:
                        if (this->data_pos_ + 1 == in.size()) {
                            this->pending_linefeed_ = true;
                            this->data_pos_++;
                            this->finish_row(raw_end);
                            IF_CONSTEXPR (Bounded) {
                                if (--remaining_rows == 0) return;
                            }
                            break;
                        }
                        else if (parse_flag(in[this->data_pos_ + 1]) == ParseFlags::NEWLINE) {
                            this->data_pos_++;
                        }

                        CSV_FALLTHROUGH;

                    case ParseFlags::NEWLINE:
                        this->data_pos_++;
                        this->finish_row(raw_end);
                        IF_CONSTEXPR (Bounded) {
                            if (--remaining_rows == 0) return;
                        }
                        break;

                    case ParseFlags::NOT_SPECIAL:
                        this->parse_field();
                        break;

                    case ParseFlags::QUOTE_ESCAPE_QUOTE:
                        if (data_pos_ + 1 == in.size()) {
                            this->pending_quote_ = true;
                            return;
                        }
                        else if (data_pos_ + 1 < in.size()) {
                            auto next_ch = parse_flag(in[data_pos_ + 1]);
                            if (next_ch >= ParseFlags::DELIMITER) {
                                quote_escape_ = false;
                                data_pos_++;
                                break;
                            }
                            else if (next_ch == ParseFlags::QUOTE) {
                                data_pos_ += 2;
                                this->field_length_ += 2;
                                this->field_has_double_quote_ = true;
                                break;
                            }
                        }

                        this->field_length_++;
                        data_pos_++;
                        break;

                    default:
                        if (this->field_length_ == 0) {
                            quote_escape_ = true;
                            data_pos_++;
                            if (field_start_ == UNINITIALIZED_FIELD && data_pos_ < in.size() && !ws_flag(in[data_pos_]))
                                field_start_ = data_pos_ - this->row_start_;
                            break;
                        }

                        this->field_length_++;
                        data_pos_++;
                        break;
                    }
                }
                // END PROTECTED DFA LOOP
            }

            void resolve_pending_quote_at_start(csv::string_view in) {
                using internals::ParseFlags;

                if (!this->pending_quote_ || this->data_pos_ >= in.size()) {
                    return;
                }

                const auto action = quote_action(this->parse_flag(in[this->data_pos_]));
                this->pending_quote_ = false;

                if (action == QuoteAction::Close) {
                    this->quote_escape_ = false;
                    return;
                }

                if (action == QuoteAction::Doubled) {
                    this->quote_escape_ = true;
                    this->field_has_double_quote_ = true;
                    this->field_length_++;
                    this->data_pos_++;
                    return;
                }

                this->quote_escape_ = true;
                this->field_length_++;
            }

            void resolve_pending_linefeed_at_start(csv::string_view in) {
                using internals::ParseFlags;

                if (!this->pending_linefeed_ || this->data_pos_ >= in.size()) {
                    return;
                }

                this->pending_linefeed_ = false;
                if (this->parse_flag(in[this->data_pos_]) == ParseFlags::NEWLINE) {
                    this->data_pos_++;
                    this->row_start_ = this->data_pos_;
                }
            }

            void parse_field() noexcept {
                using internals::ParseFlags;
                const auto& in = this->bytes_;

                if (field_start_ == UNINITIALIZED_FIELD) {
                    field_length_ = quote_escape_ ? 0 : output_policy_.try_scalar(field_count_, data_pos_);
                    field_start_ = data_pos_ - row_start_;
                    if (field_length_) {
                        data_pos_ += field_length_;
                        return;
                    }
                }

                // The DFA already classified this byte as NOT_SPECIAL.
                ++data_pos_;

#if CSV_SIMD_ENABLED
                data_pos_ = find_next_non_special(in, data_pos_, simd_sentinels_,
                    quote_escape_, structural_masks_);
#endif

                while (data_pos_ < in.size() && compound_parse_flag(in[data_pos_]) == ParseFlags::NOT_SPECIAL)
                    data_pos_++;

                field_length_ = data_pos_ - (field_start_ + row_start_);
            }

            /** Finish parsing the current field. */
            void push_field() {
                const size_t field_start = this->field_start_ == UNINITIALIZED_FIELD
                    ? 0
                    : this->field_start_;
                this->output_policy_.push_field(
                    this->row_start_, this->field_count_, field_start,
                    this->field_length_, this->field_has_double_quote_
                );
                ++this->field_count_;
                this->field_has_double_quote_ = false;
                this->field_start_ = UNINITIALIZED_FIELD;
                this->field_length_ = 0;
            }

            void finish_row(size_t raw_end) {
                if (this->field_length_ > 0
                    || this->field_start_ != UNINITIALIZED_FIELD
                    || this->field_count_ != 0) {
                    this->push_field();
                }
                this->emit_row(raw_end, this->data_pos_);
            }

            void emit_row(size_t raw_end, size_t next_start) {
                this->output_policy_.end_row(this->row_start_, raw_end, this->field_count_);
                if (this->first_row_raw_end_ == ParserChunkResult::no_row) {
                    this->first_row_raw_end_ = raw_end;
                }
                this->field_count_ = 0;
                this->row_start_ = next_start;
            }

            void finish_eof() {
                const bool empty_last_field = this->row_start_ < this->bytes_.size()
                    && (parse_flag(this->bytes_.back()) == ParseFlags::DELIMITER
                        || parse_flag(this->bytes_.back()) == ParseFlags::QUOTE);

                if (this->field_length_ > 0 || empty_last_field) {
                    this->push_field();
                }

                if (this->field_count_ != 0) {
                    this->data_pos_ = this->bytes_.size();
                    this->emit_row(this->data_pos_, this->data_pos_);
                }
            }

            void prepare_chunk(
                csv::string_view chunk,
                std::shared_ptr<void> owner,
                const ParserChunkOptions& options
            ) {
                this->bytes_ = chunk;
                this->data_pos_ = 0;
                // A new window may reuse the same allocation. resume_prefix()
                // stays in the current window and can keep its remaining bits.
                this->structural_masks_.block_end = 0;
                this->row_start_ = 0;
                this->field_count_ = 0;
                this->field_start_ = UNINITIALIZED_FIELD;
                this->field_length_ = 0;
                this->field_has_double_quote_ = false;
                this->first_row_raw_end_ = ParserChunkResult::no_row;
                this->quote_escape_ = options.initial_state.quote_escape;
                this->pending_quote_ = options.initial_state.pending_quote;
                this->pending_linefeed_ = options.initial_state.pending_linefeed;
                this->start_boundary_pending_ = true;
                this->output_policy_.begin_chunk(
                    chunk, std::move(owner), options.source_start, this->parse_flags_,
                    this->ws_flags_, this->has_ws_trimming_, this->col_names_
                );
            }

            ParserChunkResult parse_prepared_chunk(
                csv::string_view chunk,
                std::shared_ptr<void> owner,
                const ParserChunkOptions& options
            ) {
                this->prepare_chunk(chunk, std::move(owner), options);
                size_t remaining_rows = 0;
                this->parse<false>(remaining_rows);
                return this->finish_parse(options.initial_state);
            }

            ParserChunkResult parse_prepared_prefix(
                ParserDFAState start_state, size_t max_rows, bool source_exhausted
            ) {
                if (max_rows != 0) {
                    this->parse<true>(max_rows);
                    if (source_exhausted && max_rows != 0) {
                        this->finish_eof();
                    }
                }
                return this->finish_parse(start_state);
            }

            ParserDFAState current_dfa_state() const noexcept {
                return ParserDFAState{ this->quote_escape_, this->pending_quote_, this->pending_linefeed_ };
            }

            ParserChunkResult finish_parse(ParserDFAState start_state) {
                this->ending_state_ = this->current_dfa_state();
                this->initial_state_ = this->ending_state_.pending_linefeed
                    ? this->ending_state_
                    : ParserDFAState{};
                return ParserChunkResult(start_state, this->ending_state_, this->row_start_, this->first_row_raw_end_);
            }
        };

        template<typename Sink = RowCollection, bool EagerClassify = false>
        using CSVParserCore = CSVScanner<CSVRowOutput<Sink, EagerClassify>>;
    }
}

namespace csv {
    namespace internals {
        namespace memory {
            class RawCSVQuoteArena {
            public:
                explicit RawCSVQuoteArena(size_t capacity) : capacity_(capacity) {}

                size_t size() const noexcept { return used_; }

                // A scanner consumes disjoint fields from one immutable slice.
                // Even before compaction their lengths sum to at most its size.
                // Allocate once on the first escape, before publishing its row.
                // Only the producer accesses used_. Readers retain the returned
                // pointers into completed ranges until the arena is destroyed.
                CSV_FORCE_INLINE char* allocate_contiguous(size_t length) {
                    assert(used_ <= capacity_ && length <= capacity_ - used_);
                    if (used_ + length > committed_) commit(used_ + length);
                    char* start = bytes_.get() + used_;
                    used_ += length;
                    return start;
                }

            private:
                void commit(size_t required) {
#if defined(_WIN32) && CSV_EXCEPTIONS_ENABLED
                    // A retained row may pin a very large slice for a single
                    // escape. Reserve its address range once, then commit only
                    // the prefix we use. Keep small allocations on the heap.
                    const size_t step = 256 * 1024;
                    if (capacity_ > step) {
                        if (!bytes_) {
                            auto base = VirtualAlloc(nullptr, capacity_, MEM_RESERVE, PAGE_READWRITE);
                            if (!base) throw std::bad_alloc();
                            bytes_.get_deleter().reserved = true;
                            bytes_.reset(static_cast<char*>(base));
                        }
                        const size_t extra = step - 1 - ((required - 1) % step);
                        const size_t end = required + (std::min)(extra, capacity_ - required);
                        if (!VirtualAlloc(bytes_.get() + committed_, end - committed_, MEM_COMMIT, PAGE_READWRITE))
                            throw std::bad_alloc();
                        committed_ = end;
                        return;
                    }
#else
                    (void)required;
#endif
                    bytes_.reset(new char[capacity_]);
                    committed_ = capacity_;
                }

#if defined(_WIN32) && CSV_EXCEPTIONS_ENABLED
                struct Release {
                    // libstdc++ checks default construction before the enclosing class is complete.
                    Release() noexcept : reserved(false) {}
                    bool reserved;
                    void operator()(char* p) const noexcept {
                        if (reserved) VirtualFree(p, 0, MEM_RELEASE);
                        else delete[] p;
                    }
                };
                std::unique_ptr<char[], Release> bytes_;
#else
                std::unique_ptr<char[]> bytes_;
#endif
                size_t committed_ = 0;
                size_t used_ = 0;
                size_t capacity_;
            };
        }
    }
}

namespace csv {
    namespace internals {
        struct BoundStringScan;

        namespace parser {
            /** Synchronous callbacks into the binding's typed staging storage. */
            struct BoundRowSink {
                using Read = const char* (*)(void*, const char*, const char*, BoundStringScan*);
                const std::vector<size_t>& columns;
                const Read* readers;
                void* record;
                std::shared_ptr<void>* views;
                void* context;
                void (*begin)(void*);
                void (*field)(void*, size_t slot, csv::string_view);
                void (*row)(void*, size_t width, csv::string_view raw, size_t source_offset);
            };

            class BoundOutput {
            public:
                using Sink = BoundRowSink;

                void set_output(Sink& sink) noexcept { sink_ = &sink; }
                void clear_output() noexcept { sink_ = nullptr; }
                Sink& output() noexcept { return *sink_; }

                void begin_chunk(csv::string_view bytes, std::shared_ptr<void> owner, size_t source_start,
                    const ParseFlagMap& parse_flags, const WhitespaceMap& ws_flags,
                    bool has_ws_trimming, const ColNamesPtr&) {
                    decoded_.reset();
                    source_ = std::move(owner);
                    bytes_ = bytes;
                    source_start_ = source_start;
                    parse_flags_ = &parse_flags;
                    ws_flags_ = has_ws_trimming ? &ws_flags : nullptr;
                    const char delimiter = infer_delimiter(parse_flags);
                    const char quote = infer_quote_char(parse_flags, delimiter);
                    scalars_ = scalar_dialect(delimiter, quote, has_ws_trimming);
                    slot_ = 0;
                    started_ = false;
                }

                // A serial scan can switch from numeric destinations to views
                // without preparing another chunk. Keep stream buffers reusable
                // when no view needs to retain them.
                void resume_views(const std::shared_ptr<void>& owner) {
                    if (!source_) source_ = owner;
                }

                // Consume one selected field at a time. A verified delimiter
                // followed by ordinary text can move directly to the next
                // field. Leave quotes, empty fields and line endings to the
                // DFA. On failure, pos still points at the current field.
                CSV_FORCE_INLINE size_t try_scalar(size_t& column, size_t& pos) noexcept {
                    if (!scalars_ || !selected(column)) return 0;
                    const auto& sink = *sink_;
                    const char* start = bytes_.data() + pos;
                    const char* end = bytes_.data() + bytes_.size();
                    begin_row();
                    do {
                        const auto read = sink.readers[slot_];
                        if (!read) break;
                        const char* next = read(sink.record, start, end, nullptr);
                        if (!next) break;
                        const auto boundary = next == end ? ParseFlags::NEWLINE : (*parse_flags_)[*next + CHAR_OFFSET];
                        if (boundary < ParseFlags::DELIMITER) break;
                        ++slot_;
                        if (boundary != ParseFlags::DELIMITER || next + 1 == end ||
                            (*parse_flags_)[next[1] + CHAR_OFFSET] != ParseFlags::NOT_SPECIAL)
                            return static_cast<size_t>(next - start);
                        ++column;
                        start = next + 1;
                        pos = static_cast<size_t>(start - bytes_.data());
                    } while (selected(column));
                    return 0;
                }

                void push_field(size_t row_start, size_t column, size_t start, size_t length, bool doubled) {
                    if (!selected(column)) return;
                    begin_row();
                    auto field = bytes_.substr(row_start + start, length);
                    if (doubled) {
                        auto* out = decode_buffer(length);
                        field = csv::string_view(out, compact_doubled_quotes(field, out, *parse_flags_));
                    }
                    if (ws_flags_) field = get_trimmed(field, *ws_flags_);
                    sink_->field(sink_->context, slot_, field);
                    ++slot_;
                }

                void end_row(size_t start, size_t end, size_t width) {
                    begin_row();
                    if (sink_->views) {
                        if (decoded_) {
                            if (*sink_->views != decoded_) *sink_->views = decoded_;
                        } else if (*sink_->views != source_) {
                            *sink_->views = source_;
                        }
                    }
                    sink_->row(sink_->context, width, bytes_.substr(start, end - start), source_start_ + start);
                    slot_ = 0;
                    started_ = false;
                }

            private:
                // Lazily attach stable decoded bytes to this source slice.
                // Each scan owns its buffer, including speculative repairs.
                // Later fields never move previously published views.
                struct Decoded {
                    Decoded(const std::shared_ptr<void>& input, size_t size) : source(input), quotes(size) {}
                    std::shared_ptr<void> source;
                    memory::RawCSVQuoteArena quotes;
                };

                char* decode_buffer(size_t length) {
                    if (!sink_->views) {
                        unescaped_.resize(length);
                        return unescaped_.data();
                    }
                    if (!decoded_) decoded_ = std::make_shared<Decoded>(source_, bytes_.size());
                    return decoded_->quotes.allocate_contiguous(length);
                }

                CSV_FORCE_INLINE bool selected(size_t column) const noexcept {
                    return slot_ < sink_->columns.size() && sink_->columns[slot_] == column;
                }

                void begin_row() {
                    if (started_) return;
                    sink_->begin(sink_->context);
                    started_ = true;
                }

                Sink* sink_ = nullptr;
                csv::string_view bytes_;
                size_t source_start_ = 0;
                const ParseFlagMap* parse_flags_ = nullptr;
                const WhitespaceMap* ws_flags_ = nullptr;
                size_t slot_ = 0;
                bool started_ = false;
                bool scalars_ = false;
                std::vector<char> unescaped_;
                std::shared_ptr<void> source_;
                std::shared_ptr<Decoded> decoded_;
            };

            using BoundScanner = CSVScanner<BoundOutput>;

            struct RecordSample {
                size_t bytes = 0;
                size_t rows = 0;
            };

            // Scan logical records without materializing fields or retaining the preview.
            template<class Count>
            RecordSample scan_row_widths(csv::string_view bytes, const ParseFlagMap& flags,
                const WhitespaceMap& whitespace, bool finish, Count count) {
                size_t nonempty = 0;
                auto observe = [&](size_t width) {
                    if (width) ++nonempty;
                    count(width);
                };
                const std::vector<size_t> no_columns;
                BoundRowSink sink{no_columns, nullptr, nullptr, nullptr, &observe, [](void*) {},
                    [](void*, size_t, csv::string_view) {},
                    [](void* counter, size_t width, csv::string_view, size_t) {
                        (*static_cast<decltype(observe)*>(counter))(width);
                    }};
                BoundScanner scanner(flags, whitespace);
                RecordSample sample;
                sample.bytes = scanner.parse_chunk(bytes, {}, sink).complete_prefix_length;
                // The guesser scores an unterminated tail. Only complete rows
                // belong in the sample used to extrapolate vector capacity.
                sample.rows = nonempty;
                if (finish) scanner.end_feed();
                return sample;
            }
        }
    }
}

#if defined(__cpp_impl_reflection) && __cpp_impl_reflection >= 202506L
#if __has_include(<meta>)
#include <meta>
#if defined(__cpp_lib_reflection) && __cpp_lib_reflection >= 202506L
#define CSV_HAS_REFLECTION
#endif
#endif
#endif

namespace csv {
#ifdef CSV_HAS_REFLECTION
    /** @name Reflection annotations
     *
     *  Author-side markers for reflected records, applied with the C++26
     *  annotation syntax `[[=csv::Marker]]`. They take effect only for records
     *  mapped by reflection, i.e. those without a csv::record_traits
     *  specialization. A record_traits specialization is authoritative and
     *  ignores these annotations.
     */
    ///@{

    /** Annotate a data member to override its CSV header.
     *
     *  Apply as `[[=csv::Rename("header")]]` to a member. A call-site
     *  csv::rename<Member>(...) passed to CSVReader::bind_record takes
     *  precedence over this annotation.
     *
     *  The header is stored inline because std::string_view is not a structural
     *  type and so cannot be an annotation member. The length is carried in the
     *  template argument, so storage is exactly the size of the literal.
     */
    template<std::size_t N>
    struct Rename {
        char storage[N]{};

        consteval Rename(const char (&literal)[N]) {
            for (std::size_t i = 0; i < N; ++i) storage[i] = literal[i];
        }

        // Exclude the terminator captured from the string literal.
        constexpr std::string_view view() const { return { storage, N - 1 }; }
    };

    template<std::size_t N>
    Rename(const char (&)[N]) -> Rename<N>;

    namespace internals {
        struct TransientAnnotation {};
        struct ReflectableAnnotation {};
    }

    /** Annotate a member with `[[=csv::Transient]]` to omit it from mapping. */
    inline constexpr internals::TransientAnnotation Transient{};

    /** Annotate a class with `[[=csv::Reflectable]]` to allow reflected reads to
     *  write its non-public data members. Define CSV_ALLOW_PRIVATE to grant this
     *  for every reflected record without the per-class marker.
     */
    inline constexpr internals::ReflectableAnnotation Reflectable{};
    ///@}

    namespace internals { namespace reflection {
        // Whether a record may expose non-public members for reading or writing.
        // ForcePrivate is the call-site override: a reader entry point can grant
        // access for one read of a type the caller does not own and cannot annotate.
        template<class Record, bool ForcePrivate = false>
        consteval bool record_allows_private() {
#ifdef CSV_ALLOW_PRIVATE
            return true;
#else
            return ForcePrivate || !std::meta::annotations_of_with_type(
                ^^Record, ^^ReflectableAnnotation).empty();
#endif
        }

        // A [[=csv::Transient]] member is skipped during reflected mapping.
        consteval bool is_transient_member(std::meta::info member) {
            return !std::meta::annotations_of_with_type(member, ^^TransientAnnotation).empty();
        }

        // csv::Rename is a class template, so a member can carry any Rename<N>.
        // Match by template identity rather than by a single concrete type.
        consteval bool is_rename_annotation(std::meta::info annotation) {
            const std::meta::info type = std::meta::type_of(annotation);
            return std::meta::has_template_arguments(type) &&
                std::meta::template_of(type) == ^^csv::Rename;
        }

        consteval std::size_t rename_annotation_count(std::meta::info member) {
            std::size_t count = 0;
            for (std::meta::info annotation : std::meta::annotations_of(member))
                count += is_rename_annotation(annotation);
            return count;
        }

        consteval std::meta::info rename_annotation(std::meta::info member) {
            for (std::meta::info annotation : std::meta::annotations_of(member))
                if (is_rename_annotation(annotation)) return annotation;
            return std::meta::info{};
        }

        // The annotation-supplied header for a member, or its identifier.
        // The returned view refers to static storage and outlives this call.
        template<std::meta::info Member>
        constexpr csv::string_view annotated_column_name() {
            if constexpr (rename_annotation_count(Member) == 0) {
                return std::meta::identifier_of(Member);
            } else {
                static_assert(rename_annotation_count(Member) == 1,
                    "A reflected member can carry only one [[=csv::Rename]] annotation.");
                constexpr std::meta::info annotation = rename_annotation(Member);
                return std::define_static_string(
                    std::meta::extract<typename [:std::meta::type_of(annotation):]>(annotation).view());
            }
        }

        template<std::meta::info Member, class... Renames>
        csv::string_view reflected_column_name(const Renames&... renames) {
            static_assert((0 + ... + (Member == Renames::first_type::value)) <= 1,
                "A reflected member can be renamed only once.");
            // Call-site csv::rename<Member>(...) overrides any [[=csv::Rename]] annotation.
            csv::string_view name = annotated_column_name<Member>();
            ((Member == Renames::first_type::value ? (void)(name = renames.second) : (void)0), ...);
            return name;
        }

        template<class Record, bool ForcePrivate, std::meta::info Member>
        consteval bool member_access_allowed() {
            return std::meta::is_public(Member) || record_allows_private<Record, ForcePrivate>();
        }

        // The subset of a record's members that reflected mapping binds:
        // every data member except those marked [[=csv::Transient]].
        template<class Record>
        consteval std::vector<std::meta::info> collect_mapped_members() {
            std::vector<std::meta::info> kept;
            for (auto member : std::meta::nonstatic_data_members_of(
                ^^Record, std::meta::access_context::unchecked()))
                if (!is_transient_member(member)) kept.push_back(member);
            return kept;
        }

        template<class Record>
        inline constexpr auto mapped_members =
            std::define_static_array(collect_mapped_members<Record>());
    }}

    /** Override the header used for one member of a reflected record. */
    template<std::meta::info Member>
    auto rename(csv::string_view name) {
        static_assert(std::meta::is_nonstatic_data_member(Member),
            "A rename must refer to a non-static data member.");
        return std::make_pair(std::integral_constant<std::meta::info, Member>{},
            name.empty() ? std::string() : std::string(name.data(), name.size()));
    }
#endif
}

namespace csv {
    class CSVRow;
    struct CSVError;

    /** Specialize for a record read directly by CSVReader.
     *
     *  Define `template<class Bind> static void columns(Bind bind)` and call
     *  `bind(csv::column("header", &Record::member), ...)` once. A zero-based
     *  physical column index can replace a header name. Members omitted from
     *  the mapping keep their current values.
     */
    template<class Record> struct record_traits;

    namespace internals {
        struct ColNames;

        // These types appear in the return types of the public column
        // helpers. Keep their original namespace and representation.
        struct ColumnSelection {
            size_t index;
            std::string name;
            bool named;

            inline bool resolve(const ColNames& schema, size_t& physical, CSVError& error) const;
        };

        template<class Record, class T>
        struct RecordColumn {
            ColumnSelection selection;
            T Record::*member;
        };
    }

    /** Select a zero-based physical column for a mapped record member. */
    template<class Record, class T>
    internals::RecordColumn<Record, T> column(size_t index, T Record::*member) {
        return { { index, {}, false }, member };
    }

    /** Select a named column for a mapped record member. */
    template<class Record, class T>
    internals::RecordColumn<Record, T> column(csv::string_view name, T Record::*member) {
        return { { 0, name.empty() ? std::string() : std::string(name.data(), name.size()), true },
            member };
    }

    namespace internals { namespace reflection {
        template<class T>
        struct is_bound_timestamp : std::false_type {};

        template<class Rep, class Period>
        struct is_bound_timestamp<std::chrono::duration<Rep, Period>> : std::true_type {};

        template<class Duration>
        struct is_bound_timestamp<std::chrono::time_point<std::chrono::system_clock, Duration>>
            : std::true_type {};

        template<class T>
        struct is_record_column_value : std::integral_constant<bool,
            !std::is_const<T>::value && !std::is_volatile<T>::value &&
            (std::is_arithmetic<T>::value || std::is_same<T, std::string>::value ||
                std::is_same<T, csv::string_view>::value || is_bound_timestamp<T>::value)> {};

        template<class Record, class = void>
        struct has_record_traits : std::false_type {};

        template<class Record>
        struct has_record_traits<Record, csv::void_t<decltype(sizeof(record_traits<Record>))>>
            : std::true_type {};

        // A record may own its construction with a static factory, à la C#'s
        // IParsable<T>.Parse. The factory takes the parsed row and returns the
        // record, so it handles types the column-binding engine cannot: those
        // without a default constructor, with const or computed members, or
        // needing validation during construction.
        template<class Record, class = void>
        struct has_csv_row_factory : std::false_type {};

        template<class Record>
        struct has_csv_row_factory<Record, csv::void_t<decltype(
            Record::from_csv_row(std::declval<const CSVRow&>()))>>
            : std::is_convertible<decltype(Record::from_csv_row(std::declval<const CSVRow&>())), Record> {};

        // A record built by its own factory is read through the ordinary CSVRow
        // path, so it is not handled by the column-binding record reader.
        template<class Record>
        constexpr bool uses_record_factory() {
            return std::is_class<Record>::value && !std::is_const<Record>::value &&
                !std::is_volatile<Record>::value && has_csv_row_factory<Record>::value;
        }

        // A record owning its serialization with a static factory, symmetric to
        // from_csv_row. It returns the ordered fields; an optional csv_header()
        // static supplies column names.
        template<class Record, class = void>
        struct has_to_csv_fields : std::false_type {};

        template<class Record>
        struct has_to_csv_fields<Record, csv::void_t<decltype(
            std::declval<const Record&>().to_csv_fields())>> : std::true_type {};

        template<class Record>
        constexpr bool uses_record_write_factory() {
            return std::is_class<Record>::value && has_to_csv_fields<Record>::value;
        }

        // A factory record supplies only data fields unless it also declares a
        // static csv_header() range; traits and reflected records always have headers.
        template<class Record, class = void>
        struct has_csv_header : std::false_type {};

        template<class Record>
        struct has_csv_header<Record, csv::void_t<decltype(Record::csv_header())>>
            : std::true_type {};

#ifdef CSV_HAS_REFLECTION
        template<class Record, bool ForcePrivate, std::meta::info Member>
        consteval bool is_reflected_record_column() {
            using Value = typename [:std::meta::type_of(Member):];
            return member_access_allowed<Record, ForcePrivate, Member>() &&
                !std::meta::is_bit_field(Member) &&
                std::meta::has_identifier(Member) && is_record_column_value<Value>::value;
        }

        template<class Record, bool ForcePrivate, size_t... I>
        constexpr bool has_reflected_record_columns(std::index_sequence<I...>) {
            return sizeof...(I) != 0 &&
                (is_reflected_record_column<Record, ForcePrivate, mapped_members<Record>[I]>() && ...);
        }
#endif

        template<class Record, bool ForcePrivate = false>
        constexpr bool supports_record_read() {
#ifdef CSV_HAS_REFLECTION
            if constexpr (!std::is_class_v<Record> || std::is_const_v<Record> ||
                std::is_volatile_v<Record>) {
                return false;
            } else if constexpr (uses_record_factory<Record>()) {
                // A factory-built record reads through the CSVRow path instead.
                return false;
            } else if constexpr (has_record_traits<Record>::value) {
                return true;
            } else if constexpr (!requires { sizeof(Record); }) {
                return false;
            } else if constexpr (std::is_convertible_v<Record&, CSVRow&>) {
                // Keep the ordinary CSVRow overload for callers already using it.
                return false;
            } else {
                return has_reflected_record_columns<Record, ForcePrivate>(
                    std::make_index_sequence<mapped_members<Record>.size()>{});
            }
#else
            // ForcePrivate has no effect without reflection; a single return keeps
            // this usable as a C++11 constexpr function.
            return std::is_class<Record>::value && !std::is_const<Record>::value &&
                !std::is_volatile<Record>::value && has_record_traits<Record>::value &&
                !uses_record_factory<Record>() && !ForcePrivate;
#endif
        }

        template<class Record, bool ForcePrivate = false>
        constexpr bool supports_record_write() {
#ifdef CSV_HAS_REFLECTION
            if constexpr (uses_record_write_factory<Record>()) {
                return true;
            } else if constexpr (has_record_traits<Record>::value) {
                return true;
            } else if constexpr (!std::is_class_v<Record> || !requires { sizeof(Record); }) {
                return false;
            } else {
                // Public members only by default; a private member is serialized
                // only when the record opts in (same gate as reading).
                return has_reflected_record_columns<Record, ForcePrivate>(
                    std::make_index_sequence<mapped_members<Record>.size()>{});
            }
#else
            return std::is_class<Record>::value &&
                (has_record_traits<Record>::value || uses_record_write_factory<Record>()) &&
                !ForcePrivate;
#endif
        }

        // Whether serialization can emit a header row for Record.
        template<class Record, bool ForcePrivate = false>
        constexpr bool record_write_has_header() {
            return uses_record_write_factory<Record>() ? has_csv_header<Record>::value
                : supports_record_write<Record, ForcePrivate>();
        }
    }}

    namespace internals {
        using reflection::supports_record_read;
        using reflection::supports_record_write;
        using reflection::uses_record_factory;
    }
}

namespace csv { namespace internals { namespace reflection {
#ifdef CSV_HAS_REFLECTION
    // Expand members once per operation. Only the reader builds owning
    // column selectors. Writers splice values or static names directly.
    // These visitors contain only references. Passing the binder directly
    // keeps GCC from outlining an extra reflected setup function.
    template<class Record, bool ForcePrivate, bool BindColumns, class Visitor, size_t... I>
    void visit_reflected(Visitor visitor, std::index_sequence<I...>) {
        static_assert((member_access_allowed<Record, ForcePrivate, mapped_members<Record>[I]>() && ...),
            "A non-public member requires [[=csv::Reflectable]], CSV_ALLOW_PRIVATE, or ForcePrivate=true.");
        if constexpr (BindColumns) {
            visitor(column(reflected_column_name<mapped_members<Record>[I]>(),
                &[:mapped_members<Record>[I]:])...);
        } else {
            visitor.template reflected<mapped_members<Record>[I]...>();
        }
    }
#endif

    template<class Record, bool ForcePrivate, bool BindColumns = false, class Visitor>
    void visit_columns(Visitor&& visitor) {
#ifdef CSV_HAS_REFLECTION
        if constexpr (!has_record_traits<Record>::value) {
            visit_reflected<Record, ForcePrivate, BindColumns>(visitor,
                std::make_index_sequence<mapped_members<Record>.size()>{});
        } else
#endif
        {
            // Readers have always passed a named binder and writers a
            // temporary. Preserve that distinction for overloaded traits.
            record_traits<Record>::columns(std::forward<Visitor>(visitor));
        }
    }

    // ---- Record serialization (the inverse of record reading) ----
    //
    // These traversals visit a record's mapped fields and headers in binding
    // order. The writer supplies the field visitor so numeric and string
    // formatting stays on its one code path (internals::to_string). The three
    // tiers mirror the read side: a static factory, a csv::record_traits
    // specialization, or C++26 reflection honoring the member annotations.

    // Tier 2: a Bind that reads each record_traits column instead of binding it.
    // It reuses the user's columns() declaration in its original order.
    template<class Record, class Fn>
    struct RecordFieldVisitor {
        const Record& record;
        Fn& fn;

        template<class... Owner, class... T>
        void operator()(const RecordColumn<Owner, T>&... columns) const {
            // Fold over the columns, emitting each member value in order.
            (void)std::initializer_list<int>{ (fn(record.*columns.member), 0)... };
        }

#ifdef CSV_HAS_REFLECTION
        template<std::meta::info... Members>
        void reflected() const {
            (static_cast<void>(fn(record.[:Members:])), ...);
        }
#endif
    };

    template<class Fn>
    struct RecordHeaderVisitor {
        Fn& fn;

        template<class... Owner, class... T>
        void operator()(const RecordColumn<Owner, T>&... columns) const {
            // An index-only selector contributes an empty header field.
            (void)std::initializer_list<int>{ (fn(csv::string_view(columns.selection.name)), 0)... };
        }

#ifdef CSV_HAS_REFLECTION
        template<std::meta::info... Members>
        void reflected() const {
            (static_cast<void>(fn(reflected_column_name<Members>())), ...);
        }
#endif
    };

    template<class Record, bool ForcePrivate, class Fn>
    void for_each_record_field(const Record& record, Fn& fn) {
        visit_columns<Record, ForcePrivate>(RecordFieldVisitor<Record, Fn>{record, fn});
    }

    template<class Record, bool ForcePrivate, class Fn>
    void for_each_record_header_impl(Fn& fn, std::true_type) {
        // A factory record carries headers only via a static csv_header().
        for (csv::string_view name : Record::csv_header()) fn(name);
    }

    template<class Record, bool ForcePrivate, class Fn>
    void for_each_record_header_impl(Fn& fn, std::false_type) {
        visit_columns<Record, ForcePrivate>(RecordHeaderVisitor<Fn>{fn});
    }

    // Visit each mapped header of `Record` in binding order.
    template<class Record, bool ForcePrivate = false, class Fn>
    void for_each_record_header(Fn&& fn) {
        for_each_record_header_impl<Record, ForcePrivate>(fn,
            std::integral_constant<bool, uses_record_write_factory<Record>()>());
    }
}}}

namespace csv {
    template<class... T> class CSVBinding;

    namespace internals {
        inline bool ColumnSelection::resolve(const ColNames& schema, size_t& physical, CSVError& error) const {
            physical = index;
            if (named) {
                const int found = schema.index_of(name);
                if (found == CSV_NOT_FOUND)
                    return fail(error, CSVErrorCode::ColumnNotFound,
                        make_prefixed_message(ERROR_COLUMN_NOT_FOUND, name));
                physical = static_cast<size_t>(found);
            }
            return true;
        }

        template<class T>
        struct ColumnBinding {
            ColumnSelection selection;
            T* destination;
        };

        template<class T> T& binding_target(T*);
        template<class T> T& binding_target(ColumnBinding<T>*);
        template<class T> T& binding_target(const ColumnBinding<T>*);

        template<class... Args>
        using binding_for = CSVBinding<typename std::remove_reference<decltype(binding_target(
            static_cast<typename std::remove_reference<Args>::type*>(nullptr)))>::type...>;

        // Only records containing views need a handle to the backing chunk.
        template<bool Views>
        struct BoundViewOwner {
            std::shared_ptr<void>* backing() noexcept { return nullptr; }
        };

        template<>
        struct BoundViewOwner<true> {
            std::shared_ptr<void>* backing() noexcept { return &owner; }
            std::shared_ptr<void> owner;
        };

        inline CSVConversionError stage_bound_value(csv::string_view text, csv::string_view& value) {
            value = text;
            return CSVConversionError::None;
        }

        template<class T>
        CSVConversionError stage_bound_value(csv::string_view text, T& value) {
            return convert_field_span(text, value);
        }

        inline CSVConversionError stage_bound_value(csv::string_view text, std::string& value) {
            value.assign(text.empty() ? "" : text.data(), text.size());
            return CSVConversionError::None;
        }

        // Shared by the string fields of one complete-record attempt.
        // Neither the scalar callbacks nor numeric records need this state.
        struct BoundStringScan {
            const SentinelVecs& sentinels;
            const ParseFlagMap& flags;
            csv::string_view bytes;
            StructuralMasks masks;
        };

        // Parse into staging storage. A prefix becomes a field only once
        // the caller has checked its delimiter or record terminator.
        struct BoundCursor {
            const char* pos;
            const char* end;
            BoundStringScan* strings;

            CSV_FORCE_INLINE bool delimiter(char expected) {
                return pos != end && *pos++ == expected;
            }

            template<class T>
            CSV_FORCE_INLINE typename std::enable_if<std::is_integral<T>::value, bool>::type
            read(T& value) {
                std::int64_t parsed;
                return classify_scalar::parse_integer_prefix(pos, end, parsed) &&
                    assign_scalar(parsed, value) == CSVConversionError::None;
            }

            CSV_FORCE_INLINE bool read(bool& value) {
                return classify_scalar::parse_bool_prefix(pos, end, value);
            }

            template<class T>
            CSV_FORCE_INLINE typename std::enable_if<std::is_floating_point<T>::value, bool>::type
            read(T& value) {
                const char* start = pos;
                double parsed;
                if (!classify_scalar::parse_float_prefix(pos, end, parsed)) return false;
                // Whole integers use int64 conversion, including positive
                // zero for "-0". Preserve exact rounding and bigint errors.
                if ((pos - start > 15 || (parsed == 0 && *start == '-')) &&
                    csv::string_view(start, pos - start).find_first_of(".eE") == csv::string_view::npos)
                    return false;
                value = static_cast<T>(parsed);
                return true;
            }

            template<class T>
            CSV_FORCE_INLINE typename std::enable_if<reflection::is_bound_timestamp<T>::value, bool>::type
            read(T& value) {
                std::uint64_t parsed;
                return classify_scalar::parse_timestamp_prefix(pos, end, parsed) &&
                    assign_scalar(parsed, value) == CSVConversionError::None;
            }

            static std::string* storage(std::string& value) { return &value; }
            static std::string* storage(csv::string_view&) { return nullptr; }

            template<class String>
            bool read_quoted(String& value) {
                const char marker = *pos++;
                const char* start = pos;
                auto* owned = storage(value);
                size_t pairs = 0;
                while (pos != end) {
                    const auto quote = static_cast<const char*>(std::memchr(pos, marker, end - pos));
                    if (!quote || quote + 1 == end) return false;
                    const auto action = quote_action(strings->flags[quote[1] + CHAR_OFFSET]);
                    if (action == QuoteAction::Doubled) {
                        // Escaped views need the scanner's retained quote arena.
                        if (!owned) return false;
                        ++pairs;
                        pos = quote + 2;
                        continue;
                    }
                    // Keep permissive literal quotes and ambiguous input
                    // on the scanner path, starting at the original record.
                    if (action != QuoteAction::Close) return false;
                    pos = quote + 1;
                    const csv::string_view field(start, quote - start);
                    if (pairs) {
                        // Each accepted pair loses exactly one byte. Sizing
                        // for the raw span can force a short string to allocate.
                        owned->resize(field.size() - pairs);
                        compact_doubled_quotes(field, &(*owned)[0], strings->flags);
                    } else {
                        stage_bound_value(field, value);
                    }
                    return true;
                }
                return false;
            }

            template<class String>
            CSV_FORCE_INLINE bool read_string(String& value) {
                if (!strings) return false;
                const auto& flags = strings->flags;
                if (pos != end && flags[*pos + CHAR_OFFSET] == ParseFlags::QUOTE)
                    return read_quoted(value);

                const char* start = pos;
#if CSV_SIMD_ENABLED
                // Numeric and quoted fields can skip past the cached
                // block. Always resume relative to this record's base.
                const auto base = strings->bytes.data();
                pos = base + find_next_non_special(strings->bytes, pos - base,
                    strings->sentinels, false, strings->masks);
#endif
                while (pos != end && flags[*pos + CHAR_OFFSET] == ParseFlags::NOT_SPECIAL) ++pos;
                stage_bound_value(csv::string_view(start, pos - start), value);
                return true;
            }

            CSV_FORCE_INLINE bool read(csv::string_view& value) { return read_string(value); }
            CSV_FORCE_INLINE bool read(std::string& value) { return read_string(value); }
        };

        template<class T>
        void commit_bound_value(T& destination, T& value) {
            destination = value;
        }

        inline void commit_bound_value(std::string& destination, std::string& value) {
            destination.swap(value);
        }

        template<class T>
        CSV_FORCE_INLINE T& bound_destination(std::nullptr_t, T* destination) {
            return *destination;
        }

        template<class Record, class T>
        CSV_FORCE_INLINE T& bound_destination(Record* record, T Record::*member) {
            return record->*member;
        }

        template<class Value>
        constexpr size_t bound_type_count(std::tuple<>*) { return 0; }

        template<class Value, class First, class... Rest>
        constexpr size_t bound_type_count(std::tuple<First, Rest...>*) {
            return std::is_same<First, Value>::value +
                bound_type_count<Value>(static_cast<std::tuple<Rest...>*>(nullptr));
        }

        inline bool fail_bound_read(CSVError& error, CSVErrorCode code,
            size_t record, size_t column, const char* message) {
            return fail(error, code, "Record " + std::to_string(record) +
                ", column " + std::to_string(column) + ": " + message);
        }
    }

    /** Select a zero-based physical column and a destination lvalue. */
    template<class T>
    internals::ColumnBinding<T> column(size_t index, T& destination) {
        return { { index, {}, false }, std::addressof(destination) };
    }

    /** Select a column by name according to the reader's column-name policy. */
    template<class T>
    internals::ColumnBinding<T> column(csv::string_view name, T& destination) {
        return { { 0, name.empty() ? std::string() : std::string(name.data(), name.size()), true },
            std::addressof(destination) };
    }

    /** Reusable mapping from physical CSV columns to destination lvalues.
     *
     *  Obtain a binding from CSVReader. Destinations must outlive its use.
     *  A successfully published string view stays valid until the next successful
     *  read into the binding, or until the binding is replaced or destroyed.
     *  Failed reads and EOF preserve the prior values and views.
     */
    template<class... T>
    class CSVBinding {
    public:
        CSVBinding() = default;
        CSVBinding(CSVBinding&&) = default;
        CSVBinding& operator=(CSVBinding&&) = default;
        CSVBinding(const CSVBinding&) = delete;
        CSVBinding& operator=(const CSVBinding&) = delete;

    private:
        friend class CSVReader;

        static constexpr size_t view_count =
            internals::bound_type_count<csv::string_view>(static_cast<std::tuple<T...>*>(nullptr));

        struct Record : internals::BoundViewOwner<(view_count != 0)> {
            std::tuple<T...> values{};
            size_t width = 0;
            size_t failed = sizeof...(T);
#if CSV_ENABLE_THREADS
            size_t source_offset = 0;
            size_t raw_length = 0;
#endif
            CSVConversionError conversion = CSVConversionError::None;
        };

        struct Plan {
            using Stage = void (*)(Record&, csv::string_view);

            std::vector<size_t> columns;
            std::array<size_t, sizeof...(T)> heads;
            std::array<size_t, sizeof...(T)> next;
            std::array<Stage, sizeof...(T)> stages;
            using Read = internals::parser::BoundRowSink::Read;
            std::array<Read, sizeof...(T)> readers;
            bool dense = false;
            bool ordered = true;

            void begin(Record& row) const noexcept {
                row.failed = sizeof...(T);
            }

            void field(Record& row, size_t slot, csv::string_view text) const {
                // Later arguments cannot replace the row's first conversion error.
                for (size_t index = heads[slot]; index < row.failed; index = next[index])
                    stages[index](row, text);
            }

            template<size_t I>
            static void stage_value(Record& row, csv::string_view text) {
                const auto conversion = internals::stage_bound_value(text, std::get<I>(row.values));
                if (conversion != CSVConversionError::None) {
                    row.failed = I;
                    row.conversion = conversion;
                }
            }

            template<size_t I>
            static const char* read_value(void* record, const char* start, const char* end,
                internals::BoundStringScan* strings) {
                internals::BoundCursor cursor{start, end, strings};
                auto& value = std::get<I>(static_cast<Record*>(record)->values);
                return cursor.read(value) ? cursor.pos : nullptr;
            }

            // A one-to-one permutation can still consume the input in
            // physical order. Identity mappings inline each conversion.
            CSV_FORCE_INLINE bool read_permuted(internals::BoundCursor& cursor, char delimiter, Record& row) const {
                for (size_t i = 0; i < sizeof...(T); ++i) {
                    if (i && !cursor.delimiter(delimiter)) return false;
                    cursor.pos = readers[i](&row, cursor.pos, cursor.end, cursor.strings);
                    if (!cursor.pos) return false;
                }
                return true;
            }

            template<size_t I>
            static CSV_FORCE_INLINE typename std::enable_if<I == sizeof...(T), bool>::type
            read_fields(internals::BoundCursor&, char, Record&) { return true; }

            template<size_t I>
            static CSV_FORCE_INLINE typename std::enable_if<I < sizeof...(T), bool>::type
            read_fields(internals::BoundCursor& cursor, char delimiter, Record& row) {
                IF_CONSTEXPR (I != 0) {
                    if (!cursor.delimiter(delimiter)) return false;
                }
                return cursor.read(std::get<I>(row.values)) && read_fields<I + 1>(cursor, delimiter, row);
            }

            // A zero length leaves the entire record to the CSV scanner,
            // including ambiguous quotes, short windows and conversion diagnostics.
            CSV_FORCE_INLINE size_t read_record(csv::string_view bytes,
                const internals::SentinelVecs& sentinels, const internals::ParseFlagMap& flags,
                const std::shared_ptr<void>& owner, Record& row) const {
                constexpr auto strings = view_count +
                    internals::bound_type_count<std::string>(static_cast<std::tuple<T...>*>(nullptr));
                const char delimiter = sentinels.v_delim[0];
                IF_CONSTEXPR (strings != 0) {
                    internals::BoundStringScan scan{sentinels, flags, bytes, {}};
                    return scan_record(bytes, delimiter, owner, row, &scan);
                }
                return scan_record(bytes, delimiter, owner, row, nullptr);
            }

            CSV_FORCE_INLINE size_t scan_record(csv::string_view bytes, char delimiter,
                const std::shared_ptr<void>& owner, Record& row, internals::BoundStringScan* strings) const {
                internals::BoundCursor cursor{bytes.data(), bytes.data() + bytes.size(), strings};
                const bool parsed = ordered ? read_fields<0>(cursor, delimiter, row) :
                    read_permuted(cursor, delimiter, row);
                if (!parsed || cursor.pos == cursor.end || cursor.pos == bytes.data()) return 0;
                const size_t length = static_cast<size_t>(cursor.pos - bytes.data());
                if (*cursor.pos == '\r') ++cursor.pos;
                if (cursor.pos == cursor.end || *cursor.pos != '\n') return 0;

                IF_CONSTEXPR (view_count != 0) *row.backing() = owner;
                row.failed = row.width = sizeof...(T);
#if CSV_ENABLE_THREADS
                row.raw_length = length;
#else
                (void)length;
#endif
                return static_cast<size_t>(cursor.pos - bytes.data()) + 1;
            }

            void configure(const std::array<size_t, sizeof...(T)>& indices, size_t width) {
                columns.assign(indices.begin(), indices.end());
                std::sort(columns.begin(), columns.end());
                columns.erase(std::unique(columns.begin(), columns.end()), columns.end());
                // Only a one-to-one mapping of the full input can bypass
                // the scanner's width checks, even for headerless input.
                dense = width != 0 && width == sizeof...(T) && columns.size() == width && columns.back() < width;
                const auto by_argument = readers;
                heads.fill(sizeof...(T));
                // Each physical slot links its destinations in binding argument order.
                for (size_t i = indices.size(); i != 0;) {
                    --i;
                    if (indices[i] != i) ordered = false;
                    // A single destination always occupies slot zero, even
                    // when it projects a later physical column.
                    const size_t slot = sizeof...(T) == 1 ? 0 : static_cast<size_t>(
                        std::lower_bound(columns.begin(), columns.end(), indices[i]) - columns.begin());
                    // Duplicate destinations share a single scanned span.
                    readers[slot] = heads[slot] == sizeof...(T) ? by_argument[i] : nullptr;
                    next[i] = heads[slot];
                    heads[slot] = i;
                }
            }
        };

        bool matches(const internals::ColNamesPtr& schema) const noexcept {
            return schema_ && schema_ == schema;
        }

        template<class... Args>
        bool configure(const internals::ColNamesPtr& schema, size_t width, CSVError& error, Args&&... args) {
            static_assert(sizeof...(T) == sizeof...(Args), "Binding destination count mismatch.");
            error.clear();
            if (!schema || sizeof...(T) == 0)
                return internals::fail_static(error, CSVErrorCode::InvalidArgument,
                    "A binding requires a reader and at least one destination.");
            CSVBinding candidate;
            Plan plan;
            if (!candidate.resolve<0>(*schema, error, plan, std::forward<Args>(args)...))
                return false;
            candidate.schema_ = schema;
            plan.configure(candidate.indices_, width);
            candidate.plan_ = std::make_shared<Plan>(std::move(plan));
            *this = std::move(candidate);
            return true;
        }

        template<size_t I>
        bool resolve(const internals::ColNames&, CSVError&, Plan&) {
            return true;
        }

        template<size_t I, class Arg, class... Args>
        bool resolve(const internals::ColNames& schema, CSVError& error, Plan& plan,
            Arg&& arg, Args&&... args) {
            plan.stages[I] = &Plan::template stage_value<I>;
            plan.readers[I] = &Plan::template read_value<I>;
            return resolve_column(schema, error, I, indices_[I], std::get<I>(destinations_),
                std::forward<Arg>(arg)) &&
                resolve<I + 1>(schema, error, plan, std::forward<Args>(args)...);
        }

        template<class Value>
        static bool resolve_column(const internals::ColNames& schema, CSVError& error,
            size_t, size_t& index, Value*& destination, const internals::ColumnBinding<Value>& descriptor) {
            destination = descriptor.destination;
            return descriptor.selection.resolve(schema, index, error);
        }

        template<class Row, class Value>
        static bool resolve_column(const internals::ColNames& schema, CSVError& error,
            size_t, size_t& index, Value*&, const internals::RecordColumn<Row, Value>& descriptor) {
            static_assert(internals::reflection::is_record_column_value<Value>::value,
                "A mapped record member must have a supported mutable field type.");
            if (!descriptor.member)
                return internals::fail_static(error, CSVErrorCode::InvalidArgument,
                    "A record binding requires a non-null member pointer.");
            return descriptor.selection.resolve(schema, index, error);
        }

        template<class Value>
        static bool resolve_column(const internals::ColNames&, CSVError&,
            size_t position, size_t& index, Value*& destination, Value& value) {
            index = position;
            destination = std::addressof(value);
            return true;
        }

        internals::parser::BoundRowSink serial_sink() noexcept {
            return { plan_->columns, plan_->readers.data(), &staged_, staged_.backing(), this,
                &begin_serial_row, &stage_serial_field, &end_serial_row };
        }

        static void begin_serial_row(void* context) {
            auto& binding = *static_cast<CSVBinding*>(context);
            binding.plan_->begin(binding.staged_);
        }

        static void stage_serial_field(void* context, size_t slot, csv::string_view text) {
            auto& binding = *static_cast<CSVBinding*>(context);
            binding.plan_->field(binding.staged_, slot, text);
        }

        static void end_serial_row(void* context, size_t width, csv::string_view raw, size_t) {
            auto& binding = *static_cast<CSVBinding*>(context);
            binding.staged_.width = width;
            binding.raw_ = raw;
        }

        template<class Publish>
        bool convert_ordinary(size_t record, const CSVRow& row, CSVError& error, const Publish& publish) {
            plan_->begin(staged_);
            staged_.width = row.size();
            IF_CONSTEXPR (view_count != 0) {
                // Ordinary lookahead already owns the decoded record.
                if (*staged_.backing() != row.data) *staged_.backing() = row.data;
            }
            const auto& columns = plan_->columns;
            for (size_t slot = 0; slot < columns.size() && columns[slot] < row.size(); ++slot)
                plan_->field(staged_, slot, row.get_field(columns[slot]));
            return commit(record, staged_, error, publish);
        }

        template<class Publish>
        bool commit(size_t record, Record& row, CSVError& error, const Publish& publish) {
            // Diagnose the first failing binding argument, regardless of physical order.
            if (plan_->columns.back() >= row.width) {
                for (size_t i = 0; i < row.failed; ++i) {
                    const size_t column = indices_[i];
                    if (column >= row.width)
                        return internals::fail_bound_read(error, CSVErrorCode::IndexOutOfBounds,
                            record, column, "Selected column is absent from the record.");
                }
            }
            if (row.failed < sizeof...(T))
                return internals::fail_bound_read(error, CSVErrorCode::ConversionFailed,
                    record, indices_[row.failed], csv_conversion_error_message(row.conversion));

            publish(row);
            return true;
        }

        template<class Target, class Destinations>
        static CSV_FORCE_INLINE void publish_values(Record& row, std::shared_ptr<void>* published,
            Target target, const Destinations& destinations) {
            // A failed conversion must leave the last published chunk alive.
            IF_CONSTEXPR (view_count != 0) {
                if (*published != *row.backing()) *published = *row.backing();
            }
            publish_values<0>(row, target, destinations);
        }

        template<size_t I, class Target, class Destinations>
        static typename std::enable_if<I == sizeof...(T)>::type
        publish_values(Record&, Target, const Destinations&) {}

        template<size_t I, class Target, class Destinations>
        static CSV_FORCE_INLINE typename std::enable_if<I < sizeof...(T)>::type
        publish_values(Record& row, Target target, const Destinations& destinations) {
            internals::commit_bound_value(internals::bound_destination(target, std::get<I>(destinations)),
                std::get<I>(row.values));
            publish_values<I + 1>(row, target, destinations);
        }

        internals::ColNamesPtr schema_;
        std::shared_ptr<const Plan> plan_;
        std::array<size_t, sizeof...(T)> indices_{};
        std::tuple<T*...> destinations_{};
        std::shared_ptr<void> published_;
        Record staged_{};
        csv::string_view raw_;
    };

#ifdef CSV_HAS_REFLECTION
    namespace internals {
        template<std::meta::info Member, bool ForcePrivate, class Record, class... Renames>
        auto reflected_column(Record& record, const Renames&... renames) {
            static_assert(reflection::member_access_allowed<Record, ForcePrivate, Member>(),
                "Reflected destinations must be public, or the record must be annotated "
                "[[=csv::Reflectable]] (built with CSV_ALLOW_PRIVATE, or read with ForcePrivate=true).");
            static_assert(!std::meta::is_bit_field(Member),
                "Reflected destinations must not be bit-fields.");
            return column(reflection::reflected_column_name<Member>(renames...), record.[:Member:]);
        }

        template<bool ForcePrivate, class Reader, class Record, size_t... I, class... Renames>
        auto bind_reflected_columns(const Reader& reader, CSVError& error, Record& record,
            std::index_sequence<I...>, const Renames&... renames) {
            static_assert(((std::meta::parent_of(Renames::first_type::value) == ^^Record) && ...),
                "Every rename must refer to a direct member of the bound record type.");
            return reader.try_bind_columns(error,
                reflected_column<reflection::mapped_members<Record>[I], ForcePrivate>(record, renames...)...);
        }

        template<bool ForcePrivate = false, class Reader, class Record, class... Renames>
        auto bind_reflected_columns(const Reader& reader, CSVError& error, Record& record,
            const Renames&... renames) {
            static_assert(std::is_class_v<Record> && !std::is_const_v<Record>,
                "A reflected record must be a mutable class or struct.");
            return bind_reflected_columns<ForcePrivate>(reader, error, record,
                std::make_index_sequence<reflection::mapped_members<Record>.size()>{}, renames...);
        }
    }
#endif
}

namespace csv {
    namespace internals {
        /** Synchronous parsing writes directly to the consumer's FIFO.
         *  A background producer instead publishes to shared_, from which
         *  the consumer can detach a batch into the very same FIFO.
         */
        template<class T>
        class ReaderQueue {
        public:
            explicit ReaderQueue(bool threaded = true)
#if CSV_ENABLE_THREADS
                : shared_(threaded ? new ThreadSafeDeque<T> : nullptr)
#endif
            { (void)threaded; }

            SingleThreadDeque<T>& local() noexcept { return local_; }
            ThreadSafeDeque<T>* shared() const noexcept {
#if CSV_ENABLE_THREADS
                return shared_.get();
#else
                return nullptr;
#endif
            }

            bool has_rows() const noexcept { return !local_.empty() || (shared() && !shared()->empty()); }
            size_t size() const noexcept { return local_.size() + (shared() ? shared()->size() : 0); }

            bool is_waitable() const noexcept { return shared() && shared()->is_waitable(); }
            void wait() { if (shared()) shared()->wait(); }
            void notify_all() { if (shared()) shared()->notify_all(); }
            void kill_all() { if (shared()) shared()->kill_all(); }

            bool try_copy_front(T& item) const {
                return local_.try_copy_front(item) || (shared() && shared()->try_copy_front(item));
            }

            T pop() {
#if CSV_ENABLE_THREADS
                if (local_.empty()) return shared_->pop_front_with_batch(local_.records_, local_.index_);
#endif
                return local_.pop_front();
            }

            // Called only after ensure_queued_rows succeeds.
            size_t prepare_batch(size_t limit) {
#if CSV_ENABLE_THREADS
                if (local_.empty()) shared_->detach_front_batch(local_.records_, local_.index_, limit);
#endif
                return (std::min)(limit, local_.size());
            }

        private:
            SingleThreadDeque<T> local_;
#if CSV_ENABLE_THREADS
            std::unique_ptr<ThreadSafeDeque<T>> shared_;
#endif
        };
    }
}

#if !defined(__EMSCRIPTEN__)
/* Copyright 2017 https://github.com/mandreyel
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this
 * software and associated documentation files (the "Software"), to deal in the Software
 * without restriction, including without limitation the rights to use, copy, modify,
 * merge, publish, distribute, sublicense, and/or sell copies of the Software, and to
 * permit persons to whom the Software is furnished to do so, subject to the following
 * conditions:
 *
 * The above copyright notice and this permission notice shall be included in all copies
 * or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A
 * PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT
 * HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF
 * CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE
 * OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

 /* csv-parser local note:
  *
  * This vendored mio.hpp includes a minimal Windows-specific narrowing fix in
  * int64_high/int64_low to avoid -Wconversion failures under strict MinGW builds.
  * Keep this patch small and easy to rebase if/when upstream is updated.
  * 
  * - Vincent La 3/31/2026
  */

#ifndef MIO_MMAP_HEADER
#define MIO_MMAP_HEADER

// #include "mio/page.hpp"
/* Copyright 2017 https://github.com/mandreyel
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this
 * software and associated documentation files (the "Software"), to deal in the Software
 * without restriction, including without limitation the rights to use, copy, modify,
 * merge, publish, distribute, sublicense, and/or sell copies of the Software, and to
 * permit persons to whom the Software is furnished to do so, subject to the following
 * conditions:
 *
 * The above copyright notice and this permission notice shall be included in all copies
 * or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A
 * PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT
 * HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF
 * CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE
 * OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

#ifndef MIO_PAGE_HEADER
#define MIO_PAGE_HEADER

#ifdef _WIN32
# include <windows.h>
#else
# include <unistd.h>
#endif

namespace mio {

/**
 * This is used by `basic_mmap` to determine whether to create a read-only or
 * a read-write memory mapping.
 */
enum class access_mode
{
    read,
    write
};

/**
 * Determines the operating system's page allocation granularity.
 *
 * On the first call to this function, it invokes the operating system specific syscall
 * to determine the page size, caches the value, and returns it. Any subsequent call to
 * this function serves the cached value, so no further syscalls are made.
 */
inline size_t page_size()
{
    static const size_t page_size = []
    {
#ifdef _WIN32
        SYSTEM_INFO SystemInfo;
        GetSystemInfo(&SystemInfo);
        return SystemInfo.dwAllocationGranularity;
#else
        return sysconf(_SC_PAGE_SIZE);
#endif
    }();
    return page_size;
}

/**
 * Alligns `offset` to the operating's system page size such that it subtracts the
 * difference until the nearest page boundary before `offset`, or does nothing if
 * `offset` is already page aligned.
 */
inline size_t make_offset_page_aligned(size_t offset) noexcept
{
    const size_t page_size_ = page_size();
    // Use integer division to round down to the nearest page alignment.
    return offset / page_size_ * page_size_;
}

} // namespace mio

#endif // MIO_PAGE_HEADER

#ifdef _WIN32
# ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
# endif // WIN32_LEAN_AND_MEAN
# include <windows.h>
#else // ifdef _WIN32
# define INVALID_HANDLE_VALUE -1
#endif // ifdef _WIN32

namespace mio {

// This value may be provided as the `length` parameter to the constructor or
// `map`, in which case a memory mapping of the entire file is created.
enum { map_entire_file = 0 };

#ifdef _WIN32
using file_handle_type = HANDLE;
#else
using file_handle_type = int;
#endif

// This value represents an invalid file handle type. This can be used to
// determine whether `basic_mmap::file_handle` is valid, for example.
const static file_handle_type invalid_handle = INVALID_HANDLE_VALUE;

template<access_mode AccessMode, typename ByteT>
struct basic_mmap
{
    using value_type = ByteT;
    using size_type = size_t;
    using reference = value_type&;
    using const_reference = const value_type&;
    using pointer = value_type*;
    using const_pointer = const value_type*;
    using difference_type = std::ptrdiff_t;
    using iterator = pointer;
    using const_iterator = const_pointer;
    using reverse_iterator = std::reverse_iterator<iterator>;
    using const_reverse_iterator = std::reverse_iterator<const_iterator>;
    using iterator_category = std::random_access_iterator_tag;
    using handle_type = file_handle_type;

    static_assert(sizeof(ByteT) == sizeof(char), "ByteT must be the same size as char.");

private:
    // Points to the first requested byte, and not to the actual start of the mapping.
    pointer data_ = nullptr;

    // Length--in bytes--requested by user (which may not be the length of the
    // full mapping) and the length of the full mapping.
    size_type length_ = 0;
    size_type mapped_length_ = 0;

    // Letting user map a file using both an existing file handle and a path
    // introcudes some complexity (see `is_handle_internal_`).
    // On POSIX, we only need a file handle to create a mapping, while on
    // Windows systems the file handle is necessary to retrieve a file mapping
    // handle, but any subsequent operations on the mapped region must be done
    // through the latter.
    handle_type file_handle_ = INVALID_HANDLE_VALUE;
#ifdef _WIN32
    handle_type file_mapping_handle_ = INVALID_HANDLE_VALUE;
#endif

    // Letting user map a file using both an existing file handle and a path
    // introcudes some complexity in that we must not close the file handle if
    // user provided it, but we must close it if we obtained it using the
    // provided path. For this reason, this flag is used to determine when to
    // close `file_handle_`.
    bool is_handle_internal_;

public:
    /**
     * The default constructed mmap object is in a non-mapped state, that is,
     * any operation that attempts to access nonexistent underlying data will
     * result in undefined behaviour/segmentation faults.
     */
    basic_mmap() = default;

#ifdef __cpp_exceptions
    /**
     * The same as invoking the `map` function, except any error that may occur
     * while establishing the mapping is wrapped in a `std::system_error` and is
     * thrown.
     */
    template<typename String>
    basic_mmap(const String& path, const size_type offset = 0, const size_type length = map_entire_file)
    {
        std::error_code error;
        map(path, offset, length, error);
        if(error) { throw std::system_error(error); }
    }

    /**
     * The same as invoking the `map` function, except any error that may occur
     * while establishing the mapping is wrapped in a `std::system_error` and is
     * thrown.
     */
    basic_mmap(const handle_type handle, const size_type offset = 0, const size_type length = map_entire_file)
    {
        std::error_code error;
        map(handle, offset, length, error);
        if(error) { throw std::system_error(error); }
    }
#endif // __cpp_exceptions

    /**
     * `basic_mmap` has single-ownership semantics, so transferring ownership
     * may only be accomplished by moving the object.
     */
    basic_mmap(const basic_mmap&) = delete;
    basic_mmap(basic_mmap&&);
    basic_mmap& operator=(const basic_mmap&) = delete;
    basic_mmap& operator=(basic_mmap&&);

    /**
     * If this is a read-write mapping, the destructor invokes sync. Regardless
     * of the access mode, unmap is invoked as a final step.
     */
    ~basic_mmap();

    /**
     * On UNIX systems 'file_handle' and 'mapping_handle' are the same. On Windows,
     * however, a mapped region of a file gets its own handle, which is returned by
     * 'mapping_handle'.
     */
    handle_type file_handle() const noexcept { return file_handle_; }
    handle_type mapping_handle() const noexcept;

    /** Returns whether a valid memory mapping has been created. */
    bool is_open() const noexcept { return file_handle_ != invalid_handle; }

    /**
     * Returns true if no mapping was established, that is, conceptually the
     * same as though the length that was mapped was 0. This function is
     * provided so that this class has Container semantics.
     */
    bool empty() const noexcept { return length() == 0; }

    /** Returns true if a mapping was established. */
    bool is_mapped() const noexcept;

    /**
     * `size` and `length` both return the logical length, i.e. the number of bytes
     * user requested to be mapped, while `mapped_length` returns the actual number of
     * bytes that were mapped which is a multiple of the underlying operating system's
     * page allocation granularity.
     */
    size_type size() const noexcept { return length(); }
    size_type length() const noexcept { return length_; }
    size_type mapped_length() const noexcept { return mapped_length_; }

    /** Returns the offset relative to the start of the mapping. */
    size_type mapping_offset() const noexcept
    {
        return mapped_length_ - length_;
    }

    /**
     * Returns a pointer to the first requested byte, or `nullptr` if no memory mapping
     * exists.
     */
    template<
        access_mode A = AccessMode,
        typename = typename std::enable_if<A == access_mode::write>::type
    > pointer data() noexcept { return data_; }
    const_pointer data() const noexcept { return data_; }

    /**
     * Returns an iterator to the first requested byte, if a valid memory mapping
     * exists, otherwise this function call is undefined behaviour.
     */
    template<
        access_mode A = AccessMode,
        typename = typename std::enable_if<A == access_mode::write>::type
    > iterator begin() noexcept { return data(); }
    const_iterator begin() const noexcept { return data(); }
    const_iterator cbegin() const noexcept { return data(); }

    /**
     * Returns an iterator one past the last requested byte, if a valid memory mapping
     * exists, otherwise this function call is undefined behaviour.
     */
    template<
        access_mode A = AccessMode,
        typename = typename std::enable_if<A == access_mode::write>::type
    > iterator end() noexcept { return data() + length(); }
    const_iterator end() const noexcept { return data() + length(); }
    const_iterator cend() const noexcept { return data() + length(); }

    /**
     * Returns a reverse iterator to the last memory mapped byte, if a valid
     * memory mapping exists, otherwise this function call is undefined
     * behaviour.
     */
    template<
        access_mode A = AccessMode,
        typename = typename std::enable_if<A == access_mode::write>::type
    > reverse_iterator rbegin() noexcept { return reverse_iterator(end()); }
    const_reverse_iterator rbegin() const noexcept
    { return const_reverse_iterator(end()); }
    const_reverse_iterator crbegin() const noexcept
    { return const_reverse_iterator(end()); }

    /**
     * Returns a reverse iterator past the first mapped byte, if a valid memory
     * mapping exists, otherwise this function call is undefined behaviour.
     */
    template<
        access_mode A = AccessMode,
        typename = typename std::enable_if<A == access_mode::write>::type
    > reverse_iterator rend() noexcept { return reverse_iterator(begin()); }
    const_reverse_iterator rend() const noexcept
    { return const_reverse_iterator(begin()); }
    const_reverse_iterator crend() const noexcept
    { return const_reverse_iterator(begin()); }

    /**
     * Returns a reference to the `i`th byte from the first requested byte (as returned
     * by `data`). If this is invoked when no valid memory mapping has been created
     * prior to this call, undefined behaviour ensues.
     */
    reference operator[](const size_type i) noexcept { return data_[i]; }
    const_reference operator[](const size_type i) const noexcept { return data_[i]; }

    /**
     * Establishes a memory mapping with AccessMode. If the mapping is unsuccesful, the
     * reason is reported via `error` and the object remains in a state as if this
     * function hadn't been called.
     *
     * `path`, which must be a path to an existing file, is used to retrieve a file
     * handle (which is closed when the object destructs or `unmap` is called), which is
     * then used to memory map the requested region. Upon failure, `error` is set to
     * indicate the reason and the object remains in an unmapped state.
     *
     * `offset` is the number of bytes, relative to the start of the file, where the
     * mapping should begin. When specifying it, there is no need to worry about
     * providing a value that is aligned with the operating system's page allocation
     * granularity. This is adjusted by the implementation such that the first requested
     * byte (as returned by `data` or `begin`), so long as `offset` is valid, will be at
     * `offset` from the start of the file.
     *
     * `length` is the number of bytes to map. It may be `map_entire_file`, in which
     * case a mapping of the entire file is created.
     */
    template<typename String>
    void map(const String& path, const size_type offset,
            const size_type length, std::error_code& error);

    /**
     * Establishes a memory mapping with AccessMode. If the mapping is unsuccesful, the
     * reason is reported via `error` and the object remains in a state as if this
     * function hadn't been called.
     *
     * `path`, which must be a path to an existing file, is used to retrieve a file
     * handle (which is closed when the object destructs or `unmap` is called), which is
     * then used to memory map the requested region. Upon failure, `error` is set to
     * indicate the reason and the object remains in an unmapped state.
     * 
     * The entire file is mapped.
     */
    template<typename String>
    void map(const String& path, std::error_code& error)
    {
        map(path, 0, map_entire_file, error);
    }

    /**
     * Establishes a memory mapping with AccessMode. If the mapping is
     * unsuccesful, the reason is reported via `error` and the object remains in
     * a state as if this function hadn't been called.
     *
     * `handle`, which must be a valid file handle, which is used to memory map the
     * requested region. Upon failure, `error` is set to indicate the reason and the
     * object remains in an unmapped state.
     *
     * `offset` is the number of bytes, relative to the start of the file, where the
     * mapping should begin. When specifying it, there is no need to worry about
     * providing a value that is aligned with the operating system's page allocation
     * granularity. This is adjusted by the implementation such that the first requested
     * byte (as returned by `data` or `begin`), so long as `offset` is valid, will be at
     * `offset` from the start of the file.
     *
     * `length` is the number of bytes to map. It may be `map_entire_file`, in which
     * case a mapping of the entire file is created.
     */
    void map(const handle_type handle, const size_type offset,
            const size_type length, std::error_code& error);

    /**
     * Establishes a memory mapping with AccessMode. If the mapping is
     * unsuccesful, the reason is reported via `error` and the object remains in
     * a state as if this function hadn't been called.
     *
     * `handle`, which must be a valid file handle, which is used to memory map the
     * requested region. Upon failure, `error` is set to indicate the reason and the
     * object remains in an unmapped state.
     * 
     * The entire file is mapped.
     */
    void map(const handle_type handle, std::error_code& error)
    {
        map(handle, 0, map_entire_file, error);
    }

    /**
     * If a valid memory mapping has been created prior to this call, this call
     * instructs the kernel to unmap the memory region and disassociate this object
     * from the file.
     *
     * The file handle associated with the file that is mapped is only closed if the
     * mapping was created using a file path. If, on the other hand, an existing
     * file handle was used to create the mapping, the file handle is not closed.
     */
    void unmap();

    void swap(basic_mmap& other);

    /** Flushes the memory mapped page to disk. Errors are reported via `error`. */
    template<access_mode A = AccessMode>
    typename std::enable_if<A == access_mode::write, void>::type
    sync(std::error_code& error);

    /**
     * All operators compare the address of the first byte and size of the two mapped
     * regions.
     */

private:
    template<
        access_mode A = AccessMode,
        typename = typename std::enable_if<A == access_mode::write>::type
    > pointer get_mapping_start() noexcept
    {
        return !data() ? nullptr : data() - mapping_offset();
    }

    const_pointer get_mapping_start() const noexcept
    {
        return !data() ? nullptr : data() - mapping_offset();
    }

    /**
     * The destructor syncs changes to disk if `AccessMode` is `write`, but not
     * if it's `read`, but since the destructor cannot be templated, we need to
     * do SFINAE in a dedicated function, where one syncs and the other is a noop.
     */
    template<access_mode A = AccessMode>
    typename std::enable_if<A == access_mode::write, void>::type
    conditional_sync();
    template<access_mode A = AccessMode>
    typename std::enable_if<A == access_mode::read, void>::type conditional_sync();
};

template<access_mode AccessMode, typename ByteT>
bool operator==(const basic_mmap<AccessMode, ByteT>& a,
        const basic_mmap<AccessMode, ByteT>& b);

template<access_mode AccessMode, typename ByteT>
bool operator!=(const basic_mmap<AccessMode, ByteT>& a,
        const basic_mmap<AccessMode, ByteT>& b);

template<access_mode AccessMode, typename ByteT>
bool operator<(const basic_mmap<AccessMode, ByteT>& a,
        const basic_mmap<AccessMode, ByteT>& b);

template<access_mode AccessMode, typename ByteT>
bool operator<=(const basic_mmap<AccessMode, ByteT>& a,
        const basic_mmap<AccessMode, ByteT>& b);

template<access_mode AccessMode, typename ByteT>
bool operator>(const basic_mmap<AccessMode, ByteT>& a,
        const basic_mmap<AccessMode, ByteT>& b);

template<access_mode AccessMode, typename ByteT>
bool operator>=(const basic_mmap<AccessMode, ByteT>& a,
        const basic_mmap<AccessMode, ByteT>& b);

/**
 * This is the basis for all read-only mmap objects and should be preferred over
 * directly using `basic_mmap`.
 */
template<typename ByteT>
using basic_mmap_source = basic_mmap<access_mode::read, ByteT>;

/**
 * This is the basis for all read-write mmap objects and should be preferred over
 * directly using `basic_mmap`.
 */
template<typename ByteT>
using basic_mmap_sink = basic_mmap<access_mode::write, ByteT>;

/**
 * These aliases cover the most common use cases, both representing a raw byte stream
 * (either with a char or an unsigned char/uint8_t).
 */
using mmap_source = basic_mmap_source<char>;
using ummap_source = basic_mmap_source<unsigned char>;

using mmap_sink = basic_mmap_sink<char>;
using ummap_sink = basic_mmap_sink<unsigned char>;

/**
 * Convenience factory method that constructs a mapping for any `basic_mmap` or
 * `basic_mmap` type.
 */
template<
    typename MMap,
    typename MappingToken
> MMap make_mmap(const MappingToken& token,
        int64_t offset, int64_t length, std::error_code& error)
{
    MMap mmap;
    mmap.map(token, offset, length, error);
    return mmap;
}

/**
 * Convenience factory method.
 *
 * MappingToken may be a String (`std::string`, `std::string_view`, `const char*`,
 * `std::filesystem::path`, `std::vector<char>`, or similar), or a
 * `mmap_source::handle_type`.
 */
template<typename MappingToken>
mmap_source make_mmap_source(const MappingToken& token, mmap_source::size_type offset,
        mmap_source::size_type length, std::error_code& error)
{
    return make_mmap<mmap_source>(token, offset, length, error);
}

template<typename MappingToken>
mmap_source make_mmap_source(const MappingToken& token, std::error_code& error)
{
    return make_mmap_source(token, 0, map_entire_file, error);
}

/**
 * Convenience factory method.
 *
 * MappingToken may be a String (`std::string`, `std::string_view`, `const char*`,
 * `std::filesystem::path`, `std::vector<char>`, or similar), or a
 * `mmap_sink::handle_type`.
 */
template<typename MappingToken>
mmap_sink make_mmap_sink(const MappingToken& token, mmap_sink::size_type offset,
        mmap_sink::size_type length, std::error_code& error)
{
    return make_mmap<mmap_sink>(token, offset, length, error);
}

template<typename MappingToken>
mmap_sink make_mmap_sink(const MappingToken& token, std::error_code& error)
{
    return make_mmap_sink(token, 0, map_entire_file, error);
}

} // namespace mio

// #include "detail/mmap.ipp"
/* Copyright 2017 https://github.com/mandreyel
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this
 * software and associated documentation files (the "Software"), to deal in the Software
 * without restriction, including without limitation the rights to use, copy, modify,
 * merge, publish, distribute, sublicense, and/or sell copies of the Software, and to
 * permit persons to whom the Software is furnished to do so, subject to the following
 * conditions:
 *
 * The above copyright notice and this permission notice shall be included in all copies
 * or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A
 * PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT
 * HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF
 * CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE
 * OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

#ifndef MIO_BASIC_MMAP_IMPL
#define MIO_BASIC_MMAP_IMPL

// #include "mio/mmap.hpp"

// #include "mio/page.hpp"

// #include "mio/detail/string_util.hpp"
/* Copyright 2017 https://github.com/mandreyel
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this
 * software and associated documentation files (the "Software"), to deal in the Software
 * without restriction, including without limitation the rights to use, copy, modify,
 * merge, publish, distribute, sublicense, and/or sell copies of the Software, and to
 * permit persons to whom the Software is furnished to do so, subject to the following
 * conditions:
 *
 * The above copyright notice and this permission notice shall be included in all copies
 * or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A
 * PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT
 * HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF
 * CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE
 * OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

#ifndef MIO_STRING_UTIL_HEADER
#define MIO_STRING_UTIL_HEADER

namespace mio {
namespace detail {

template<
    typename S,
    typename C = typename std::decay<S>::type,
    typename = decltype(std::declval<C>().data()),
    typename = typename std::enable_if<
        std::is_same<typename C::value_type, char>::value
#ifdef _WIN32
        || std::is_same<typename C::value_type, wchar_t>::value
#endif
    >::type
> struct char_type_helper {
    using type = typename C::value_type;
};

template<class T>
struct char_type {
    using type = typename char_type_helper<T>::type;
};

// TODO: can we avoid this brute force approach?
template<>
struct char_type<char*> {
    using type = char;
};

template<>
struct char_type<const char*> {
    using type = char;
};

template<size_t N>
struct char_type<char[N]> {
    using type = char;
};

template<size_t N>
struct char_type<const char[N]> {
    using type = char;
};

#ifdef _WIN32
template<>
struct char_type<wchar_t*> {
    using type = wchar_t;
};

template<>
struct char_type<const wchar_t*> {
    using type = wchar_t;
};

template<size_t N>
struct char_type<wchar_t[N]> {
    using type = wchar_t;
};

template<size_t N>
struct char_type<const wchar_t[N]> {
    using type = wchar_t;
};
#endif // _WIN32

template<typename CharT, typename S>
struct is_c_str_helper
{
    static constexpr bool value = std::is_same<
        CharT*,
        // TODO: I'm so sorry for this... Can this be made cleaner?
        typename std::add_pointer<
            typename std::remove_cv<
                typename std::remove_pointer<
                    typename std::decay<
                        S
                    >::type
                >::type
            >::type
        >::type
    >::value;
};

template<typename S>
struct is_c_str
{
    static constexpr bool value = is_c_str_helper<char, S>::value;
};

#ifdef _WIN32
template<typename S>
struct is_c_wstr
{
    static constexpr bool value = is_c_str_helper<wchar_t, S>::value;
};
#endif // _WIN32

template<typename S>
struct is_c_str_or_c_wstr
{
    static constexpr bool value = is_c_str<S>::value
#ifdef _WIN32
        || is_c_wstr<S>::value
#endif
        ;
};

template<
    typename String,
    typename = decltype(std::declval<String>().data()),
    typename = typename std::enable_if<!is_c_str_or_c_wstr<String>::value>::type
> const typename char_type<String>::type* c_str(const String& path)
{
    return path.data();
}

template<
    typename String,
    typename = decltype(std::declval<String>().empty()),
    typename = typename std::enable_if<!is_c_str_or_c_wstr<String>::value>::type
> bool empty(const String& path)
{
    return path.empty();
}

template<
    typename String,
    typename = typename std::enable_if<is_c_str_or_c_wstr<String>::value>::type
> const typename char_type<String>::type* c_str(String path)
{
    return path;
}

template<
    typename String,
    typename = typename std::enable_if<is_c_str_or_c_wstr<String>::value>::type
> bool empty(String path)
{
    return !path || (*path == 0);
}

} // namespace detail
} // namespace mio

#endif // MIO_STRING_UTIL_HEADER

#ifndef _WIN32
# include <unistd.h>
# include <fcntl.h>
# include <sys/mman.h>
# include <sys/stat.h>
#endif

namespace mio {
namespace detail {

#ifdef _WIN32
namespace win {

/** Returns the 4 upper bytes of an 8-byte integer. */
inline DWORD int64_high(int64_t n) noexcept
{
    return static_cast<DWORD>(static_cast<uint64_t>(n) >> 32);
}

/** Returns the 4 lower bytes of an 8-byte integer. */
inline DWORD int64_low(int64_t n) noexcept
{
    return static_cast<DWORD>(static_cast<uint64_t>(n) & 0xffffffffULL);
}

template<
    typename String,
    typename = typename std::enable_if<
        std::is_same<typename char_type<String>::type, char>::value
    >::type
> file_handle_type open_file_helper(const String& path, const access_mode mode)
{
    return ::CreateFileA(c_str(path),
            mode == access_mode::read ? GENERIC_READ : GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            0,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL,
            0);
}

template<typename String>
typename std::enable_if<
    std::is_same<typename char_type<String>::type, wchar_t>::value,
    file_handle_type
>::type open_file_helper(const String& path, const access_mode mode)
{
    return ::CreateFileW(c_str(path),
            mode == access_mode::read ? GENERIC_READ : GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            0,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL,
            0);
}

} // win
#endif // _WIN32

/**
 * Returns the last platform specific system error (errno on POSIX and
 * GetLastError on Win) as a `std::error_code`.
 */
inline std::error_code last_error() noexcept
{
    std::error_code error;
#ifdef _WIN32
    error.assign(GetLastError(), std::system_category());
#else
    error.assign(errno, std::system_category());
#endif
    return error;
}

template<typename String>
file_handle_type open_file(const String& path, const access_mode mode,
        std::error_code& error)
{
    error.clear();
    if(detail::empty(path))
    {
        error = std::make_error_code(std::errc::invalid_argument);
        return invalid_handle;
    }
#ifdef _WIN32
    const auto handle = win::open_file_helper(path, mode);
#else // POSIX
    const auto handle = ::open(c_str(path),
            mode == access_mode::read ? O_RDONLY : O_RDWR);
#endif
    if(handle == invalid_handle)
    {
        error = detail::last_error();
    }
    return handle;
}

inline size_t query_file_size(file_handle_type handle, std::error_code& error)
{
    error.clear();
#ifdef _WIN32
    LARGE_INTEGER file_size;
    if(::GetFileSizeEx(handle, &file_size) == 0)
    {
        error = detail::last_error();
        return 0;
    }
	return static_cast<int64_t>(file_size.QuadPart);
#else // POSIX
    struct stat sbuf;
    if(::fstat(handle, &sbuf) == -1)
    {
        error = detail::last_error();
        return 0;
    }
    return sbuf.st_size;
#endif
}

struct mmap_context
{
    char* data;
    int64_t length;
    int64_t mapped_length;
#ifdef _WIN32
    file_handle_type file_mapping_handle;
#endif
};

inline mmap_context memory_map(const file_handle_type file_handle, const int64_t offset,
    const int64_t length, const access_mode mode, std::error_code& error)
{
    const int64_t aligned_offset = make_offset_page_aligned(offset);
    const int64_t length_to_map = offset - aligned_offset + length;
#ifdef _WIN32
    const int64_t max_file_size = offset + length;
    const auto file_mapping_handle = ::CreateFileMapping(
            file_handle,
            0,
            mode == access_mode::read ? PAGE_READONLY : PAGE_READWRITE,
            win::int64_high(max_file_size),
            win::int64_low(max_file_size),
            0);
    if(file_mapping_handle == invalid_handle)
    {
        error = detail::last_error();
        return {};
    }
    char* mapping_start = static_cast<char*>(::MapViewOfFile(
            file_mapping_handle,
            mode == access_mode::read ? FILE_MAP_READ : FILE_MAP_WRITE,
            win::int64_high(aligned_offset),
            win::int64_low(aligned_offset),
            length_to_map));
    if(mapping_start == nullptr)
    {
        // Close file handle if mapping it failed.
        ::CloseHandle(file_mapping_handle);
        error = detail::last_error();
        return {};
    }
#else // POSIX
    char* mapping_start = static_cast<char*>(::mmap(
            0, // Don't give hint as to where to map.
            length_to_map,
            mode == access_mode::read ? PROT_READ : PROT_WRITE,
            MAP_SHARED,
            file_handle,
            aligned_offset));
    if(mapping_start == MAP_FAILED)
    {
        error = detail::last_error();
        return {};
    }
#endif
    mmap_context ctx;
    ctx.data = mapping_start + offset - aligned_offset;
    ctx.length = length;
    ctx.mapped_length = length_to_map;
#ifdef _WIN32
    ctx.file_mapping_handle = file_mapping_handle;
#endif
    return ctx;
}

} // namespace detail

// -- basic_mmap --

template<access_mode AccessMode, typename ByteT>
basic_mmap<AccessMode, ByteT>::~basic_mmap()
{
    conditional_sync();
    unmap();
}

template<access_mode AccessMode, typename ByteT>
basic_mmap<AccessMode, ByteT>::basic_mmap(basic_mmap&& other)
    : data_(std::move(other.data_))
    , length_(std::move(other.length_))
    , mapped_length_(std::move(other.mapped_length_))
    , file_handle_(std::move(other.file_handle_))
#ifdef _WIN32
    , file_mapping_handle_(std::move(other.file_mapping_handle_))
#endif
    , is_handle_internal_(std::move(other.is_handle_internal_))
{
    other.data_ = nullptr;
    other.length_ = other.mapped_length_ = 0;
    other.file_handle_ = invalid_handle;
#ifdef _WIN32
    other.file_mapping_handle_ = invalid_handle;
#endif
}

template<access_mode AccessMode, typename ByteT>
basic_mmap<AccessMode, ByteT>&
basic_mmap<AccessMode, ByteT>::operator=(basic_mmap&& other)
{
    if(this != &other)
    {
        // First the existing mapping needs to be removed.
        unmap();
        data_ = std::move(other.data_);
        length_ = std::move(other.length_);
        mapped_length_ = std::move(other.mapped_length_);
        file_handle_ = std::move(other.file_handle_);
#ifdef _WIN32
        file_mapping_handle_ = std::move(other.file_mapping_handle_);
#endif
        is_handle_internal_ = std::move(other.is_handle_internal_);

        // The moved from basic_mmap's fields need to be reset, because
        // otherwise other's destructor will unmap the same mapping that was
        // just moved into this.
        other.data_ = nullptr;
        other.length_ = other.mapped_length_ = 0;
        other.file_handle_ = invalid_handle;
#ifdef _WIN32
        other.file_mapping_handle_ = invalid_handle;
#endif
        other.is_handle_internal_ = false;
    }
    return *this;
}

template<access_mode AccessMode, typename ByteT>
typename basic_mmap<AccessMode, ByteT>::handle_type
basic_mmap<AccessMode, ByteT>::mapping_handle() const noexcept
{
#ifdef _WIN32
    return file_mapping_handle_;
#else
    return file_handle_;
#endif
}

template<access_mode AccessMode, typename ByteT>
template<typename String>
void basic_mmap<AccessMode, ByteT>::map(const String& path, const size_type offset,
        const size_type length, std::error_code& error)
{
    error.clear();
    if(detail::empty(path))
    {
        error = std::make_error_code(std::errc::invalid_argument);
        return;
    }
    const auto handle = detail::open_file(path, AccessMode, error);
    if(error)
    {
        return;
    }

    map(handle, offset, length, error);
    // This MUST be after the call to map, as that sets this to true.
    if(!error)
    {
        is_handle_internal_ = true;
    }
}

template<access_mode AccessMode, typename ByteT>
void basic_mmap<AccessMode, ByteT>::map(const handle_type handle,
        const size_type offset, const size_type length, std::error_code& error)
{
    error.clear();
    if(handle == invalid_handle)
    {
        error = std::make_error_code(std::errc::bad_file_descriptor);
        return;
    }

    const auto file_size = detail::query_file_size(handle, error);
    if(error)
    {
        return;
    }

    if(offset + length > file_size)
    {
        error = std::make_error_code(std::errc::invalid_argument);
        return;
    }

    const auto ctx = detail::memory_map(handle, offset,
            length == map_entire_file ? (file_size - offset) : length,
            AccessMode, error);
    if(!error)
    {
        // We must unmap the previous mapping that may have existed prior to this call.
        // Note that this must only be invoked after a new mapping has been created in
        // order to provide the strong guarantee that, should the new mapping fail, the
        // `map` function leaves this instance in a state as though the function had
        // never been invoked.
        unmap();
        file_handle_ = handle;
        is_handle_internal_ = false;
        data_ = reinterpret_cast<pointer>(ctx.data);
        length_ = ctx.length;
        mapped_length_ = ctx.mapped_length;
#ifdef _WIN32
        file_mapping_handle_ = ctx.file_mapping_handle;
#endif
    }
}

template<access_mode AccessMode, typename ByteT>
template<access_mode A>
typename std::enable_if<A == access_mode::write, void>::type
basic_mmap<AccessMode, ByteT>::sync(std::error_code& error)
{
    error.clear();
    if(!is_open())
    {
        error = std::make_error_code(std::errc::bad_file_descriptor);
        return;
    }

    if(data())
    {
#ifdef _WIN32
        if(::FlushViewOfFile(get_mapping_start(), mapped_length_) == 0
           || ::FlushFileBuffers(file_handle_) == 0)
#else // POSIX
        if(::msync(get_mapping_start(), mapped_length_, MS_SYNC) != 0)
#endif
        {
            error = detail::last_error();
            return;
        }
    }
#ifdef _WIN32
    if(::FlushFileBuffers(file_handle_) == 0)
    {
        error = detail::last_error();
    }
#endif
}

template<access_mode AccessMode, typename ByteT>
void basic_mmap<AccessMode, ByteT>::unmap()
{
    if(!is_open()) { return; }
    // TODO do we care about errors here?
#ifdef _WIN32
    if(is_mapped())
    {
        ::UnmapViewOfFile(get_mapping_start());
        ::CloseHandle(file_mapping_handle_);
    }
#else // POSIX
    if(data_) { ::munmap(const_cast<pointer>(get_mapping_start()), mapped_length_); }
#endif

    // If `file_handle_` was obtained by our opening it (when map is called with
    // a path, rather than an existing file handle), we need to close it,
    // otherwise it must not be closed as it may still be used outside this
    // instance.
    if(is_handle_internal_)
    {
#ifdef _WIN32
        ::CloseHandle(file_handle_);
#else // POSIX
        ::close(file_handle_);
#endif
    }

    // Reset fields to their default values.
    data_ = nullptr;
    length_ = mapped_length_ = 0;
    file_handle_ = invalid_handle;
#ifdef _WIN32
    file_mapping_handle_ = invalid_handle;
#endif
}

template<access_mode AccessMode, typename ByteT>
bool basic_mmap<AccessMode, ByteT>::is_mapped() const noexcept
{
#ifdef _WIN32
    return file_mapping_handle_ != invalid_handle;
#else // POSIX
    return is_open();
#endif
}

template<access_mode AccessMode, typename ByteT>
void basic_mmap<AccessMode, ByteT>::swap(basic_mmap& other)
{
    if(this != &other)
    {
        using std::swap;
        swap(data_, other.data_);
        swap(file_handle_, other.file_handle_);
#ifdef _WIN32
        swap(file_mapping_handle_, other.file_mapping_handle_);
#endif
        swap(length_, other.length_);
        swap(mapped_length_, other.mapped_length_);
        swap(is_handle_internal_, other.is_handle_internal_);
    }
}

template<access_mode AccessMode, typename ByteT>
template<access_mode A>
typename std::enable_if<A == access_mode::write, void>::type
basic_mmap<AccessMode, ByteT>::conditional_sync()
{
    // This is invoked from the destructor, so not much we can do about
    // failures here.
    std::error_code ec;
    sync(ec);
}

template<access_mode AccessMode, typename ByteT>
template<access_mode A>
typename std::enable_if<A == access_mode::read, void>::type
basic_mmap<AccessMode, ByteT>::conditional_sync()
{
    // noop
}

template<access_mode AccessMode, typename ByteT>
bool operator==(const basic_mmap<AccessMode, ByteT>& a,
        const basic_mmap<AccessMode, ByteT>& b)
{
    return a.data() == b.data()
        && a.size() == b.size();
}

template<access_mode AccessMode, typename ByteT>
bool operator!=(const basic_mmap<AccessMode, ByteT>& a,
        const basic_mmap<AccessMode, ByteT>& b)
{
    return !(a == b);
}

template<access_mode AccessMode, typename ByteT>
bool operator<(const basic_mmap<AccessMode, ByteT>& a,
        const basic_mmap<AccessMode, ByteT>& b)
{
    if(a.data() == b.data()) { return a.size() < b.size(); }
    return a.data() < b.data();
}

template<access_mode AccessMode, typename ByteT>
bool operator<=(const basic_mmap<AccessMode, ByteT>& a,
        const basic_mmap<AccessMode, ByteT>& b)
{
    return !(a > b);
}

template<access_mode AccessMode, typename ByteT>
bool operator>(const basic_mmap<AccessMode, ByteT>& a,
        const basic_mmap<AccessMode, ByteT>& b)
{
    if(a.data() == b.data()) { return a.size() > b.size(); }
    return a.data() > b.data();
}

template<access_mode AccessMode, typename ByteT>
bool operator>=(const basic_mmap<AccessMode, ByteT>& a,
        const basic_mmap<AccessMode, ByteT>& b)
{
    return !(a < b);
}

} // namespace mio

#endif // MIO_BASIC_MMAP_IMPL

#endif // MIO_MMAP_HEADER
/* Copyright 2017 https://github.com/mandreyel
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this
 * software and associated documentation files (the "Software"), to deal in the Software
 * without restriction, including without limitation the rights to use, copy, modify,
 * merge, publish, distribute, sublicense, and/or sell copies of the Software, and to
 * permit persons to whom the Software is furnished to do so, subject to the following
 * conditions:
 *
 * The above copyright notice and this permission notice shall be included in all copies
 * or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A
 * PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT
 * HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF
 * CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE
 * OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

#ifndef MIO_PAGE_HEADER
#define MIO_PAGE_HEADER

#ifdef _WIN32
# include <windows.h>
#else
# include <unistd.h>
#endif

namespace mio {

/**
 * This is used by `basic_mmap` to determine whether to create a read-only or
 * a read-write memory mapping.
 */
enum class access_mode
{
    read,
    write
};

/**
 * Determines the operating system's page allocation granularity.
 *
 * On the first call to this function, it invokes the operating system specific syscall
 * to determine the page size, caches the value, and returns it. Any subsequent call to
 * this function serves the cached value, so no further syscalls are made.
 */
inline size_t page_size()
{
    static const size_t page_size = []
    {
#ifdef _WIN32
        SYSTEM_INFO SystemInfo;
        GetSystemInfo(&SystemInfo);
        return SystemInfo.dwAllocationGranularity;
#else
        return sysconf(_SC_PAGE_SIZE);
#endif
    }();
    return page_size;
}

/**
 * Alligns `offset` to the operating's system page size such that it subtracts the
 * difference until the nearest page boundary before `offset`, or does nothing if
 * `offset` is already page aligned.
 */
inline size_t make_offset_page_aligned(size_t offset) noexcept
{
    const size_t page_size_ = page_size();
    // Use integer division to round down to the nearest page alignment.
    return offset / page_size_ * page_size_;
}

} // namespace mio

#endif // MIO_PAGE_HEADER
/* Copyright 2017 https://github.com/mandreyel
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this
 * software and associated documentation files (the "Software"), to deal in the Software
 * without restriction, including without limitation the rights to use, copy, modify,
 * merge, publish, distribute, sublicense, and/or sell copies of the Software, and to
 * permit persons to whom the Software is furnished to do so, subject to the following
 * conditions:
 *
 * The above copyright notice and this permission notice shall be included in all copies
 * or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED,
 * INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A
 * PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT
 * HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF
 * CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE
 * OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 */

#ifndef MIO_SHARED_MMAP_HEADER
#define MIO_SHARED_MMAP_HEADER

// #include "mio/mmap.hpp"

// std::error_code
// std::shared_ptr

namespace mio {

/**
 * Exposes (nearly) the same interface as `basic_mmap`, but endowes it with
 * `std::shared_ptr` semantics.
 *
 * This is not the default behaviour of `basic_mmap` to avoid allocating on the heap if
 * shared semantics are not required.
 */
template<
    access_mode AccessMode,
    typename ByteT
> class basic_shared_mmap
{
    using impl_type = basic_mmap<AccessMode, ByteT>;
    std::shared_ptr<impl_type> pimpl_;

public:
    using value_type = typename impl_type::value_type;
    using size_type = typename impl_type::size_type;
    using reference = typename impl_type::reference;
    using const_reference = typename impl_type::const_reference;
    using pointer = typename impl_type::pointer;
    using const_pointer = typename impl_type::const_pointer;
    using difference_type = typename impl_type::difference_type;
    using iterator = typename impl_type::iterator;
    using const_iterator = typename impl_type::const_iterator;
    using reverse_iterator = typename impl_type::reverse_iterator;
    using const_reverse_iterator = typename impl_type::const_reverse_iterator;
    using iterator_category = typename impl_type::iterator_category;
    using handle_type = typename impl_type::handle_type;
    using mmap_type = impl_type;

    basic_shared_mmap() = default;
    basic_shared_mmap(const basic_shared_mmap&) = default;
    basic_shared_mmap& operator=(const basic_shared_mmap&) = default;
    basic_shared_mmap(basic_shared_mmap&&) = default;
    basic_shared_mmap& operator=(basic_shared_mmap&&) = default;

    /** Takes ownership of an existing mmap object. */
    basic_shared_mmap(mmap_type&& mmap)
        : pimpl_(std::make_shared<mmap_type>(std::move(mmap)))
    {}

    /** Takes ownership of an existing mmap object. */
    basic_shared_mmap& operator=(mmap_type&& mmap)
    {
        pimpl_ = std::make_shared<mmap_type>(std::move(mmap));
        return *this;
    }

    /** Initializes this object with an already established shared mmap. */
    basic_shared_mmap(std::shared_ptr<mmap_type> mmap) : pimpl_(std::move(mmap)) {}

    /** Initializes this object with an already established shared mmap. */
    basic_shared_mmap& operator=(std::shared_ptr<mmap_type> mmap)
    {
        pimpl_ = std::move(mmap);
        return *this;
    }

#ifdef __cpp_exceptions
    /**
     * The same as invoking the `map` function, except any error that may occur
     * while establishing the mapping is wrapped in a `std::system_error` and is
     * thrown.
     */
    template<typename String>
    basic_shared_mmap(const String& path, const size_type offset = 0, const size_type length = map_entire_file)
    {
        std::error_code error;
        map(path, offset, length, error);
        if(error) { throw std::system_error(error); }
    }

    /**
     * The same as invoking the `map` function, except any error that may occur
     * while establishing the mapping is wrapped in a `std::system_error` and is
     * thrown.
     */
    basic_shared_mmap(const handle_type handle, const size_type offset = 0, const size_type length = map_entire_file)
    {
        std::error_code error;
        map(handle, offset, length, error);
        if(error) { throw std::system_error(error); }
    }
#endif // __cpp_exceptions

    /**
     * If this is a read-write mapping and the last reference to the mapping,
     * the destructor invokes sync. Regardless of the access mode, unmap is
     * invoked as a final step.
     */
    ~basic_shared_mmap() = default;

    /** Returns the underlying `std::shared_ptr` instance that holds the mmap. */
    std::shared_ptr<mmap_type> get_shared_ptr() { return pimpl_; }

    /**
     * On UNIX systems 'file_handle' and 'mapping_handle' are the same. On Windows,
     * however, a mapped region of a file gets its own handle, which is returned by
     * 'mapping_handle'.
     */
    handle_type file_handle() const noexcept
    {
        return pimpl_ ? pimpl_->file_handle() : invalid_handle;
    }

    handle_type mapping_handle() const noexcept
    {
        return pimpl_ ? pimpl_->mapping_handle() : invalid_handle;
    }

    /** Returns whether a valid memory mapping has been created. */
    bool is_open() const noexcept { return pimpl_ && pimpl_->is_open(); }

    /**
     * Returns true if no mapping was established, that is, conceptually the
     * same as though the length that was mapped was 0. This function is
     * provided so that this class has Container semantics.
     */
    bool empty() const noexcept { return !pimpl_ || pimpl_->empty(); }

    /**
     * `size` and `length` both return the logical length, i.e. the number of bytes
     * user requested to be mapped, while `mapped_length` returns the actual number of
     * bytes that were mapped which is a multiple of the underlying operating system's
     * page allocation granularity.
     */
    size_type size() const noexcept { return pimpl_ ? pimpl_->length() : 0; }
    size_type length() const noexcept { return pimpl_ ? pimpl_->length() : 0; }
    size_type mapped_length() const noexcept
    {
        return pimpl_ ? pimpl_->mapped_length() : 0;
    }

    /**
     * Returns a pointer to the first requested byte, or `nullptr` if no memory mapping
     * exists.
     */
    template<
        access_mode A = AccessMode,
        typename = typename std::enable_if<A == access_mode::write>::type
    > pointer data() noexcept { return pimpl_->data(); }
    const_pointer data() const noexcept { return pimpl_ ? pimpl_->data() : nullptr; }

    /**
     * Returns an iterator to the first requested byte, if a valid memory mapping
     * exists, otherwise this function call is undefined behaviour.
     */
    iterator begin() noexcept { return pimpl_->begin(); }
    const_iterator begin() const noexcept { return pimpl_->begin(); }
    const_iterator cbegin() const noexcept { return pimpl_->cbegin(); }

    /**
     * Returns an iterator one past the last requested byte, if a valid memory mapping
     * exists, otherwise this function call is undefined behaviour.
     */
    template<
        access_mode A = AccessMode,
        typename = typename std::enable_if<A == access_mode::write>::type
    > iterator end() noexcept { return pimpl_->end(); }
    const_iterator end() const noexcept { return pimpl_->end(); }
    const_iterator cend() const noexcept { return pimpl_->cend(); }

    /**
     * Returns a reverse iterator to the last memory mapped byte, if a valid
     * memory mapping exists, otherwise this function call is undefined
     * behaviour.
     */
    template<
        access_mode A = AccessMode,
        typename = typename std::enable_if<A == access_mode::write>::type
    > reverse_iterator rbegin() noexcept { return pimpl_->rbegin(); }
    const_reverse_iterator rbegin() const noexcept { return pimpl_->rbegin(); }
    const_reverse_iterator crbegin() const noexcept { return pimpl_->crbegin(); }

    /**
     * Returns a reverse iterator past the first mapped byte, if a valid memory
     * mapping exists, otherwise this function call is undefined behaviour.
     */
    template<
        access_mode A = AccessMode,
        typename = typename std::enable_if<A == access_mode::write>::type
    > reverse_iterator rend() noexcept { return pimpl_->rend(); }
    const_reverse_iterator rend() const noexcept { return pimpl_->rend(); }
    const_reverse_iterator crend() const noexcept { return pimpl_->crend(); }

    /**
     * Returns a reference to the `i`th byte from the first requested byte (as returned
     * by `data`). If this is invoked when no valid memory mapping has been created
     * prior to this call, undefined behaviour ensues.
     */
    reference operator[](const size_type i) noexcept { return (*pimpl_)[i]; }
    const_reference operator[](const size_type i) const noexcept { return (*pimpl_)[i]; }

    /**
     * Establishes a memory mapping with AccessMode. If the mapping is unsuccesful, the
     * reason is reported via `error` and the object remains in a state as if this
     * function hadn't been called.
     *
     * `path`, which must be a path to an existing file, is used to retrieve a file
     * handle (which is closed when the object destructs or `unmap` is called), which is
     * then used to memory map the requested region. Upon failure, `error` is set to
     * indicate the reason and the object remains in an unmapped state.
     *
     * `offset` is the number of bytes, relative to the start of the file, where the
     * mapping should begin. When specifying it, there is no need to worry about
     * providing a value that is aligned with the operating system's page allocation
     * granularity. This is adjusted by the implementation such that the first requested
     * byte (as returned by `data` or `begin`), so long as `offset` is valid, will be at
     * `offset` from the start of the file.
     *
     * `length` is the number of bytes to map. It may be `map_entire_file`, in which
     * case a mapping of the entire file is created.
     */
    template<typename String>
    void map(const String& path, const size_type offset,
        const size_type length, std::error_code& error)
    {
        map_impl(path, offset, length, error);
    }

    /**
     * Establishes a memory mapping with AccessMode. If the mapping is unsuccesful, the
     * reason is reported via `error` and the object remains in a state as if this
     * function hadn't been called.
     *
     * `path`, which must be a path to an existing file, is used to retrieve a file
     * handle (which is closed when the object destructs or `unmap` is called), which is
     * then used to memory map the requested region. Upon failure, `error` is set to
     * indicate the reason and the object remains in an unmapped state.
     *
     * The entire file is mapped.
     */
    template<typename String>
    void map(const String& path, std::error_code& error)
    {
        map_impl(path, 0, map_entire_file, error);
    }

    /**
     * Establishes a memory mapping with AccessMode. If the mapping is unsuccesful, the
     * reason is reported via `error` and the object remains in a state as if this
     * function hadn't been called.
     *
     * `handle`, which must be a valid file handle, which is used to memory map the
     * requested region. Upon failure, `error` is set to indicate the reason and the
     * object remains in an unmapped state.
     *
     * `offset` is the number of bytes, relative to the start of the file, where the
     * mapping should begin. When specifying it, there is no need to worry about
     * providing a value that is aligned with the operating system's page allocation
     * granularity. This is adjusted by the implementation such that the first requested
     * byte (as returned by `data` or `begin`), so long as `offset` is valid, will be at
     * `offset` from the start of the file.
     *
     * `length` is the number of bytes to map. It may be `map_entire_file`, in which
     * case a mapping of the entire file is created.
     */
    void map(const handle_type handle, const size_type offset,
        const size_type length, std::error_code& error)
    {
        map_impl(handle, offset, length, error);
    }

    /**
     * Establishes a memory mapping with AccessMode. If the mapping is unsuccesful, the
     * reason is reported via `error` and the object remains in a state as if this
     * function hadn't been called.
     *
     * `handle`, which must be a valid file handle, which is used to memory map the
     * requested region. Upon failure, `error` is set to indicate the reason and the
     * object remains in an unmapped state.
     *
     * The entire file is mapped.
     */
    void map(const handle_type handle, std::error_code& error)
    {
        map_impl(handle, 0, map_entire_file, error);
    }

    /**
     * If a valid memory mapping has been created prior to this call, this call
     * instructs the kernel to unmap the memory region and disassociate this object
     * from the file.
     *
     * The file handle associated with the file that is mapped is only closed if the
     * mapping was created using a file path. If, on the other hand, an existing
     * file handle was used to create the mapping, the file handle is not closed.
     */
    void unmap() { if(pimpl_) pimpl_->unmap(); }

    void swap(basic_shared_mmap& other) { pimpl_.swap(other.pimpl_); }

    /** Flushes the memory mapped page to disk. Errors are reported via `error`. */
    template<
        access_mode A = AccessMode,
        typename = typename std::enable_if<A == access_mode::write>::type
    > void sync(std::error_code& error) { if(pimpl_) pimpl_->sync(error); }

    /** All operators compare the underlying `basic_mmap`'s addresses. */

    friend bool operator==(const basic_shared_mmap& a, const basic_shared_mmap& b)
    {
        return a.pimpl_ == b.pimpl_;
    }

    friend bool operator!=(const basic_shared_mmap& a, const basic_shared_mmap& b)
    {
        return !(a == b);
    }

    friend bool operator<(const basic_shared_mmap& a, const basic_shared_mmap& b)
    {
        return a.pimpl_ < b.pimpl_;
    }

    friend bool operator<=(const basic_shared_mmap& a, const basic_shared_mmap& b)
    {
        return a.pimpl_ <= b.pimpl_;
    }

    friend bool operator>(const basic_shared_mmap& a, const basic_shared_mmap& b)
    {
        return a.pimpl_ > b.pimpl_;
    }

    friend bool operator>=(const basic_shared_mmap& a, const basic_shared_mmap& b)
    {
        return a.pimpl_ >= b.pimpl_;
    }

private:
    template<typename MappingToken>
    void map_impl(const MappingToken& token, const size_type offset,
        const size_type length, std::error_code& error)
    {
        if(!pimpl_)
        {
            mmap_type mmap = make_mmap<mmap_type>(token, offset, length, error);
            if(error) { return; }
            pimpl_ = std::make_shared<mmap_type>(std::move(mmap));
        }
        else
        {
            pimpl_->map(token, offset, length, error);
        }
    }
};

/**
 * This is the basis for all read-only mmap objects and should be preferred over
 * directly using basic_shared_mmap.
 */
template<typename ByteT>
using basic_shared_mmap_source = basic_shared_mmap<access_mode::read, ByteT>;

/**
 * This is the basis for all read-write mmap objects and should be preferred over
 * directly using basic_shared_mmap.
 */
template<typename ByteT>
using basic_shared_mmap_sink = basic_shared_mmap<access_mode::write, ByteT>;

/**
 * These aliases cover the most common use cases, both representing a raw byte stream
 * (either with a char or an unsigned char/uint8_t).
 */
using shared_mmap_source = basic_shared_mmap_source<char>;
using shared_ummap_source = basic_shared_mmap_source<unsigned char>;

using shared_mmap_sink = basic_shared_mmap_sink<char>;
using shared_ummap_sink = basic_shared_mmap_sink<unsigned char>;

} // namespace mio

#endif // MIO_SHARED_MMAP_HEADER

#endif

namespace csv {
    namespace internals {
        namespace speculative {
        struct SpeculativeParseDiagnostics {
            size_t chunks = 0;
            size_t ambiguous_chunks = 0;
            size_t probability_model_chunks = 0;
            size_t record_size_heuristic_chunks = 0;
            size_t assumed_quoted_chunks = 0;
            size_t assumed_unquoted_chunks = 0;
            size_t validation_repairs = 0;

            void merge(const SpeculativeParseDiagnostics& other) noexcept {
                this->chunks += other.chunks;
                this->ambiguous_chunks += other.ambiguous_chunks;
                this->probability_model_chunks += other.probability_model_chunks;
                this->record_size_heuristic_chunks += other.record_size_heuristic_chunks;
                this->assumed_quoted_chunks += other.assumed_quoted_chunks;
                this->assumed_unquoted_chunks += other.assumed_unquoted_chunks;
                this->validation_repairs += other.validation_repairs;
            }
        };
        }

        using SpeculativeParseDiagnostics = speculative::SpeculativeParseDiagnostics;
    }
}

#if CSV_ENABLE_THREADS
#include <condition_variable>
#include <thread>
#endif

namespace csv {
    namespace internals {
        namespace parallel {

        class IndexedTaskPool {
        public:
            explicit IndexedTaskPool(size_t worker_count)
#if CSV_ENABLE_THREADS
                : worker_count_(worker_count)
#endif
            {
                this->start_workers(worker_count);
            }

            IndexedTaskPool(const IndexedTaskPool&) = delete;
            IndexedTaskPool& operator=(const IndexedTaskPool&) = delete;

            ~IndexedTaskPool() {
                this->stop_workers();
            }

            size_t worker_count() const noexcept {
#if CSV_ENABLE_THREADS
                return this->worker_count_;
#else
                return 0;
#endif
            }

            template<typename Fn>
            void parallel_for(size_t task_count, Fn&& fn) {
                if (task_count == 0) {
                    return;
                }

#if CSV_ENABLE_THREADS
                if (this->workers_.empty()) {
                    this->run_serial(task_count, std::forward<Fn>(fn));
                    return;
                }

                run_generation(task_count, std::forward<Fn>(fn), [] {});
#else
                this->run_serial(task_count, std::forward<Fn>(fn));
#endif
            }

#if CSV_ENABLE_THREADS
            // Publish completion under the pool mutex. Only the coordinator
            // touches the validator, and it never holds the lock during repair
            // or queue handoff. Out-of-order results wait in their own slots.
            template<class Fn, class Release>
            void parallel_for_ordered(size_t count, Fn&& fn, Release&& release) {
                if (count == 0) return;
                if (workers_.empty()) {
                    run_serial(count, std::forward<Fn>(fn));
                    for (size_t i = 0; i < count; ++i) release(i);
                    return;
                }

                std::vector<unsigned char> ready(count);
                size_t next = 0;
                run_generation(count, [&](size_t worker, size_t index) {
                    fn(worker, index);
                    std::lock_guard<std::mutex> lock(mutex_);
                    ready[index] = 1;
                    if (index == next) task_done_.notify_one();
                }, [&] {
                    std::unique_lock<std::mutex> lock(mutex_);
                    while (next < count) {
                        task_done_.wait(lock, [&] { return ready[next] || task_exception_; });
                        if (task_exception_) break;
                        const size_t begin = next;
                        while (next < count && ready[next]) ++next;
                        const size_t end = next;
                        lock.unlock();
                        for (size_t i = begin; i < end; ++i) release(i);
                        lock.lock();
                    }
                });
            }
#endif

        private:
#if CSV_ENABLE_THREADS
            void record_failure() {
                if (!task_exception_) {
                    task_exception_ = std::current_exception();
                    next_task_.store(task_count_);
                    task_done_.notify_one();
                }
            }

            template<class Fn, class Drain>
            void run_generation(size_t task_count, Fn&& fn, Drain&& drain) {
                std::exception_ptr captured_exception;
                {
                    std::unique_lock<std::mutex> lock(this->mutex_);
                    this->current_task_ = std::forward<Fn>(fn);
                    this->task_exception_ = nullptr;
                    this->next_task_.store(0);
                    this->task_count_ = task_count;
                    this->active_workers_ = this->workers_.size();
                    ++this->generation_;
                }

                this->task_ready_.notify_all();

                // Never unwind past the worker captures until this generation
                // has drained, even when ordered validation throws.
                CSV_TRY { drain(); }
                CSV_CATCH((...), {
                    std::lock_guard<std::mutex> lock(this->mutex_);
                    this->record_failure();
                })

                {
                    std::unique_lock<std::mutex> lock(this->mutex_);
                    this->task_done_.wait(lock, [this]() {
                        return this->completed_generation_ == this->generation_;
                    });

                    captured_exception = this->task_exception_;
                    this->current_task_ = std::function<void(size_t, size_t)>();
                    this->task_exception_ = nullptr;
                }

#if CSV_EXCEPTIONS_ENABLED
                if (captured_exception) {
                    std::rethrow_exception(captured_exception);
                }
#endif
            }
#endif

            template<typename Fn>
            void run_serial(size_t task_count, Fn&& fn) {
                for (size_t task_index = 0; task_index < task_count; ++task_index) {
                    fn(0, task_index);
                }
            }

#if CSV_ENABLE_THREADS
            size_t worker_count_ = 0;

            void start_workers(size_t worker_count) {
                if (worker_count <= 1) {
                    return;
                }

                this->workers_.reserve(worker_count);
                for (size_t worker_index = 0; worker_index < worker_count; ++worker_index) {
                    this->workers_.push_back(std::thread(&IndexedTaskPool::worker_loop, this, worker_index));
                }
            }

            void stop_workers() {
                {
                    std::lock_guard<std::mutex> lock(this->mutex_);
                    this->stop_ = true;
                    ++this->generation_;
                }

                this->task_ready_.notify_all();
                for (size_t i = 0; i < this->workers_.size(); ++i) {
                    if (this->workers_[i].joinable()) {
                        this->workers_[i].join();
                    }
                }
            }

            void worker_loop(size_t worker_index) {
                size_t seen_generation = 0;

                for (;;) {
                    {
                        std::unique_lock<std::mutex> lock(this->mutex_);
                        this->task_ready_.wait(lock, [this, &seen_generation]() {
                            return this->stop_ || this->generation_ != seen_generation;
                        });

                        if (this->stop_) {
                            return;
                        }

                        seen_generation = this->generation_;
                    }

                    for (;;) {
                        const size_t task_index = this->next_task_.fetch_add(1);
                        if (task_index >= this->task_count_) {
                            break;
                        }

                        CSV_TRY {
                            this->current_task_(worker_index, task_index);
                        }
                        CSV_CATCH((...), {
                            std::lock_guard<std::mutex> lock(this->mutex_);
                            this->record_failure();
                            break;
                        })
                    }

                    {
                        std::lock_guard<std::mutex> lock(this->mutex_);
                        if (--this->active_workers_ == 0) {
                            this->completed_generation_ = seen_generation;
                            this->task_done_.notify_one();
                        }
                    }
                }
            }

            std::vector<std::thread> workers_;
            std::mutex mutex_;
            std::condition_variable task_ready_;
            std::condition_variable task_done_;
            std::function<void(size_t, size_t)> current_task_;
            std::exception_ptr task_exception_ = nullptr;
            std::atomic<size_t> next_task_{0};
            size_t task_count_ = 0;
            size_t active_workers_ = 0;
            size_t generation_ = 0;
            size_t completed_generation_ = 0;
            bool stop_ = false;
#else
            void start_workers(size_t) {}
            void stop_workers() {}
#endif
        };

        }
    }
}

#if CSV_ENABLE_THREADS || defined(CSV_ENABLE_SPECULATIVE_SCAN)

namespace csv {
    namespace internals {
        namespace speculative {
        CSV_INLINE_VARIABLE constexpr size_t CSV_SPECULATIVE_PREFIX_SIZE = 64 * 1024;

        struct PrefixScanResult {
            ParserDFAState ending_state;
            size_t records_seen = 0;
            size_t first_record_end = (std::numeric_limits<size_t>::max)();
            size_t total_states = 0;
            size_t unquoted_states = 0;
            size_t max_record_length = 0;
            size_t quoted_fields = 0;
            size_t first_quote_open = (std::numeric_limits<size_t>::max)();
            size_t first_quote_close = (std::numeric_limits<size_t>::max)();
            long double log_other_start_valid_probability = 0;
        };

        struct ChunkSpeculation {
            size_t sequence_number = 0;
            size_t offset = 0;
            size_t length = 0;
            size_t prefix_length = 0;
            ParserDFAState assumed_start_state;
            PrefixScanResult outside_scan;
            PrefixScanResult inside_scan;
            bool ambiguous = false;
            bool used_probability_model = false;
            bool used_record_size_heuristic = false;
            long double quoted_start_odds = 0;
        };

        inline void observe_speculation(
            SpeculativeParseDiagnostics& diagnostics,
            const ChunkSpeculation& speculation
        ) noexcept {
            diagnostics.chunks++;
            if (speculation.ambiguous) {
                diagnostics.ambiguous_chunks++;
            }
            if (speculation.used_probability_model) {
                diagnostics.probability_model_chunks++;
            }
            if (speculation.used_record_size_heuristic) {
                diagnostics.record_size_heuristic_chunks++;
            }
            if (speculation.assumed_start_state.quote_escape) {
                diagnostics.assumed_quoted_chunks++;
            }
            else {
                diagnostics.assumed_unquoted_chunks++;
            }
        }

        class SpeculativeScanner {
        public:
            explicit SpeculativeScanner(
                const ParseFlagMap& parse_flags,
                size_t prefix_bytes = CSV_SPECULATIVE_PREFIX_SIZE
            ) : parse_flags_(parse_flags), prefix_bytes_(prefix_bytes) {}

            ChunkSpeculation speculate(
                size_t sequence_number,
                size_t offset,
                csv::string_view chunk
            ) const {
                const size_t prefix_length = std::min(chunk.size(), this->prefix_bytes_);
                const csv::string_view prefix(chunk.data(), prefix_length);

                ChunkSpeculation result;
                result.sequence_number = sequence_number;
                result.offset = offset;
                result.length = chunk.size();
                result.prefix_length = prefix_length;
                this->scan_prefix(prefix, result.outside_scan, result.inside_scan);
                result.ambiguous = this->is_ambiguous(result.outside_scan, result.inside_scan);
                result.assumed_start_state = this->choose_start_state(result);
                return result;
            }

        private:
            CONSTEXPR_17 ParseFlags parse_flag(const char ch) const noexcept {
                return parse_flags_.data()[ch + CHAR_OFFSET];
            }

            static constexpr size_t missing_index() noexcept {
                return (std::numeric_limits<size_t>::max)();
            }

            struct PrefixCounterState {
                PrefixScanResult result;
                size_t record_start = 0;
                size_t quoted_start = missing_index();
                bool quoted_field_partial = false;
                long double separator_weight = 0;
            };

            void observe_quoted_span(
                PrefixCounterState& state,
                size_t field_length
            ) const noexcept {
                state.result.quoted_fields++;

                if (field_length == 0) {
                    return;
                }

                if (state.quoted_field_partial || field_length == 1) {
                    state.separator_weight += 1;
                }
                else {
                    state.separator_weight += 2;
                }
            }

            void finish_record(PrefixCounterState& state, size_t record_end) const noexcept {
                state.result.records_seen++;
                const size_t record_length = record_end - state.record_start;
                if (record_length > state.result.max_record_length) {
                    state.result.max_record_length = record_length;
                }
                state.record_start = record_end;
            }

            bool is_separator_or_record_end(ParseFlags flag) const noexcept {
                return flag == ParseFlags::DELIMITER
                    || flag == ParseFlags::CARRIAGE_RETURN
                    || flag == ParseFlags::NEWLINE;
            }

            bool quote_can_open(csv::string_view prefix, size_t pos) const noexcept {
                if (pos == 0) {
                    return true;
                }

                return this->is_separator_or_record_end(this->parse_flag(prefix[pos - 1]));
            }

            bool quote_can_close(csv::string_view prefix, size_t pos) const noexcept {
                if (pos + 1 >= prefix.size()) {
                    return true;
                }

                return this->is_separator_or_record_end(this->parse_flag(prefix[pos + 1]));
            }

            void start_quoted_span(PrefixCounterState& state, size_t pos, bool partial) const noexcept {
                state.quoted_start = pos;
                state.quoted_field_partial = partial;
            }

            void finish_quoted_span(PrefixCounterState& state, size_t pos) const noexcept {
                if (state.quoted_start == this->missing_index()) {
                    return;
                }

                this->observe_quoted_span(state, pos - state.quoted_start);
                state.quoted_start = this->missing_index();
                state.quoted_field_partial = false;
            }

            void finish_partial_quoted_span(PrefixCounterState& state, size_t prefix_size) const noexcept {
                if (state.quoted_start == this->missing_index()) {
                    return;
                }

                this->observe_quoted_span(state, prefix_size - state.quoted_start);
                state.quoted_start = this->missing_index();
                state.quoted_field_partial = false;
            }

            void finish_scan(
                PrefixCounterState& state,
                csv::string_view prefix,
                bool ending_state,
                long double log_separator_probability
            ) const noexcept {
                const size_t tail_length = prefix.size() - state.record_start;
                if (tail_length > state.result.max_record_length) {
                    state.result.max_record_length = tail_length;
                }
                state.result.ending_state = ParserDFAState(ending_state);
                state.result.log_other_start_valid_probability = state.separator_weight == 0
                    ? 0
                    : state.separator_weight * log_separator_probability;
            }

            // The speculative pass should be much cheaper than parsing. This
            // is a quote-parity scan: q-o / o-q pattern evidence usually
            // decides the starting state, and the probability model is left
            // for the rare ambiguous prefix.
            void scan_prefix(
                csv::string_view prefix,
                PrefixScanResult& outside_scan,
                PrefixScanResult& inside_scan
            ) const {
                using internals::ParseFlags;

                PrefixCounterState outside;
                PrefixCounterState inside;
                this->start_quoted_span(inside, 0, true);

                bool odd_quotes = false;
                size_t separators = 0;

                for (size_t pos = 0; pos < prefix.size();) {
                    const ParseFlags flag = this->parse_flag(prefix[pos]);
                    size_t width = 1;
                    if (flag == ParseFlags::CARRIAGE_RETURN
                        && pos + 1 < prefix.size()
                        && this->parse_flag(prefix[pos + 1]) == ParseFlags::NEWLINE) {
                        width = 2;
                    }

                    outside.result.total_states += width;
                    inside.result.total_states += width;
                    if (!odd_quotes) {
                        outside.result.unquoted_states += width;
                    }
                    else {
                        inside.result.unquoted_states += width;
                    }

                    if (flag == ParseFlags::DELIMITER || flag == ParseFlags::CARRIAGE_RETURN || flag == ParseFlags::NEWLINE) {
                        separators++;
                    }

                    if (flag == ParseFlags::QUOTE) {
                        if (outside.result.first_quote_open == this->missing_index()
                            && this->quote_can_open(prefix, pos)) {
                            outside.result.first_quote_open = pos;
                        }
                        if (inside.result.first_quote_close == this->missing_index()
                            && this->quote_can_close(prefix, pos)) {
                            inside.result.first_quote_close = pos;
                        }

                        if (odd_quotes) {
                            this->finish_quoted_span(outside, pos);
                            this->start_quoted_span(inside, pos + 1, false);
                        }
                        else {
                            this->start_quoted_span(outside, pos + 1, false);
                            this->finish_quoted_span(inside, pos);
                        }

                        odd_quotes = !odd_quotes;
                        pos++;
                        continue;
                    }

                    if (flag == ParseFlags::CARRIAGE_RETURN || flag == ParseFlags::NEWLINE) {
                        const size_t record_end = pos + width;
                        if (!odd_quotes) {
                            this->finish_record(outside, record_end);
                            if (outside.result.first_record_end == this->missing_index()) {
                                outside.result.first_record_end = record_end;
                            }
                        }
                        else {
                            this->finish_record(inside, record_end);
                            if (inside.result.first_record_end == this->missing_index()) {
                                inside.result.first_record_end = record_end;
                            }
                        }
                    }

                    pos += width;
                }

                const long double separator_probability = prefix.empty()
                    ? 0
                    : static_cast<long double>(separators) / static_cast<long double>(prefix.size());
                const long double log_separator_probability = separator_probability > 0
                    ? std::log(separator_probability)
                    : -std::numeric_limits<long double>::infinity();

                if (odd_quotes) {
                    this->finish_partial_quoted_span(outside, prefix.size());
                }
                else {
                    this->finish_partial_quoted_span(inside, prefix.size());
                }

                this->finish_scan(outside, prefix, odd_quotes, log_separator_probability);
                this->finish_scan(inside, prefix, !odd_quotes, log_separator_probability);
                outside_scan = outside.result;
                inside_scan = inside.result;
            }

            long double unquoted_ratio(const PrefixScanResult& scan) const noexcept {
                if (scan.total_states == 0) {
                    return scan.ending_state.quote_escape ? 0 : 1;
                }

                return static_cast<long double>(scan.unquoted_states)
                    / static_cast<long double>(scan.total_states);
            }

            long double quoted_odds_from_probability_model(
                const PrefixScanResult& outside_scan,
                const PrefixScanResult& inside_scan
            ) const noexcept {
                const long double log_k = inside_scan.log_other_start_valid_probability
                    - outside_scan.log_other_start_valid_probability;

                if (log_k > 64) {
                    return std::numeric_limits<long double>::infinity();
                }
                if (log_k < -64) {
                    return 0;
                }

                const long double k = std::exp(log_k);
                const long double u_u = this->unquoted_ratio(outside_scan);
                const long double u_q = this->unquoted_ratio(inside_scan);
                const long double a = u_q;
                const long double b = u_u - k * (1 - u_q);
                const long double c = -k * (1 - u_u);
                const long double epsilon = 1e-18L;

                if (std::fabs(a) < epsilon) {
                    if (std::fabs(b) < epsilon) {
                        return k > 1 ? std::numeric_limits<long double>::infinity() : 0;
                    }

                    const long double linear_root = -c / b;
                    return linear_root > 0 ? linear_root : 0;
                }

                const long double discriminant = b * b - 4 * a * c;
                if (discriminant < 0) {
                    return 1;
                }

                const long double root = (-b + std::sqrt(discriminant)) / (2 * a);
                return root > 0 ? root : 0;
            }

            int pattern_start_state(
                const PrefixScanResult& outside_scan,
                const PrefixScanResult& inside_scan
            ) const noexcept {
                const size_t outside_open = outside_scan.first_quote_open;
                const size_t inside_close = inside_scan.first_quote_close;
                const size_t missing = (std::numeric_limits<size_t>::max)();

                if (outside_open == missing && inside_close == missing) {
                    return -1;
                }

                if (outside_open < inside_close) {
                    return 0;
                }

                if (inside_close < outside_open) {
                    return 1;
                }

                return -1;
            }

            ParserDFAState choose_start_state(ChunkSpeculation& speculation) const noexcept {
                const PrefixScanResult& outside_scan = speculation.outside_scan;
                const PrefixScanResult& inside_scan = speculation.inside_scan;
                const int pattern_state = this->pattern_start_state(outside_scan, inside_scan);

                if (pattern_state == 0) {
                    return ParserDFAState(false);
                }

                if (pattern_state == 1) {
                    return ParserDFAState(true);
                }

                if (outside_scan.records_seen > 0 && inside_scan.records_seen == 0) {
                    return ParserDFAState(false);
                }

                if (inside_scan.records_seen > 0 && outside_scan.records_seen == 0) {
                    return ParserDFAState(true);
                }

                if (speculation.ambiguous) {
                    speculation.quoted_start_odds = this->quoted_odds_from_probability_model(
                        outside_scan,
                        inside_scan
                    );

                    if (speculation.quoted_start_odds > 1.000001L) {
                        speculation.used_probability_model = true;
                        return ParserDFAState(true);
                    }

                    if (speculation.quoted_start_odds < 0.999999L) {
                        speculation.used_probability_model = true;
                        return ParserDFAState(false);
                    }

                    speculation.used_record_size_heuristic = true;
                    return inside_scan.max_record_length < outside_scan.max_record_length
                        ? ParserDFAState(true)
                        : ParserDFAState(false);
                }

                return ParserDFAState(false);
            }

            bool is_ambiguous(
                const PrefixScanResult& outside_scan,
                const PrefixScanResult& inside_scan
            ) const noexcept {
                if (this->pattern_start_state(outside_scan, inside_scan) != -1) {
                    return false;
                }

                return (outside_scan.records_seen == inside_scan.records_seen)
                    || (outside_scan.records_seen > 0 && inside_scan.records_seen > 0);
            }

            ParseFlagMap parse_flags_;
            size_t prefix_bytes_;
        };
        }
    }
}

#endif

namespace csv {
    namespace internals {
        namespace speculative {
        struct CSVRowFragment {
            CSVRowFragment() = default;
            CSVRowFragment(
                csv::string_view bytes,
                std::shared_ptr<void> owner,
                ParserDFAState initial_state = ParserDFAState(),
                ParserDFAState ending_state = ParserDFAState(),
                size_t offset = 0
            ) : bytes(bytes),
                owner(std::move(owner)),
                initial_state(initial_state),
                ending_state(ending_state),
                offset(offset),
                present(true) {}

            bool empty() const noexcept {
                return !present;
            }

            csv::string_view bytes;
            std::shared_ptr<void> owner;
            ParserDFAState initial_state;
            ParserDFAState ending_state;
            size_t offset = 0;
            bool present = false;
        };

        inline CSVRowFragment concatenate_row_fragments(
            const CSVRowFragment& left,
            const CSVRowFragment& right
        ) {
            if (left.empty()) {
                return right;
            }

            if (right.empty()) {
                return left;
            }

            // A reader's slices share one window. Extend the view when the
            // fragments are adjacent so repairing a row doesn't duplicate input.
            if (left.owner && left.owner == right.owner
                && left.bytes.data() + left.bytes.size() == right.bytes.data()) {
                return CSVRowFragment(
                    csv::string_view(left.bytes.data(), left.bytes.size() + right.bytes.size()),
                    left.owner, left.initial_state, right.ending_state, left.offset
                );
            }

            auto bytes = std::make_shared<std::string>();
            bytes->reserve(left.bytes.size() + right.bytes.size());
            if (!left.bytes.empty()) {
                bytes->append(left.bytes.data(), left.bytes.size());
            }
            if (!right.bytes.empty()) {
                bytes->append(right.bytes.data(), right.bytes.size());
            }

            return CSVRowFragment(
                csv::string_view(*bytes),
                bytes,
                left.initial_state,
                right.ending_state,
                left.offset
            );
        }

        template<typename Payload>
        struct ParsedChunk {
            size_t sequence_number = 0;
            size_t offset = 0;
            csv::string_view chunk;
            std::shared_ptr<void> owner;
            bool starts_at_record_boundary = true;
            ParserChunkResult parse_result;
            CSVRowFragment prefix_fragment;
            Payload complete_rows;
            CSVRowFragment suffix_fragment;
        };

        using ParsedChunkRows = ParsedChunk<std::vector<CSVRow>>;

        // Keep both overloads visible when a module consumer instantiates
        // the split. Custom batches can advance a logical start index.
        template<class Payload>
        inline void discard_first_record(Payload& rows) {
            rows.discard_first_record();
        }

        template<class Row>
        inline void discard_first_record(std::vector<Row>& rows) {
            rows.erase(rows.begin());
        }

        template<typename Payload>
        inline ParsedChunk<Payload> split_parsed_chunk_rows(
            size_t sequence_number,
            csv::string_view chunk,
            std::shared_ptr<void> owner,
            const ParserChunkResult& parse_result,
            Payload parsed_rows,
            bool starts_at_record_boundary,
            size_t chunk_offset = 0
        ) {
            ParsedChunk<Payload> result;
            result.sequence_number = sequence_number;
            result.offset = chunk_offset;
            result.chunk = chunk;
            result.owner = owner;
            result.starts_at_record_boundary = starts_at_record_boundary;
            result.parse_result = parse_result;

            if (!starts_at_record_boundary && !parse_result.initial_state.pending_linefeed) {
                if (parse_result.first_row_raw_end == ParserChunkResult::no_row) {
                    result.prefix_fragment = CSVRowFragment(
                        chunk, owner, parse_result.initial_state, parse_result.ending_state, chunk_offset
                    );
                    return result;
                }

                // A zero-byte prefix can complete a blank record. Retain its
                // terminator so the repair scanner can distinguish it from EOF.
                const size_t prefix_length = std::max(size_t(1), parse_result.first_row_raw_end);
                result.prefix_fragment = CSVRowFragment(
                    chunk.substr(0, prefix_length),
                    owner,
                    parse_result.initial_state,
                    ParserDFAState(),
                    chunk_offset
                );
                discard_first_record(parsed_rows);
            }

            result.complete_rows = std::move(parsed_rows);
            if (parse_result.complete_prefix_length < chunk.size()) {
                result.suffix_fragment = CSVRowFragment(
                    chunk.substr(parse_result.complete_prefix_length),
                    owner,
                    ParserDFAState(),
                    parse_result.ending_state,
                    chunk_offset + parse_result.complete_prefix_length
                );
            }

            return result;
        }

        template<typename Payload = std::vector<CSVRow>, typename Parser>
        inline Payload materialize_row_fragment(
            Parser& parser,
            const CSVRowFragment& fragment
        ) {
            Payload rows;
            if (fragment.empty()) {
                return rows;
            }

            parser.parse_chunk(
                fragment.bytes,
                fragment.owner,
                rows,
                ParserChunkOptions(ParserDFAState(), fragment.offset)
            );
            parser.end_feed();
            return rows;
        }

        template<typename Payload, typename Parser>
        inline ParsedChunk<Payload> parse_and_split_chunk(
            Parser& parser,
            size_t sequence_number,
            csv::string_view bytes,
            const std::shared_ptr<void>& owner,
            const ParserChunkOptions& options,
            bool starts_at_record_boundary,
            size_t record_capacity = 0
        ) {
            Payload records;
            if (record_capacity && record_capacity <= records.max_size()) {
                records.reserve(record_capacity);
            }
            const ParserChunkResult result = parser.parse_chunk(bytes, owner, records, options);
            return split_parsed_chunk_rows(
                sequence_number, bytes, owner, result, std::move(records),
                starts_at_record_boundary, options.source_start
            );
        }

        template<typename Payload, typename Parser>
        inline ParsedChunk<Payload> repair_parsed_chunk_rows(
            Parser& parser,
            const ParsedChunk<Payload>& chunk,
            ParserDFAState corrected_initial_state
        ) {
            return parse_and_split_chunk<Payload>(
                parser,
                chunk.sequence_number,
                chunk.chunk,
                chunk.owner,
                ParserChunkOptions(corrected_initial_state, chunk.offset),
                chunk.starts_at_record_boundary
            );
        }

        template<bool EagerClassify = false>
        using ChunkParserCoreT = CSVParserCore<std::vector<CSVRow>, EagerClassify>;

        using ChunkParserCore = ChunkParserCoreT<false>;
        }
    }
}

#if CSV_ENABLE_THREADS || defined(CSV_ENABLE_SPECULATIVE_SCAN)

namespace csv {
    namespace internals {
        namespace speculative {
        template<
            typename RowSink,
            typename Parser = CSVParserCore<std::vector<CSVRow>>,
            typename Payload = std::vector<CSVRow>>
        class SpeculativeParseValidator {
        public:
            SpeculativeParseValidator(
                Parser& repair_parser,
                RowSink& output,
                ParserDFAState initial_state = ParserDFAState()
            ) : repair_parser_(repair_parser),
                output_(output),
                expected_start_state_(initial_state) {}

            ParserChunkResult validate_and_release(ParsedChunk<Payload>&& chunk) {
                if (!parser_dfa_state_equal(chunk.parse_result.initial_state, this->expected_start_state_)) {
                    chunk = repair_parsed_chunk_rows(
                        this->repair_parser_,
                        chunk,
                        this->expected_start_state_
                    );
                    this->repair_count_++;
                }

                const ParserChunkResult parse_result = chunk.parse_result;
                this->release(std::move(chunk));
                return parse_result;
            }

            void finish(bool flush_pending = true) {
                if (flush_pending) {
                    this->release_pending_suffix();
                }
            }

            size_t repair_count() const noexcept {
                return this->repair_count_;
            }

            ParserDFAState expected_start_state() const noexcept {
                return this->expected_start_state_;
            }

            bool has_pending_suffix() const noexcept {
                return !this->pending_suffix_.empty();
            }

            const CSVRowFragment& pending_suffix() const noexcept {
                return this->pending_suffix_;
            }

        private:
            void release(ParsedChunk<Payload>&& chunk) {
                if (!chunk.prefix_fragment.empty()) {
                    if (!this->pending_suffix_.empty()) {
                        this->pending_suffix_ = concatenate_row_fragments(
                            this->pending_suffix_,
                            chunk.prefix_fragment
                        );
                    }
                    else {
                        this->pending_suffix_ = chunk.prefix_fragment;
                    }

                    if (chunk.parse_result.complete_prefix_length == 0) {
                        this->expected_start_state_ = chunk.parse_result.ending_state;
                        return;
                    }

                    this->release_pending_suffix();
                }

                csv_append_rows(this->output_, std::move(chunk.complete_rows));

                this->pending_suffix_ = chunk.suffix_fragment;
                this->expected_start_state_ = chunk.parse_result.ending_state;
            }

            void release_pending_suffix() {
                if (this->pending_suffix_.empty()) {
                    return;
                }

                auto rows = materialize_row_fragment<Payload>(this->repair_parser_, this->pending_suffix_);
                csv_append_rows(this->output_, std::move(rows));

                this->pending_suffix_ = CSVRowFragment();
            }

            Parser& repair_parser_;
            RowSink& output_;
            ParserDFAState expected_start_state_;
            CSVRowFragment pending_suffix_;
            size_t repair_count_ = 0;
        };
        }
    }
}

#endif

#if CSV_ENABLE_THREADS

namespace csv {
    namespace internals {
        namespace parser {
        template<class Plan, class Record>
        class BoundChunkParser {
        public:
            BoundChunkParser(const ParseFlagMap& flags, const WhitespaceMap& whitespace, const Plan* plan)
                : scanner_(flags, whitespace), plan_(plan) {}

            ParserChunkResult parse_chunk(csv::string_view bytes, const std::shared_ptr<void>& owner,
                std::vector<Record>& output, const ParserChunkOptions& options) {
                output_ = &output;
                auto sink = row_sink();
                ResetSink reset{scanner_.output_policy()};
                const auto source = sink.views ? owner : std::shared_ptr<void>{};
                const auto* sentinels = scanner_.scalar_sentinels();
                if (!plan_->dense || !sentinels)
                    return scanner_.parse_chunk(bytes, source, sink, options);

                // A speculative slice may start inside a field. Establish
                // the first record boundary and keep it for validation.
                auto result = scanner_.parse_prefix(bytes, source, sink, options, 1, false);
                size_t offset = result.complete_prefix_length;
                if (!offset || offset == bytes.size()) return result;
                while (offset < bytes.size()) {
                    const size_t consumed = plan_->read_record(bytes.substr(offset), *sentinels,
                        scanner_.parse_flags(), source, row_);
                    if (!consumed) break;
                    row_.source_offset = options.source_start + offset;
                    output.push_back(std::move(row_));
                    offset += consumed;
                }
                // Prepare even an empty tail so end_feed never sees a stale
                // chunk. Validation uses offsets relative to the full slice.
                const auto tail = scanner_.parse_chunk(bytes.substr(offset), source, sink,
                    ParserChunkOptions({}, options.source_start + offset));
                result.complete_prefix_length = offset + tail.complete_prefix_length;
                result.ending_state = tail.ending_state;
                return result;
            }

            void release_chunk() noexcept {}

            void end_feed() {
                auto sink = row_sink();
                ResetSink reset{scanner_.output_policy()};
                scanner_.set_output(sink);
                scanner_.end_feed();
            }

        private:
            // The scanner outlives each stack-local sink. Drop its pointer
            // before the sink goes out of scope, including on exceptions.
            struct ResetSink {
                BoundOutput& output;
                ~ResetSink() { output.clear_output(); }
            };

            BoundRowSink row_sink() {
                return { plan_->columns, plan_->readers.data(), &row_, row_.backing(), this,
                    [](void* context) {
                        auto& parser = *static_cast<BoundChunkParser*>(context);
                        parser.plan_->begin(parser.row_);
                    },
                    [](void* context, size_t slot, csv::string_view text) {
                        auto& parser = *static_cast<BoundChunkParser*>(context);
                        parser.plan_->field(parser.row_, slot, text);
                    },
                    [](void* context, size_t width, csv::string_view raw, size_t source_offset) {
                        auto& parser = *static_cast<BoundChunkParser*>(context);
                        parser.row_.width = width;
                        parser.row_.source_offset = source_offset;
                        parser.row_.raw_length = raw.size();
                        parser.output_->push_back(std::move(parser.row_));
                    } };
            }

            BoundScanner scanner_;
            const Plan* plan_;
            Record row_;
            std::vector<Record>* output_ = nullptr;
        };
        }

        namespace speculative {
        struct SpeculativeParseChunk {
            size_t sequence_number = 0;
            size_t offset = 0;
            csv::string_view bytes;
            std::shared_ptr<void> owner;
            ChunkSpeculation speculation;
            bool starts_at_record_boundary = false;
        };

        struct ParallelCSVParseResult {
            size_t chunks_processed = 0;
            size_t repair_count = 0;
            size_t complete_prefix_length = 0;
            bool has_pending_suffix = false;
            ParserDFAState ending_state;
            SpeculativeParseDiagnostics diagnostics;
        };

        inline std::vector<SpeculativeParseChunk> make_speculative_parse_chunks(
            csv::string_view data,
            std::shared_ptr<void> owner,
            size_t chunk_size,
            const SpeculativeScanner& scanner,
            size_t base_offset = 0,
            size_t first_sequence_number = 0
        ) {
            std::vector<SpeculativeParseChunk> chunks;
            if (chunk_size == 0) {
                return chunks;
            }

            size_t sequence_number = first_sequence_number;
            for (size_t offset = 0; offset < data.size(); offset += chunk_size) {
                const size_t length = std::min(chunk_size, data.size() - offset);
                const csv::string_view bytes(data.data() + offset, length);
                const bool first_chunk = offset == 0;

                SpeculativeParseChunk chunk;
                chunk.sequence_number = sequence_number;
                chunk.offset = base_offset + offset;
                chunk.bytes = bytes;
                chunk.owner = owner;
                chunk.speculation = scanner.speculate(sequence_number, chunk.offset, bytes);
                chunk.starts_at_record_boundary = first_chunk;

                // The first chunk in a speculative window starts at a known row
                // boundary because source windows must be aligned to incomplete-row
                // starts before the next read.
                if (first_chunk) {
                    chunk.speculation.assumed_start_state = ParserDFAState();
                }

                chunks.push_back(chunk);
                sequence_number++;
            }

            return chunks;
        }

        template<typename Parser, typename Payload, typename Config>
        class ParallelChunkParser {
        public:
            ParallelChunkParser(
                const ParseFlagMap& parse_flags,
                const WhitespaceMap& ws_flags,
                size_t worker_count = 1,
                const Config& config = Config()
            ) : ParallelChunkParser(parse_flags, ws_flags,
                std::make_shared<internals::parallel::IndexedTaskPool>(worker_count == 0 ? 1 : worker_count),
                config) {}

            ParallelChunkParser(
                const ParseFlagMap& parse_flags,
                const WhitespaceMap& ws_flags,
                const std::shared_ptr<internals::parallel::IndexedTaskPool>& task_pool,
                const Config& config
            ) : parse_flags_(parse_flags),
                ws_flags_(ws_flags),
                config_(config),
                task_pool_(task_pool) {
                this->init_worker_parsers();
            }

            ~ParallelChunkParser() {}

            ParallelChunkParser(const ParallelChunkParser&) = delete;
            ParallelChunkParser& operator=(const ParallelChunkParser&) = delete;

            ParsedChunk<Payload> parse_chunk(const SpeculativeParseChunk& chunk) const {
                Parser parser(this->parse_flags_, this->ws_flags_, this->config_);
                return this->parse_chunk_with(parser, chunk);
            }

            template<typename RowSink>
            ParallelCSVParseResult parse_chunks(
                const std::vector<SpeculativeParseChunk>& chunks,
                RowSink& output,
                bool finish = true
            ) {
                ParallelCSVParseResult result;
                result.chunks_processed = chunks.size();
                for (size_t i = 0; i < chunks.size(); ++i) {
                    observe_speculation(result.diagnostics, chunks[i].speculation);
                }

                std::vector<ParsedChunk<Payload>> parsed(chunks.size());
                Parser repair_parser(this->parse_flags_, this->ws_flags_, this->config_);
                SpeculativeParseValidator<RowSink, Parser, Payload> validator(repair_parser, output);
                const auto release = [&](size_t index) {
                    validator.validate_and_release(std::move(parsed[index]));
                };
                const auto parse = [&](size_t worker, size_t index) {
                    CSV_DEBUG_ASSERT(worker < this->worker_parsers_.size());
                    parsed[index] = this->parse_chunk_with(this->worker_parsers_[worker], chunks[index]);
                };
                const bool parallel = this->task_pool_->worker_count() > 1 && chunks.size() > 1;
                // Only packed rows consistently benefit from waking the
                // coordinator for each ready prefix. Bound records and
                // compact batches keep a single barrier per window.
                if (parallel && std::is_same<Payload, std::vector<CSVRow>>::value) {
                    this->task_pool_->parallel_for_ordered(chunks.size(), parse, release);
                }
                else {
                    if (parallel) this->task_pool_->parallel_for(chunks.size(), parse);
                    else {
                        Parser parser(this->parse_flags_, this->ws_flags_, this->config_);
                        for (size_t i = 0; i < chunks.size(); ++i)
                            parsed[i] = this->parse_chunk_with(parser, chunks[i]);
                    }
                    for (size_t i = 0; i < parsed.size(); ++i) release(i);
                }
                validator.finish(finish);

                result.repair_count = validator.repair_count();
                result.diagnostics.validation_repairs += result.repair_count;
                result.has_pending_suffix = validator.has_pending_suffix();
                result.ending_state = validator.expected_start_state();
                if (!chunks.empty()) {
                    if (validator.has_pending_suffix()) {
                        result.complete_prefix_length = validator.pending_suffix().offset - chunks.front().offset;
                    }
                    else {
                        result.complete_prefix_length =
                            chunks.back().offset + chunks.back().bytes.size() - chunks.front().offset;
                    }
                }
                return result;
            }

        private:
            // Use the existing prefix sample. Bound records include staging
            // metadata and can exceed twice the input even for integers.
            // Raise the cap only if the estimated rows fit within the space
            // a vector growing from the old cap could use during one resize
            // (two input sizes plus three for the replacement).
            static size_t estimated_rows(const SpeculativeParseChunk& chunk) noexcept {
                const auto& sample = chunk.speculation;
                const size_t rows = sample.assumed_start_state.quote_escape
                    ? sample.inside_scan.records_seen : sample.outside_scan.records_seen;
                if (!rows || !sample.prefix_length) return 0;
                const size_t bytes_per_row = std::max(size_t(1), sample.prefix_length / rows);
                using Row = typename Payload::value_type;
                const bool fits = !std::is_same<Row, CSVRow>::value && bytes_per_row >= (sizeof(Row) + 4) / 5;
                const size_t factor = fits ? 5 : 2;
                const size_t max_bytes = std::min(chunk.bytes.size(),
                    (std::numeric_limits<size_t>::max)() / factor) * factor;
                const size_t limit = max_bytes / sizeof(Row);
                const size_t estimate = std::min(limit, chunk.bytes.size() / bytes_per_row);
                return estimate + std::min(estimate / 10, limit - estimate);
            }

            ParsedChunk<Payload> parse_chunk_with(
                Parser& parser,
                const SpeculativeParseChunk& chunk
            ) const {
                auto parsed = parse_and_split_chunk<Payload>(
                    parser,
                    chunk.sequence_number,
                    chunk.bytes,
                    chunk.owner,
                    ParserChunkOptions(chunk.speculation.assumed_start_state, chunk.offset),
                    chunk.starts_at_record_boundary,
                    estimated_rows(chunk)
                );
                parser.release_chunk();
                return parsed;
            }

            void init_worker_parsers() {
                const size_t worker_count = this->task_pool_->worker_count();
                if (worker_count <= 1) {
                    return;
                }

                this->worker_parsers_.reserve(worker_count);
                for (size_t i = 0; i < worker_count; ++i) {
                    this->worker_parsers_.push_back(
                        Parser(this->parse_flags_, this->ws_flags_, this->config_)
                    );
                }
            }

            ParseFlagMap parse_flags_;
            WhitespaceMap ws_flags_;
            Config config_;
            std::shared_ptr<internals::parallel::IndexedTaskPool> task_pool_;
            std::vector<Parser> worker_parsers_;
        };

        template<bool EagerClassify = false>
        using ParallelCSVParser = ParallelChunkParser<
            ChunkParserCoreT<EagerClassify>, std::vector<CSVRow>, ColNamesPtr>;

        }
    }
}

#endif

namespace csv {
    namespace internals {
        /** Return leading BOM bytes to skip, reporting unsupported Unicode encodings.
         *
         *  BOM handling happens at the source-window level (CSVParseOrchestrator and
         *  format guessing); CSVParserCore only ever sees BOM-free bytes.
         */
        inline size_t get_bom_skip(csv::string_view data, bool& utf8_bom, CSVError& error) {
            error.clear();
            utf8_bom = false;

            if (data.size() >= 4) {
                const unsigned char b0 = static_cast<unsigned char>(data[0]);
                const unsigned char b1 = static_cast<unsigned char>(data[1]);
                const unsigned char b2 = static_cast<unsigned char>(data[2]);
                const unsigned char b3 = static_cast<unsigned char>(data[3]);

                if ((b0 == 0xFF && b1 == 0xFE && b2 == 0x00 && b3 == 0x00)
                    || (b0 == 0x00 && b1 == 0x00 && b2 == 0xFE && b3 == 0xFF)) {
                    fail_static(error, CSVErrorCode::UnsupportedEncoding, ERROR_UNSUPPORTED_UTF32);
                    return 0;
                }
            }

            if (data.size() >= 3) {
                const unsigned char b0 = static_cast<unsigned char>(data[0]);
                const unsigned char b1 = static_cast<unsigned char>(data[1]);
                const unsigned char b2 = static_cast<unsigned char>(data[2]);

                if (b0 == 0xEF && b1 == 0xBB && b2 == 0xBF) {
                    utf8_bom = true;
                    return 3;
                }
            }

            if (data.size() >= 2) {
                const unsigned char b0 = static_cast<unsigned char>(data[0]);
                const unsigned char b1 = static_cast<unsigned char>(data[1]);

                if ((b0 == 0xFF && b1 == 0xFE) || (b0 == 0xFE && b1 == 0xFF)) {
                    fail_static(error, CSVErrorCode::UnsupportedEncoding, ERROR_UNSUPPORTED_UTF16);
                    return 0;
                }
            }

            return 0;
        }

        namespace parser {
        struct GuessScore {
            size_t header;
            size_t mode_row_length;
            double score;
            RecordSample sample;
        };

        inline GuessScore calculate_score(csv::string_view head, const CSVFormat& format) {
            const char delimiter = resolved_delimiter(format);
            const auto parse_flags = format.is_quoting_enabled()
                ? make_parse_flags(delimiter, format.get_quote_char())
                : make_parse_flags(delimiter);
            const auto ws_flags = make_ws_flags(format.get_trim_chars());
            // Keep the original hash-table insertion order for equal-score widths.
            std::unordered_map<size_t, std::pair<size_t, size_t>> counts = {{0, {0, 0}}};
            size_t row_index = 0;
            size_t first_row_length = 0;
            auto count_width = [&](size_t width) {
                if (row_index == 0) first_row_length = width;
                if (width) {
                    auto& frequency = counts[width];
                    if (frequency.first++ == 0) frequency.second = row_index;
                }
                ++row_index; // Blank rows also count toward the header's physical index.
            };
            const auto sample = scan_row_widths(head, parse_flags, ws_flags, true, count_width);

            double final_score = 0;
            size_t header_row = 0;
            size_t mode_row_length = 0;

            // Choose the row-length group with the largest width * frequency score.
            for (const auto& pair : counts) {
                const size_t row_size = pair.first;
                const size_t row_count = pair.second.first;
                const double score = (double)(row_size * row_count);
                if (score > final_score) {
                    final_score = score;
                    mode_row_length = row_size;
                    header_row = pair.second.second;
                }
            }

            // Prefer the first row as header when it is at least as wide as the winning group.
            if (first_row_length >= mode_row_length && first_row_length > 0) {
                header_row = 0;
            }

            return { header_row, mode_row_length, final_score, sample };
        }

        /** Guess the delimiter used by a delimiter-separated values file. */
        inline CSVGuessResult guess_format(
            csv::string_view head, const std::vector<char>& delims, CSVError& error,
            RecordSample* sample = nullptr) {
            error.clear();
            if (sample) *sample = {};
            if (delims.empty()) {
                fail_static(error, CSVErrorCode::InvalidFormat, "At least one delimiter is required.");
                return {',', 0, 0};
            }
            /** Score each row-length group for every candidate delimiter.
             *  The highest score (row_length * count) wins, even if that
             *  row length is not the most frequent.
             *
             *  Header detection: If the first row is at least as wide as the
             *  winning group, use row 0. Otherwise use that group's first row.
             */
            // The parser core does not handle BOMs, so strip one here (once, not
            // per candidate). This also rejects UTF-16/UTF-32 before guessing
            // scores mis-decoded bytes.
            bool utf8_bom = false;
            const size_t bom_skip = get_bom_skip(head, utf8_bom, error);
            if (error) return {',', 0, 0};
            head = head.substr(bom_skip);

            CSVFormat format;
            size_t max_score = 0;
            size_t header = 0;
            size_t n_cols = 0;
            char current_delim = delims[0];

            for (char cand_delim : delims) {
                if (!format.try_delimiter(cand_delim, error)) return {',', 0, 0};
                auto result = calculate_score(head, format);

                if ((size_t)result.score > max_score) {
                    max_score = (size_t)result.score;
                    current_delim = cand_delim;
                    header = result.header;
                    n_cols = result.mode_row_length;
                    if (sample) {
                        *sample = result.sample;
                        sample->bytes += bom_skip; // Match the source window's absolute offset.
                    }
                }
            }

            return { current_delim, (int)header, n_cols };
        }

        template<typename TStream>
        size_t read_stream_bytes(TStream& source, char* destination, size_t size, CSVError& error) {
#if !CSV_EXCEPTIONS_ENABLED
            if (source.exceptions() != std::ios::goodbit) {
                fail_static(error, CSVErrorCode::InvalidArgument,
                    "Explicit CSV reads require a non-throwing stream exception mask.");
                return 0;
            }
#endif
            CSV_TRY {
                source.read(destination, static_cast<std::streamsize>(size));
            }
            CSV_CATCH((const std::ios_base::failure&), {
                if (!source.eof() || source.bad()) {
                    fail_static(error, CSVErrorCode::ReadFailed, ERROR_STREAM_READ_FAILURE);
                    return 0;
                }
            })
            if (source.bad() || (source.fail() && !source.eof())) {
                fail_static(error, CSVErrorCode::ReadFailed, ERROR_STREAM_READ_FAILURE);
                return 0;
            }
            return static_cast<size_t>(source.gcount());
        }

        /** Read the first 500KB from a seekless stream source. */
        template<typename TStream,
            csv::enable_if_t<std::is_base_of<std::istream, TStream>::value, int> = 0>
        std::string get_csv_head_stream(TStream& source, CSVError& error) {
            error.clear();
            std::string buf(CSV_HEAD_PREVIEW_SIZE, '\0');
            buf.resize(read_stream_bytes(source, &buf[0], buf.size(), error));
            return buf;
        }

#if defined(__EMSCRIPTEN__)
        /** Open a file-backed source and read the first 500KB through the stream path. */
        inline std::string get_csv_head_stream(csv::string_view filename, CSVError& error) {
            error.clear();
            std::ifstream infile(std::string(filename), std::ios::binary);
            if (!infile.is_open()) {
                fail(error, CSVErrorCode::OpenFailed, make_prefixed_message(ERROR_CANNOT_OPEN_FILE, filename));
                return {};
            }
            return get_csv_head_stream(infile, error);
        }
#endif

#if !defined(__EMSCRIPTEN__)
        /** Read the format preview and obtain the total size for the mmap adapter. */
        inline std::pair<std::string, size_t> get_csv_head_mmap(csv::string_view filename, CSVError& failure,
            size_t budget = CSV_HEAD_PREVIEW_SIZE) {
            failure.clear();
            errno = 0;
            std::ifstream input(std::string(filename), std::ios::binary | std::ios::ate);
            const std::streamoff length = input ? static_cast<std::streamoff>(input.tellg()) : std::streamoff(-1);
            if (length < 0 || static_cast<uintmax_t>(length) > (std::numeric_limits<size_t>::max)()) {
                const std::error_code system_error = length >= 0
                    ? std::make_error_code(std::errc::value_too_large)
                    : (errno ? std::error_code(errno, std::generic_category())
                             : std::make_error_code(std::errc::io_error));
                fail(failure, CSVErrorCode::OpenFailed, make_prefixed_message(ERROR_CANNOT_OPEN_FILE, filename));
                failure.system = system_error;
                return {};
            }
            const size_t file_size = static_cast<size_t>(length);
            if (file_size == 0 || budget == 0) return { {}, file_size };
            input.seekg(0);
            std::string head(std::min(file_size, std::min(budget, CSV_HEAD_PREVIEW_SIZE)), '\0');
            head.resize(read_stream_bytes(input, &head[0], head.size(), failure));
            return { std::move(head), file_size };
        }
#endif

        /** Read the format preview from a file. */
        inline std::string get_csv_head(csv::string_view filename, CSVError& error) {
#if defined(__EMSCRIPTEN__)
            return get_csv_head_stream(filename, error);
#else
            return get_csv_head_mmap(filename, error).first;
#endif
        }

        struct ResolvedFormat {
            CSVFormat format;
            size_t n_cols = 0;
            bool background = false;
        };

        class CSVParserDriverBase;
        }
    }

    /** @brief Guess the delimiter, header row, and mode column count of a CSV file
         *
         *  **Heuristic:** For each candidate delimiter, calculate a score based on
         *  the most common row length (mode). The delimiter with the highest score wins.
         *
         *  **Header Detection:**
         *  - If the first row has >= columns than the mode, it's treated as the header
         *  - Otherwise, the first row with the mode length is treated as the header
         *
         *  This approach handles:
         *  - Headers with trailing delimiters or optional columns (wider than data rows)
         *  - Comment lines before the actual header (first row shorter than mode)
         *  - Standard CSVs where first row is the header
         *
        *  @note Score = (row_length * count_of_rows_with_that_length)
        *  @note Also returns inferred mode-width column count (CSVGuessResult::n_cols)
         */
    /** Infer a file's format, reporting source and encoding failures. */
    inline CSVGuessResult try_guess_format(csv::string_view filename, CSVError& error,
        const std::vector<char>& delims = { ',', '|', '\t', ';', '^', '~' }) {
        error.clear();
        auto head = internals::parser::get_csv_head(filename, error);
        if (error) return {',', 0, 0};
        return internals::parser::guess_format(head, delims, error);
    }

#if CSV_EXCEPTIONS_ENABLED
    inline CSVGuessResult guess_format(csv::string_view filename,
        const std::vector<char>& delims = { ',', '|', '\t', ';', '^', '~' }) {
        return internals::checked_call([&](CSVError& error) { return try_guess_format(filename, error, delims); });
    }
#endif

    namespace internals {
        namespace parser {

        struct CSVSourceWindow {
            csv::string_view bytes;
            std::shared_ptr<void> owner;
            size_t offset = 0;
            size_t capacity = 0; // Stream buffer capacity, including any consumed prefix.
            size_t staged_budget = 0; // A provisional physical window below the stream's threshold.
            bool exhausted = false;
            enum class Preview { None, File, Stream };
            Preview preview = Preview::None;
        };

#if CSV_ENABLE_THREADS
        using ParseBoundWindow = std::function<speculative::ParallelCSVParseResult(
            const CSVSourceWindow&, const ParseFlagMap&, const WhitespaceMap&,
            const std::shared_ptr<parallel::IndexedTaskPool>&,
            const std::vector<speculative::SpeculativeParseChunk>&)>;
#endif

        // One dispatch per input window. The row callback itself remains
        // statically typed inside the scanner output policy.
        using ParseDirectWindow = std::function<ParserChunkResult(
            csv::string_view, size_t, bool, const ParseFlagMap&, const WhitespaceMap&)>;

        class ICSVParseOrchestrator {
        public:
            virtual ~ICSVParseOrchestrator() {}

            virtual size_t worker_count() const noexcept = 0;
            virtual SpeculativeParseDiagnostics diagnostics() const noexcept = 0;
            virtual bool utf8_bom() const noexcept = 0;
            virtual void reset_with_initial_state(ParserDFAState state) noexcept = 0;
            virtual ParserDFAState ending_state() const noexcept = 0;

            virtual void set_output(RowCollection&) = 0;
#if CSV_ENABLE_THREADS
            virtual void set_output(SingleThreadDeque<CSVRow>&) = 0;
#endif
            virtual CSVRow pop_header() = 0;
            virtual CSVParseWindowResult parse_window(
                const CSVSourceWindow&, size_t budget, CSVError& error
            ) = 0;

            virtual CSVParseWindowResult parse_direct(
                const CSVSourceWindow&, const ParseDirectWindow&, CSVError&) = 0;
            virtual CSVParseWindowResult parse_header(
                const CSVSourceWindow&, size_t limit, CSVError&) = 0;
            virtual CSVParseWindowResult parse_bound(
                const CSVSourceWindow&, BoundRowSink&, bool resume, CSVError&) = 0;
#if CSV_ENABLE_THREADS
            virtual CSVParseWindowResult parse_bound_window(
                const CSVSourceWindow&, size_t, const ParseBoundWindow&, CSVError&) = 0;
#endif
        };

        inline std::unique_ptr<ICSVParseOrchestrator> make_csv_parse_orchestrator(
            const ParseFlagMap& parse_flags,
            const WhitespaceMap& ws_flags,
            const CSVFormat& format,
            size_t source_size,
            const ColNamesPtr& col_names = nullptr,
            bool enable_speculative_parallel = true,
            bool source_size_known = true
        );

        /** Abstract base class for source adapters.
         *
         *  It preserves the existing parser API while delegating byte-level
         *  parsing to CSVParserCore.
         */
        class CSVParserDriverBase : public CSVParserCore<> {
        public:
            CSVParserDriverBase() = default;
            CSVParserDriverBase(const CSVFormat& source_format, const ColNamesPtr& col_names) : CSVParserCore<>(source_format, col_names) {}
            CSVParserDriverBase(
                const ParseFlagMap& parse_flags,
                const WhitespaceMap& ws_flags
            ) : CSVParserCore<>(parse_flags, ws_flags) {}

            virtual ~CSVParserDriverBase() {}

            /** Source errors are read by the consumer only after joining its scheduler. */
            const CSVError& error() const noexcept { return error_; }

            /** Whether or not we have reached the end of source */
            bool eof() const noexcept { return this->eof_; }

            const ResolvedFormat& get_resolved_format() const noexcept { return format; }

            /** Parse the next block of data */
            virtual void next(size_t bytes = CSV_CHUNK_SIZE_DEFAULT);

            /** Share the automatic budget between input and decoded CSVRow
             *  bytes. read_window retries long records at the full budget.
             *  Explicit budgets and bound reads keep their original windows. */
            size_t row_window_budget() const {
                const auto budget = format.format.get_chunk_size();
                // Avoid a second parse window when the entire file fits in one.
                const bool fits = source_size_ != 0 && source_size_ <= budget;
                return uses_automatic_source_budget() && !fits ? budget / 2 : budget;
            }

            void next_rows() { next(row_window_budget()); }

#if CSV_ENABLE_THREADS
            void next_callback_window(const ParseBoundWindow& parse) {
                next_bound_window(row_window_budget(), parse);
            }
#endif

            void set_output(RowCollection& output) {
                CSVParserCore<>::set_output(output);
                parse_orchestrator_->set_output(output);
            }

            void set_output(ReaderQueue<CSVRow>& queue) {
#if CSV_ENABLE_THREADS
                if (queue.shared()) {
                    set_output(*queue.shared());
                    return;
                }
#endif
                parse_orchestrator_->set_output(queue.local());
            }

            void next_direct(const ParseDirectWindow& parse, bool retain_suffix) {
            read_window(format.format.get_chunk_size(), [&](const CSVSourceWindow& window, size_t) {
                return parse_orchestrator_->parse_direct(window, parse, error_);
            }, retain_suffix);
        }
            void next_header(size_t bytes, size_t limit) {
            if (eof_ || error_) return;
            const bool retained = !refill_window_;
            const bool preview = window_.preview == CSVSourceWindow::Preview::Stream;
            if (preview) window_.preview = CSVSourceWindow::Preview::None;
            else if (!prepare_window(bytes)) return;
            const bool short_window = preview || retained || window_.staged_budget != 0;
            const auto result = parse_orchestrator_->parse_header(window_, limit, error_);
            if (error_) return;
            const bool need_more = limit != 0 && !result.completed_row();
            // Fold a partial stream preview into the requested data window so
            // speculation sees its full budget. A file preview ending inside
            // a record retries from the record boundary (issue #337).
            consume_window(result.complete_prefix_length, need_more || (preview && !window_.exhausted));
            if (need_more && retry_incomplete_window(bytes, short_window, result.complete_prefix_length)) {
                next_header(bytes, limit);
            }
        }
            CSVRow pop_header_row() {
            auto row = parse_orchestrator_->pop_header();
            // Blank preamble rows affect the header index but were never counted.
            if (guessed_sample_.rows && row.size()) --guessed_sample_.rows;
            return row;
        }
            size_t record_capacity_hint(size_t record_size, bool native) const {
            // Reuse the unread file preview after header processing. Don't rescan
            // an entire small file or request additional bytes from a stream.
            if (window_.preview != CSVSourceWindow::Preview::File || window_.exhausted ||
                window_.bytes.empty() || window_.offset >= source_size_) return 0;
            auto sample = guessed_sample_;
            if (sample.bytes) {
                if (sample.bytes <= window_.offset) return 0;
                sample.bytes -= window_.offset;
            } else {
                const auto preview = window_.bytes.substr(0, 64 * 1024);
                sample = scan_row_widths(preview, parse_flags_, whitespace_flags(), false, [](size_t) {});
            }
            // Ignore a partial final record and avoid extrapolating from very few rows.
            if (sample.rows < 64) return 0;
            // Reserve the full estimate for native records up to twice the
            // input size. For larger expansions keep the original cap. A
            // larger partial reserve can make the last reallocation costlier.
            const size_t mean = sample.bytes / sample.rows;
            const bool fits = native && mean >= record_size / 2 + record_size % 2;
            return (source_size_ - window_.offset) / (fits ? mean : (std::max)(record_size, mean));
        }
            bool next_bound(size_t bytes, BoundRowSink& sink) {
            const bool produced = read_window(bytes, [&](const CSVSourceWindow& window, size_t) {
                const bool resume = resume_bound_;
                // If the sink throws, retry from the driver's last completed record.
                resume_bound_ = false;
                return parse_orchestrator_->parse_bound(window, sink, resume, error_);
            }, true);
            resume_bound_ = produced && !refill_window_;
            return produced;
        }

            template<class Plan, class Record>
            CSV_FORCE_INLINE bool next_typed(const Plan& plan, Record& row) {
                // Leave BOM processing and window refills to next_bound.
                if (refill_window_ || window_.offset == 0 || eof_ || error_) return false;
                const auto* sentinels = this->scalar_sentinels();
                if (!sentinels) return false;
                const size_t consumed = plan.read_record(window_.bytes, *sentinels, this->parse_flags_, window_.owner, row);
                if (!consumed) return false;
                consume_window(consumed, false);
                return true;
            }

            csv::string_view resident_text(size_t offset) const noexcept {
            const size_t index = offset - resident_offset_;
            const bool in_window = offset >= resident_offset_ && index < resident_bytes_.size();
            assert(in_window);
            return in_window ? resident_bytes_.substr(index) : csv::string_view{};
        }
#if CSV_ENABLE_THREADS
            void resume_at_record(size_t offset) {
            const auto text = resident_text(offset);
            if (text.empty()) {
                fail_static(error_, CSVErrorCode::ReadFailed, ERROR_STREAM_READ_FAILURE);
                return;
            }
            window_.bytes = text;
            window_.offset = offset;
            refill_window_ = false;
            error_.clear();
            eof_ = false;
            resume_bound_ = false;
            parse_orchestrator_->reset_with_initial_state({});
        }

            bool callback_prefetch_eligible() const noexcept {
                return source_size_ > format.format.get_chunk_size();
            }

            template<class Plan, class Record>
            void next_bound_window(size_t bytes, const Plan& plan, ThreadSafeDeque<Record>& output) {
                using Parser = BoundChunkParser<Plan, Record>;
                using Rows = std::vector<Record>;
                next_bound_window(bytes,
                    [&plan, &output](const CSVSourceWindow& window, const ParseFlagMap& flags,
                        const WhitespaceMap& whitespace, const std::shared_ptr<parallel::IndexedTaskPool>& pool,
                        const std::vector<speculative::SpeculativeParseChunk>& chunks)
                        -> speculative::ParallelCSVParseResult {
                        if (!chunks.empty()) {
                            speculative::ParallelChunkParser<Parser, Rows, const Plan*> parser(
                                flags, whitespace, pool, &plan);
                            return parser.parse_chunks(chunks, output, window.exhausted);
                        }
                        Parser parser(flags, whitespace, &plan);
                        Rows rows;
                        const auto parsed = parser.parse_chunk(
                            window.bytes, window.owner, rows, ParserChunkOptions({}, window.offset));
                        if (window.exhausted) parser.end_feed();
                        csv_append_rows(output, std::move(rows));
                        speculative::ParallelCSVParseResult result;
                        result.complete_prefix_length = window.exhausted
                            ? window.bytes.size() : parsed.complete_prefix_length;
                        result.ending_state = parsed.ending_state;
                        return result;
                    });
            }
#endif

            virtual SpeculativeParseDiagnostics speculative_diagnostics() const noexcept {
                return this->parse_orchestrator_
                    ? this->parse_orchestrator_->diagnostics()
                    : SpeculativeParseDiagnostics();
            }

            virtual size_t parse_worker_count() const noexcept {
                return this->parse_orchestrator_
                    ? this->parse_orchestrator_->worker_count()
                    : 1;
            }

            virtual bool utf8_bom() const noexcept {
                return this->parse_orchestrator_
                    ? this->parse_orchestrator_->utf8_bom()
                    : false;
            }

        protected:
            /** @name Current Stream/File State */
            ///@{
            bool eof_ = false;
            CSVError error_;

            ResolvedFormat format;

            /** The size of the incoming CSV */
            size_t source_size_ = 0;
            ///@}

            std::unique_ptr<ICSVParseOrchestrator> parse_orchestrator_;

            void resolve_format_from_head(const CSVFormat& source_format, CSVSourceWindow&& preview) {
            if (error_) return;
            window_ = std::move(preview);
            resident_bytes_ = window_.bytes;
            // A partial stream preview is enough for header inference. Direct
            // data reads must still fill the requested window before parsing.
            const bool unknown_size = window_.preview == CSVSourceWindow::Preview::Stream && !window_.exhausted;
            refill_window_ = unknown_size;
            // Setters reject empty candidates, but moving a format can leave its
            // source vector empty. Validate that boundary before using resolved access.
            if (source_format.possible_delimiters.empty()) {
                fail_static(error_, CSVErrorCode::InvalidFormat, "At least one delimiter is required.");
                return;
            }

            auto& resolved = format;
            resolved.format = source_format;

            const bool infer_delimiter = source_format.guess_delim();
            const bool infer_header = !source_format.header_explicitly_set_
                && (infer_delimiter || !source_format.col_names_explicitly_set_);
            const bool infer_n_cols = (source_format.get_header() < 0 && source_format.get_col_names().empty());

            if (infer_delimiter || infer_header || infer_n_cols) {
                // Delimiter scoring uses default quoting and no trimming. Custom
                // dialects need a sample with the reader's actual parse flags.
                const bool reuse = source_format.is_quoting_enabled() && source_format.quote_char == '"'
                    && source_format.trim_chars.empty();
                auto guess_result = guess_format(window_.bytes, source_format.get_possible_delims(), error_,
                    reuse ? &guessed_sample_ : nullptr);
                if (error_) return;
                if (infer_delimiter) {
                    if (!resolved.format.try_delimiter(guess_result.delim, error_)) return;
                }

                if (infer_header) {
                    // Inferred header should not clear user-provided column names.
                    resolved.format.header = guess_result.header_row;
                }

                resolved.n_cols = guess_result.n_cols;
            }

            const char delimiter = resolved_delimiter(resolved.format);
            if (resolved.format.no_quote) {
                this->set_parse_flags(
                    make_parse_flags(delimiter),
                    delimiter,
                    delimiter
                );
            }
            else {
                this->set_parse_flags(
                    make_parse_flags(delimiter, resolved.format.quote_char),
                    delimiter,
                    resolved.format.quote_char
                );
            }

            parse_orchestrator_ = make_csv_parse_orchestrator(parse_flags_, whitespace_flags(),
                resolved.format, source_size_, col_names_, true, !unknown_size);
            const size_t workers = parse_worker_count();
            // An exhausted preview still contains unparsed rows, but a single
            // worker can consume them without a coordinator or more source I/O.
            resolved.background = source_format.is_threading_enabled() && (!window_.exhausted || workers > 1);
            if (uses_automatic_source_budget()) {
                resolved.format._chunk_size = workers > CSV_CHUNK_SIZE_MAX / CSV_CHUNK_SIZE_DEFAULT
                    ? CSV_CHUNK_SIZE_MAX : workers * CSV_CHUNK_SIZE_DEFAULT;
            }
        }
            bool uses_automatic_source_budget() const noexcept { return !format.format.chunk_size_explicitly_set_; }

            virtual CSVSourceWindow load_window(CSVSourceWindow& remainder, size_t budget) = 0;
            // A stream can reach its byte limit before its EOF flag is set.
            virtual bool probe_source_eof() { return false; }

        private:
            template<class Parse>
            bool read_window(size_t bytes, const Parse& parse, bool retain_completed);
#if CSV_ENABLE_THREADS
            void next_bound_window(size_t bytes, const ParseBoundWindow& parse) {
            read_window(bytes, [&](const CSVSourceWindow& window, size_t budget) {
                return parse_orchestrator_->parse_bound_window(window, budget, parse, error_);
            }, false);
        }
#endif
            bool prepare_window(size_t bytes) {
            if (eof_ || error_) return false;
            if (refill_window_) {
                resident_bytes_ = {};
                window_ = load_window(window_, bytes);
                resident_bytes_ = window_.bytes;
                resident_offset_ = window_.offset;
                refill_window_ = false;
            }
            return !error_;
        }
            void consume_window(size_t consumed, bool refill) {
            resume_bound_ = false;
            window_.bytes.remove_prefix(consumed);
            window_.offset += consumed;
            if (window_.exhausted && (window_.bytes.empty() || refill)) {
                eof_ = true;
            }
            refill_window_ = refill || window_.bytes.empty();
        }
            bool retry_incomplete_window(size_t budget, bool short_window, size_t consumed) {
            if (eof_ || error_) return false;
            // Retry from the record boundary after a preview, a retained
            // suffix, or a skipped BOM or linefeed reduced the available space.
            if (short_window || consumed != 0) return true;
            if (probe_source_eof()) {
                window_.exhausted = true;
                refill_window_ = false;
                return true;
            }
            if (!error_) fail(error_, CSVErrorCode::RowTooLarge, make_row_larger_than_chunk_message(budget));
            return false;
        }

            // View of the entire backing allocation or mapping, owned by window_.
            // Queued width errors and bound replay use it until the next physical read.
            csv::string_view resident_bytes_;
            size_t resident_offset_ = 0;
            CSVSourceWindow window_;
            RecordSample guessed_sample_;
            bool refill_window_ = true;
            bool resume_bound_ = false;
        };
        }
    }
}

#if !defined(__EMSCRIPTEN__)
namespace csv {
    namespace internals {
        namespace parser {
        /** Parser for memory-mapped files.
         *
         *  @par Implementation
         *  This class constructs moving windows over a file to avoid
         *  creating massive memory maps which may require more RAM
         *  than the user has available. It contains logic to automatically
         *  re-align each memory map to the beginning of a CSV row.
         *
         *  @par Head buffer
         *  The first window reuses the pre-read head buffer used for format
         *  guessing. Subsequent windows map from the next unread record.
         */
        class MmapParser : public CSVParserDriverBase {
        public:
            MmapParser(
                csv::string_view filename,
                const CSVFormat& format,
                const ColNamesPtr& col_names = nullptr
            ) : CSVParserDriverBase(format, col_names), filename_(filename) {
            resolve_format_from_head(format, read_preview(format.get_chunk_size()));
        }

        private:
            CSVSourceWindow read_preview(size_t budget) {
            auto head = get_csv_head_mmap(filename_, error_, budget);
            if (error_) return {};
            source_size_ = head.second;
            auto owner = std::make_shared<std::string>(std::move(head.first));
            CSVSourceWindow window;
            window.bytes = *owner;
            window.owner = std::move(owner);
            window.preview = CSVSourceWindow::Preview::File;
            window.exhausted = window.bytes.size() == source_size_;
            return window;
        }
            CSVSourceWindow load_window(CSVSourceWindow& remainder, size_t budget) override;
            CSVSourceWindow map_window(size_t offset, size_t requested_size, CSVError& failure) const {
            CSVSourceWindow window;
            window.offset = offset;
            const size_t remaining = source_size_ - offset;
            const size_t length = std::min(remaining, requested_size);
            window.exhausted = length == remaining || length == 0;
            if (length == 0) return window;

            std::error_code error;
            auto mmap = mio::make_mmap_source(filename_, offset, length, error);
            if (error) {
                fail(failure, CSVErrorCode::MappingFailed,
                    make_mmap_failure_message(filename_, offset, length));
                failure.system = error;
                return window;
            }

            auto owner = std::make_shared<mio::basic_mmap_source<char>>(std::move(mmap));
            window.bytes = csv::string_view(owner->data(), owner->length());
            window.owner = std::move(owner);
            return window;
        }

            std::string filename_;
        };
        }
    }
}
#endif

#ifdef CSV_HAS_CXX20
#include <concepts>
#endif

#if CSV_ENABLE_THREADS
#include <condition_variable>
#include <thread>
#endif

namespace csv {
    namespace internals {
        /** Synchronous read scheduler used by no-thread builds and runtime opt-out.
         *
         *  It mirrors the threaded scheduler's tiny surface so CSVReader can keep
         *  worker-launch and exception-transfer details out of its public facade
         *  logic.
         */
        class SynchronousCSVReadScheduler {
        public:
            SynchronousCSVReadScheduler() noexcept = default;

            explicit SynchronousCSVReadScheduler(bool enabled) noexcept {
                (void)enabled;
            }

            void set_threading_enabled(bool enabled) noexcept {
                (void)enabled;
            }

            void run(std::function<void()> task) {
                task();
            }

            void run(
                std::function<void()> task,
                const std::function<void()>& before_async_run
            ) {
                (void)before_async_run;
                this->run(std::move(task));
            }

            void join() noexcept {}
            void shutdown() noexcept {}

            bool wait_if_active(
                const std::function<bool()>& is_waitable,
                const std::function<void()>& wait
            ) {
                (void)is_waitable;
                (void)wait;
                return false;
            }

            void clear_exception() noexcept {}

            std::exception_ptr take_exception() noexcept {
                return nullptr;
            }

            void adopt_exception(std::exception_ptr eptr) noexcept {
                (void)eptr;
            }

            void rethrow_exception_if_any() {}
        };

#if CSV_ENABLE_THREADS
        /** Thread-backed scheduler selected when CSV_ENABLE_THREADS is available.
         *
         *  Starts one coordinator on the first asynchronous request and reuses
         *  it for subsequent source windows. The reader serializes scheduling
         *  operations. The coordinator shares task completion and exception
         *  state with the reader through one mutex.
         */
        class ThreadedCSVReadScheduler {
        public:
            ThreadedCSVReadScheduler() noexcept = default;

            ThreadedCSVReadScheduler(const ThreadedCSVReadScheduler&) = delete;
            ThreadedCSVReadScheduler& operator=(const ThreadedCSVReadScheduler&) = delete;

            ~ThreadedCSVReadScheduler() {
                this->shutdown();
            }

            void run(
                std::function<void()> task,
                const std::function<void()>& before_async_run = std::function<void()>()
            ) {
                this->join();
                this->clear_exception();

                // Start the coordinator before the callback can mark a queue
                // waitable. A failed thread launch leaves no work outstanding.
                if (!this->worker_.joinable()) {
                    this->worker_ = std::thread([this] { this->coordinate(); });
                }
                if (before_async_run) {
                    before_async_run();
                }

                {
                    std::lock_guard<std::mutex> lock(this->mutex_);
                    this->task_.swap(task);
                    this->active_ = true;
                }
                this->condition_.notify_one();
            }

            void join() noexcept {
                if (this->worker_.joinable()) {
                    std::unique_lock<std::mutex> lock(this->mutex_);
                    this->condition_.wait(lock, [this] { return !this->active_; });
                }
            }

            void shutdown() noexcept {
                this->join();
                if (!this->worker_.joinable()) {
                    return;
                }
                {
                    std::lock_guard<std::mutex> lock(this->mutex_);
                    this->stopping_ = true;
                }
                this->condition_.notify_one();
                this->worker_.join();
                this->stopping_ = false;
            }

            bool wait_if_active(
                const std::function<bool()>& is_waitable,
                const std::function<void()>& wait
            ) {
                if (is_waitable()) {
                    wait();
                    return true;
                }

                return false;
            }

            void clear_exception() noexcept {
                std::lock_guard<std::mutex> lock(this->mutex_);
                this->exception_ = nullptr;
            }

            std::exception_ptr take_exception() noexcept {
                std::lock_guard<std::mutex> lock(this->mutex_);
                auto eptr = this->exception_;
                this->exception_ = nullptr;
                return eptr;
            }

            void adopt_exception(std::exception_ptr eptr) noexcept {
                std::lock_guard<std::mutex> lock(this->mutex_);
                this->exception_ = std::move(eptr);
            }

            void rethrow_exception_if_any() {
#if CSV_EXCEPTIONS_ENABLED
                if (auto eptr = this->take_exception()) {
                    std::rethrow_exception(eptr);
                }
#endif
            }

        private:
            std::thread worker_;
            std::mutex mutex_;
            std::condition_variable condition_;
            std::function<void()> task_;
            std::exception_ptr exception_ = nullptr;
            bool active_ = false;
            bool stopping_ = false;

            void coordinate() noexcept {
                std::unique_lock<std::mutex> lock(this->mutex_);
                for (;;) {
                    this->condition_.wait(lock, [this] {
                        return this->active_ || this->stopping_;
                    });
                    if (this->stopping_) {
                        return;
                    }
                    {
                        std::function<void()> task;
                        task.swap(this->task_);
                        lock.unlock();
                        this->run_now(task);
                        // Release captures before making completion observable.
                    }
                    lock.lock();
                    this->active_ = false;
                    this->condition_.notify_one();
                }
            }

            void run_now(const std::function<void()>& task) noexcept {
                CSV_TRY {
                    task();
                }
                CSV_CATCH((...), {
                    this->adopt_exception(std::current_exception());
                })
            }
        };

        /** Runtime scheduler selector used by CSVReader.
         *
         *  Keeps runtime threading policy at the boundary without virtual
         *  dispatch. The selected concrete scheduler is stored as a void* and
         *  identified by comparing it to the owned threaded scheduler.
         */
        class CSVReadScheduler {
        public:
            explicit CSVReadScheduler(bool threading_enabled = true) noexcept {
                this->select(threading_enabled);
            }

            CSVReadScheduler(const CSVReadScheduler&) = delete;
            CSVReadScheduler& operator=(const CSVReadScheduler&) = delete;

            ~CSVReadScheduler() = default;

            void set_threading_enabled(bool enabled) noexcept {
                if (enabled) {
                    this->join();
                }
                else {
                    this->shutdown();
                }
                auto eptr = this->take_exception();
                this->select(enabled);
                this->adopt_exception(std::move(eptr));
            }

            void run(
                std::function<void()> task,
                const std::function<void()>& before_async_run = std::function<void()>()
            ) {
                if (this->is_threaded()) {
                    this->threaded_.run(std::move(task), before_async_run);
                }
                else {
                    this->sync_.run(std::move(task));
                }
            }

            bool wait_if_active(
                const std::function<bool()>& is_waitable,
                const std::function<void()>& wait
            ) {
                return this->is_threaded()
                    && this->threaded_.wait_if_active(is_waitable, wait);
            }

            void join() noexcept {
                if (this->is_threaded()) {
                    this->threaded_.join();
                }
            }

            void shutdown() noexcept {
                this->threaded_.shutdown();
            }

            void clear_exception() noexcept {
                if (this->is_threaded()) {
                    this->threaded_.clear_exception();
                }
                else {
                    this->sync_.clear_exception();
                }
            }

            std::exception_ptr take_exception() noexcept {
                return this->is_threaded()
                    ? this->threaded_.take_exception()
                    : this->sync_.take_exception();
            }

            void adopt_exception(std::exception_ptr eptr) noexcept {
                if (this->is_threaded()) {
                    this->threaded_.adopt_exception(std::move(eptr));
                }
                else {
                    this->sync_.adopt_exception(std::move(eptr));
                }
            }

            void rethrow_exception_if_any() {
#if CSV_EXCEPTIONS_ENABLED
                if (auto eptr = this->take_exception()) {
                    std::rethrow_exception(eptr);
                }
#endif
            }

        private:
            SynchronousCSVReadScheduler sync_;
            ThreadedCSVReadScheduler threaded_;
            void* scheduler_ = &sync_;

            void select(bool threading_enabled) noexcept {
                if (threading_enabled) {
                    this->scheduler_ = &this->threaded_;
                }
                else {
                    this->scheduler_ = &this->sync_;
                }
            }

            bool is_threaded() const noexcept {
                return this->scheduler_ == &this->threaded_;
            }
        };
#else
        using CSVReadScheduler = SynchronousCSVReadScheduler;
#endif

#ifdef CSV_HAS_CXX20
        template<typename Scheduler>
        concept CSVConcreteReadSchedulerLike = requires(
            Scheduler scheduler,
            std::function<void()> task,
            std::function<void()> before_async_run,
            std::function<bool()> is_waitable,
            std::exception_ptr eptr
        ) {
            { scheduler.run(task) } -> std::same_as<void>;
            { scheduler.run(task, before_async_run) } -> std::same_as<void>;
            { scheduler.wait_if_active(is_waitable, before_async_run) } -> std::same_as<bool>;
            { scheduler.join() } -> std::same_as<void>;
            { scheduler.clear_exception() } -> std::same_as<void>;
            { scheduler.take_exception() } -> std::same_as<std::exception_ptr>;
            { scheduler.adopt_exception(eptr) } -> std::same_as<void>;
            { scheduler.rethrow_exception_if_any() } -> std::same_as<void>;
        };

        template<typename Scheduler>
        concept CSVReadSchedulerLike = CSVConcreteReadSchedulerLike<Scheduler>
            && requires(Scheduler scheduler, bool enabled) {
                { scheduler.set_threading_enabled(enabled) } -> std::same_as<void>;
            };

        static_assert(
            CSVConcreteReadSchedulerLike<SynchronousCSVReadScheduler>,
            "SynchronousCSVReadScheduler must satisfy the concrete read scheduler contract."
        );
#if CSV_ENABLE_THREADS
        static_assert(
            CSVConcreteReadSchedulerLike<ThreadedCSVReadScheduler>,
            "ThreadedCSVReadScheduler must satisfy the concrete read scheduler contract."
        );
#endif
        static_assert(
            CSVReadSchedulerLike<CSVReadScheduler>,
            "CSVReadScheduler must satisfy the reader-facing scheduler contract."
        );
#endif
    }
}

namespace csv {
    namespace internals {
        namespace parser {
        template<bool EagerClassify = false>
        class CSVParseOrchestrator : public ICSVParseOrchestrator {
        public:
            CSVParseOrchestrator(
                const ParseFlagMap& parse_flags,
                const WhitespaceMap& ws_flags,
                const CSVFormat& format,
                size_t source_size,
                const ColNamesPtr& col_names = nullptr,
                bool enable_speculative_parallel = true,
                bool source_size_known = true
            )
                : serial_parser_(parse_flags, ws_flags, col_names),
                  parse_flags_(parse_flags), ws_flags_(ws_flags)
#if CSV_ENABLE_THREADS
                  , col_names_(col_names), scanner_(parse_flags)
#endif
            {
#if CSV_ENABLE_THREADS
                size_t n_threads = 1;
                if (format.is_threading_enabled()
                    && enable_speculative_parallel
                    && (!source_size_known || source_size >= format.get_speculative_parallel_min_bytes())) {
                    n_threads = format.get_speculative_parallel_threads();
                    if (n_threads == 0) {
                        const unsigned int hardware_threads = std::thread::hardware_concurrency();
                        n_threads = hardware_threads == 0 ? 2 : static_cast<size_t>(hardware_threads);
                    }
                }

                minimum_source_extent_ = source_size_known ? 0 : format.get_speculative_parallel_min_bytes();
                this->worker_count_ = n_threads == 0 ? 1 : n_threads;
                this->use_speculative_parallel_ = format.is_threading_enabled()
                    && enable_speculative_parallel
                    && this->worker_count_ > 1
                    && (!source_size_known || format.should_use_speculative_parallel(
                        source_size,
                        this->worker_count_
                    ));
#else
                (void)format;
                (void)source_size;
                (void)enable_speculative_parallel;
                (void)source_size_known;
#endif
            }

            size_t worker_count() const noexcept override {
#if CSV_ENABLE_THREADS
                return this->use_speculative_parallel_ ? this->worker_count_ : 1;
#else
                return 1;
#endif
            }

            SpeculativeParseDiagnostics diagnostics() const noexcept override {
#if CSV_ENABLE_THREADS
                std::lock_guard<std::mutex> lock(diagnostics_mutex_);
#endif
                return this->speculative_diagnostics_;
            }

            bool utf8_bom() const noexcept override {
                return this->utf8_bom_;
            }

            void set_output(RowCollection& output) override {
#if CSV_ENABLE_THREADS
                local_parser_.reset();
#endif
                serial_parser_.set_output(output);
            }

#if CSV_ENABLE_THREADS
            void set_output(SingleThreadDeque<CSVRow>& output) override {
                local_parser_.reset(new LocalParser(parse_flags_, ws_flags_, col_names_));
                local_parser_->set_output(output);
            }
#endif

            CSVRow pop_header() override {
#if CSV_ENABLE_THREADS
                if (local_parser_) return local_parser_->output().pop_front();
#endif
                return serial_parser_.output().pop_front();
            }

            void reset_with_initial_state(ParserDFAState state) noexcept override {
                pending_linefeed_ = false;
#if CSV_ENABLE_THREADS
                if (local_parser_) local_parser_->reset_with_initial_state(state);
#endif
                serial_parser_.reset_with_initial_state(state);
            }

            ParserDFAState ending_state() const noexcept override {
#if CSV_ENABLE_THREADS
                if (local_parser_) return local_parser_->ending_state();
#endif
                return serial_parser_.ending_state();
            }

            CSVParseWindowResult parse_window(
                const CSVSourceWindow& window, size_t budget, CSVError& error
            ) override {
                const size_t skip = scan_window_prefix(window.bytes, error);
                if (error) return {};
#if CSV_ENABLE_THREADS
                const auto chunk = window.bytes.substr(skip);
                const size_t base_offset = window.offset + skip;
                const size_t slice = speculative_slice_size(window, budget);
                if (chunk.size() > slice) {
                    if (!speculative_parser_) {
                        speculative_parser_.reset(new speculative::ParallelCSVParser<EagerClassify>(
                            parse_flags_, ws_flags_, task_pool(), col_names_));
                    }
                    const auto consumed = parse_speculative_window(*speculative_parser_, chunk,
                        window.owner, base_offset, slice, window.exhausted, serial_parser_.output());
                    return window_result(consumed, skip);
                }
#else
                (void)budget;
#endif
                return parse_rows(window, skip, 0);
            }

            CSVParseWindowResult parse_direct(const CSVSourceWindow& window,
                const ParseDirectWindow& parse, CSVError& error) override {
                const auto skip = scan_window_prefix(window.bytes, error);
                if (error) return {};
                const auto input = window.bytes.substr(skip);
                const auto result = parse(input, window.offset + skip, window.exhausted, parse_flags_, ws_flags_);
                note_linefeed(result, input.size());
                return window_result(result.complete_prefix_length, skip);
            }

            CSVParseWindowResult parse_header(const CSVSourceWindow& window, size_t limit,
                CSVError& error) override {
                const size_t skip = scan_window_prefix(window.bytes, error);
                if (error || limit == 0) return window_result(0, skip);
                return parse_rows(window, skip, limit);
            }

            CSVParseWindowResult parse_bound(const CSVSourceWindow& window,
                BoundRowSink& sink, bool resume, CSVError& error) override {
                if (resume) {
                    if (sink.views) bound_scanner_->output_policy().resume_views(window.owner);
                    const auto result = bound_scanner_->resume_prefix(sink, window.exhausted);
                    note_linefeed(result, window.bytes.size());
                    return window_result(result.complete_prefix_length, 0);
                }
                if (!bound_scanner_) bound_scanner_.reset(new BoundScanner(parse_flags_, ws_flags_));
#if CSV_EXCEPTIONS_ENABLED
                const bool checked_bom = bom_scanned_;
                const bool pending_linefeed = pending_linefeed_;
#endif
                const size_t skip = scan_window_prefix(window.bytes, error);
                if (error) return {};
                const auto chunk = window.bytes.substr(skip);
                CSV_TRY {
                    const auto result = bound_scanner_->parse_prefix(chunk,
                        sink.views ? window.owner : std::shared_ptr<void>{}, sink,
                        ParserChunkOptions({}, window.offset + skip), 1, window.exhausted);
                    note_linefeed(result, chunk.size());
                    return window_result(result.complete_prefix_length, skip);
                }
                CSV_CATCH((...), {
                    // The driver did not advance past the BOM or split CRLF.
                    bom_scanned_ = checked_bom;
                    pending_linefeed_ = pending_linefeed;
                    throw;
                })
            }

#if CSV_ENABLE_THREADS
            CSVParseWindowResult parse_bound_window(const CSVSourceWindow& window, size_t budget,
                const ParseBoundWindow& parse, CSVError& error) override {
                const size_t skip = scan_window_prefix(window.bytes, error);
                if (error) return {};
                auto input = window;
                input.bytes.remove_prefix(skip);
                input.offset += skip;
                const size_t slice = speculative_slice_size(window, budget);
                if (input.bytes.size() > slice) {
                    const auto chunks = speculative::make_speculative_parse_chunks(
                        input.bytes, input.owner, slice, scanner_, input.offset);
                    const auto result = parse(input, parse_flags_, ws_flags_, task_pool(), chunks);
                    return window_result(finish_speculative_window(result, input.bytes.size()), skip);
                }
                const auto result = parse(input, parse_flags_, ws_flags_, {}, {});
                return window_result(finish_speculative_window(result, input.bytes.size()), skip);
            }
#endif
        private:
            CSVParseWindowResult parse_rows(const CSVSourceWindow& window, size_t skip, size_t limit) {
#if CSV_ENABLE_THREADS
                if (local_parser_) return parse_rows(*local_parser_, window, skip, limit);
#endif
                return parse_rows(serial_parser_, window, skip, limit);
            }

            template<class Parser>
            CSVParseWindowResult parse_rows(Parser& parser, const CSVSourceWindow& window,
                size_t skip, size_t limit) {
                const auto chunk = window.bytes.substr(skip);
                const auto offset = window.offset + skip;
                const auto result = limit
                    ? parser.parse_prefix(chunk, window.owner, parser.output(),
                        ParserChunkOptions({}, offset), limit, window.exhausted)
                    : parser.parse_chunk(chunk, window.owner, parser.output(), offset);
                note_linefeed(result, chunk.size());
                size_t consumed = result.complete_prefix_length;
                if (!limit && window.exhausted) {
                    parser.end_feed();
                    consumed = chunk.size();
                }
                // Published rows retain their data independently.
                parser.release_chunk();
                return window_result(consumed, skip);
            }

            // Source offsets include the BOM and the LF of a CRLF split
            // across windows. Neither byte sequence belongs to a record.
            size_t scan_window_prefix(csv::string_view chunk, CSVError& error) {
                if (!bom_scanned_) {
                    const size_t skip = get_bom_skip(chunk, utf8_bom_, error);
                    bom_scanned_ = !error;
                    return skip;
                }
                if (!pending_linefeed_ || chunk.empty()) return 0;
                pending_linefeed_ = false;
                return parse_flags_[chunk.front() + CHAR_OFFSET] == ParseFlags::NEWLINE ? 1 : 0;
            }

            static CSVParseWindowResult window_result(size_t consumed, size_t skipped) noexcept {
                CSVParseWindowResult result;
                result.complete_prefix_length = consumed + skipped;
                result.skipped_prefix_length = skipped;
                return result;
            }

            void note_linefeed(const ParserChunkResult& result, size_t chunk_size) noexcept {
                if (result.complete_prefix_length == chunk_size && result.ending_state.pending_linefeed) {
                    reset_with_initial_state({});
                    pending_linefeed_ = true;
                }
            }

#if CSV_ENABLE_THREADS
            const std::shared_ptr<parallel::IndexedTaskPool>& task_pool() {
                if (!task_pool_) {
                    task_pool_ = std::make_shared<parallel::IndexedTaskPool>(worker_count_);
                }
                return task_pool_;
            }

            size_t speculative_slice_size(const CSVSourceWindow& window, size_t budget) const noexcept {
                // For seekless input the highest offset read so far is the
                // lower bound on its size.
                if (!use_speculative_parallel_ || window.offset + window.bytes.size() < minimum_source_extent_) {
                    return window.bytes.size();
                }
                // A short request may reuse a larger preview or retained tail.
                const size_t window_size = std::max(budget, window.bytes.size());
                return window_size / worker_count_ + (window_size % worker_count_ != 0);
            }

            template<typename Parser, typename Output>
            size_t parse_speculative_window(Parser& parser, csv::string_view chunk,
                const std::shared_ptr<void>& owner, size_t base_offset, size_t slice_size,
                bool source_exhausted, Output& output) {
                const auto chunks = speculative::make_speculative_parse_chunks(
                    chunk, owner, slice_size, scanner_, base_offset);
                const auto result = parser.parse_chunks(chunks, output, source_exhausted);
                return finish_speculative_window(result, chunk.size());
            }

            size_t finish_speculative_window(const speculative::ParallelCSVParseResult& result, size_t chunk_size) {
                // The consumer may inspect diagnostics after the first batch is published.
                std::lock_guard<std::mutex> lock(diagnostics_mutex_);
                speculative_diagnostics_.merge(result.diagnostics);
                note_linefeed(ParserChunkResult({}, result.ending_state, result.complete_prefix_length), chunk_size);
                return result.complete_prefix_length;
            }
#endif

            CSVParserCore<RowCollection, EagerClassify> serial_parser_;
#if CSV_ENABLE_THREADS
            using LocalParser = CSVParserCore<SingleThreadDeque<CSVRow>, EagerClassify>;
            std::unique_ptr<LocalParser> local_parser_;
            mutable std::mutex diagnostics_mutex_;
#endif
            SpeculativeParseDiagnostics speculative_diagnostics_;

            /** Whether the first source window has been checked for a Unicode BOM. */
            bool bom_scanned_ = false;
            bool utf8_bom_ = false;
            bool pending_linefeed_ = false;
            ParseFlagMap parse_flags_;
            WhitespaceMap ws_flags_;
            std::unique_ptr<BoundScanner> bound_scanner_;
#if CSV_ENABLE_THREADS
            ColNamesPtr col_names_;
            speculative::SpeculativeScanner scanner_;
            bool use_speculative_parallel_ = false;
            size_t worker_count_ = 1;
            size_t minimum_source_extent_ = 0;
            std::shared_ptr<parallel::IndexedTaskPool> task_pool_;
            std::unique_ptr<speculative::ParallelCSVParser<EagerClassify>> speculative_parser_;
#endif
        };

        inline std::unique_ptr<ICSVParseOrchestrator> make_csv_parse_orchestrator(
            const ParseFlagMap& parse_flags,
            const WhitespaceMap& ws_flags,
            const CSVFormat& format,
            size_t source_size,
            const ColNamesPtr& col_names,
            bool enable_speculative_parallel,
            bool source_size_known
        ) {
            if (format.is_eager_field_classification_enabled()) {
                return std::unique_ptr<ICSVParseOrchestrator>(new CSVParseOrchestrator<true>(
                    parse_flags,
                    ws_flags,
                    format,
                    source_size,
                    col_names,
                    enable_speculative_parallel,
                    source_size_known
                ));
            }

            return std::unique_ptr<ICSVParseOrchestrator>(new CSVParseOrchestrator<false>(
                    parse_flags,
                    ws_flags,
                    format,
                    source_size,
                    col_names,
                    enable_speculative_parallel,
                    source_size_known
                ));
        }
        }
    }
}

namespace csv {
    namespace internals {
        namespace parser {
        /** A class for parsing CSV data from any std::istream, including
         *  non-seekable sources such as pipes and decompression filters.
         *
         *  @par Chunk boundary handling
         *  The unconsumed tail of each window is moved to the front before
         *  reading more bytes. Retaining it preserves incomplete records.
         *
         *  @par Format resolution
         *  The driver infers the delimiter and header row from the preview
         *  when not explicitly set. The first data window carries forward
         *  any unread bytes from the preview.
         */
        template<typename TStream>
        class StreamParser : public CSVParserDriverBase {
        public:
            StreamParser(
                TStream& source,
                const CSVFormat& format,
                const ColNamesPtr& col_names = nullptr
            ) : CSVParserDriverBase(format, col_names),
                source_(source) {
                this->resolve_format_from_head(format, read_preview(format.get_chunk_size()));
            }

            StreamParser(
                TStream& source,
                ParseFlagMap parse_flags,
                WhitespaceMap ws_flags
            ) : CSVParserDriverBase(parse_flags, ws_flags),
                source_(source) {
                this->parse_orchestrator_ = make_csv_parse_orchestrator(
                    this->parse_flags_,
                    this->whitespace_flags(),
                    CSVFormat(),
                    0,
                    nullptr,
                    false,
                    false
                );
            }

            void reset_with_initial_state(ParserDFAState state) noexcept {
                if (this->parse_orchestrator_) {
                    this->parse_orchestrator_->reset_with_initial_state(state);
                }
                else {
                    CSVParserDriverBase::reset_with_initial_state(state);
                }
            }

            void reset_with_initial_state(bool starts_in_quoted, bool in_escape = false) noexcept {
                this->reset_with_initial_state(ParserDFAState{ starts_in_quoted, in_escape });
            }

            ParserDFAState ending_state() const noexcept {
                return this->parse_orchestrator_
                    ? this->parse_orchestrator_->ending_state()
                    : CSVParserDriverBase::ending_state();
            }

        private:
            CSVSourceWindow read_preview(size_t budget) {
                CSVSourceWindow window;
                window.capacity = std::min(budget, CSV_HEAD_PREVIEW_SIZE);
                window.owner = allocate_input_buffer(window.capacity);
                auto* bytes = static_cast<char*>(window.owner.get());
                const size_t size = read_stream_bytes(source_, bytes, window.capacity, this->error_);
                window.bytes = csv::string_view(bytes, size);
                window.exhausted = source_.eof();
                window.preview = CSVSourceWindow::Preview::Stream;
                if (window.exhausted) this->source_size_ = size;
                return window;
            }

            size_t stream_window_size(size_t budget, size_t offset, size_t tail_size) const noexcept {
                const size_t full_size = std::max(budget, tail_size);
                const size_t threshold = this->format.format.get_speculative_parallel_min_bytes();
                if (budget <= CSV_CHUNK_SIZE_DEFAULT || !this->uses_automatic_source_budget()
                    || offset >= threshold || tail_size >= threshold - offset) {
                    return full_size;
                }

                // Keep demand small on a live stream. When an unfinished record fills
                // the window, grow until it completes or reaches the total budget.
                if (tail_size < CSV_CHUNK_SIZE_DEFAULT) return CSV_CHUNK_SIZE_DEFAULT;
                return tail_size + std::min(full_size - tail_size, tail_size);
            }

            CSVSourceWindow load_window(CSVSourceWindow& remainder, size_t budget) override {
                if (source_.eof()) {
                    if (source_.bad()) {
                        fail_static(this->error_, CSVErrorCode::ReadFailed, ERROR_STREAM_READ_FAILURE);
                    }
                    remainder.exhausted = true;
                    return remainder;
                }
                CSVSourceWindow window;
                window.offset = remainder.offset;
                const size_t tail_size = remainder.bytes.size();
                const size_t window_size = stream_window_size(budget, window.offset, tail_size);
                if (window_size < budget) window.staged_budget = window_size;
                if (remainder.owner.use_count() == 1 && remainder.capacity >= window_size) {
                    window.owner = remainder.owner;
                    window.capacity = remainder.capacity;
                    auto* data = static_cast<char*>(window.owner.get());
                    if (tail_size != 0 && remainder.bytes.data() != data) {
                        std::memmove(data, remainder.bytes.data(), tail_size);
                    }
                }
                else {
                    // Published CSVRows may keep their input storage. Preserve
                    // their views and carry only the unfinished record forward.
                    window.owner = allocate_input_buffer(window_size);
                    window.capacity = window_size;
                    if (tail_size != 0) {
                        std::memcpy(window.owner.get(), remainder.bytes.data(), tail_size);
                    }
                }

                auto* data = static_cast<char*>(window.owner.get());
                // Keep the carried tail valid if the stream throws before
                // the new window can be returned to the driver.
                window.bytes = csv::string_view(data, tail_size);
                remainder = window;
                size_t size = tail_size;
                while (size < window_size) {
                    const auto request = static_cast<size_t>(std::min<uintmax_t>(window_size - size,
                        (std::numeric_limits<std::streamsize>::max)()));
                    const size_t received = read_stream_bytes(source_, data + size, request, this->error_);
                    size += received;
                    if (received < request) break;
                }
                if (source_.bad()) {
                    fail_static(this->error_, CSVErrorCode::ReadFailed, ERROR_STREAM_READ_FAILURE);
                }
                window.exhausted = source_.eof() || size == 0;
                window.bytes = csv::string_view(data, size);
                return window;
            }

            bool probe_source_eof() override {
                // Probe only after the parser finds no complete record in a
                // full window. A live stream may wait for the next byte here.
                CSV_TRY {
                    source_.peek();
                }
                CSV_CATCH((const std::ios_base::failure&), {
                    if (!source_.eof() || source_.bad()) {
                        fail_static(this->error_, CSVErrorCode::ReadFailed, ERROR_STREAM_READ_FAILURE);
                        return false;
                    }
                })

                if (source_.bad() || (source_.fail() && !source_.eof())) {
                    fail_static(this->error_, CSVErrorCode::ReadFailed, ERROR_STREAM_READ_FAILURE);
                    return false;
                }

                return source_.eof();
            }

            static std::shared_ptr<void> allocate_input_buffer(size_t size) {
                return std::shared_ptr<void>(new char[size], std::default_delete<char[]>());
            }

            TStream& source_;
        };
        }
    }
}

/** The all encompassing namespace */
namespace csv {
    /** @class CSVReader
     *  @brief Main class for parsing CSVs from files and in-memory sources
     *
     *  All rows are compared to the column names for length consistency
     *  - By default, rows that are too short or too long are dropped
     *  - Custom behavior can be defined by overriding bad_row_handler in a subclass
     *
     *  **Streaming semantics:** CSVReader is a single-pass streaming reader.
     *  read_row(), read_chunk(), for_each_row() and iteration share one cursor.
     *  Each operation consumes the rows it delivers. The next operation starts
     *  at the next unread record. has_next_row()/try_has_next_row() can check for a
     *  logical next row without consuming it, but there is no rewind or seek.
     *
    *  **Ownership and sharing:** CSVReader is non-copyable and move-enabled. It manages
    *  live parsing state (worker thread, internal queue, and optional owned stream), so
    *  ownership transfer should be explicit. To share or transfer a reader, wrap it in a
    *  `std::unique_ptr<CSVReader>`:
     *  @code{.cpp}
     *  auto reader = std::make_unique<csv::CSVReader>("data.csv");
     *  process(std::move(reader));   // transfer ownership
     *  @endcode
     */
    class CSVReader {
        template<class> friend class internals::RowVisitor;
        template<class Record>
        using CanCollectRecord = std::integral_constant<bool,
            std::is_default_constructible<Record>::value &&
            (std::is_move_constructible<Record>::value || std::is_copy_constructible<Record>::value)>;

    public:
        /**
         * An input iterator capable of handling large files.
         * @note Created by CSVReader::begin() and CSVReader::end(), and by rows().
         *
         * @par Iterating over a file
         * @snippet tests/test_csv_iterator.cpp CSVReader Iterator 1
         *
         * @par Using with `<algorithm>` library
         * @snippet tests/test_csv_iterator.cpp CSVReader Iterator 2
         * 
         * @note This iterator is `std::input_iterator_tag` (single-pass) by design.
         *       Algorithms requiring ForwardIterator are not safe to use directly on it.
         *       Copy to `std::vector<CSVRow>` first when random-access algorithms are needed.
         *       See `include/internal/ARCHITECTURE.md` § "CSVReader::iterator is single-pass by design"
         *       for the full rationale.
         */
#if CSV_EXCEPTIONS_ENABLED
        template<class T>
        class row_iterator {
        public:
#ifndef DOXYGEN_SHOULD_SKIP_THIS
            using value_type = T;
            using difference_type = std::ptrdiff_t;
            using pointer = T*;
            using reference = T&;
            using iterator_category = std::input_iterator_tag;
#endif

            row_iterator() = default;
            row_iterator(CSVReader* reader) : reader_(reader) {}
            row_iterator(CSVReader* reader, T&& row)
                : reader_(reader), row_(std::move_if_noexcept(row)) {}

            /** Access the cached row. Advancing the iterator invalidates the reference. */
            CONSTEXPR_14 reference operator*() { return row_; }
            CONSTEXPR_14 reference operator*() const { return row_; }
            CSV_FORCE_INLINE pointer operator->() { return std::addressof(row_); }
            CSV_FORCE_INLINE pointer operator->() const { return std::addressof(row_); }

            /** Advance to the next row, fetching it from the reader as needed. */
            CSV_FORCE_INLINE row_iterator& operator++() {
                if (!reader_->read_row(row_))
                    reader_ = nullptr;
                return *this;
            }

            /** Advance while returning a copy of the iterator and its previous row.
             *  A previous row's borrowed text remains valid through this advance.
             */
            row_iterator operator++(int) {
                auto previous = *this;
                if (internals::supports_record_read<T>() && reader_->record_views_) {
                    auto& retain = reader_->record_views_->retain_previous;
                    struct ResetRetention {
                        bool& retain;
                        ~ResetRetention() { retain = false; }
                    } reset{retain};
                    retain = true;
                    ++*this;
                } else {
                    ++*this;
                }
                return previous;
            }

            CONSTEXPR bool operator==(const row_iterator& other) const noexcept {
                return reader_ == other.reader_;
            }

            CONSTEXPR bool operator!=(const row_iterator& other) const noexcept { return !operator==(other); }
        private:
            CSVReader* reader_ = nullptr;
            mutable T row_{};
        };

        using iterator = row_iterator<CSVRow>;

        /** Single-pass range borrowing a reader and consuming its rows. */
        template<class T>
        class row_range {
        public:
            explicit row_range(CSVReader& reader) noexcept : reader_(&reader) {}

            row_iterator<T> begin() const {
                row_iterator<T> first(reader_);
                ++first;
                return first;
            }

            row_iterator<T> end() const noexcept(std::is_nothrow_default_constructible<T>::value) {
                return {};
            }

        private:
            CSVReader* reader_;
        };
#endif

        /** @name Constructors
         *  Constructors for iterating over large files and parsing in-memory sources.
         */
         ///@{
        /** @brief Construct CSVReader from filename.
         * 
         * Native builds use CODE PATH 1 of 2: MmapParser with mio for maximum performance.
         * Emscripten builds fall back to the stream-based implementation because mmap is unavailable.
         *
         * During construction, parser installation performs an initial synchronous metadata
         * read so delimiter and header information are resolved before user reads begin.
         *
         * @note On native builds, bugs can exist in this path independently of the stream path.
         * @note When writing tests that validate I/O behavior, test both filename and stream constructors.
         * @see StreamParser for the stream-based alternative.
         */
        /** Open a reader, returning null on initialization failure.
         *  A borrowed stream must outlive the reader and any pending worker.
         *  In a no-exceptions build it must have a non-throwing exception mask.
         */
        static std::unique_ptr<CSVReader> try_open(
            csv::string_view filename, CSVError& error,
            const CSVFormat& format = CSVFormat::guess_csv()) {
        error.clear();
        std::unique_ptr<CSVReader> reader(new CSVReader());
        reader->open_file(filename, format);
        error = reader->error_;
        return error ? nullptr : std::move(reader);
    }

        template<typename TStream,
            csv::enable_if_t<std::is_base_of<std::istream, TStream>::value, int> = 0>
        static std::unique_ptr<CSVReader> try_open(
            TStream& source, CSVError& error,
            const CSVFormat& format = CSVFormat::guess_csv()) {
            error.clear();
            std::unique_ptr<CSVReader> reader(new CSVReader());
            reader->init_from_stream(source, format);
            error = reader->error_;
            return error ? nullptr : std::move(reader);
        }

        static std::unique_ptr<CSVReader> try_open(
            std::unique_ptr<std::istream> source, CSVError& error,
            const CSVFormat& format = CSVFormat::guess_csv()) {
        error.clear();
        if (!source) {
            internals::fail_static(error, CSVErrorCode::InvalidArgument, internals::ERROR_READER_NULL_STREAM);
            return nullptr;
        }
        std::unique_ptr<CSVReader> reader(new CSVReader());
        reader->owned_stream = std::move(source);
        reader->init_from_stream(*reader->owned_stream, format);
        error = reader->error_;
        return error ? nullptr : std::move(reader);
    }

#ifdef CSV_HAS_STD_EXPECTED
        template<typename Source>
        static std::expected<std::unique_ptr<CSVReader>, CSVError> try_open(
            Source&& source, const CSVFormat& format = CSVFormat::guess_csv()) {
            CSVError error;
            auto reader = try_open(std::forward<Source>(source), error, format);
            if (error) return std::unexpected(std::move(error));
            return reader;
        }
#endif

#if CSV_EXCEPTIONS_ENABLED
        CSVReader(csv::string_view filename, const CSVFormat& format = CSVFormat::guess_csv()) {
            open_file(filename, format);
            internals::throw_error(error_);
        }

        /** @brief Construct CSVReader from std::istream
         * 
         * Uses StreamParser. On native builds this is CODE PATH 2 of 2 and remains independent
         * from the filename-based mmap path. On Emscripten, the filename constructor also funnels
         * through this implementation.
         *
         *  @tparam TStream An input stream deriving from `std::istream`
         *  @note Delimiter/header guessing is still available by default via CSVFormat::guess_csv().
         *        For deterministic parsing of known dialects, pass an explicit CSVFormat.
         *  @note On native builds, tests that validate I/O behavior should cover both constructors
         *  @see MmapParser for the memory-mapped alternative
         */
        template<typename TStream,
            csv::enable_if_t<std::is_base_of<std::istream, TStream>::value, int> = 0>
        CSVReader(TStream& source, const CSVFormat& format = CSVFormat::guess_csv()) {
            init_from_stream(source, format);
            internals::throw_error(error_);
        }

        /** @brief Construct CSVReader from an owned std::istream
         *
         *  This is an opt-in safety switch for stream lifetime management.
         *  CSVReader takes ownership and guarantees the stream outlives parsing.
         */
        CSVReader(std::unique_ptr<std::istream> source,
            const CSVFormat& format = CSVFormat::guess_csv()) {
            owned_stream = std::move(source);
            if (!owned_stream)
                internals::throw_null_stream();
            init_from_stream(*owned_stream, format);
            internals::throw_error(error_);
        }
#endif
        ///@}

        CSVReader(const CSVReader&) = delete;             ///< Not copyable
        CSVReader& operator=(const CSVReader&) = delete;  ///< Not copyable

        /** Move constructor.
         *
         * Required so C++11 builds can return CSVReader by value from helpers like
         * csv::parse()/csv::parse_unsafe(), where copy elision is not guaranteed.
         *
         * Any active read scheduler on the source is joined before moving parser state to
         * avoid a thread continuing to run against the source object's address.
         */
        CSVReader(CSVReader&& other) noexcept {
            other.read_scheduler_.shutdown();
            this->move_state_from(other);
        }

        /** Move assignment.
         *
         * Joins active workers on both sides before transferring parser state.
         */
        CSVReader& operator=(CSVReader&& other) noexcept {
            if (this == &other) {
                return *this;
            }

            this->read_scheduler_.join();
            other.read_scheduler_.shutdown();
            this->move_state_from(other);

            return *this;
        }

        ~CSVReader() {
            this->read_scheduler_.join();
        }

        /** @name Retrieving CSV Rows */
        ///@{
        /** Retrieve the next CSV row, returning `true` while more rows are available.
         *
         * This is the lowest-level row-consumption API on `CSVReader`. Each successful
         * call overwrites `row` with the next parsed record in stream order.
         *
         * @returns `true` if a row was produced, `false` after end-of-stream is reached.
         *
         * @note This permanently consumes rows from the stream.
         *
         * @par Performance Notes
         * - Automatic CSVRow reads normally request 5,000,000 bytes per worker
         *   and can use 10,000,000 per worker for a long record or to read
         *   an entire file in a single window.
         *   Setting `CSVFormat::chunk_size()` fixes the total window size.
         * - For field-access performance details, read the documentation for
         *   `CSVRow` and `CSVField`.
         *
         * **Example:**
         * \snippet tests/test_read_csv.cpp CSVField Example
         */
#if CSV_EXCEPTIONS_ENABLED
        bool read_row(CSVRow &row) {
        return internals::checked_call([&](CSVError& error) { return try_read_row(row, error); });
    }
#endif
        /** Retrieve a row, distinguishing EOF (false, no error) from failure.
         *  A failure is terminal. Successfully consumed rows are not rolled back.
         */
        bool try_read_row(CSVRow& row, CSVError& error) {
        error.clear();
        if (active_plan_ || active_queue_) finish_special_read();
        while (this->check_for_rows()) {
            CSVRow candidate = records->pop();
            if (accept_ordinary_row(candidate)) {
                row = std::move(candidate);
                ++_n_rows;
                return true;
            }
        }

        error = error_;
        return false;
    }

        /** Check whether a logical next row is available without consuming it.
         *
         * This may read from the source and block while parsing completes. Rows
         * excluded by the active variable-column policy may be discarded while
         * searching for the next row that a consumption API would return.
         *
         * @returns `true` if the next call to a row-consumption API can produce a
         *          row, or `false` after ordinary exhaustion.
         *
         * @note This reader remains a single-consumer object. Do not call this
         *       concurrently with other reader operations.
         */
#if CSV_EXCEPTIONS_ENABLED
        bool has_next_row() {
        return internals::checked_call([&](CSVError& error) { return try_has_next_row(error); });
    }
#endif
        /** Check for a logical next row, distinguishing exhaustion from failure.
         *  This has the same blocking, filtering, and non-consumption semantics
         *  as has_next_row(). Returns false with a clear error at ordinary exhaustion.
         */
        bool try_has_next_row(CSVError& error) {
        error.clear();
        if (active_plan_ || active_queue_) finish_special_read();
        while (this->check_for_rows()) {
            CSVRow candidate;
            if (!this->records->try_copy_front(candidate)) {
                continue;
            }

            if (this->row_is_returnable(candidate)) {
                return true;
            }

            if (error_) {
                error = error_;
                return false;
            }

            // Keep this lookahead loop separate from try_read_row(): only callers
            // requesting a peek should pay for a front-row copy. Under the
            // single-consumer contract, the copied front remains first until
            // this discard, including when it belongs to a detached batch.
            records->pop();
            ++physical_record_;
        }

        error = error_;
        return false;
    }

        /** Bind destinations in order, or select source positions and names with column().
         *  Named bindings use the resolved header, including its case policy. Physical
         *  indices are zero-based. The destinations must outlive reads into the binding.
         */
        template<class... Args>
        internals::binding_for<Args...> try_bind_columns(CSVError& error, Args&&... args) const {
            internals::binding_for<Args...> result;
            result.configure(col_names, n_cols, error, std::forward<Args>(args)...);
            return result;
        }

#if CSV_EXCEPTIONS_ENABLED
        template<class... Args>
        internals::binding_for<Args...> bind_columns(Args&&... args) const {
            return internals::checked_call([&](CSVError& error) {
                return try_bind_columns(error, std::forward<Args>(args)...);
            });
        }
#endif

#ifdef CSV_HAS_REFLECTION
        /** Bind public data members by name, applying any member-specific header overrides.
         *
         *  Pass `ForcePrivate = true` to bind non-public members of a record the
         *  caller does not own and cannot annotate `[[=csv::Reflectable]]`. This is
         *  the per-call equivalent of the `CSV_ALLOW_PRIVATE` build macro, scoped to
         *  one binding instead of the whole translation unit. Use it only for types
         *  whose representation you understand; it bypasses the record's access control.
         */
        template<bool ForcePrivate = false, class Record, class... Renames>
        auto try_bind_record(CSVError& error, Record& record, const Renames&... renames) const {
            return internals::bind_reflected_columns<ForcePrivate>(*this, error, record, renames...);
        }
#if CSV_EXCEPTIONS_ENABLED
        template<bool ForcePrivate = false, class Record, class... Renames>
        auto bind_record(Record& record, const Renames&... renames) const {
            return internals::checked_call([&](CSVError& error) {
                return try_bind_record<ForcePrivate>(error, record, renames...);
            });
        }
#endif

        /** Consume the next row into `record`, forcing access to non-public members.
         *
         *  The per-call override for reading a reflected record whose fields are
         *  private and which you cannot annotate (for example a third-party type).
         *  Equivalent to try_read_row() otherwise. Fails to compile if `Record` is
         *  not a reflected record (a record_traits or factory type ignores this).
         */
        template<class Record>
        bool try_read_row_forced(Record& record, CSVError& error) {
            static_assert(internals::supports_record_read<Record, true>(),
                "try_read_row_forced requires a reflected record (no record_traits or factory).");
            auto* binding = record_binding_for<Record, false, true>(error);
            return binding && binding->read(*this, std::addressof(record), error);
        }

#if CSV_EXCEPTIONS_ENABLED
        /** Consume the next row into `record`, forcing access to non-public members. */
        template<class Record>
        bool read_row_forced(Record& record) {
            return internals::checked_call([&](CSVError& error) { return try_read_row_forced(record, error); });
        }

        /** Read a batch of reflected records, forcing access to non-public members.
         *  A zero row count clears the output and throws std::invalid_argument.
         */
        template<class Record>
        bool read_chunk_forced(std::vector<Record>& out, size_t max_rows) {
            return internals::checked_call([&](CSVError& error) {
                return try_read_chunk_forced(out, max_rows, error);
            });
        }

        /** Drain remaining reflected records, forcing access to non-public members. */
        template<class Record>
        std::vector<Record> deserialize_forced() {
            std::vector<Record> out;
            read_chunk_forced(out, (std::numeric_limits<size_t>::max)());
            return out;
        }
#endif

        /** Read a batch of reflected records, forcing access to non-public members. */
        template<class Record>
        bool try_read_chunk_forced(std::vector<Record>& out, size_t max_rows, CSVError& error) {
            static_assert(internals::supports_record_read<Record, true>(),
                "try_read_chunk_forced requires a reflected record (no record_traits or factory).");
            return read_mapped_chunk<true>(out, max_rows, error);
        }
#endif

        /** Consume one record. A CSV conversion or width error preserves all destinations.
         *  Error context numbers data records from one and physical columns from zero.
         */
        template<class... T>
        bool try_read_row(CSVBinding<T...>& binding, CSVError& error) {
            if (!binding.matches(col_names))
                return internals::fail_static(error, CSVErrorCode::InvalidArgument,
                    "This column binding does not belong to the reader.");
            return try_read_binding(binding, error, [&binding](typename CSVBinding<T...>::Record& row) {
                binding.publish_values(row, &binding.published_, nullptr, binding.destinations_);
            });
        }

#if CSV_EXCEPTIONS_ENABLED
        template<class... T>
        bool read_row(CSVBinding<T...>& binding) {
            return internals::checked_call([&](CSVError& error) { return try_read_row(binding, error); });
        }

        /** Consume the next row into the mapped members of `record`. */
        template<class Record, csv::enable_if_t<internals::supports_record_read<Record>(), int> = 0>
        bool read_row(Record& record) {
            return internals::checked_call([&](CSVError& error) { return try_read_row(record, error); });
        }
#endif

        /** Consume the next row into the mapped members of `record`.
         *
         *  Specialize csv::record_traits to map members. With C++26 reflection
         *  enabled, a record without a specialization maps its direct data members
         *  by name. All of those members must be writable public fields of supported
         *  types. Returns false with a clear error at ordinary EOF.
         *  Failure and EOF preserve the destination. String views published by
         *  this overload stay valid until the next successful direct record read
         *  from this reader or until its state is destroyed.
         */
        template<class Record, csv::enable_if_t<internals::supports_record_read<Record>(), int> = 0>
        bool try_read_row(Record& record, CSVError& error) {
            auto* binding = record_binding_for<Record>(error);
            return binding && binding->read(*this, std::addressof(record), error);
        }

        /** Consume the next row and assign `record` from its static factory.
         *
         *  Selected when `Record` declares `static Record from_csv_row(const CSVRow&)`
         *  and is move- or copy-assignable. For immutable records (e.g. with const
         *  members) use try_read_record() or the batch APIs, which construct in place.
         *  Failure and EOF preserve `record`.
         */
        template<class Record, csv::enable_if_t<internals::uses_record_factory<Record>() &&
            (std::is_move_assignable<Record>::value || std::is_copy_assignable<Record>::value),
            int> = 0>
        bool try_read_row(Record& record, CSVError& error) {
            CSVRow row;
            if (!try_read_row(row, error)) return false;
            record = Record::from_csv_row(row);
            return true;
        }

#if CSV_EXCEPTIONS_ENABLED
        /** Consume the next row and assign `record` from its static factory. */
        template<class Record, csv::enable_if_t<internals::uses_record_factory<Record>() &&
            (std::is_move_assignable<Record>::value || std::is_copy_assignable<Record>::value),
            int> = 0>
        bool read_row(Record& record) {
            return internals::checked_call([&](CSVError& error) { return try_read_row(record, error); });
        }
#endif

#ifdef CSV_HAS_CXX17
        /** Consume one row and construct a factory record, or std::nullopt at EOF.
         *
         *  Works for immutable factory records (const members, no default ctor)
         *  because it constructs rather than assigns, and never invokes the factory
         *  on an unread row. Returns std::nullopt at ordinary EOF and on failure;
         *  inspect `error` to distinguish the two.
         *
         *  @note Requires C++17 or later.
         */
        template<class Record, csv::enable_if_t<internals::uses_record_factory<Record>(), int> = 0>
        std::optional<Record> try_read_record(CSVError& error) {
            CSVRow row;
            if (!try_read_row(row, error)) return std::nullopt;
            return Record::from_csv_row(row);
        }

#if CSV_EXCEPTIONS_ENABLED
        /** Consume one row and construct a factory record, or std::nullopt at EOF.
         *  Throws on a CSV error; returns std::nullopt only at ordinary EOF.
         */
        template<class Record, csv::enable_if_t<internals::uses_record_factory<Record>(), int> = 0>
        std::optional<Record> read_record() {
            return internals::checked_call([&](CSVError& error) { return try_read_record<Record>(error); });
        }
#endif
#endif

        /** Clear `out` and build a batch of records with their static factory. */
        template<class Record, csv::enable_if_t<internals::uses_record_factory<Record>(), int> = 0>
        bool try_read_chunk(std::vector<Record>& out, size_t max_rows, CSVError& error) {
            out.clear();
            if (!validate_chunk_size(max_rows, error)) return false;
            if (error_) { error = error_; return false; }
            std::vector<CSVRow> rows;
            bool produced = false;
            while (out.size() < max_rows) {
                const size_t want = max_rows - out.size();
                if (!try_read_chunk(rows, want, error)) break;
                produced = true;
                for (CSVRow& row : rows) out.push_back(Record::from_csv_row(row));
            }
            return produced && !error;
        }

#if CSV_EXCEPTIONS_ENABLED
        /** Build a batch of factory records. Throws on a CSV error, keeping the accepted prefix. */
        template<class Record, csv::enable_if_t<internals::uses_record_factory<Record>(), int> = 0>
        bool read_chunk(std::vector<Record>& out, size_t max_rows) {
            if (max_rows == 0) { out.clear(); return false; }
            return internals::checked_call([&](CSVError& error) { return try_read_chunk(out, max_rows, error); });
        }

        /** Read every remaining row into a vector of `Record`, choosing the applicable path.
         *
         *  Works for reflected/record_traits records and for factory records alike.
         *  Equivalent to draining the reader; see the std::vector conversion operator.
         */
        template<class Record, csv::enable_if_t<internals::supports_record_read<Record>() ||
            internals::uses_record_factory<Record>(), int> = 0>
        std::vector<Record> deserialize() {
            std::vector<Record> out;
            read_chunk(out, (std::numeric_limits<size_t>::max)());
            return out;
        }
#endif

        /** Read up to `max_rows` rows into a caller-owned batch buffer.
         *
         * This is the easiest way to process a CSV in bounded batches without
         * materializing the entire file. Each call clears `out`, then appends up
         * to `max_rows` newly parsed rows in stream order.
         *
         * @returns `true` if this call produced any rows. Returns `false` only
         *          after end-of-stream is reached and no rows were produced.
         *          A final partial chunk still returns `true`.
         *
         * @param[out] out Destination batch buffer. Existing contents are discarded.
         * @param[in] max_rows Maximum number of rows to place into `out`.
         *
         * @note Like read_row(), this permanently consumes rows from the stream.
         *
         * **Example:**
         * \snippet tests/test_read_csv_file.cpp CSVReader read_chunk Example
         */
#if CSV_EXCEPTIONS_ENABLED
        bool read_chunk(std::vector<CSVRow>& out, size_t max_rows) {
        if (max_rows == 0) { out.clear(); return false; }
        return internals::checked_call([&](CSVError& error) { return try_read_chunk(out, max_rows, error); });
    }

        /** Read a batch of mapped records. Throws on a CSV error and leaves the accepted prefix. */
        template<class Record, csv::enable_if_t<internals::supports_record_read<Record>(), int> = 0>
        bool read_chunk(std::vector<Record>& out, size_t max_rows) {
            if (max_rows == 0) { out.clear(); return false; }
            return internals::checked_call([&](CSVError& error) { return try_read_chunk(out, max_rows, error); });
        }

        /** Collect remaining CSVRow objects or mapped records in input order.
         *  CSVRow keeps its input storage alive. Mapped records require owning
         *  text and must be default-constructible and movable or copyable.
         *  As with read_chunk(), a failed read throws and does not rewind the
         *  reader. At EOF the result is empty.
         */
        template<class Record, csv::enable_if_t<std::is_same<Record, CSVRow>::value ||
            internals::supports_record_read<Record>() ||
            internals::uses_record_factory<Record>(), int> = 0,
            csv::enable_if_t<CanCollectRecord<Record>::value, int> = 0>
        explicit operator std::vector<Record>() {
            std::vector<Record> out;
            if (parser && !error_ && physical_record_ == 0) {
                // Even non-consuming lookahead can have started a worker.
                read_scheduler_.join();
                const size_t hint = parser->record_capacity_hint(
                    sizeof(Record), !std::is_same<Record, CSVRow>::value);
                if (hint && hint <= out.max_size()) {
                    try {
                        out.reserve(hint);
                    } catch (const std::bad_alloc&) {
                        // A short first sample can overestimate the final allocation.
                        // Let normal vector growth report any actual allocation failure.
                    }
                }
            }
            // A result too large for the vector must fail instead of returning a prefix.
            read_chunk(out, (std::numeric_limits<size_t>::max)());
            return out;
        }

        /** Read the first available row and return an iterator positioned on it. */
        iterator begin() {
        return rows().begin();
    }

        /** Return the past-the-end iterator. */
        CSV_CONST iterator end() const noexcept;

        /** Consume rows as `T` through a single-pass range. The reader must outlive
         *  the range and its iterators. Conversion follows the corresponding
         *  read_row() overload. `T` must be default-constructible and copyable.
         *  In `*it++`, borrowed text refers to the previous record and remains valid
         *  until the next successful direct record read or until reader state is destroyed.
         */
        template<class T = CSVRow>
        row_range<T> rows() & noexcept { return row_range<T>(*this); }
#endif
        /** Clear out and read a batch. Failure may leave a successfully consumed prefix.
         *  max_rows must be nonzero. Inspect error even when out contains rows.
         */
        bool try_read_chunk(std::vector<CSVRow>& out, size_t max_rows, CSVError& error) {
        out.clear();
        if (!validate_chunk_size(max_rows, error)) return false;
        if (active_plan_ || active_queue_) finish_special_read();

        const auto prepare = [&out, max_rows](size_t count) {
            const size_t needed = out.size() + count;
            if (out.capacity() < needed) {
                const size_t limit = std::min(max_rows, out.max_size());
                const size_t growth = std::min(out.capacity(), limit - out.capacity());
                out.reserve(std::max(needed, out.capacity() + growth));
            }
        };
        const auto append = [this, &out](CSVRow row) {
            if (accept_ordinary_row(row)) {
                out.push_back(std::move(row));
                ++_n_rows;
            }
            return !error_;
        };
        drain_reader_chunks(*records, [this] { parser->next_rows(); },
            out, max_rows, prepare, append);

        error = error_;
        return !error && !out.empty();
    }

        /** Clear `out` and read up to `max_rows` mapped records in stream order.
         *  Each record starts value-initialized. The record must be default-constructible
         *  and movable or copyable. Use owning strings for mapped text in a batch.
         *  A mapping to a borrowed string view is rejected before consuming rows.
         *  `max_rows` must be nonzero. Pass the maximum `size_t` to read all remaining rows.
         *  The vector grows as rows are appended. A CSV error returns false and may
         *  leave an already consumed prefix in `out`.
         *  Ordinary EOF clears `error` and returns true only if this call produced rows.
         */
        template<class Record, csv::enable_if_t<internals::supports_record_read<Record>(), int> = 0>
        bool try_read_chunk(std::vector<Record>& out, size_t max_rows, CSVError& error) {
            return read_mapped_chunk<false>(out, max_rows, error);
        }

        ///@}

        /** @name CSV Metadata */
        ///@{
        /** Return the resolved parsing format for this CSV source.
         *
         * The returned format includes the inferred delimiter and header, active
         * column names, and total input budget. Reusing an automatic budget on a
         * new reader scales it for that reader's worker count.
         */
        CSVFormat get_format() const {
        CSVFormat new_format = this->_format;

        // The public setters make column names and the header row mutually
        // exclusive. Set both directly to preserve the resolved format.
        new_format.col_names = this->col_names->get_col_names();
        new_format.header = this->_format.header;

        return new_format;
    }

        /** Return the active column names in CSV order. */
        const std::vector<std::string>& get_col_names() const{
            static const std::vector<std::string> empty_col_names;
            return (this->col_names) ? this->col_names->get_col_names() : empty_col_names;
        }

        /** Internal accessor for preserving resolved column-name lookup policy across helper types. */
        internals::ConstColNamesPtr col_names_ptr() const noexcept {
            return this->col_names;
        }

        /** Return the index of `col_name`, or `csv::CSV_NOT_FOUND` if absent. */
        int index_of(csv::string_view col_name) const {
            return this->col_names->index_of(col_name);
        }
        ///@}

        /** Visit remaining data rows in order on the calling thread.
         *
         *  The callback receives a CSVRowView. All borrowed text expires
         *  when it returns. Return void to visit every row, bool to
         *  continue (true) or stop successfully (false), or CSVError to
         *  continue on success and stop on error. A successful stop consumes
         *  the delivered row. The next read starts at the following record.
         *
         *  Prefer void for a full scan. Stoppable callbacks use bounded
         *  serial reads and disable parallel window prefetching even when
         *  they always continue. A stop may wait for in-flight workers.
         *
         *  Do not read from, move or destroy this reader inside a callback.
         *  Callback exceptions propagate unchanged. Errors and exceptions
         *  end traversal and leave the reader in a failed state.
         *
         *  @return An empty error on completion or intentional stop, or
         *          the first reader or callback error.
         */
        template<class Callback>
        CSVError for_each_row(Callback&& callback);

        /** @name CSV Metadata: Attributes */
        ///@{
        /** Whether no data rows have been successfully returned yet.
         *
         *  This is historical consumption metadata equivalent to `n_rows() == 0`;
         *  it does not report whether unread rows remain. Use has_next_row() or
         *  try_has_next_row() for non-consuming lookahead.
         */
        CONSTEXPR bool empty() const noexcept { return this->n_rows() == 0; }

        /** Retrieves the number of rows that have been read so far */
        CONSTEXPR size_t n_rows() const noexcept { return this->_n_rows; }

        /** Whether or not CSV was prefixed with a UTF-8 bom */
        bool utf8_bom() const noexcept { return this->parser->utf8_bom(); }

        /** Return speculative-parsing counters for filename-backed readers. */
        internals::SpeculativeParseDiagnostics speculative_diagnostics() const noexcept {
            return this->parser ? this->parser->speculative_diagnostics()
                : internals::SpeculativeParseDiagnostics();
        }

        /** Return the number of parser worker threads used by the active parser. */
        size_t parse_worker_count() const noexcept {
            return this->parser ? this->parser->parse_worker_count() : 1;
        }
        ///@}

    protected:
        /**
         * \defgroup csv_internal CSV Parser Internals
         * @brief Internals of CSVReader. Only maintainers and those looking to
         *        extend the parser should read this.
         * @{
         */

        /** Sets this reader's column names and associated data */
        void set_col_names(const std::vector<std::string>& names) {
        this->col_names->set_policy(this->_format.get_column_name_policy());
        this->col_names->set_col_names(names);
        this->n_cols = names.size();
        record_binding_.reset();
    }

        /** @name CSV Settings **/
        ///@{
        CSVFormat _format;
        ///@}

        /** @name Parser State */
        ///@{
        /** Pointer to a object containing column information */
        internals::ColNamesPtr col_names = std::make_shared<internals::ColNames>();

        /** Helper class which actually does the parsing */
        std::unique_ptr<internals::parser::CSVParserDriverBase> parser = nullptr;

        /** Queue of parsed CSV rows */
        std::unique_ptr<internals::ReaderQueue<CSVRow>> records;

        /**
         * Optional owned stream used by two paths:
         *  1) Emscripten filename-constructor fallback to stream parsing
         *  2) Opt-in ownership constructor taking std::unique_ptr<std::istream>
         */
        std::unique_ptr<std::istream> owned_stream = nullptr;

        size_t n_cols = 0;  /**< The number of columns in this CSV */
        size_t _n_rows = 0; /**< How many rows (minus header) have been read so far */

        /** @name Worker Reading Functions
         *
         *  Functions that actively drive parser execution and produce rows.
         */
        ///@{
        bool read_csv(size_t bytes = internals::CSV_CHUNK_SIZE_DEFAULT) {
        // Protected entry point for derived readers. Preserve worker completion
        // notification on both normal and exceptional exits.
        if (active_plan_ || active_queue_) finish_special_read();
        read_scheduler_.join();
        read_scheduler_.rethrow_exception_if_any();
        // Keep the current window available for width diagnostics until its queue drains.
        if (records->has_rows() || error_ || !parser || parser->eof() || bytes == 0) return true;
        publish_rows(*records, [this, bytes] {
            // A smaller request can leave a record for a later full-budget read.
            parser->next(std::min(bytes, _chunk_size));
        });
        return true;
    }
        ///@}

        /**@}*/

    private:
        CSVReader() = default;
        CSVError error_;
        // Binding plans determine the staged record type at runtime. The
        // reader needs type erasure only when changing consumption modes.
        std::shared_ptr<const void> active_plan_;
        // With a plan this holds staged bound records. Without a plan it
        // holds unread callback batches after a successful stop. Both
        // provide the next resident offset when changing read modes.
        std::shared_ptr<void> active_queue_;
        bool (*next_offset_)(void*, size_t&) = nullptr;
        size_t physical_record_ = 0;
        struct RecordBinding {
            using ReadChunk = bool (*)(RecordBinding&, CSVReader&, void*, size_t, CSVError&);

            RecordBinding(const void* record_type, ReadChunk chunk_reader)
                : type(record_type), read_chunk(chunk_reader) {}
            virtual ~RecordBinding() = default;
            virtual bool read(CSVReader&, void*, CSVError&) = 0;
            const void* const type;
            const ReadChunk read_chunk;
        };

        // Retain only the last implicit mapping. Published views survive a change
        // of mapping until a new direct record is successfully published.
        std::unique_ptr<RecordBinding> record_binding_;
        struct RecordViews {
            std::shared_ptr<void> current;
            std::shared_ptr<void> previous;
            bool retain_previous = false;
        };
        std::unique_ptr<RecordViews> record_views_;

        template<class Record>
        static const void* record_type() noexcept {
            static char identity;
            return &identity;
        }

        template<class Record, bool Batch = false, bool ForcePrivate = false>
        CSV_FORCE_INLINE RecordBinding* record_binding_for(CSVError& error) {
            if ((!record_binding_ || record_binding_->type != record_type<Record>() ||
                (Batch && !record_binding_->read_chunk)) &&
                !configure_record_binding<Record, Batch, ForcePrivate>(error)) return nullptr;
            return record_binding_.get();
        }

        template<bool ForcePrivate, class Record>
        bool read_mapped_chunk(std::vector<Record>& out, size_t max_rows, CSVError& error) {
            out.clear();
            if (!validate_chunk_size(max_rows, error)) return false;
            if (error_) { error = error_; return false; }
            auto* binding = record_binding_for<Record, true, ForcePrivate>(error);
            return binding && binding->read_chunk(*binding, *this, std::addressof(out), max_rows, error);
        }

        template<class Row, class... T>
        struct TypedRecordBinding final : RecordBinding {
            template<bool Batch>
            explicit TypedRecordBinding(std::integral_constant<bool, Batch> batch, T Row::*... members)
                : RecordBinding(record_type<Row>(), chunk_reader(batch)), members_(members...) {}

            bool read(CSVReader& reader, void* destination, CSVError& error) override {
                return reader.try_read_binding(binding_, error,
                    [&, destination](typename CSVBinding<T...>::Record& row) {
                        std::shared_ptr<void>* published = nullptr;
                        constexpr size_t views = CSVBinding<T...>::view_count;
                        IF_CONSTEXPR (views != 0) {
                            if (!reader.record_views_) reader.record_views_.reset(new RecordViews);
                            auto& storage = *reader.record_views_;
                            if (storage.retain_previous) {
                                // Postfix needs the old bytes through this successful read.
                                storage.current.swap(storage.previous);
                            }
                            published = &storage.current;
                        }
                        binding_.publish_values(row, published, static_cast<Row*>(destination), members_);
                    });
            }

            CSVBinding<T...> binding_;
            std::tuple<T Row::*...> members_;

        private:
            // Instantiate vector operations only when the batch API is used. A scalar
            // read into an existing record does not require copying or moving it.
            static ReadChunk chunk_reader(std::false_type) noexcept { return nullptr; }
            static ReadChunk chunk_reader(std::true_type) noexcept { return &collect_chunk; }

            static bool collect_chunk(RecordBinding& binding, CSVReader& reader, void* destination,
                size_t max_rows, CSVError& error) {
                using CanCollect = std::integral_constant<bool,
                    CSVBinding<T...>::view_count == 0 && CanCollectRecord<Row>::value>;
                return static_cast<TypedRecordBinding&>(binding).collect(
                    reader, destination, max_rows, error, CanCollect{});
            }

            bool collect(CSVReader& reader, void* destination, size_t max_rows,
                CSVError& error, std::true_type) {
                auto& out = *static_cast<std::vector<Row>*>(destination);
                const auto append = [this, &out](typename CSVBinding<T...>::Record& staged) {
                    Row record{};
                    binding_.publish_values(staged, nullptr, std::addressof(record), members_);
                    using PushValue = typename std::conditional<std::is_move_constructible<Row>::value,
                        Row&&, const Row&>::type;
                    out.push_back(static_cast<PushValue>(record));
                };
                return reader.try_read_binding_chunk(binding_, out, max_rows, error, append);
            }

            bool collect(CSVReader&, void*, size_t, CSVError& error, std::false_type) {
                return internals::fail_static(error, CSVErrorCode::InvalidArgument,
                    CSVBinding<T...>::view_count
                    ? "read_chunk() requires owning mapped text; use std::string for batch records."
                    : "read_chunk() requires a default-constructible record that can be moved or copied.");
            }
        };

        template<class Row, bool Batch>
        struct RecordBinder {
            const CSVReader& reader;
            std::unique_ptr<RecordBinding>& binding;
            CSVError& error;

            template<class... Owner, class... T>
            void operator()(const internals::RecordColumn<Owner, T>&... columns) const {
                if (error) return;
                if (binding) {
                    internals::fail_static(error, CSVErrorCode::InvalidArgument,
                        "A record mapping must bind its columns in one call.");
                    return;
                }
                // The constructor accepts only member pointers implicitly convertible to Row's.
                std::unique_ptr<TypedRecordBinding<Row, T...>> candidate(
                    new TypedRecordBinding<Row, T...>(std::integral_constant<bool, Batch>{}, columns.member...));
                if (candidate->binding_.configure(reader.col_names, reader.n_cols, error, columns...))
                    binding = std::move(candidate);
            }
        };

        template<class Row, bool Batch, bool ForcePrivate = false>
        bool configure_record_binding(CSVError& error) {
            error.clear();
            if (error_) { error = error_; return false; }
            std::unique_ptr<RecordBinding> candidate;
            RecordBinder<Row, Batch> binder{*this, candidate, error};
            internals::reflection::visit_columns<Row, ForcePrivate, true>(binder);
            if (error) return false;
            if (!candidate)
                return internals::fail_static(error, CSVErrorCode::InvalidArgument,
                    "A record mapping must bind at least one column.");
            record_binding_ = std::move(candidate);
            return true;
        }

        bool accept_width(size_t width, csv::string_view raw) {
        const auto policy = this->_format.variable_column_policy;
        if (policy == VariableColumnPolicy::KEEP_NON_EMPTY) return width != 0;
        if (width == n_cols) return true;
        if (policy == VariableColumnPolicy::THROW) {
            return internals::fail(error_, CSVErrorCode::RowLengthMismatch,
                internals::make_prefixed_message(width < n_cols ? internals::ERROR_ROW_TOO_SHORT
                    : internals::ERROR_ROW_TOO_LONG, raw));
        }
        return policy != VariableColumnPolicy::IGNORE_ROW;
    }
        bool accept_queued_width(size_t width, size_t offset, size_t length) {
        if (_format.variable_column_policy != VariableColumnPolicy::THROW || width == n_cols) {
            return accept_width(width, {});
        }
        read_scheduler_.join();
        return accept_width(width, parser->resident_text(offset).substr(0, length));
    }
        CSV_FORCE_INLINE bool matches_nonempty_width(size_t width) const noexcept {
            return width == n_cols && width != 0;
        }
        void finish_special_read();
        bool read_buffered_row(CSVRow& row) {
        finish_special_read();
        do {
            while (records->has_rows()) {
                CSVRow candidate = records->pop();
                if (accept_ordinary_row(candidate)) {
                    row = std::move(candidate);
                    return true;
                }
                if (error_) return false;
            }
            read_scheduler_.join();
        } while (records->has_rows());
        read_scheduler_.rethrow_exception_if_any();
        if (parser->error()) error_ = parser->error();
        return false;
    }

        template<class Binding, class Publish>
        bool read_buffered_binding(Binding& binding, const Publish& publish) {
            CSVRow row;
            if (!read_buffered_row(row) ||
                !binding.convert_ordinary(physical_record_, row, error_, publish)) return false;
            ++_n_rows;
            return true;
        }

        template<class Binding, class Publish>
        bool try_read_binding(Binding& binding, CSVError& error, const Publish& publish) {
            error.clear();
            if (error_) { error = error_; return false; }
            if (active_plan_.get() != binding.plan_.get()) {
                if (read_buffered_binding(binding, publish)) return true;
                if (error_) { error = error_; return false; }
                activate_binding(binding);
            }
            const bool ok =
#if CSV_ENABLE_THREADS
                active_queue_ ? read_threaded_binding(binding, publish) :
#endif
                binding.plan_->dense ? read_dense_binding(binding, publish) :
                read_serial_binding(binding, publish);
            if (!ok) error = error_;
            return ok;
        }

        template<class Binding, class Row, class Publish>
        bool try_read_binding_chunk(Binding& binding, std::vector<Row>& out, size_t max_rows,
            CSVError& error, const Publish& publish) {
            if (active_plan_.get() != binding.plan_.get()) {
                while (out.size() < max_rows && read_buffered_binding(binding, publish)) {}
                if (error_) { error = error_; return false; }
                if (out.size() == max_rows) return true;
                activate_binding(binding);
            }
#if CSV_ENABLE_THREADS
            if (active_queue_) {
                read_threaded_binding_chunk(binding, out, max_rows, publish);
            } else
#endif
            if (binding.plan_->dense) {
                while (out.size() < max_rows && read_dense_binding(binding, publish)) {}
            } else {
                while (out.size() < max_rows && read_serial_binding(binding, publish)) {}
            }
            error = error_;
            return !error && !out.empty();
        }

#if CSV_ENABLE_THREADS
        template<class Binding>
        using BoundQueue = internals::ReaderQueue<typename Binding::Record>;
#endif

        template<class Binding>
        void activate_binding(const Binding& binding) {
#if CSV_ENABLE_THREADS
            if (records->shared()) {
                using Queue = BoundQueue<Binding>;
                active_queue_ = std::make_shared<Queue>();
                next_offset_ = [](void* ptr, size_t& offset) {
                    auto& queue = *static_cast<Queue*>(ptr);
                    if (!queue.has_rows()) return false;
                    offset = queue.pop().source_offset;
                    return true;
                };
            }
#endif
            active_plan_ = binding.plan_;
        }

        template<class Binding, class Publish>
        CSV_FORCE_INLINE bool commit_read_binding(Binding& binding, typename Binding::Record& row,
            const Publish& publish) {
            if (!binding.commit(physical_record_, row, error_, publish)) return false;
            ++_n_rows;
            return true;
        }

        template<class Binding, class Publish>
        CSV_FORCE_INLINE bool read_dense_binding(Binding& binding, const Publish& publish) {
            if (!parser->next_typed(*binding.plan_, binding.staged_))
                return read_serial_binding(binding, publish);
            ++physical_record_;
            return commit_read_binding(binding, binding.staged_, publish);
        }

        template<class Binding, class Publish>
        bool read_serial_binding(Binding& binding, const Publish& publish) {
            auto sink = binding.serial_sink();
            while (parser->next_bound(_chunk_size, sink)) {
                ++physical_record_;
                const size_t width = binding.staged_.width;
                if (!matches_nonempty_width(width)) {
                    if (!accept_width(width, binding.raw_)) {
                        if (error_) return false;
                        continue;
                    }
                }
                return commit_read_binding(binding, binding.staged_, publish);
            }
            error_ = parser->error();
            return false;
        }

#if CSV_ENABLE_THREADS
        template<class Binding>
        struct BoundReadWindow {
            // The queue and plan outlive the worker independently of the binding
            // and its caller-owned destinations.
            CSVReader& reader;
            BoundQueue<Binding>& queue;

            void operator()() const {
                const auto& plan = *static_cast<const typename Binding::Plan*>(reader.active_plan_.get());
                reader.parser->next_bound_window(reader._chunk_size, plan, *queue.shared());
            }
        };

        template<class Record>
        CSV_FORCE_INLINE bool accept_bound_record(const Record& row) {
            ++physical_record_;
            return matches_nonempty_width(row.width) ||
                accept_queued_width(row.width, row.source_offset, row.raw_length);
        }

        template<class Binding, class Publish>
        bool read_threaded_binding(Binding& binding, const Publish& publish) {
            auto& queue = *static_cast<BoundQueue<Binding>*>(active_queue_.get());
            const BoundReadWindow<Binding> parse{*this, queue};
            while (ensure_queued_rows(queue, parse)) {
                auto row = queue.pop();
                if (accept_bound_record(row)) return commit_read_binding(binding, row, publish);
                if (error_) return false;
            }
            return false;
        }

        template<class Binding, class Row, class Publish>
        void read_threaded_binding_chunk(Binding& binding, std::vector<Row>& out, size_t max_rows,
            const Publish& publish) {
            auto& queue = *static_cast<BoundQueue<Binding>*>(active_queue_.get());
            const BoundReadWindow<Binding> parse{*this, queue};
            drain_reader_chunks(queue, parse, out, max_rows, [](size_t) {},
                [this, &binding, &publish](typename Binding::Record&& staged) {
                    if (accept_bound_record(staged)) return commit_read_binding(binding, staged, publish);
                    return !error_;
                });
            // Consumed staging slots can still own strings from skipped records or
            // swapped destinations. Release them when the detached batch is done.
            if (error_ || queue.local().empty()) queue.local().clear();
        }
#endif

        // Release waiting consumers even when the source throws. The scheduler
        // transports the exception to the caller after the worker has finished.
        template<class Queue, class Parse>
        static void publish_rows(Queue& queue, const Parse& parse) {
            queue.notify_all();
            CSV_TRY { parse(); }
            CSV_CATCH((...), { queue.kill_all(); throw; })
            queue.kill_all();
        }

        template<class Queue, class Parse>
        bool request_rows(Queue& queue, Parse parse) {
            if (read_scheduler_.wait_if_active([&queue] { return queue.is_waitable(); },
                [&queue] { queue.wait(); })) return true;
            read_scheduler_.join();
            if (queue.has_rows()) return true;
            read_scheduler_.rethrow_exception_if_any();
            if (!source_can_read_more()) return false;
            read_scheduler_.run([&queue, parse] { publish_rows(queue, parse); },
                [&queue] { queue.notify_all(); });
            return true;
        }

        template<class Queue, class Parse>
        CSV_FORCE_INLINE bool ensure_queued_rows(Queue& queue, const Parse& parse) {
            while (!queue.has_rows()) {
                if (!request_rows(queue, parse)) return false;
            }
            return true;
        }

        template<class Queue, class Parse, class Row, class Prepare, class Consume>
        void drain_reader_chunks(Queue& queue, const Parse& parse, std::vector<Row>& out,
            size_t max_rows, const Prepare& prepare, const Consume& consume) {
            while (out.size() < max_rows && !error_ && ensure_queued_rows(queue, parse)) {
                drain_reader_batch(queue, max_rows - out.size(), prepare, consume);
            }
        }

        template<class Queue, class Prepare, class Consume>
        void drain_reader_batch(Queue& queue, size_t remaining,
            const Prepare& prepare, const Consume& consume) {
            const size_t count = queue.prepare_batch(remaining);
            prepare(count);
            for (size_t i = 0; i < count; ++i) {
                if (!consume(std::move(queue.local().take_front()))) break;
            }
        }

        void open_file(csv::string_view filename, const CSVFormat& format) {
#if defined(__EMSCRIPTEN__)
        owned_stream.reset(new std::ifstream(std::string(filename), std::ios::binary));
        if (!*owned_stream) {
            internals::fail(error_, CSVErrorCode::OpenFailed,
                internals::make_prefixed_message(internals::ERROR_CANNOT_OPEN_FILE, filename));
            return;
        }
        init_from_stream(*owned_stream, format);
#else
        init_parser(std::unique_ptr<internals::parser::CSVParserDriverBase>(
            new internals::parser::MmapParser(filename, format, col_names)));
#endif
    }

        /** @name Reader Scheduling: Flags and State */
        ///@{
        size_t _chunk_size = internals::CSV_CHUNK_SIZE_DEFAULT; /**< Current chunk size in bytes */
        internals::CSVReadScheduler read_scheduler_;
        ///@}

        void move_state_from(CSVReader& other) noexcept {
            active_plan_ = std::move(other.active_plan_);
            active_queue_ = std::move(other.active_queue_);
            next_offset_ = other.next_offset_;
            physical_record_ = other.physical_record_;
            record_binding_ = std::move(other.record_binding_);
            record_views_ = std::move(other.record_views_);
            this->_format = std::move(other._format);
            this->error_ = std::move(other.error_);
            this->col_names = std::move(other.col_names);
            this->parser = std::move(other.parser);
            this->records = std::move(other.records);
            this->owned_stream = std::move(other.owned_stream);
            this->n_cols = other.n_cols;
            this->_n_rows = other._n_rows;
            this->_chunk_size = other._chunk_size;
            this->read_scheduler_.set_threading_enabled(records && records->shared());
            this->read_scheduler_.adopt_exception(other.read_scheduler_.take_exception());
            other.reset_after_move();
        }

        void reset_after_move() noexcept {
            this->n_cols = 0;
            this->_n_rows = 0;
            this->_chunk_size = internals::CSV_CHUNK_SIZE_DEFAULT;
        }

        /** @name Format and Header Helpers
         *
         *  Parser bootstrap and metadata/header handling shared across mmap and stream paths.
         */
        ///@{
        /** Shared parser installation after source-specific bootstrap has completed
         *  in concrete parser implementations.
         */
        void init_parser(std::unique_ptr<internals::parser::CSVParserDriverBase> parser_impl) {
        if (parser_impl->error()) {
            error_ = parser_impl->error();
            return;
        }
        const auto& resolved = parser_impl->get_resolved_format();
        this->_format = resolved.format;
        this->_chunk_size = this->_format.get_chunk_size();
        this->n_cols = resolved.n_cols;

        if (!this->_format.col_names.empty()) {
            this->set_col_names(this->_format.col_names);
        }

        this->parser = std::move(parser_impl);
        records.reset(new internals::ReaderQueue<CSVRow>(resolved.background));
        read_scheduler_.set_threading_enabled(resolved.background);
        this->parser->set_output(*records);
        this->initial_read();
    }

        template<typename TStream,
            csv::enable_if_t<std::is_base_of<std::istream, TStream>::value, int> = 0>
        void init_from_stream(TStream& source, const CSVFormat& format) {
            this->init_parser(
                std::unique_ptr<internals::parser::CSVParserDriverBase>(
                    new internals::parser::StreamParser<TStream>(source, format, this->col_names)
                )
            );
        }

        /** Read until the header row is consumed (or EOF) to get metadata */
        void initial_read() {
        // Issue #337: A single read window may end before the header row when
        // earlier rows are long, so keep reading until the header is consumed.
        size_t remaining = _format.header < 0 ? 0 : static_cast<size_t>(_format.header) + 1;
        do {
            parser->next_header(_chunk_size, remaining);
            if (parser->error()) {
                error_ = parser->error();
                return;
            }
            if (remaining && !records->has_rows() && !parser->eof()) {
                internals::fail(error_, CSVErrorCode::RowTooLarge,
                    internals::make_row_larger_than_chunk_message(this->_chunk_size));
                return;
            }
            while (remaining && records->has_rows()) {
                CSVRow row = parser->pop_header_row();
                if (!row.data) {
                    internals::packed_row_too_large(error_);
                    return;
                }
                if (--remaining == 0 && col_names->empty()) set_col_names(row);
            }
        } while (remaining && !parser->eof());
    }

        ///@}

        /** @name Reading Helpers
         *
         *  Shared consumer-side logic used by both single-row and batch reads.
         */
        ///@{
        // A THROW-policy mismatch records a terminal error in error_.
        CSV_FORCE_INLINE bool row_is_returnable(const CSVRow& candidate) {
            const size_t width = candidate.size();
            if (matches_nonempty_width(width)) return true;
            if (!candidate.data) return internals::packed_row_too_large(error_);
            return accept_queued_width(width, candidate.byte_offset(), candidate.raw_length());
        }

        /** Count a consumed physical record and apply the variable-column policy. */
        CSV_FORCE_INLINE bool accept_ordinary_row(const CSVRow& candidate) {
            ++physical_record_;
            return row_is_returnable(candidate);
        }

        /**
         * Wait for a row to become available, returning false at EOF or on error.
         */
        CSV_FORCE_INLINE bool check_for_rows() {
            return !error_ && (records->has_rows() || wait_for_rows());
        }

        bool wait_for_rows() {
        // A request can complete without a row. Only the consumer removes rows,
        // so once one is available the caller can safely consume it.
        do {
            if (!request_rows(*records, [this] { parser->next_rows(); })) return false;
        } while (!records->has_rows());
        return true;
    }
        bool source_can_read_more() {
        // Callers join the scheduler before inspecting parser state.
        if (parser->error()) { error_ = parser->error(); return false; }
        if (parser->eof()) return false;
        return true;
    }

        static bool validate_chunk_size(size_t max_rows, CSVError& error) {
        error.clear();
        return max_rows != 0 || internals::fail_static(error, CSVErrorCode::InvalidArgument,
            "read_chunk() requires a non-zero row count.");
    }
        ///@}
    };

    #if defined(CSV_HAS_CXX20) && CSV_EXCEPTIONS_ENABLED
    static_assert(
        internals::csv_write_rows_input_range<CSVReader>,
        "CSVReader must remain compatible with csv::DelimWriter::write_rows()."
    );
    #endif
}

#ifdef CSV_HAS_CXX20
#include <ranges>
#endif

namespace csv {
namespace internals {
    // Keep the field itself alive through conversion: a DataFrameCell may
    // own an edited string, so a view into a temporary cell would dangle.
    template<typename Field>
    class CheckedFieldValue {
    public:
        template<typename Row>
        CheckedFieldValue(Row& row, size_t index, CSVError& error)
            : field_(row.try_field(index, error)), error_(&error) {}

        template<typename Consumer>
        void with_view(Consumer&& consumer) const {
            // A failed try_field() need not return a readable field. Consume
            // immediately so even an owning get_sv() result outlives the call.
            if (!*error_) std::forward<Consumer>(consumer)(field_.get_sv());
        }

    private:
        Field field_;
        const CSVError* error_;
    };

    /** Borrow a row and error state for synchronous, single-pass field access.
     *  A failed access ends iteration and preserves the first error. Consumers
     *  must check that error before accepting any values already consumed.
     */
    template<typename Row>
    class CheckedFieldRange {
        using field_type = typename std::decay<decltype(std::declval<Row&>()
            .try_field(size_t{0}, std::declval<CSVError&>()))>::type;

    public:
        using field_value = CheckedFieldValue<field_type>;

        class iterator {
        public:
            using iterator_category = std::input_iterator_tag;
            using value_type = field_value;
            using difference_type = std::ptrdiff_t;
            using reference = field_value;
            using pointer = void;

            iterator() = default;
            iterator(const CheckedFieldRange* owner, size_t index)
                : owner_(owner), index_(index) {}

            field_value operator*() const {
                return field_value(*owner_->row_, index_, *owner_->error_);
            }

            iterator& operator++() {
                if (!owner_->failed()) ++index_;
                return *this;
            }

            iterator operator++(int) {
                iterator previous = *this;
                ++*this;
                return previous;
            }

            bool operator==(const iterator& other) const {
                return owner_ == other.owner_
                    && (index_ == other.index_ || (owner_ && owner_->failed()));
            }

            bool operator!=(const iterator& other) const { return !(*this == other); }

        private:
            const CheckedFieldRange* owner_ = nullptr;
            size_t index_ = 0;
        };

        CheckedFieldRange(Row& row, CSVError& error)
            : row_(&row), error_(&error) {
            if (error) return;
            // Validate even zero-width proxies, before asking for their size.
            if (!record_valid(row, 0)) {
                fail_static(error, CSVErrorCode::InvalidProxy, "CSV row or column proxy is invalid.");
                return;
            }
            size_ = row.size();
        }

        iterator begin() const { return iterator(this, 0); }
        iterator end() const { return iterator(this, size_); }

    private:
        template<typename T>
        static auto record_valid(const T& row, int) -> decltype(row.is_valid(), bool()) {
            return row.is_valid();
        }

        template<typename T>
        static bool record_valid(const T&, long) { return true; }

        bool failed() const { return static_cast<bool>(*error_); }

        Row* row_;
        CSVError* error_;
        size_t size_ = 0;
    };

    template<typename Row>
    CheckedFieldRange<Row> checked_field_range(Row& row, CSVError& error) {
        return CheckedFieldRange<Row>(row, error);
    }
}
}

namespace csv {
    template<typename KeyType>
    class DataFrame;
    template<typename KeyType>
    class DataFrameColumn;
    template<typename KeyType>
    class DataFrameRow;
}

namespace csv {
namespace internals {
    CSV_INLINE_VARIABLE int DECIMAL_PLACES = 5;

        /** Compute 10 to the power of an integral exponent. */
        // CSV_CONST permits caching results by argument value. A reference
        // would key on the address of a changing digit counter under GCC.
        template<typename T>
        CSV_CONST CONSTEXPR_14
        long double pow10(T n) noexcept {
            static_assert(std::is_integral<T>::value, "pow10 only supports integral exponents");

            long double multiplicand = n > 0 ? 10 : 0.1,
                ret = 1;
            T iterations = n > 0 ? n : -n;

            for (T i = 0; i < iterations; i++) {
                ret *= multiplicand;
            }

            return ret;
        }

        template<>
        CSV_CONST CONSTEXPR_14
        long double pow10(unsigned n) noexcept {
            long double multiplicand = n > 0 ? 10 : 0.1,
                ret = 1;

            for (unsigned i = 0; i < n; i++) {
                ret *= multiplicand;
            }

            return ret;
        }

        /** Calculate the absolute value of a number. */
        template<typename T = int>
        inline T csv_abs(T x) {
            using std::abs;
            return abs(x);
        }

        /** Calculate the number of digits in a number. */
        template<
            typename T,
            csv::enable_if_t<std::is_arithmetic<T>::value, int> = 0
        >
        int num_digits(T x)
        {
            x = csv_abs(x);
            int digits = 0;
            for (; x >= 1; digits++)
                x /= 10;

            return (x == 0) ? 1 : digits;
        }

        /** to_string() for unsigned integers */
        template<typename T,
            csv::enable_if_t<std::is_unsigned<T>::value, int> = 0>
        inline std::string to_string(T value) {
            std::string digits_reverse = "";
            if (value == 0) return "0";

            for (; value > 0; value /= 10)
                digits_reverse += (char)('0' + (value % 10));

            return std::string(digits_reverse.rbegin(), digits_reverse.rend());
        }

        /** to_string() for signed integers */
        template<
            typename T,
            csv::enable_if_t<std::is_integral<T>::value && std::is_signed<T>::value, int> = 0
        >
        inline std::string to_string(T value) {
            return (value >= 0) ? to_string(static_cast<unsigned long long>(value))
                : "-" + to_string(0ULL - static_cast<unsigned long long>(value));
        }

        /** Digits of a non-negative whole number of any size.
         *  Dividing by powers of 10 gives wrong digits once these are no longer exact.
         */
        inline std::string integral_digits(long double value) {
            // Largest power of 10 that fits in an unsigned long long
            if (value < 1e19L) return to_string(static_cast<unsigned long long>(value));

            // Without decimals the output does not depend on the locale
            const int length = std::snprintf(nullptr, 0, "%.0Lf", value);
            std::string digits(static_cast<size_t>(length) + 1, '\0');
            std::snprintf(&digits[0], digits.size(), "%.0Lf", value);
            digits.pop_back(); // Null terminator
            return digits;
        }

    /** to_string() for floating point numbers */
    template<
        typename T,
        csv::enable_if_t<std::is_floating_point<T>::value, int> = 0
    >
    inline std::string to_string(T value) {
        if (std::isnan(value)) return "nan";
        if (std::isinf(value)) return (value < 0) ? "-inf" : "inf";

        std::string result = "";

            long double integral_part;
            long double fractional_part = csv_abs(std::modf((long double)value, &integral_part));

            const long double scale = pow10(DECIMAL_PLACES);
            long double rounded_fractional = std::round(fractional_part * scale);

            // Work with the absolute value of the integral part so digit extraction
            // and carry both work correctly for negative numbers.
            long double abs_integral = csv_abs(integral_part);

            // Carry rounding overflow from fractional digits into integral digits.
            if (rounded_fractional >= scale) {
                abs_integral += 1;
                rounded_fractional = 0;
            }

            // Integral part
            if (value < 0) result = "-";

            result += integral_digits(abs_integral);

            // Decimal part
            result += ".";

            if (rounded_fractional > 0) {
                for (int n_digits = DECIMAL_PLACES; n_digits > 0; n_digits--) {
                    int digit = (int)(std::fmod(rounded_fractional, pow10(n_digits)) / pow10(n_digits - 1));
                    result += (char)('0' + digit);
                }
            }
            else {
                result += "0";
            }

        return result;
    }
}

/** Sets how many places after the decimal will be written for floating point numbers. */
#ifdef CSV_HAS_CXX17
inline void set_decimal_places(int precision) {
#else
static inline void set_decimal_places(int precision) {
#endif
    internals::DECIMAL_PLACES = precision;
}

namespace internals {
    template<typename T, typename = void>
    struct has_checked_csv_fields : std::false_type {};

    template<typename T>
    struct has_checked_csv_fields<T, csv::void_t<
        decltype(std::declval<const typename std::remove_reference<T>::type&>().size()),
        decltype(std::declval<const typename std::remove_reference<T>::type&>()
            .try_field(size_t{0}, std::declval<CSVError&>()).get_sv())>> : std::true_type {};

    template<typename T>
    struct is_data_frame : std::false_type {};

    template<typename KeyType>
    struct is_data_frame<DataFrame<KeyType>> : std::true_type {};

    template<typename T>
    struct is_data_frame_row : std::false_type {};

    template<typename KeyType>
    struct is_data_frame_row<DataFrameRow<KeyType>> : std::true_type {};

    /** SFINAE trait: detects if a type is iterable (has std::begin/end). */
    template<typename T, typename = void>
    struct is_iterable : std::false_type {};

    template<typename T>
    struct is_iterable<T, csv::void_t<
        decltype(std::begin(std::declval<const T&>())),
        decltype(std::end(std::declval<const T&>()))>> : std::true_type {};

    /** Tuple-like types are handled separately from iterable ranges. */
    template<typename T, typename = void>
    struct is_tuple : std::false_type {};

    template<typename T>
    struct is_tuple<T, csv::void_t<decltype(std::tuple_size<T>::value)>> : std::true_type {};

}

/** @name CSV Writing */
///@{
    /** 
     *  Class for writing delimiter separated values files
     *
     *  To write formatted strings, one should
     *   -# Initialize a DelimWriter with respect to some output stream 
     *   -# Call write_row() on std::vector<std::string>s of unformatted text
     *
     *  @tparam OutputStream The output stream, e.g. `std::ofstream`, `std::stringstream`
     *  @tparam Delim        The delimiter character
     *  @tparam Quote        The quote character
     *  @par Hint
     *  Use the aliases csv::CSVWriter<OutputStream> to write CSV
     *  formatted strings and csv::TSVWriter<OutputStream>
     *  to write tab separated strings
     *
     *  @par Example w/ std::vector, std::deque, std::list
     *  @snippet test_write_csv.cpp CSV Writer Example
     *
     *  @par Example w/ std::tuple
     *  @snippet test_write_csv.cpp CSV Writer Tuple Example
     */
    template<class OutputStream, char Delim, char Quote>
    class DelimWriter {
    public:
        /** Construct a DelimWriter over the specified output stream. */

        DelimWriter(OutputStream& _out, bool _quote_minimal = true)
            : out(&_out), quote_minimal(_quote_minimal) {}

        /** Construct a DelimWriter that owns an output file stream. */
#if CSV_EXCEPTIONS_ENABLED
        template<typename T = OutputStream,
            csv::enable_if_t<std::is_same<T, std::ofstream>::value, int> = 0>
        DelimWriter(const std::string& filename, bool _quote_minimal = true)
            : DelimWriter(std::unique_ptr<OutputStream>(new OutputStream(filename, std::ios::out)),
                _quote_minimal) {
            if (!owned_out->is_open())
                internals::throw_failed_open_for_writing(filename);
        }
#endif

        /** Open an owned output file, returning null on failure.
         *  The returned writer owns its stream. Use try_close() to observe final I/O errors.
         */
        template<typename T = OutputStream,
            csv::enable_if_t<std::is_same<T, std::ofstream>::value, int> = 0>
        static std::unique_ptr<DelimWriter> try_open(
            const std::string& filename, CSVError& error, bool quote_minimal = true
        ) {
            error.clear();
            std::unique_ptr<OutputStream> stream(new OutputStream(filename, std::ios::out));
            if (!stream->is_open()) {
                internals::fail(error, CSVErrorCode::OpenFailed,
                    std::string(internals::ERROR_FAILED_OPEN_WRITE) + filename);
                return nullptr;
            }
            return std::unique_ptr<DelimWriter>(new DelimWriter(std::move(stream), quote_minimal));
        }

        DelimWriter(const DelimWriter&) = delete;
        DelimWriter& operator=(const DelimWriter&) = delete;

        DelimWriter(DelimWriter&& other) noexcept
            : owned_out(std::move(other.owned_out)),
            out(other.out),
            quote_minimal(other.quote_minimal),
            auto_flush_(other.auto_flush_),
            batch_buffer_(std::move(other.batch_buffer_)) {
            if (owned_out && out) {
                out = owned_out.get();
            }
            other.out = nullptr;
            other.quote_minimal = true;
        }

        DelimWriter& operator=(DelimWriter&& other) noexcept {
            if (this == &other) return *this;

            owned_out = std::move(other.owned_out);
            out = other.out;
            quote_minimal = other.quote_minimal;
            auto_flush_ = other.auto_flush_;
            batch_buffer_ = std::move(other.batch_buffer_);

            if (owned_out && out) {
                out = owned_out.get();
            }

            other.out = nullptr;
            other.quote_minimal = true;
            return *this;
        }

        /** Configure whether each write operation flushes the underlying stream. */
        DelimWriter& set_auto_flush(bool value) & noexcept {
            this->auto_flush_ = value;
            return *this;
        }

        /** Configure whether each write operation flushes the underlying stream. */
        DelimWriter&& set_auto_flush(bool value) && noexcept {
            this->auto_flush_ = value;
            return std::move(*this);
        }

        /** Return whether each write operation flushes the underlying stream. */
        bool get_auto_flush() const noexcept {
            return this->auto_flush_;
        }

        /** Best-effort flush. Use try_flush() or try_close() to observe errors. */
        ~DelimWriter() {
            // A failed write can have emitted a prefix. Never retry its buffered bytes
            // during destruction; the caller has already received the I/O failure.
            if (!out || !ready_for_destruction(*out, 0)) return;
            CSV_TRY {
                flush_batch();
                out->flush();
            }
            CSV_CATCH((...), {
                // Destruction must not replace an active exception or terminate a caller
                // that already handled a checked I/O failure.
            })
        }

        /** Write a C-style array of strings as one delimited row. */
        template<typename T, size_t N>
        DelimWriter& operator<<(const T (&record)[N]) {
            write_range_impl(record);
            return *this;
        }

        /** Write a std::array of strings as one delimited row. */
        template<typename T, size_t N>
        DelimWriter& operator<<(const std::array<T, N>& record) {
            write_range_impl(record);
            return *this;
        }

        /** Write a complete DataFrame: visible column names followed by visible rows.
         *  Sparse edits and row selections are included. A frame with no rows still
         *  writes its header. The writer's delimiter, quoting, and buffering settings
         *  apply, and auto-flush flushes the stream once at the end of the document.
         */
#if CSV_EXCEPTIONS_ENABLED
        template<typename KeyType>
        DelimWriter& operator<<(const DataFrame<KeyType>& frame) {
            append_range_fields(frame.columns());
            end_record();
            flush_batch_if_needed();

#ifdef CSV_HAS_CXX20
            return write_rows(frame);
#else
            for (const auto& row : frame) {
                append_frame_fields(row);
                end_record();
                flush_batch_if_needed();
            }
            finish_write_call();
            return *this;
#endif
        }

#endif

        /** Write a row from any single-row argument accepted by operator<<
         *  (std::vector, std::array, std::tuple, C-array, C++20 range, etc.).
         *  Use operator<< when exceptions are enabled, or try_write_frame() in
         *  either exception mode, for a complete DataFrame.
         *
         *  @code
         *  writer.write_row(my_vector);
         *  writer.write_row(my_tuple);
         *  @endcode
         *
         *  SFINAE ensures this overload is only viable when the argument type
         *  is accepted by an existing operator<< overload.
         */
        template<typename T,
            csv::enable_if_t<!internals::is_data_frame<typename std::decay<T>::type>::value, int> = 0>
        auto write_row(T&& record) -> decltype(*this << std::forward<T>(record)) {
            return *this << std::forward<T>(record);
        }

        /** Write a row from a variadic list of mixed-type values.
         *
         *  Requires at least two arguments; for a single container or tuple,
         *  use the single-argument overload above.
         *
         *  @code
         *  writer.write_row("Alice", 30, 1.75, "Paris");
         *  @endcode
         */
        template<typename T, typename U, typename... Rest>
        DelimWriter& write_row(T&& first, U&& second, Rest&&... rest) {
            this->write_tuple<0>(std::forward_as_tuple(
                std::forward<T>(first), std::forward<U>(second), std::forward<Rest>(rest)...));
            return *this;
        }

        /** Write one mapped record as a delimited data row (no header).
         *
         *  The inverse of CSVReader's typed read. `Record` maps its fields through a
         *  `to_csv_fields()` member, a csv::record_traits specialization, or C++26
         *  reflection honoring [[=csv::Rename]] and [[=csv::Transient]]. Fields are
         *  written in the mapping's order. Use write_record_header() once first for
         *  a header row, or serialize() to emit both.
         */
        template<typename Record,
            csv::enable_if_t<internals::supports_record_write<typename std::decay<Record>::type>(),
                int> = 0>
        DelimWriter& write_record(const Record& record) {
            append_record_fields(record);
            return finish_record();
        }

        /** Write the header row (mapped column names) for `Record`. */
        template<typename Record,
            csv::enable_if_t<internals::reflection::record_write_has_header<Record>(), int> = 0>
        DelimWriter& write_record_header() {
            write_record_header_fields<Record, false>();
            return finish_record();
        }

        /** Write one reflected record, forcing serialization of non-public members.
         *
         *  The write-side counterpart to CSVReader::read_row_forced: emits a record
         *  whose fields are private and which you cannot annotate [[=csv::Reflectable]]
         *  (for example a third-party type). Serialization reads the member values;
         *  it does not mutate the record.
         */
        template<typename Record>
        DelimWriter& write_record_forced(const Record& record) {
            static_assert(internals::supports_record_write<Record, true>(),
                "write_record_forced requires a reflected record (no record_traits or factory).");
            append_record_fields<true>(record);
            return finish_record();
        }

        /** Write the header row for `Record`, forcing access to non-public members. */
        template<typename Record>
        DelimWriter& write_record_header_forced() {
            static_assert(internals::supports_record_write<Record, true>(),
                "write_record_header_forced requires a reflected record (no record_traits or factory).");
            write_record_header_fields<Record, true>();
            return finish_record();
        }

#ifdef CSV_HAS_CXX20
        /** Write many rows using a shared batch buffer.
         *
         *  Accepts any input_range whose elements are either:
         *   - ranges of string-like fields, or
         *   - row-like objects exposing to_sv_range().
         *
         *  Buffered writers flush the batch when it grows large or when this call ends.
         *  Auto-flushing writers additionally flush the underlying stream once at the
         *  end of the bulk call.
         *
         *  Passing a DataFrame writes data rows only. Use operator<< to include
         *  its column names as a header.
         *
         *  @note Requires C++20 or later.
         */
        template<std::ranges::input_range Rows>
            requires internals::csv_write_rows_input_range<Rows>
        DelimWriter& write_rows(Rows&& rows) {
            for (auto&& row : rows) {
                append_row_like(row);
                flush_batch_if_needed();
            }

            finish_write_call();
            return *this;
        }

        /** Write a range of string-like fields as one delimited row.
         *
         *  Accepts any input_range whose elements are convertible to csv::string_view.
         *  This includes std::vector<std::string>, std::vector<csv::string_view>,
         *  std::array, C++20 views, etc.
         */
        template<std::ranges::input_range Range>
        DelimWriter& operator<<(Range&& container)
            requires std::ranges::input_range<Range>
                && std::convertible_to<std::ranges::range_reference_t<Range>, csv::string_view> {
            write_range_impl(container);
            return *this;
        }

        /** Write a row-like object that exposes to_sv_range(). */
        template<typename RowLike>
        DelimWriter& operator<<(const RowLike& row)
            requires internals::has_to_sv_range<RowLike>
                && (!internals::csv_string_field_range<RowLike>) {
            append_row_like(row);
            finish_write_call();
            return *this;
        }
#else
        /** Write a range of string-like fields as one delimited row.
         *
         *  Accepts any input_range whose elements are convertible to csv::string_view.
         *  This includes std::vector<std::string>, std::vector<csv::string_view>,
         *  std::array, C++20 views, etc.
         *
         *  @note Available before C++20 through compile-time overload selection.
         */
        template<typename Range>
        typename std::enable_if<
            internals::is_iterable<Range>::value 
            && !internals::is_tuple<Range>::value
            && !std::is_same<Range, std::string>::value
            && !std::is_same<Range, csv::string_view>::value,
            DelimWriter&
        >::type operator<<(const Range& record) {
            write_range_impl(record);
            return *this;
        }
#endif

        /** @copydoc operator<< */
        template<typename... T>
        DelimWriter& operator<<(const std::tuple<T...>& record) {
            this->write_tuple<0, T...>(record);
            return *this;
        }

        /** Flushes the written data. */
        void flush() {
            flush_batch();
            out->flush();
        }

        /** Write the same inputs accepted by write_row(), reporting stream failures.
         *  CSVRow and DataFrame row/column proxies are accepted directly in C++11
         *  and later in either exception mode. Field-access failures discard the
         *  current buffered record while preserving previously buffered records.
         *  With buffering enabled, success means accepted into the buffer; try_flush()
         *  or try_close() observes completion. Output already written is not rolled back.
         *  Checked operations require a stream exposing fail(). In exception-disabled
         *  builds, standard streams must have their exception mask disabled.
         */
        template<typename T,
            csv::enable_if_t<internals::has_checked_csv_fields<T>::value, int> = 0>
        bool try_write_row(CSVError& error, T&& record) {
            return this->checked_write(error, std::forward<T>(record));
        }

        template<typename... Args>
        auto try_write_row(CSVError& error, Args&&... args)
            -> decltype(this->write_row(std::forward<Args>(args)...), bool()) {
            return this->checked_write(error, std::forward<Args>(args)...);
        }

        /** Write a complete DataFrame, including its header, and report failures.
         *  Visible edits and structural column changes are preserved. A frame with
         *  no data rows still writes its header.
         */
        template<typename KeyType>
        bool try_write_frame(const DataFrame<KeyType>& frame, CSVError& error) {
            return this->checked_write(error, frame);
        }

#ifdef CSV_HAS_CXX20
        /** Write a batch using the same accepted row ranges and buffering policy as write_rows(). */
        template<std::ranges::input_range Rows>
            requires (internals::csv_write_rows_input_range<Rows>
                || internals::has_checked_csv_fields<std::ranges::range_reference_t<Rows>>::value)
        bool try_write_rows(Rows&& rows, CSVError& error) {
            return this->checked_operation(error, [this, &rows, &error]() {
                for (auto&& row : rows) {
                    if (!this->append_checked_row(row, error, 0)) return false;
                    this->flush_batch_if_needed();
                    if (!this->check_write_status(error)) return false;
                }
                this->finish_write_call();
                return true;
            });
        }
#endif

        /** Flush buffered data and the stream, reporting I/O errors. */
        bool try_flush(CSVError& error) {
            return this->checked_operation(error, [this]() {
                this->flush();
                return true;
            });
        }

        /** Flush and close an owned output file, including after a flush failure.
         *  Borrowed streams remain the caller's responsibility to close.
         *  Further checked operations on a closed writer report InvalidArgument.
         */
        template<typename T = OutputStream,
            csv::enable_if_t<std::is_same<T, std::ofstream>::value, int> = 0>
        bool try_close(CSVError& error) {
            error.clear();
            if (!owned_out || !out) {
                return internals::fail_static(error, CSVErrorCode::InvalidArgument,
                    "try_close() requires an open, owned output file.");
            }

            const bool flushed = this->try_flush(error);
            // Detach before closing so neither close errors nor a failed flush can
            // trigger a second write from the writer's destructor.
            out = nullptr;
            CSV_TRY {
                owned_out->close();
            }
            CSV_CATCH((const std::ios_base::failure& failure), {
                if (flushed) internals::fail(error, CSVErrorCode::WriteFailed, failure.what());
                return false;
            })
            if (!flushed) return false;
            if (owned_out->fail()) {
                return internals::fail_static(error, CSVErrorCode::WriteFailed, "Failed to close CSV output.");
            }
            return true;
        }

    private:
        DelimWriter(std::unique_ptr<OutputStream> stream, bool quote_minimal)
            : owned_out(std::move(stream)), out(owned_out.get()), quote_minimal(quote_minimal) {}

        // These probes preserve support for lightweight custom output streams in
        // the existing unchecked API. Only checked calls require fail().
        template<typename Stream>
        static auto exceptions_disabled(const Stream& stream, int)
            -> decltype(stream.exceptions(), bool()) {
            return stream.exceptions() == std::ios_base::goodbit;
        }

        template<typename Stream>
        static bool exceptions_disabled(const Stream&, long) { return true; }

        template<typename Stream>
        static auto ready_for_destruction(const Stream& stream, int)
            -> decltype(stream.fail(), bool()) {
#if CSV_EXCEPTIONS_ENABLED
            return !stream.fail();
#else
            return !stream.fail() && exceptions_disabled(stream, 0);
#endif
        }

        template<typename Stream>
        static bool ready_for_destruction(const Stream&, long) { return true; }

        template<typename Fn>
        bool checked_operation(CSVError& error, Fn&& operation) {
            error.clear();
            if (!out) {
                return internals::fail_static(error, CSVErrorCode::InvalidArgument, "CSV output is closed.");
            }
#if !CSV_EXCEPTIONS_ENABLED
            if (!exceptions_disabled(*out, 0)) {
                return internals::fail_static(error, CSVErrorCode::InvalidArgument,
                    "Checked CSV output requires a stream with exceptions disabled.");
            }
#endif
            if (out->fail()) {
                return internals::fail_static(error, CSVErrorCode::WriteFailed, "CSV output stream has failed.");
            }
            CSV_TRY {
                if (!std::forward<Fn>(operation)()) return false;
            }
            CSV_CATCH((const std::ios_base::failure& failure), {
                return internals::fail(error, CSVErrorCode::WriteFailed, failure.what());
            })
            return this->check_write_status(error);
        }

        bool check_write_status(CSVError& error) const {
            return !out->fail() || internals::fail_static(error, CSVErrorCode::WriteFailed,
                "CSV output stream has failed.");
        }

        template<typename... Args>
        bool checked_write(CSVError& error, Args&&... args) {
            return this->checked_operation(error, [&]() {
                return this->checked_write_call(error, std::forward<Args>(args)...);
            });
        }

        template<typename T>
        bool checked_write_call(CSVError& error, T&& record) {
            return this->checked_write_record(std::forward<T>(record), error, 0);
        }

        template<typename T, typename U, typename... Rest>
        bool checked_write_call(CSVError&, T&& first, U&& second, Rest&&... rest) {
            this->write_row(std::forward<T>(first), std::forward<U>(second), std::forward<Rest>(rest)...);
            return true;
        }

        template<typename KeyType>
        bool checked_write_record(const DataFrame<KeyType>& frame, CSVError& error, int) {
            append_range_fields(frame.columns());
            end_record();
            flush_batch_if_needed();
            if (!this->check_write_status(error)) return false;
            for (const auto& row : frame) {
                if (!this->append_checked_row(row, error, 0)) return false;
                flush_batch_if_needed();
                if (!this->check_write_status(error)) return false;
            }
            finish_write_call();
            return true;
        }

        template<typename Row>
        auto checked_write_record(Row&& row, CSVError& error, int)
            -> decltype(row.try_field(size_t{0}, error).get_sv(), bool()) {
            if (!this->append_checked_row(row, error, 0)) return false;
            finish_write_call();
            return true;
        }

        template<typename Row>
        bool checked_write_record(Row&& row, CSVError&, long) {
            this->write_row(std::forward<Row>(row));
            return true;
        }

        template<typename Row>
        auto append_checked_row(Row&& row, CSVError& error, int)
            -> decltype(row.try_field(size_t{0}, error).get_sv(), bool()) {
            const size_t row_start = batch_buffer_.size();
            append_range_fields(internals::checked_field_range(row, error));
            if (error) {
                // No bytes from this row have been sent yet. Discard its
                // incomplete buffered record while retaining earlier rows.
                batch_buffer_.resize(row_start);
                return false;
            }
            end_record();
            return true;
        }

#ifdef CSV_HAS_CXX20
        template<typename Row>
        bool append_checked_row(Row&& row, CSVError&, long) {
            append_row_like(std::forward<Row>(row));
            return true;
        }
#endif

        /** Append delimited fields from a range without terminating the record.
         *
         *  Shared by single-row writes and bulk row appends so escaping and
         *  delimiter handling stay on one code path.
         */
        template<typename Range>
        inline void append_range_fields(Range&& record) {
            auto it = std::begin(record);
            auto end = std::end(record);

            if (it != end) {
                const size_t field_start = batch_buffer_.size();
                write_field(*it);
                ++it;
                if (it == end) quote_lone_empty_field(field_start);
            }

            for (; it != end; ++it) {
                batch_buffer_.push_back(Delim);
                write_field(*it);
            }
        }

        struct RecordFieldWriter {
            DelimWriter& writer;
            bool& first;
            size_t& field_start;
            size_t& count;

            template<typename Value>
            void operator()(const Value& value) const {
                if (!first) writer.batch_buffer_.push_back(Delim);
                field_start = writer.batch_buffer_.size();
                first = false;
                ++count;
                writer.write_field(value);
            }
        };

        // Shared header emission for write_record_header[_forced].
        template<typename Record, bool ForcePrivate>
        void write_record_header_fields() {
            bool first = true;
            internals::reflection::for_each_record_header<Record, ForcePrivate>([&](csv::string_view name) {
                if (!first) batch_buffer_.push_back(Delim);
                first = false;
                write_escaped_field(name);
            });
        }

        /** Append a mapped record's fields in binding order without ending the row.
         *
         *  A `to_csv_fields()` factory returns a ready range of fields; the
         *  record_traits and reflection tiers visit each member value and route it
         *  through write_field(), so numeric and string formatting stays unified.
         */
        template<bool ForcePrivate = false, typename Record>
        void append_record_fields(const Record& record) {
            append_record_fields_impl<ForcePrivate>(record,
                std::integral_constant<bool, internals::reflection::uses_record_write_factory<Record>()>());
        }

        template<bool ForcePrivate, typename Record>
        void append_record_fields_impl(const Record& record, std::true_type) {
            append_range_fields(record.to_csv_fields());
        }

        template<bool ForcePrivate, typename Record>
        void append_record_fields_impl(const Record& record, std::false_type) {
            bool first = true;
            size_t field_start = 0;
            size_t count = 0;
            RecordFieldWriter field_writer = { *this, first, field_start, count };
            internals::reflection::for_each_record_field<Record, ForcePrivate>(record, field_writer);
            // A single empty field must be quoted so the row is not a blank line.
            if (count == 1) quote_lone_empty_field(field_start);
        }

        /** A row with one empty field would otherwise be a blank line, which
         *  reads back as a row with no fields, so quote that field.
         */
        void quote_lone_empty_field(size_t field_start) {
            if (batch_buffer_.size() == field_start) {
                batch_buffer_.push_back(Quote);
                batch_buffer_.push_back(Quote);
            }
        }

        /** SIMD fast-forward for quote escape logic */
        size_t find_first_special_for_writer(csv::string_view in) const {
            size_t pos = internals::find_next_non_special(in, 0, simd_sentinels_);

            for (; pos < in.size(); ++pos) {
                char ch = in[pos];
                if (ch == Quote || ch == Delim || ch == '\r' || ch == '\n')
                    return pos;
            }

            return in.size();
        }

        /** Helper to write a complete range-backed row and apply the normal
         *  end-of-record and flush policy for operator<< entry points.
         */
        template<typename Range>
        inline void write_range_impl(const Range& record) {
            append_range_fields(record);

            finish_record();
        }

#if CSV_EXCEPTIONS_ENABLED
        template<typename KeyType>
        void append_frame_fields(const DataFrameRow<KeyType>& row) {
            const size_t start = batch_buffer_.size();
            const size_t width = row.size();
            try {
                for (size_t i = 0; i < width; ++i) {
                    if (i) batch_buffer_.push_back(Delim);
                    // An edited cell owns its text. Consume the view before
                    // the temporary cell dies at the end of this statement.
                    write_escaped_field(row.make_cell(i).get_sv());
                }
                if (width == 1) quote_lone_empty_field(start);
            } catch (...) {
                // A short source row can fail after earlier fields were
                // appended. Never flush that partial row on destruction.
                batch_buffer_.resize(start);
                throw;
            }
        }
#endif

#ifdef CSV_HAS_CXX20
        template<typename Row>
        void append_row_like(Row&& row) {
            IF_CONSTEXPR(internals::csv_string_field_range<Row>) {
                append_range_fields(std::forward<Row>(row));
            }
#if CSV_EXCEPTIONS_ENABLED
            else IF_CONSTEXPR(internals::is_data_frame_row<typename std::decay<Row>::type>::value) {
                append_frame_fields(row);
            }
#endif
            else {
                append_range_fields(row.to_sv_range());
            }

            end_record();
        }
#endif

        void write_field(const std::string& value) {
            write_escaped_field(csv::string_view(value.data(), value.size()));
        }

        // Preserve the owning checked field through serialization. This also
        // avoids instantiating the string-conversion fallback in C++11/14.
        template<typename Field>
        void write_field(const internals::CheckedFieldValue<Field>& in) {
            in.with_view([this](csv::string_view value) { write_escaped_field(value); });
        }

        template<
            typename T,
            csv::enable_if_t<
                !std::is_convertible<T, std::string>::value
                && !std::is_convertible<T, csv::string_view>::value
            , int> = 0
        >
        void write_field(T in) {
            const std::string serialized = internals::to_string(in);
            write_raw(serialized);
        }

        template<
            typename T,
            csv::enable_if_t<
                std::is_convertible<T, std::string>::value
                || std::is_convertible<T, csv::string_view>::value
            , int> = 0
        >
        void write_field(T in) {
            IF_CONSTEXPR(std::is_convertible<T, csv::string_view>::value) {
                write_escaped_field(in);
            }
            else {
                const std::string serialized(in);
                write_escaped_field(serialized);
            }
        }

        void write_raw(csv::string_view in) {
            if (!in.empty())
                batch_buffer_.append(in.data(), in.size());
        }

        void write_escaped_field(csv::string_view in) {
            const size_t first_special = find_first_special_for_writer(in);

            if (first_special == in.size()) {
                if (!quote_minimal) {
                    batch_buffer_.push_back(Quote);
                    write_raw(in);
                    batch_buffer_.push_back(Quote);
                } else {
                    write_raw(in);
                }
                return;
            }

            write_quoted_field(in, first_special);
        }

        void write_quoted_field(csv::string_view in, size_t first_special) {
            batch_buffer_.push_back(Quote);

            size_t chunk_start = 0;
            size_t pos = first_special;
            while (pos < in.size()) {
                if (in[pos] == Quote) {
                    write_raw(in.substr(chunk_start, pos - chunk_start));
                    batch_buffer_.push_back(Quote);
                    batch_buffer_.push_back(Quote);
                    chunk_start = pos + 1;
                }

                ++pos;
            }

            write_raw(in.substr(chunk_start));
            batch_buffer_.push_back(Quote);
        }

        /** Recursive template for writing std::tuples */
        template<size_t Index = 0, typename... T>
        typename std::enable_if<Index < sizeof...(T), void>::type write_tuple(const std::tuple<T...>& record) {
            const size_t field_start = batch_buffer_.size();
            write_field(std::get<Index>(record));

            CSV_MSVC_PUSH_DISABLE(4127)
            IF_CONSTEXPR (sizeof...(T) == 1) quote_lone_empty_field(field_start);
            CSV_MSVC_POP

            CSV_MSVC_PUSH_DISABLE(4127)
            IF_CONSTEXPR (Index + 1 < sizeof...(T)) batch_buffer_.push_back(Delim);
            CSV_MSVC_POP

            this->write_tuple<Index + 1>(record);
        }

        /** Base case for writing std::tuples */
        template<size_t Index = 0, typename... T>
        typename std::enable_if<Index == sizeof...(T), void>::type write_tuple(const std::tuple<T...>& record) {
            (void)record;
            finish_record();
        }

        DelimWriter& finish_record() {
            end_record();
            finish_write_call();
            return *this;
        }

        /** Finalize a single CSV row inside the shared batch buffer. */
        void end_record() {
            batch_buffer_.push_back('\n');
        }

        void finish_write_call() {
            if (this->auto_flush_) {
                flush_batch();
                out->flush();
                return;
            }

            flush_batch_if_needed();
        }

        void flush_batch() {
            if (batch_buffer_.empty()) return;

            out->write(batch_buffer_.data(), static_cast<std::streamsize>(batch_buffer_.size()));
            batch_buffer_.clear();
        }

        void flush_batch_if_needed() {
            if (batch_buffer_.size() >= batch_flush_threshold_)
                flush_batch();
        }

        /**
         * An owned output stream, if the writer owns it.
         * May be null if the writer does not own its output stream, i.e.
         * if it was initialized with an output stream reference instead of a filename.
         */
        std::unique_ptr<OutputStream> owned_out;

        /** Pointer to the output stream (which may or may not be owned by this writer). */
        OutputStream* out;

        bool quote_minimal;
        bool auto_flush_ = true;
        static constexpr size_t batch_flush_threshold_ = 64 * 1024;
        std::string batch_buffer_;
        internals::SentinelVecs simd_sentinels_{Delim, Quote};
    };

    /** An alias for csv::DelimWriter for writing standard CSV files
     *
     *  @sa csv::DelimWriter::operator<<()
     *
     *  @note Use `csv::make_csv_writer()` to instantiate this class over
     *        an actual output stream.
     */
    template<class OutputStream>
    using CSVWriter = DelimWriter<OutputStream, ',', '"'>;

    /** Class for writing tab-separated values files
    *
     *  @sa csv::DelimWriter::write_row()
     *  @sa csv::DelimWriter::operator<<()
     *
     *  @note Use `csv::make_tsv_writer()` to instantiate this class over
     *        an actual output stream.
     */
    template<class OutputStream>
    using TSVWriter = DelimWriter<OutputStream, '\t', '"'>;

    /** Return a csv::CSVWriter over the output stream */
    template<class OutputStream>
    inline CSVWriter<OutputStream> make_csv_writer(OutputStream& out, bool quote_minimal=true) {
        return CSVWriter<OutputStream>(out, quote_minimal);
    }

    /** Return a csv::TSVWriter over the output stream */
    template<class OutputStream>
    inline TSVWriter<OutputStream> make_tsv_writer(OutputStream& out, bool quote_minimal=true) {
        return TSVWriter<OutputStream>(out, quote_minimal);
    }

#if CSV_EXCEPTIONS_ENABLED
    namespace internals {
        // C++11 needs tag dispatch to avoid instantiating a header writer
        // for a factory that only produces fields.
        template<class Record, bool ForcePrivate, class Writer>
        void serialize_header(Writer&, std::false_type) {}

        template<class Record, bool ForcePrivate, class Writer>
        void serialize_header(Writer& writer, std::true_type) {
#ifdef CSV_HAS_REFLECTION
            if constexpr (ForcePrivate) {
                writer.template write_record_header_forced<Record>();
            } else
#endif
            {
                writer.template write_record_header<Record>();
            }
        }
    }

    /** Serialize a range of mapped records to an output stream as CSV.
     *
     *  The counterpart to csv::deserialize(). Writes a header row of the mapped
     *  column names followed by one data row per record, in the mapping's order.
     *  `Record` maps its fields through a `to_csv_fields()` member, a
     *  csv::record_traits specialization, or C++26 reflection (honoring
     *  [[=csv::Rename]] and [[=csv::Transient]]). Pass `write_header = false` to
     *  emit data rows only.
     */
    template<bool ForcePrivate = false, class OutputStream, class Records>
    void serialize(OutputStream& out, const Records& records, bool write_header = true) {
        using Record = typename std::decay<decltype(*std::begin(records))>::type;
        static_assert(internals::supports_record_write<Record, ForcePrivate>(),
            "serialize requires a record with to_csv_fields(), a csv::record_traits "
            "specialization, or reflectable public members (pass ForcePrivate=true for "
            "an unannotated record with private members).");
        auto writer = make_csv_writer(out);
        // Serialize the range as one document. Large batches drain at
        // record boundaries, and the final flush sends the remaining rows.
        writer.set_auto_flush(false);
        using HasHeader = std::integral_constant<bool,
            internals::reflection::record_write_has_header<Record, ForcePrivate>()>;
        if (write_header) internals::serialize_header<Record, ForcePrivate>(writer, HasHeader{});
        for (const auto& record : records) {
#ifdef CSV_HAS_REFLECTION
            if constexpr (ForcePrivate) {
                writer.template write_record_forced<Record>(record);
            } else
#endif
            {
                writer.template write_record<Record>(record);
            }
        }
        writer.flush();
    }

    /** Serialize a range of mapped records and return the CSV document as a string.
     *
     *  Pass `ForcePrivate = true` to serialize a record whose fields are private and
     *  which you cannot annotate [[=csv::Reflectable]].
     */
    template<class Record, bool ForcePrivate = false, class Records,
        csv::enable_if_t<std::is_same<Record, typename std::decay<
            decltype(*std::begin(std::declval<const Records&>()))>::type>::value, int> = 0>
    std::string serialize(const Records& records, bool write_header = true) {
        std::ostringstream out;
        serialize<ForcePrivate>(out, records, write_header);
        return out.str();
    }
#endif
    ///@}
}

namespace csv {
    struct RowOverlay {
        RowOverlay() = default;
        RowOverlay(const RowOverlay&) = delete;
        RowOverlay& operator=(const RowOverlay&) = delete;

        RowOverlay(RowOverlay&& other) noexcept : values(std::move(other.values)) {
            busy.clear(std::memory_order_release);
        }

        RowOverlay& operator=(RowOverlay&& other) noexcept {
            if (this != &other) {
                values = std::move(other.values);
                busy.clear(std::memory_order_release);
            }
            return *this;
        }

        bool try_get_copy(size_t col_index, std::string& out) const {
            row_overlay_lock_guard lock(this);
            auto it = values.find(col_index);
            if (it == values.end()) {
                return false;
            }

            out = it->second;
            return true;
        }

        /** Return a view into an edited cell without copying.
         *
         *  This exists for read-only batch scans such as schema/type inference,
         *  where the caller immediately consumes the value and no concurrent
         *  sparse-overlay edits are expected. General cell access should keep
         *  using try_get_copy() or DataFrameCell so callers do not accidentally
         *  retain a view across later mutation.
         */
        bool try_get_view(size_t col_index, csv::string_view& out) const {
            row_overlay_lock_guard lock(this);
            auto it = values.find(col_index);
            if (it == values.end()) {
                return false;
            }

            out = csv::string_view(it->second);
            return true;
        }

        void set(size_t col_index, std::string value) {
            row_overlay_lock_guard lock(this);
            values[col_index] = std::move(value);
        }

        void erase(size_t col_index) {
            row_overlay_lock_guard lock(this);
            values.erase(col_index);
        }

        bool empty() const {
            row_overlay_lock_guard lock(this);
            return values.empty();
        }

        std::vector<size_t> columns() const {
            row_overlay_lock_guard lock(this);
            std::vector<size_t> columns;
            columns.reserve(values.size());
            for (const auto& entry : values) {
                columns.push_back(entry.first);
            }
            return columns;
        }

        RowOverlay snapshot() const {
            row_overlay_lock_guard lock(this);
            RowOverlay result;
            result.values = values;
            return result;
        }

    private:
        struct row_overlay_lock_guard {
            explicit row_overlay_lock_guard(const RowOverlay* overlay)
                : busy(const_cast<std::atomic_flag&>(overlay->busy)) {
                while (busy.test_and_set(std::memory_order_acquire)) {}
            }

            ~row_overlay_lock_guard() {
                busy.clear(std::memory_order_release);
            }

            std::atomic_flag& busy;
        };

        mutable std::atomic_flag busy = ATOMIC_FLAG_INIT;
        std::unordered_map<size_t, std::string> values;
    };

    struct RowOverlaySlot {
        RowOverlaySlot() noexcept : ptr(nullptr) {}
        RowOverlaySlot(const RowOverlaySlot&) = delete;
        RowOverlaySlot& operator=(const RowOverlaySlot&) = delete;

        RowOverlaySlot(RowOverlaySlot&& other) noexcept
            : ptr(nullptr),
            owned(std::move(other.owned)) {
            RowOverlay* overlay = owned.get();
            ptr.store(overlay, std::memory_order_release);
            other.ptr.store(nullptr, std::memory_order_release);
        }

        RowOverlaySlot& operator=(RowOverlaySlot&& other) noexcept {
            if (this != &other) {
                owned = std::move(other.owned);
                RowOverlay* overlay = owned.get();
                ptr.store(overlay, std::memory_order_release);
                other.ptr.store(nullptr, std::memory_order_release);
            }

            return *this;
        }

        RowOverlay* get() noexcept {
            return ptr.load(std::memory_order_acquire);
        }

        const RowOverlay* get() const noexcept {
            return ptr.load(std::memory_order_acquire);
        }

        RowOverlay* ensure() {
            RowOverlay* overlay = this->get();
            if (!overlay) {
                owned.reset(new RowOverlay());
                overlay = owned.get();
                ptr.store(overlay, std::memory_order_release);
            }

            return overlay;
        }

    private:
        std::atomic<RowOverlay*> ptr;
        std::unique_ptr<RowOverlay> owned;
    };
}

namespace csv {
    namespace internals {
        namespace data_frame {
            // Concrete backend identity only: deliberately no virtual functions.
            struct RowBackend {};

            struct CellBinding {
                const RowOverlay* overlay;
                size_t physical_column;
            };

            template<typename Container>
            inline void reserve_next(Container& values) {
                const size_t required = values.size() + 1;
                if (required > values.capacity()) {
                    values.reserve(std::max(required, values.capacity() * 2));
                }
            }

            inline void validate_column(size_t index, size_t count) {
                CSV_DEBUG_ASSERT(index < count);
                (void)index; (void)count;
            }

            inline bool validate_row(const std::vector<std::string>& row, size_t columns, CSVError& error) {
                error.clear();
                if (columns == 0 && !row.empty()) {
                    return fail_static(error, CSVErrorCode::InvalidArgument, "cannot insert a non-empty row into a DataFrame without columns");
                }
                if (row.size() != columns) {
                    return fail_static(error, CSVErrorCode::InvalidArgument, "inserted row field count must match DataFrame column count");
                }
                return true;
            }

            inline std::vector<CSVRow> select_parsed_rows(
                const std::vector<CSVRow>& rows, const std::vector<std::uint8_t>& mask, CSVError& error
            ) {
                error.clear();
                if (mask.size() != rows.size()) {
                    fail_static(error, CSVErrorCode::InvalidArgument, "selected row mask size must match DataFrame row count");
                    return {};
                }
                std::vector<CSVRow> selected;
                selected.reserve(static_cast<size_t>(std::count_if(mask.begin(), mask.end(),
                    [](std::uint8_t value) { return value != 0; })));
                for (size_t i = 0; i < rows.size(); ++i) {
                    if (mask[i]) { selected.push_back(rows[i]); }
                }
                return selected;
            }

            /** Shared lossless owned-row construction for insertion and materialization. */
            class RowStorageBuilder {
            public:
                explicit inline RowStorageBuilder(ConstColNamesPtr names, size_t source_start = 0)
                {
                    arena_.reset(names, source_start, false, 4096);
                }

                inline void begin_row(size_t fields) {
                    arena_.expect(fields);
                    count_ = 0;
                }

                inline void append_field(csv::string_view value) {
                    auto* p = arena_.prepare(count_, value.size());
                    if (!p) { ++count_; return; }
                    if (!value.empty()) std::memcpy(p, value.data(), value.size());
                    arena_.commit(count_++, value.size());
                }

                inline CSVRow finish_row(CSVError& error) {
                    const auto record = arena_.finish(count_);
                    if (!record) {
                        packed_row_too_large(error);
                        return {};
                    }
                    return CSVRow(arena_.owner(), 0, record, count_, 0);
                }

                static inline CSVRow make_row(const std::vector<std::string>& values, ConstColNamesPtr names, CSVError& error) {
                    RowStorageBuilder storage(std::move(names));
                    storage.begin_row(values.size());
                    for (const auto& value : values) { storage.append_field(csv::string_view(value)); }
                    return storage.finish_row(error);
                }

                template<typename FieldAt>
                static inline std::vector<CSVRow> insert_column(
                    size_t count, ConstColNamesPtr names, size_t index,
                    const std::string& default_value, CSVError& error, const FieldAt& field_at
                ) {
                    std::vector<CSVRow> rebuilt;
                    rebuilt.reserve(count);
                    RowStorageBuilder storage(names);
                    for (size_t row = 0; row < count; ++row) {
                        storage.begin_row(names->size());
                        for (size_t column = 0; column < names->size(); ++column) {
                            if (column == index) { storage.append_field(csv::string_view(default_value)); }
                            else {
                                const auto value = field_at(row, column < index ? column : column - 1);
                                storage.append_field(csv::string_view(value));
                            }
                        }
                        rebuilt.push_back(storage.finish_row(error));
                        if (error) return {};
                    }
                    return rebuilt;
                }

            private:
                PackedWriter arena_;
                size_t count_ = 0;
            };
        }
    }
}

namespace csv {
    namespace internals {
        namespace data_frame {
            // Read the same decoded, trimmed field bytes without scalar metadata.
            struct RowViewAccessor {
                static inline csv::string_view view(const CSVRow& row, size_t column) {
#if CSV_EXCEPTIONS_ENABLED
                    if (column >= row.size()) throw_field_index_out_of_bounds();
#endif
                    return row.get_field(column);
                }
            };
        }
    }
}

namespace csv {
    namespace internals {
        namespace data_frame {
            /** Direct parsed-row backend and stable physical backing for editing.
             * First-edit promotion never moves or destroys this storage.
             */
            class CleanDataFrame : public RowBackend {
            public:
                CleanDataFrame() = default;
                CleanDataFrame(const CleanDataFrame&) = delete;
                CleanDataFrame& operator=(const CleanDataFrame&) = delete;
                CleanDataFrame(CleanDataFrame&&) noexcept = default;
                CleanDataFrame& operator=(CleanDataFrame&&) noexcept = default;

                inline const ConstColNamesPtr& names() const noexcept { return names_; }
                inline void set_names(ConstColNamesPtr names) { names_ = std::move(names); }
                inline std::vector<CSVRow>& rows() noexcept { return rows_; }
                inline const std::vector<CSVRow>& rows() const noexcept { return rows_; }
                inline size_t n_cols() const noexcept { return names_->size(); }
                inline const RowOverlay* find_edits(size_t) const noexcept { return nullptr; }

                inline CellBinding bind(size_t, size_t column) const {
                    validate_column(column, n_cols());
                    return CellBinding{nullptr, column};
                }

                inline csv::string_view view(size_t row, size_t column) const {
                    validate_column(column, n_cols());
                    return RowViewAccessor::view(rows_[row], column);
                }

                inline CSVRow make_inserted_row(const std::vector<std::string>& row, CSVError& error) const {
                    if (!validate_row(row, n_cols(), error)) return {};
                    return RowStorageBuilder::make_row(row, names_, error);
                }

                inline void reserve_insert() { reserve_next(rows_); }
                inline void insert_row(size_t index, CSVRow&& row) {
                    rows_.insert(rows_.begin() + index, std::move(row));
                }
                inline void erase_row(size_t index) { rows_.erase(rows_.begin() + index); }

                inline CleanDataFrame selected_rows(const std::vector<std::uint8_t>& mask, CSVError& error) const {
                    CleanDataFrame selected;
                    selected.names_ = names_;
                    selected.rows_ = select_parsed_rows(rows_, mask, error);
                    return selected;
                }

                inline void replace_rows(std::vector<CSVRow>&& rows, ConstColNamesPtr names) noexcept {
                    rows_ = std::move(rows);
                    names_ = std::move(names);
                }

            private:
                ConstColNamesPtr names_ = std::make_shared<ColNames>();
                std::vector<CSVRow> rows_;
            };
        }
    }
}

namespace csv {
    namespace internals {
        namespace data_frame {
            /** Overlay-aware backend. Owns visible schema and all column mutation logic.
             * Physical rows stay in the stable clean backing; promotion leaves readers
             * and proxies bound to the same objects. Structural operations are exclusive.
             */
            class DirtyDataFrame : public RowBackend {
            public:
                explicit inline DirtyDataFrame(CleanDataFrame& backing, bool allocate_edits = true)
                    : backing_(&backing), names_(backing.names()) {
                    if (allocate_edits) { edits_.resize(backing.rows().size()); }
                }
                DirtyDataFrame(const DirtyDataFrame&) = delete;
                DirtyDataFrame& operator=(const DirtyDataFrame&) = delete;

                inline void rebind(CleanDataFrame& backing) noexcept { backing_ = &backing; }
                inline const ConstColNamesPtr& names() const noexcept { return names_; }
                inline size_t n_cols() const noexcept { return names_->size(); }
                inline const RowOverlay* find_edits(size_t row) const {
                    // Empty slots exist only in an unpublished, exclusive mutation
                    // backend. Published backends initialize every slot before release.
                    return edits_.empty() ? nullptr : edits_[row].get();
                }
                inline RowOverlay* ensure_edits(size_t row) {
                    if (auto* overlay = edits_[row].get()) { return overlay; }
                    std::lock_guard<std::mutex> lock(creation_lock_);
                    return edits_[row].ensure();
                }
                inline size_t physical_column(size_t column) const {
                    return column_indices_.empty() ? column : column_indices_[column];
                }
                inline size_t logical_column(size_t physical) const {
                    if (column_indices_.empty()) { return physical; }
                    const auto position = std::find(column_indices_.begin(), column_indices_.end(), physical);
                    CSV_DEBUG_ASSERT(position != column_indices_.end());
                    return static_cast<size_t>(std::distance(column_indices_.begin(), position));
                }
                inline CellBinding bind(size_t row, size_t column) const {
                    validate_column(column, n_cols());
                    return CellBinding{find_edits(row), physical_column(column)};
                }
                inline csv::string_view view(size_t row, size_t column) const {
                    const CellBinding cell = bind(row, column);
                    csv::string_view value;
                    if (cell.overlay && cell.overlay->try_get_view(cell.physical_column, value)) { return value; }
                    return RowViewAccessor::view(backing_->rows()[row], cell.physical_column);
                }
                inline CSVRow make_inserted_row(const std::vector<std::string>& row, CSVError& error) const {
                    if (!validate_row(row, n_cols(), error)) return {};
                    if (column_indices_.empty() && n_cols() == backing_->n_cols()) { return RowStorageBuilder::make_row(row, backing_->names(), error); }
                    std::vector<std::string> expanded(backing_->n_cols());
                    for (size_t i = 0; i < row.size(); ++i) { expanded[physical_column(i)] = row[i]; }
                    return RowStorageBuilder::make_row(expanded, backing_->names(), error);
                }
                inline void reserve_insert() {
                    backing_->reserve_insert();
                    reserve_next(edits_);
                }
                inline void insert_row(size_t index, CSVRow&& row) {
                    // Call reserve_insert before mutating keyed metadata. Slot moves
                    // and CSVRow moves cannot allocate once capacity is available.
                    backing_->insert_row(index, std::move(row));
                    edits_.insert(edits_.begin() + index, RowOverlaySlot());
                }
                inline void erase_row(size_t index) {
                    edits_.erase(edits_.begin() + index);
                    backing_->erase_row(index);
                }
                inline bool erase_column(size_t index, int key_column, CSVError& error) {
                    error.clear();
                    if (index >= n_cols()) { return false; }
                    const size_t physical = physical_column(index);
                    if (key_column != CSV_NOT_FOUND && physical == static_cast<size_t>(key_column)) {
                        return fail_static(error, CSVErrorCode::KeyColumnProtected, "cannot erase key column from DataFrame");
                    }
                    std::vector<std::string> columns = names_->get_col_names();
                    columns.erase(columns.begin() + index);
                    ColNamesPtr names = std::make_shared<ColNames>();
                    names->set_policy(names_->get_policy());
                    names->set_col_names(columns);
                    std::vector<size_t> mapping = column_indices_;
                    if (mapping.empty()) {
                        mapping.reserve(backing_->n_cols());
                        for (size_t i = 0; i < backing_->n_cols(); ++i) { mapping.push_back(i); }
                    }
                    mapping.erase(mapping.begin() + index);
                    names_ = std::move(names);
                    column_indices_ = std::move(mapping);
                    return true;
                }
                inline std::unique_ptr<DirtyDataFrame> selected_rows(
                    CleanDataFrame& selected, const std::vector<std::uint8_t>& mask
                ) const {
                    std::unique_ptr<DirtyDataFrame> result(new DirtyDataFrame(selected));
                    result->names_ = names_;
                    result->column_indices_ = column_indices_;
                    size_t target = 0;
                    for (size_t i = 0; i < mask.size(); ++i) {
                        if (mask[i]) {
                            if (const auto* overlay = find_edits(i)) {
                                *result->edits_[target].ensure() = overlay->snapshot();
                            }
                            ++target;
                        }
                    }
                    return result;
                }

                template<typename BeforeReplace>
                inline bool insert_column(
                    size_t index, const std::string& name, const std::string& default_value,
                    int& key_column, const BeforeReplace& before_replace, CSVError& error
                ) {
                    error.clear();
                    if (index > n_cols()) { return fail_static(error, CSVErrorCode::IndexOutOfBounds, "DataFrame insert_column index out of range"); }
                    if (name.empty()) { return fail_static(error, CSVErrorCode::InvalidArgument, "inserted column name must not be empty"); }
                    if (names_->index_of(name) != CSV_NOT_FOUND) {
                        return fail_static(error, CSVErrorCode::InvalidArgument, "inserted column name must not duplicate an existing column");
                    }
                    // A retained short CSV row cannot supply every visible source field.
                    // Check before materializing or preserving keys, so no unchecked field
                    // access can turn an input-shape error into termination without exceptions.
                    if (n_cols() != 0) {
                        size_t last_physical = 0;
                        for (size_t column = 0; column < n_cols(); ++column)
                            last_physical = std::max(last_physical, physical_column(column));
                        for (const auto& row : backing_->rows()) {
                            if (last_physical >= row.size())
                                return fail_static(error, CSVErrorCode::IndexOutOfBounds, CSV_ERROR_INDEX_OUT_OF_BOUNDS);
                        }
                    }
                    std::vector<std::string> columns = names_->get_col_names();
                    columns.insert(columns.begin() + index, name);
                    ColNamesPtr names = std::make_shared<ColNames>();
                    names->set_policy(names_->get_policy());
                    names->set_col_names(columns);
                    int new_key_column = key_column;
                    if (key_column != CSV_NOT_FOUND) {
                        const size_t logical = logical_column(static_cast<size_t>(key_column));
                        new_key_column = static_cast<int>(logical + (index <= logical ? 1 : 0));
                    }
                    // Select a concrete materializer once. An unpublished clean-input
                    // mutation backend has neither slot allocation nor per-field lookups.
                    std::vector<CSVRow> rebuilt = edits_.empty() && column_indices_.empty()
                        ? RowStorageBuilder::insert_column(backing_->rows().size(), names, index, default_value, error,
                            [this](size_t row, size_t column) { return RowViewAccessor::view(backing_->rows()[row], column); })
                        : RowStorageBuilder::insert_column(backing_->rows().size(), names, index, default_value, error,
                            [this](size_t row, size_t column) -> std::string {
                                const CellBinding cell = bind(row, column);
                                std::string value;
                                if (cell.overlay && cell.overlay->try_get_copy(cell.physical_column, value)) { return value; }
                                return std::string(RowViewAccessor::view(backing_->rows()[row], cell.physical_column));
                            });
                    if (error) return false;
                    // Prepare everything before releasing parsed backing or view-key bytes.
                    if (!before_replace(error)) return false;
                    backing_->replace_rows(std::move(rebuilt), std::move(names));
                    key_column = new_key_column;
                    return true;
                }

            private:
                CleanDataFrame* backing_;
                ConstColNamesPtr names_;
                std::vector<RowOverlaySlot> edits_;
                std::vector<size_t> column_indices_;
                std::mutex creation_lock_;
            };
        }
    }
}

namespace csv {
    namespace internals {
        namespace data_frame {
            /** C++11 tagged choice of concrete backends, without a vtable.
             *
             * The clean backing remains alive after first-edit publication. A reader
             * that loaded the old pointer can safely finish without a per-read lock.
             * Only structural operations (including moves) retire a dirty backend;
             * those require exclusive access and invalidate proxies.
             */
            class DataFrameStorage {
            public:
                inline DataFrameStorage() : active_(&clean_) {}
                DataFrameStorage(const DataFrameStorage&) = delete;
                DataFrameStorage& operator=(const DataFrameStorage&) = delete;

                inline DataFrameStorage(DataFrameStorage&& other) noexcept
                    : clean_(std::move(other.clean_)), dirty_(std::move(other.dirty_)), active_(&clean_) {
                    restore_choice();
                    other.active_.store(&other.clean_, std::memory_order_release);
                }
                inline DataFrameStorage& operator=(DataFrameStorage&& other) noexcept {
                    if (this != &other) {
                        clean_ = std::move(other.clean_);
                        dirty_ = std::move(other.dirty_);
                        restore_choice();
                        other.active_.store(&other.clean_, std::memory_order_release);
                    }
                    return *this;
                }

                // Both concrete backends use the same native row vector.
                inline std::vector<CSVRow>& rows() noexcept { return clean_.rows(); }
                inline const std::vector<CSVRow>& rows() const noexcept { return clean_.rows(); }
                inline void set_names(ConstColNamesPtr names) { clean_.set_names(std::move(names)); }
                inline const ConstColNamesPtr& names() const noexcept { return dispatch(Names()); }
                inline size_t n_cols() const noexcept { return dispatch(Count()); }
                inline CellBinding bind(size_t row, size_t column) const { return dispatch(Bind{row, column}); }
                inline csv::string_view view(size_t row, size_t column) const { return dispatch(View{row, column}); }
                inline CellBinding try_bind(size_t row, size_t column, CSVError& error) const {
                    error.clear();
                    if (row >= rows().size() || column >= n_cols()) {
                        fail_static(error, CSVErrorCode::IndexOutOfBounds, ERROR_COLUMN_INDEX_OUT_OF_RANGE);
                        return CellBinding{nullptr, 0};
                    }
                    const CellBinding binding = bind(row, column);
                    if (binding.physical_column >= rows()[row].size()) {
                        fail_static(error, CSVErrorCode::IndexOutOfBounds, CSV_ERROR_INDEX_OUT_OF_BOUNDS);
                        return CellBinding{nullptr, 0};
                    }
                    return binding;
                }

                inline const RowOverlay* find_edits(const CSVRow* row) const {
                    return dispatch(Edits{row_index(row)});
                }
                inline RowOverlay* ensure_edits(const CSVRow* row) {
                    return promote().ensure_edits(row_index(row));
                }
                inline CSVRow make_inserted_row(const std::vector<std::string>& row, CSVError& error) const {
                    return dispatch(MakeRow{row, error});
                }
                inline void reserve_insert() { dispatch_mutable(Reserve()); }
                inline void insert_row(size_t index, CSVRow&& row) { dispatch_mutable(Insert{index, row}); }
                inline void erase_row(size_t index) { dispatch_mutable(Erase{index}); }

                inline bool erase_column(size_t index, int key_column, CSVError& error) {
                    error.clear();
                    if (index >= n_cols()) { return false; }
                    return promote().erase_column(index, key_column, error);
                }

                template<typename BeforeReplace>
                inline bool insert_column(
                    size_t index, const std::string& name, const std::string& value,
                    int& key_column, const BeforeReplace& before_replace, CSVError& error
                ) {
                    RowBackend* choice = active_.load(std::memory_order_acquire);
                    if (choice == &clean_) {
                        // Structural mutation is exclusive: this transient dirty backend
                        // needs no overlay slots and never becomes visible to cell readers.
                        DirtyDataFrame mutation(clean_, false);
                        if (!mutation.insert_column(index, name, value, key_column, before_replace, error)) return false;
                    }
                    else {
                        if (!static_cast<DirtyDataFrame*>(choice)->insert_column(index, name, value, key_column, before_replace, error)) return false;
                        active_.store(&clean_, std::memory_order_release);
                        dirty_.reset();
                    }
                    return true;
                }

                inline DataFrameStorage selected_rows(const std::vector<std::uint8_t>& mask, CSVError& error) const {
                    DataFrameStorage selected;
                    selected.clean_ = clean_.selected_rows(mask, error);
                    if (error) return selected;
                    const RowBackend* choice = active_.load(std::memory_order_acquire);
                    if (choice != &clean_) {
                        selected.dirty_ = static_cast<const DirtyDataFrame*>(choice)->selected_rows(selected.clean_, mask);
                        selected.active_.store(selected.dirty_.get(), std::memory_order_release);
                    }
                    return selected;
                }

                inline bool pristine() const noexcept {
                    return active_.load(std::memory_order_acquire) == &clean_ && rows().empty();
                }

            private:
                template<typename Operation>
                inline auto dispatch(const Operation& operation) const
                    -> decltype(operation(std::declval<const CleanDataFrame&>())) {
                    const RowBackend* choice = active_.load(std::memory_order_acquire);
                    if (choice == &clean_) { return operation(clean_); }
                    return operation(*static_cast<const DirtyDataFrame*>(choice));
                }
                template<typename Operation>
                inline auto dispatch_mutable(const Operation& operation)
                    -> decltype(operation(std::declval<CleanDataFrame&>())) {
                    RowBackend* choice = active_.load(std::memory_order_acquire);
                    if (choice == &clean_) { return operation(clean_); }
                    return operation(*static_cast<DirtyDataFrame*>(choice));
                }

                inline DirtyDataFrame& promote() {
                    RowBackend* choice = active_.load(std::memory_order_acquire);
                    if (choice != &clean_) { return *static_cast<DirtyDataFrame*>(choice); }
                    std::lock_guard<std::mutex> lock(transition_lock_);
                    choice = active_.load(std::memory_order_acquire);
                    if (choice == &clean_) {
                        // Construct the schema and complete slot array before release.
                        dirty_.reset(new DirtyDataFrame(clean_));
                        choice = dirty_.get();
                        active_.store(choice, std::memory_order_release);
                    }
                    return *static_cast<DirtyDataFrame*>(choice);
                }
                inline size_t row_index(const CSVRow* row) const noexcept {
                    return static_cast<size_t>(row - rows().data());
                }
                inline void restore_choice() noexcept {
                    if (dirty_) {
                        dirty_->rebind(clean_);
                        active_.store(dirty_.get(), std::memory_order_release);
                    }
                    else { active_.store(&clean_, std::memory_order_release); }
                }

                struct Names { template<typename B> const ConstColNamesPtr& operator()(const B& b) const { return b.names(); } };
                struct Count { template<typename B> size_t operator()(const B& b) const { return b.n_cols(); } };
                struct Bind {
                    size_t row, column;
                    template<typename B> CellBinding operator()(const B& b) const { return b.bind(row, column); }
                };
                struct View {
                    size_t row, column;
                    template<typename B> csv::string_view operator()(const B& b) const { return b.view(row, column); }
                };
                struct Edits {
                    size_t row;
                    template<typename B> const RowOverlay* operator()(const B& b) const { return b.find_edits(row); }
                };
                struct MakeRow {
                    const std::vector<std::string>& row;
                    CSVError& error;
                    template<typename B> CSVRow operator()(const B& b) const { return b.make_inserted_row(row, error); }
                };
                struct Reserve { template<typename B> void operator()(B& b) const { b.reserve_insert(); } };
                struct Insert {
                    size_t index; CSVRow& row;
                    template<typename B> void operator()(B& b) const { b.insert_row(index, std::move(row)); }
                };
                struct Erase {
                    size_t index;
                    template<typename B> void operator()(B& b) const { b.erase_row(index); }
                };

                CleanDataFrame clean_;
                std::unique_ptr<DirtyDataFrame> dirty_;
                std::mutex transition_lock_;
                std::atomic<RowBackend*> active_;
            };
        }
    }
}

namespace csv {
    class DataFrameCell : public CSVField {
    public:
#if CSV_EXCEPTIONS_ENABLED
        using CSVField::get;
#endif
        using CSVField::get_sv;
        using CSVField::is_float;
        using CSVField::is_int;
        using CSVField::is_null;
        using CSVField::is_num;
        using CSVField::is_str;
        using CSVField::try_get;
        using CSVField::type;

        DataFrameCell() : CSVField(csv::string_view()), row_(nullptr), edit_context_(nullptr), col_index_(0), can_mutate_(false) {}

        DataFrameCell(const DataFrameCell& other)
            : CSVField(csv::string_view()),
            row_(other.row_),
            edit_context_(other.edit_context_),
            col_index_(other.col_index_),
            can_mutate_(other.can_mutate_),
            frame_bound_(other.frame_bound_),
            owned_value_(other.owned_value_) {
            this->refresh_value();
        }

        DataFrameCell(DataFrameCell&& other) noexcept
            : CSVField(csv::string_view()),
            row_(other.row_),
            edit_context_(other.edit_context_),
            col_index_(other.col_index_),
            can_mutate_(other.can_mutate_),
            frame_bound_(other.frame_bound_),
            owned_value_(std::move(other.owned_value_)) {
            this->refresh_value();
        }

        DataFrameCell(
            const CSVRow* _row,
            RowOverlay* _row_overlay,
            size_t _col_index
        ) : CSVField(csv::string_view()),
            row_(_row),
            edit_context_(_row_overlay),
            col_index_(_col_index),
            can_mutate_(true) {
            this->refresh_value(_row_overlay);
        }

        DataFrameCell(
            const CSVRow* _row,
            const RowOverlay* _row_overlay,
            size_t _col_index
        ) : CSVField(csv::string_view()),
            row_(_row),
            edit_context_(_row_overlay),
            col_index_(_col_index),
            can_mutate_(false) {
            this->refresh_value(_row_overlay);
        }

        DataFrameCell& operator=(const DataFrameCell& other) {
            if (this != &other) {
                row_ = other.row_;
                edit_context_ = other.edit_context_;
                col_index_ = other.col_index_;
                can_mutate_ = other.can_mutate_;
                owned_value_ = other.owned_value_;
                frame_bound_ = other.frame_bound_;
                this->refresh_value();
            }

            return *this;
        }

        DataFrameCell& operator=(DataFrameCell&& other) noexcept {
            if (this != &other) {
                row_ = other.row_;
                edit_context_ = other.edit_context_;
                col_index_ = other.col_index_;
                can_mutate_ = other.can_mutate_;
                owned_value_ = std::move(other.owned_value_);
                frame_bound_ = other.frame_bound_;
                this->refresh_value();
            }

            return *this;
        }

#if CSV_EXCEPTIONS_ENABLED
        DataFrameCell& operator=(csv::string_view value) {
            internals::checked_dataframe([&](CSVError& error) { return this->try_assign(value, error); });
            return *this;
        }
#endif

        /** Assign through a mutable cell, preserving the current value on validation failure. */
        bool try_assign(csv::string_view value, CSVError& error) {
            error.clear();
            if (!can_mutate_ || !edit_context_)
                return internals::fail_static(error, CSVErrorCode::ReadOnlyProxy, internals::ERROR_CANNOT_EDIT_CONST_DF_CELL);
            this->assign(std::string(value));
            return true;
        }

        /** Const-friendly read access for proxy use in column iteration and callbacks. */
#if CSV_EXCEPTIONS_ENABLED
        template<typename T = std::string>
        T get() const {
            return CSVField::template get<T>();
        }
#endif

        bool is_null() const noexcept {
            return CSVField::is_null();
        }

        bool is_str() const noexcept {
            return CSVField::is_str();
        }

        bool is_num() const noexcept {
            return CSVField::is_num();
        }

        bool is_int() const noexcept {
            return CSVField::is_int();
        }

        bool is_float() const noexcept {
            return CSVField::is_float();
        }

        DataType type() const noexcept {
            return CSVField::type();
        }

        template<typename T>
        bool try_get(T& out) const noexcept {
            return CSVField::template try_get<T>(out);
        }

        template<typename T>
        bool try_get(T& out, CSVConversionError& error) const noexcept {
            return CSVField::template try_get<T>(out, error);
        }

    private:
        template<typename KeyType> friend class DataFrame;

        // Frame-bound cells can defer overlay allocation until assignment. Cell
        // reads retain the existing snapshot semantics; row proxies resolve afresh.
        DataFrameCell(
            const CSVRow* source, const RowOverlay* overlay, size_t column,
            const internals::data_frame::DataFrameStorage* storage,
            bool mutable_access
        ) : CSVField(csv::string_view()), row_(source),
            edit_context_(mutable_access ? static_cast<const void*>(storage) : static_cast<const void*>(overlay)),
            col_index_(column), can_mutate_(mutable_access), frame_bound_(mutable_access) {
            this->refresh_value(overlay);
        }

        const internals::data_frame::DataFrameStorage* storage() const {
            return static_cast<const internals::data_frame::DataFrameStorage*>(edit_context_);
        }

        const RowOverlay* find_overlay() const {
            if (frame_bound_) {
                return this->storage()->find_edits(row_);
            }
            return static_cast<const RowOverlay*>(edit_context_);
        }

        void refresh_value() {
            this->refresh_value(this->find_overlay());
        }

        void refresh_value(const RowOverlay* overlay) {
            if (!row_) {
                CSVField::operator=(CSVField(csv::string_view()));
                return;
            }

            if (overlay && overlay->try_get_copy(col_index_, owned_value_)) {
                CSVField::operator=(CSVField(csv::string_view(owned_value_)));
                return;
            }

            owned_value_.clear();
            CSVField::operator=(CSVField(internals::data_frame::RowViewAccessor::view(*row_, col_index_)));
        }

        DataFrameCell& assign(std::string stored) {
            owned_value_ = stored;
            auto* state = frame_bound_
                ? const_cast<internals::data_frame::DataFrameStorage*>(this->storage()) : nullptr;
            RowOverlay* overlay = state ? state->ensure_edits(row_)
                : const_cast<RowOverlay*>(static_cast<const RowOverlay*>(edit_context_));
            overlay->set(col_index_, std::move(stored));
            CSVField::operator=(CSVField(csv::string_view(owned_value_)));
            return *this;
        }

        const CSVRow* row_;
        // Tagged context: standalone/read-only cells hold an overlay; mutable
        // frame-bound cells hold the lazy handler. This uses existing padding
        // for the tag instead of adding an owner pointer and row index per cell.
        const void* edit_context_;
        size_t col_index_;
        bool can_mutate_;
        bool frame_bound_ = false;
        std::string owned_value_;
    };
}

namespace csv {
    namespace internals {
        template<typename Owner, typename Proxy, typename Accessor>
        class indexed_proxy_iterator {
        public:
            using value_type = Proxy;
            using difference_type = std::ptrdiff_t;
            using pointer = const Proxy*;
            using reference = const Proxy&;
            using iterator_category = std::random_access_iterator_tag;

            indexed_proxy_iterator() = default;
            indexed_proxy_iterator(Owner* owner, size_t index, Accessor accessor = Accessor())
                : owner_(owner), index_(index), accessor_(accessor) {}

            reference operator*() const {
                cached_proxy_ = accessor_(owner_, index_);
                return cached_proxy_;
            }

            pointer operator->() const {
                operator*();
                return &cached_proxy_;
            }

            indexed_proxy_iterator& operator++() { ++index_; return *this; }
            indexed_proxy_iterator operator++(int) { auto tmp = *this; ++index_; return tmp; }
            indexed_proxy_iterator& operator--() { --index_; return *this; }
            indexed_proxy_iterator operator--(int) { auto tmp = *this; --index_; return tmp; }

            indexed_proxy_iterator operator+(difference_type n) const {
                return indexed_proxy_iterator(owner_, static_cast<size_t>(index_ + n), accessor_);
            }

            indexed_proxy_iterator operator-(difference_type n) const {
                return indexed_proxy_iterator(owner_, static_cast<size_t>(index_ - n), accessor_);
            }

            difference_type operator-(const indexed_proxy_iterator& other) const {
                return static_cast<difference_type>(index_) - static_cast<difference_type>(other.index_);
            }

            bool operator==(const indexed_proxy_iterator& other) const {
                return owner_ == other.owner_ && index_ == other.index_;
            }

            bool operator!=(const indexed_proxy_iterator& other) const {
                return !(*this == other);
            }

        private:
            Owner* owner_ = nullptr;
            size_t index_ = 0;
            Accessor accessor_;
            mutable Proxy cached_proxy_;
        };
    }
}

namespace csv {
    template<typename KeyType>
    class DataFrameColumn {
    public:
        struct cell_accessor {
            DataFrameCell operator()(const DataFrameColumn<KeyType>* owner, size_t row_index) const {
                return owner->make_cell(row_index, false);
            }
        };

        using iterator = internals::indexed_proxy_iterator<const DataFrameColumn<KeyType>, DataFrameCell, cell_accessor>;
        using const_iterator = iterator;

        DataFrameColumn() : frame_(nullptr), mutable_frame_(nullptr), col_index_(0), generation_value_(0) {}

        DataFrameColumn(const DataFrame<KeyType>* frame, size_t col_index)
            : frame_(frame),
            mutable_frame_(nullptr),
            col_index_(col_index),
            generation_(frame ? frame->column_generation_ : std::shared_ptr<size_t>()),
            generation_value_(generation_ ? *generation_ : 0) {}

        DataFrameColumn(DataFrame<KeyType>* frame, size_t col_index)
            : frame_(frame),
            mutable_frame_(frame),
            col_index_(col_index),
            generation_(frame ? frame->column_generation_ : std::shared_ptr<size_t>()),
            generation_value_(generation_ ? *generation_ : 0) {}

        /** Column name. */
#if CSV_EXCEPTIONS_ENABLED
        const std::string& name() const {
            internals::checked_dataframe([&](CSVError& error) { return this->require_valid(error); });
            return frame_->columns()[col_index_];
        }
#endif

        /** Checked cell access, preserving mutability of the column proxy. */
        DataFrameCell try_field(size_t row_index, CSVError& error) {
            if (!this->require_valid(error)) return {};
            return frame_->try_make_cell(row_index, col_index_, mutable_frame_ != nullptr, error);
        }
        DataFrameCell try_field(size_t row_index, CSVError& error) const {
            if (!this->require_valid(error)) return {};
            return frame_->try_make_cell(row_index, col_index_, false, error);
        }
        csv::string_view try_get_sv(size_t row_index, CSVError& error) const {
            // Retain the explicit owner check for GCC's object-size diagnostics
            // when an unbound proxy and the subsequent storage access are inlined.
            if (!this->require_valid(error) || !frame_) return {};
            const auto binding = frame_->storage_.try_bind(row_index, col_index_, error);
            (void)binding;
            return error ? csv::string_view() : frame_->cell_view(row_index, col_index_);
        }
        csv::string_view try_name(CSVError& error) const {
            if (!this->require_valid(error) || !frame_) return {};
            return csv::string_view(frame_->columns()[col_index_]);
        }
        template<typename T = std::string>
        std::vector<T> try_to_vector(CSVError& error) const {
            std::vector<T> values;
            if (!this->require_valid(error)) return values;
            values.reserve(this->size());
            for (size_t i = 0; i < this->size(); ++i) {
                auto cell = this->try_field(i, error);
                if (error) return values;
                T value{};
                CSVConversionError conversion;
                if (!cell.try_get(value, conversion)) {
                    internals::fail_static(error, CSVErrorCode::ConversionFailed, csv_conversion_error_message(conversion));
                    return values;
                }
                values.push_back(std::move(value));
            }
            return values;
        }
        bool try_erase(CSVError& error) {
            if (!this->require_valid(error)) return false;
            if (!mutable_frame_)
                return internals::fail_static(error, CSVErrorCode::ReadOnlyProxy, "cannot erase column from const DataFrame");
            return mutable_frame_->erase_column_at_index(col_index_, error);
        }

        /** Whether this column is bound to an existing position in the active schema. */
        bool is_valid() const noexcept {
            return frame_ && generation_ && *generation_ == generation_value_
                && col_index_ < frame_->n_cols();
        }

        /** Zero-based column position. */
        size_t index() const noexcept {
            return col_index_;
        }

        /** Number of rows in the parent batch. */
        size_t size() const noexcept {
            if (!this->is_valid()) {
                return 0;
            }

            return frame_->size();
        }

        /** Whether the parent batch contains no rows. */
        bool empty() const noexcept {
            return this->size() == 0;
        }

        /** Access a visible cell value by row index, allowing edits on mutable frames. */
#if CSV_EXCEPTIONS_ENABLED
        DataFrameCell operator[](size_t row_index) {
            return internals::checked_dataframe([&](CSVError& error) {
                return this->try_field(row_index, error);
            });
        }

        /** Access a visible cell value by row index without allowing edits. */
        DataFrameCell operator[](size_t row_index) const {
            return internals::checked_dataframe([&](CSVError& error) {
                return this->try_field(row_index, error);
            });
        }

        /** Access a visible cell value as a string_view without materializing a DataFrameCell.
         *
         *  Intended for immediate read-only scans. If the value comes from the
         *  sparse edit overlay, the returned view points into overlay-owned
         *  storage and must not be retained across DataFrame mutation.
         */
        csv::string_view get_sv(size_t row_index) const {
            return internals::checked_dataframe([&](CSVError& error) {
                return this->try_get_sv(row_index, error);
            });
        }

        /** Materialize this column as a vector of converted values. */
        template<typename T = std::string>
        std::vector<T> to_vector() const {
            return internals::checked_dataframe([&](CSVError& error) {
                return this->template try_to_vector<T>(error);
            });
        }

        /** Convert to a vector of strings. */
        operator std::vector<std::string>() const {
            std::vector<std::string> result;
            result.reserve(this->size());
            for (size_t i = 0; i < this->size(); ++i)
                result.emplace_back(this->make_cell(i, false).get_sv());
            return result;
        }

        /** Delete this column from the parent DataFrame.
         *
         *  Structural mutation invalidates outstanding row, column, and cell proxies.
         */
        bool erase() {
            return internals::checked_dataframe([&](CSVError& error) { return this->try_erase(error); });
        }
#endif

#if defined(CSV_HAS_CXX20) && CSV_EXCEPTIONS_ENABLED
        /** Convert this DataFrameColumn into a std::ranges::input_range of strings.
         *
         *  @note Requires C++20 or later.
         */
        auto to_sv_range() const {
            return std::views::iota(size_t{0}, this->size())
                | std::views::transform([this](size_t row_index) {
                    return std::string(this->make_cell(row_index, false).get_sv());
                });
        }
#endif

#if CSV_EXCEPTIONS_ENABLED
        /** Iterate over visible cells in this column. */
        iterator begin() const { return iterator(this, 0); }
        iterator end() const { return iterator(this, this->size()); }
        const_iterator cbegin() const { return const_iterator(this, 0); }
        const_iterator cend() const { return const_iterator(this, this->size()); }

#endif

    private:
        DataFrameCell make_cell(size_t row_index, bool mutable_access) const {
#if CSV_EXCEPTIONS_ENABLED
            CSVError error;
            if (!this->require_valid(error) || !frame_->validate_row_index(row_index, error))
                internals::throw_dataframe_error(error);
#else
            CSV_DEBUG_ASSERT(this->is_valid() && row_index < this->size());
#endif
            return frame_->make_cell(row_index, col_index_, mutable_access);
        }

        bool require_valid(CSVError& error) const {
            error.clear();
            if (!frame_ || !generation_ || *generation_ != generation_value_)
                return internals::fail_static(error, CSVErrorCode::InvalidProxy,
                    "DataFrameColumn proxy is invalid after structural column mutation");
            return col_index_ < frame_->n_cols() || internals::fail_static(
                error, CSVErrorCode::IndexOutOfBounds, internals::ERROR_COLUMN_INDEX_OUT_OF_RANGE);
        }

        const DataFrame<KeyType>* frame_;
        DataFrame<KeyType>* mutable_frame_;
        size_t col_index_;
        std::shared_ptr<size_t> generation_;
        size_t generation_value_;
    };
}

#if CSV_ENABLE_THREADS
#include <thread>
#endif

namespace csv {
    class DataFrameExecutor {
    public:
        explicit DataFrameExecutor(size_t worker_count = default_worker_count())
            : task_pool_(worker_count) {}

        DataFrameExecutor(const DataFrameExecutor&) = delete;
        DataFrameExecutor& operator=(const DataFrameExecutor&) = delete;

        ~DataFrameExecutor() {}

        size_t worker_count() const noexcept {
            return this->task_pool_.worker_count();
        }

        template<typename Fn>
        void parallel_for(size_t task_count, Fn&& fn) {
            if (task_count == 0) {
                return;
            }

#if CSV_ENABLE_THREADS
            const size_t workers = this->task_pool_.worker_count();
            if (workers <= 1 || task_count <= workers) {
                this->run_serial(task_count, std::forward<Fn>(fn));
                return;
            }

            this->task_pool_.parallel_for(task_count, [&fn](size_t, size_t task_index) {
                fn(task_index);
            });
#else
            this->run_serial(task_count, std::forward<Fn>(fn));
#endif
        }

    private:
        template<typename Fn>
        void run_serial(size_t task_count, Fn&& fn) {
            for (size_t i = 0; i < task_count; ++i) {
                fn(i);
            }
        }

        static size_t default_worker_count() {
#if CSV_ENABLE_THREADS
            const unsigned int hw = std::thread::hardware_concurrency();
            return hw > 0 ? static_cast<size_t>(hw) : 1;
#else
            return 0;
#endif
        }

        internals::parallel::IndexedTaskPool task_pool_;
    };
}

namespace csv {
    class DataFrameOptions {
    public:
        DataFrameOptions() = default;

        /** Policy for handling duplicate keys when creating a keyed DataFrame */
        enum class DuplicateKeyPolicy {
            THROW,      // Report an error if a duplicate key is encountered
            OVERWRITE,  // Overwrite the existing value with the new value
            KEEP_FIRST  // Ignore the new value and keep the existing value
        };

        DataFrameOptions& set_duplicate_key_policy(DuplicateKeyPolicy value) {
            this->duplicate_key_policy = value;
            return *this;
        }

        DuplicateKeyPolicy get_duplicate_key_policy() const {
            return this->duplicate_key_policy;
        }

        DataFrameOptions& set_key_column(const std::string& value) {
            this->key_column = value;
            return *this;
        }

        const std::string& get_key_column() const {
            return this->key_column;
        }

        DataFrameOptions& set_throw_on_missing_key(bool value) {
            this->throw_on_missing_key = value;
            return *this;
        }

        bool get_throw_on_missing_key() const {
            return this->throw_on_missing_key;
        }

    private:
        std::string key_column;

        DuplicateKeyPolicy duplicate_key_policy = DuplicateKeyPolicy::OVERWRITE;

        /** Whether missing or invalid key column values are errors when creating a keyed DataFrame */
        bool throw_on_missing_key = true;
    };

}

namespace csv {
    template<typename KeyType>
    class DataFrameRow {
    public:
        /** Default constructor (creates an unbound proxy). */
        DataFrameRow() : row(nullptr), frame(nullptr), row_index(0), row_overlay(nullptr), key_ptr(nullptr), can_mutate(false) {}

        /** Construct a mutable DataFrameRow wrapper. */
        DataFrameRow(
            const CSVRow* _row,
            DataFrame<KeyType>* _frame,
            size_t _row_index,
            RowOverlay* _edits,
            const KeyType* _key
        ) : row(_row), frame(_frame), row_index(_row_index), row_overlay(_edits), key_ptr(_key), can_mutate(true) {}

        /** Construct a read-only DataFrameRow wrapper. */
        DataFrameRow(
            const CSVRow* _row,
            const DataFrame<KeyType>* _frame,
            size_t _row_index,
            const RowOverlay* _edits,
            const KeyType* _key
        ) : row(_row), frame(_frame), row_index(_row_index), row_overlay(_edits), key_ptr(_key), can_mutate(false) {}

        /** Access a field by column name, preserving edit support. */
#if CSV_EXCEPTIONS_ENABLED
        DataFrameCell operator[](const std::string& col) {
            return field_or_throw(*this, col);
        }

        /** Access a field by position, preserving edit support. */
        DataFrameCell operator[](size_t n) {
            return field_or_throw(*this, n);
        }

        /** Access a field by column name, checking edits first. */
        DataFrameCell operator[](const std::string& col) const {
            return field_or_throw(*this, col);
        }

        /** Access a field by position, checking edits first. */
        DataFrameCell operator[](size_t n) const {
            return field_or_throw(*this, n);
        }
#endif

        /** Checked cell access. Failure returns an unbound, read-only cell. */
        DataFrameCell try_field(size_t index, CSVError& error) {
            if (!this->validate_field(index, error)) return {};
            return frame ? frame->try_make_cell(row_index, index, can_mutate, error) : this->make_cell(index);
        }
        DataFrameCell try_field(size_t index, CSVError& error) const {
            if (!this->validate_field(index, error)) return {};
            return frame ? frame->try_make_cell(row_index, index, false, error) : this->make_cell(index);
        }
        DataFrameCell try_field(const std::string& name, CSVError& error) {
            const size_t index = this->try_find_column(name, error);
            return error ? DataFrameCell() : this->try_field(index, error);
        }
        DataFrameCell try_field(const std::string& name, CSVError& error) const {
            const size_t index = this->try_find_column(name, error);
            return error ? DataFrameCell() : this->try_field(index, error);
        }

        bool try_erase(CSVError& error) {
            error.clear();
            if (!can_mutate || !frame)
                return internals::fail_static(error, CSVErrorCode::ReadOnlyProxy, internals::ERROR_CANNOT_ERASE_CONST_DF_ROW);
            return const_cast<DataFrame<KeyType>*>(frame)->erase_at_index(row_index);
        }

        /** Whether the proxy is bound. Structural mutation still invalidates proxies. */
        bool is_valid() const noexcept { return row != nullptr; }

        /** Get the number of visible fields in the row. */
        size_t size() const { return frame ? frame->n_cols() : (row ? row->size() : 0); }

        /** Check if the row is empty. */
        bool empty() const { return this->size() == 0; }

        /** Get column names. */
        const std::vector<std::string>& get_col_names() const { return frame ? frame->columns() : row->get_col_names(); }

        /** Get the underlying CSVRow without applying cell edits or column visibility.
         *  Use row conversion to obtain the current visible values.
         */
        const CSVRow& get_underlying_row() const { return *row; }

        /** Get the key for this row (only valid for keyed DataFrames). */
        const KeyType& key() const { return *key_ptr; }

        /** Delete this row from the parent DataFrame.
         *
         *  Structural mutation invalidates outstanding row and cell proxies.
         */
#if CSV_EXCEPTIONS_ENABLED
        bool erase() {
            return internals::checked_dataframe([&](CSVError& error) { return this->try_erase(error); });
        }

        /** Convert to vector of strings for CSVWriter compatibility. */
        operator std::vector<std::string>() const {
            std::vector<std::string> result;
            result.reserve(this->size());
            
            for (size_t i = 0; i < this->size(); i++) {
                result.push_back(std::string(this->make_cell(i).get_sv()));
            }
            return result;
        }

        /** Convert to JSON. */
        std::string to_json(const std::vector<std::string>& subset = {}) const {
            // JSON subset lookups historically use runtime_error.
            return internals::checked_call([&](CSVError& error) { return this->try_to_json(subset, error); });
        }
#endif

        /** Serialize selected visible columns, reporting lookup and physical-row bounds errors. */
        std::string try_to_json(const std::vector<std::string>& subset, CSVError& error) const {
            if (!this->validate_fields(subset, error)) return {};
            // Keep the two short calls direct. A shared dispatch helper
            // inhibited inlining of projected JSON on GCC.
            const field_string_accessor field_at(this);
            return frame
                ? this->get_frame_json_converter().template try_row_to_json<true>(this->size(), field_at, subset, error)
                : this->make_detached_json_converter().template try_row_to_json<true>(this->size(), field_at, subset, error);
        }

        /** Convert to JSON array. */
#if CSV_EXCEPTIONS_ENABLED
        std::string to_json_array(const std::vector<std::string>& subset = {}) const {
            // JSON subset lookups historically use runtime_error.
            return internals::checked_call([&](CSVError& error) {
                return this->try_to_json_array(subset, error);
            });
        }
#endif

        /** Serialize selected visible columns, reporting lookup and physical-row bounds errors. */
        std::string try_to_json_array(const std::vector<std::string>& subset, CSVError& error) const {
            if (!this->validate_fields(subset, error)) return {};
            const field_string_accessor field_at(this);
            return frame
                ? this->get_frame_json_converter().template try_row_to_json<false>(this->size(), field_at, subset, error)
                : this->make_detached_json_converter().template try_row_to_json<false>(this->size(), field_at, subset, error);
        }

#if defined(CSV_HAS_CXX20) && CSV_EXCEPTIONS_ENABLED
        /** Convert this DataFrameRow into a std::ranges::input_range of strings,
         *  respecting the sparse overlay (edited values take precedence).
         *
         *  @note Requires C++20 or later.
         */
        auto to_sv_range() const {
            return std::views::iota(size_t{0}, this->size())
                | std::views::transform([this](size_t i) { return std::string(this->make_cell(i).get_sv()); });
        }
#endif

    private:
        template<class, char, char> friend class DelimWriter;

#if CSV_EXCEPTIONS_ENABLED
        // Preserve the proxy's constness when selecting checked access.
        template<typename Self, typename Column>
        static DataFrameCell field_or_throw(Self& self, const Column& column) {
            return internals::checked_dataframe([&](CSVError& error) { return self.try_field(column, error); });
        }
#endif

        bool validate_field(size_t index, CSVError& error) const {
            error.clear();
            if (!row)
                return internals::fail_static(error, CSVErrorCode::InvalidProxy, "DataFrameRow proxy is unbound");
            if (index >= this->size())
                return internals::fail_static(error, CSVErrorCode::IndexOutOfBounds, internals::ERROR_COLUMN_INDEX_OUT_OF_RANGE);
            return true;
        }

        struct field_string_accessor {
            explicit field_string_accessor(const DataFrameRow* owner) : owner(owner) {}

            std::string operator()(size_t i) const {
                return std::string(owner->make_cell(i).get_sv());
            }

            const DataFrameRow* owner;
        };

        const internals::JsonConverter& get_frame_json_converter() const {
            return frame->json_converter_.get_or_create([this]() {
                return std::make_shared<internals::JsonConverter>(frame->columns());
            });
        }

        internals::JsonConverter make_detached_json_converter() const {
            return internals::JsonConverter(this->get_col_names());
        }

        DataFrameCell make_cell(size_t col_index) {
            if (frame) {
                return frame->make_cell(row, row_index, col_index, can_mutate);
            }

            return can_mutate
                ? DataFrameCell(row, const_cast<RowOverlay*>(row_overlay), col_index)
                : DataFrameCell(row, row_overlay, col_index);
        }

        DataFrameCell make_cell(size_t col_index) const {
            if (frame) {
                return frame->make_cell(row, row_index, col_index, false);
            }

            return DataFrameCell(row, row_overlay, col_index);
        }

        size_t try_find_column(const std::string& col, CSVError& error) const {
            error.clear();
            if (!row) {
                internals::fail_static(error, CSVErrorCode::InvalidProxy, "DataFrameRow proxy is unbound");
                return 0;
            }
            if (frame) return frame->try_find_column(col, error);
            const int position = row->col_names_ptr()->index_of(col);
            if (position == CSV_NOT_FOUND) {
                internals::fail(error, CSVErrorCode::ColumnNotFound, std::string(internals::ERROR_COLUMN_NOT_FOUND) + col);
                return 0;
            }
            return static_cast<size_t>(position);
        }

        bool validate_fields(const std::vector<std::string>& subset, CSVError& error) const {
            error.clear();
            if (subset.empty()) {
                for (size_t i = 0; i < this->size(); ++i) {
                    this->try_field(i, error);
                    if (error) return false;
                }
            } else {
                for (const auto& name : subset) {
                    this->try_field(name, error);
                    if (error) return false;
                }
            }
            return row || internals::fail_static(error, CSVErrorCode::InvalidProxy, "DataFrameRow proxy is unbound");
        }

        const CSVRow* row;
        const DataFrame<KeyType>* frame;
        size_t row_index;
        const RowOverlay* row_overlay;
        const KeyType* key_ptr;
        bool can_mutate;
    };

}

namespace csv {
    namespace internals {
        namespace data_frame {
            // Owning key types need no additional lifetime handling or runtime work.
            template<typename KeyType>
            class KeyStorage {
            public:
                template<typename InvalidateIndex>
                inline bool preserve(std::vector<KeyType>&, const InvalidateIndex&, CSVError& error) const {
                    error.clear();
                    return true;
                }
            };

            /** Keep established view keys alive when their parsed rows are replaced.
             * Only key bytes are retained, rather than entire obsolete CSV chunks.
             */
            template<>
            class KeyStorage<csv::string_view> {
            public:
                template<typename InvalidateIndex>
                inline bool preserve(std::vector<csv::string_view>& keys, const InvalidateIndex& invalidate_index, CSVError& error) {
                    error.clear();
                    if (keys.empty()) {
                        invalidate_index();
                        this->storage_.reset();
                        return true;
                    }

                    std::unique_ptr<std::string> storage(new std::string());
                    size_t bytes = 0;
                    for (const auto& key : keys) {
                        if (key.size() > storage->max_size() - bytes) {
                            return fail_static(error, CSVErrorCode::SizeLimitExceeded, "DataFrame key storage is too large");
                        }
                        bytes += key.size();
                    }
                    storage->reserve(bytes);
                    for (const auto& key : keys) {
                        if (!key.empty()) {
                            storage->append(key.data(), key.size());
                        }
                    }

                    // Form views only after the last append. Heap-own the string object
                    // so even its small-string buffer stays stable across frame moves.
                    std::vector<csv::string_view> preserved;
                    preserved.reserve(keys.size());
                    size_t offset = 0;
                    for (const auto& key : keys) {
                        preserved.emplace_back(storage->data() + offset, key.size());
                        offset += key.size();
                    }
                    // Drop index views while both old backing stores are still alive.
                    invalidate_index();
                    keys.swap(preserved);
                    this->storage_ = std::move(storage);
                    return true;
                }

            private:
                std::unique_ptr<std::string> storage_;
            };
        }
    }
}

namespace csv {
    template<typename KeyType = std::string>
    class DataFrame {
    public:
        friend class DataFrameRow<KeyType>;
        friend class DataFrameColumn<KeyType>;
        using row_type = DataFrameRow<KeyType>;
        using column_type = DataFrameColumn<KeyType>;

        struct mutable_row_accessor {
            DataFrameRow<KeyType> operator()(DataFrame<KeyType>* owner, size_t row_index) const {
                return owner->make_row_proxy(row_index);
            }
        };

        struct const_row_accessor {
            DataFrameRow<KeyType> operator()(const DataFrame<KeyType>* owner, size_t row_index) const {
                return owner->make_const_row_proxy(row_index);
            }
        };

        /** Row-wise iterator over DataFrameRow entries. Provides access to rows with edit support. */
        using iterator = internals::indexed_proxy_iterator<DataFrame<KeyType>, DataFrameRow<KeyType>, mutable_row_accessor>;

        /** Row-wise const iterator over DataFrameRow entries. Provides read-only access to rows with edit support. */
        using const_iterator = internals::indexed_proxy_iterator<const DataFrame<KeyType>, DataFrameRow<KeyType>, const_row_accessor>;

        static_assert(
            internals::is_hashable<KeyType>::value,
            "DataFrame<KeyType> requires KeyType to be hashable (std::hash<KeyType> specialization required)."
        );

        static_assert(
            internals::is_equality_comparable<KeyType>::value,
            "DataFrame<KeyType> requires KeyType to be equality comparable (operator== required)."
        );

        static_assert(
            std::is_default_constructible<KeyType>::value,
            "DataFrame<KeyType> requires KeyType to be default-constructible."
        );

        using DuplicateKeyPolicy = DataFrameOptions::DuplicateKeyPolicy;

        /** Construct an empty DataFrame. */
        DataFrame() = default;

        /**
         * Construct an unkeyed DataFrame from a CSV reader.
         * Rows are accessible by position only.
         */
#if CSV_EXCEPTIONS_ENABLED
        explicit DataFrame(CSVReader& reader) {
            internals::checked_dataframe([&](CSVError& error) {
                return this->init_unkeyed_from_reader(reader, error);
            });
        }

        /** Construct an unkeyed DataFrame directly from a CSV file.
         *  By default, the delimiter and header are detected as for CSVReader.
         *  Pass a CSVFormat to configure parsing explicitly.
         */
        explicit DataFrame(
            csv::string_view filename,
            CSVFormat format = CSVFormat::guess_csv()
        ) {
            CSVReader reader(filename, format);
            internals::checked_dataframe([&](CSVError& error) {
                return this->init_unkeyed_from_reader(reader, error);
            });
        }
#endif

        /** Construct an unkeyed DataFrame from an existing batch of rows. */
        explicit DataFrame(std::vector<CSVRow> rows) {
            this->init_unkeyed_from_rows(rows);
        }

        /** Construct a keyed DataFrame from a CSV reader with options.
         *
         * @throws std::runtime_error if key column is empty or not found
         */
#if CSV_EXCEPTIONS_ENABLED
        explicit DataFrame(CSVReader& reader, const DataFrameOptions& options) {
            internals::checked_dataframe([&](CSVError& error) {
                return this->init_from_reader(reader, options, error);
            });
        }

        /** Construct a keyed DataFrame directly from a CSV file.
         *
         * @throws std::runtime_error if key column is empty or not found
         */
        DataFrame(
            csv::string_view filename,
            const DataFrameOptions& options,
            CSVFormat format = CSVFormat::guess_csv()
        ) {
            CSVReader reader(filename, format);
            internals::checked_dataframe([&](CSVError& error) {
                return this->init_from_reader(reader, options, error);
            });
        }

        /** Construct a keyed DataFrame using a column name as the key.
         *
         * @throws std::runtime_error if key column is empty or not found
         */
        DataFrame(
            CSVReader& reader,
            const std::string& _key_column,
            DuplicateKeyPolicy policy = DuplicateKeyPolicy::OVERWRITE,
            bool throw_on_missing_key = true
        ) : DataFrame(
            reader,
            DataFrameOptions()
                .set_key_column(_key_column)
                .set_duplicate_key_policy(policy)
                .set_throw_on_missing_key(throw_on_missing_key)
        ) {}

        /** Construct a keyed DataFrame using a custom key function.
         *
         * @throws std::runtime_error if policy is THROW and duplicate keys are encountered
         */
        template<
            typename KeyFunc,
            csv::enable_if_t<csv::is_invocable_returning<KeyFunc, KeyType, const CSVRow&>::value, int> = 0
        >
        DataFrame(
            CSVReader& reader,
            KeyFunc key_func,
            DuplicateKeyPolicy policy = DuplicateKeyPolicy::OVERWRITE
        ) {
            internals::checked_dataframe([&](CSVError& error) {
                return this->init_custom_from_reader(reader, key_func, policy, error);
            });
        }

        /** Construct a keyed DataFrame using a custom key function with options. */
        template<
            typename KeyFunc,
            csv::enable_if_t<csv::is_invocable_returning<KeyFunc, KeyType, const CSVRow&>::value, int> = 0
        >
        DataFrame(
            CSVReader& reader,
            KeyFunc key_func,
            const DataFrameOptions& options
        ) : DataFrame(reader, key_func, options.get_duplicate_key_policy()) {}

#endif

        /** Read a frame, returning no object on validation or input failure. */
        static std::unique_ptr<DataFrame> try_create(CSVReader& reader, CSVError& error) {
            std::unique_ptr<DataFrame> result(new DataFrame());
            if (!result->init_unkeyed_from_reader(reader, error)) return nullptr;
            return result;
        }

        static std::unique_ptr<DataFrame> try_create(
            CSVReader& reader, const DataFrameOptions& options, CSVError& error
        ) {
            std::unique_ptr<DataFrame> result(new DataFrame());
            if (!result->init_from_reader(reader, options, error)) return nullptr;
            return result;
        }

        static std::unique_ptr<DataFrame> try_create(
            csv::string_view filename, CSVError& error,
            const CSVFormat& format = CSVFormat::guess_csv()
        ) {
            auto reader = CSVReader::try_open(filename, error, format);
            return reader ? try_create(*reader, error) : nullptr;
        }

        static std::unique_ptr<DataFrame> try_create(
            csv::string_view filename, const DataFrameOptions& options, CSVError& error,
            const CSVFormat& format = CSVFormat::guess_csv()
        ) {
            auto reader = CSVReader::try_open(filename, error, format);
            return reader ? try_create(*reader, options, error) : nullptr;
        }

        template<typename KeyFunc,
            csv::enable_if_t<csv::is_invocable_returning<KeyFunc, KeyType, const CSVRow&>::value, int> = 0>
        static std::unique_ptr<DataFrame> try_create(
            CSVReader& reader, KeyFunc key_func, CSVError& error,
            DuplicateKeyPolicy policy = DuplicateKeyPolicy::OVERWRITE
        ) {
            std::unique_ptr<DataFrame> result(new DataFrame());
            if (!result->init_custom_from_reader(reader, key_func, policy, error)) return nullptr;
            return result;
        }

        template<typename KeyFunc,
            csv::enable_if_t<csv::is_invocable_returning<KeyFunc, KeyType, const CSVRow&>::value, int> = 0>
        static std::unique_ptr<DataFrame> try_create(
            CSVReader& reader, KeyFunc key_func, const DataFrameOptions& options, CSVError& error
        ) {
            return try_create(reader, std::move(key_func), error, options.get_duplicate_key_policy());
        }

        /** Get the number of rows in the DataFrame. */
        size_t size() const noexcept {
            return storage_.rows().size();
        }

        /** Check if the DataFrame is empty (has no rows). */
        bool empty() const noexcept {
            return storage_.rows().empty();
        }

        /** Get the number of rows in the DataFrame. Alias for size(). */
        size_t n_rows() const noexcept { return storage_.rows().size(); }
        
        /** Get the number of visible columns in the DataFrame. */
        size_t n_cols() const noexcept { return storage_.n_cols(); }

        /** Check if a column exists in the DataFrame. */
        bool has_column(const std::string& name) const {
            return this->index_of(name) != CSV_NOT_FOUND;
        }

        /** Get the index of a column by name. */
        int index_of(const std::string& name) const {
            return this->storage_.names()->index_of(name);
        }

        /** Get the column names in order. */
        const std::vector<std::string>& columns() const noexcept { return this->storage_.names()->get_col_names(); }

        /** Insert a new row at the specified index. Structural mutation invalidates outstanding row and cell proxies. */
#if CSV_EXCEPTIONS_ENABLED
        void insert_row(size_t index, const std::vector<std::string>& row) {
            internals::checked_dataframe([&](CSVError& error) { return this->try_insert_row(index, row, error); });
        }

        /** Insert a new column with empty values.
         *  Materializes visible rows into fresh row storage and invalidates outstanding proxies.
         */
        void insert_column(size_t index, const std::string& name) {
            this->insert_column(index, name, std::string());
        }

        /** Insert a new column with a default value.
         *  Materializes visible rows into fresh row storage and invalidates outstanding proxies.
         *  Established row keys remain unchanged even when key-column values have been edited.
         */
        void insert_column(size_t index, const std::string& name, const std::string& default_value) {
            internals::checked_dataframe([&](CSVError& error) {
                return this->try_insert_column(index, name, default_value, error);
            });
        }

        /** Append a new column with empty values. */
        void append_column(const std::string& name) {
            this->insert_column(this->n_cols(), name);
        }

        /** Append a new column with a default value. */
        void append_column(const std::string& name, const std::string& default_value) {
            this->insert_column(this->n_cols(), name, default_value);
        }

        /** Build an unkeyed DataFrame containing rows whose corresponding mask entry is true.
         *
         *  CSVRow copies share the underlying parsed row storage, so this is intended for
         *  filtered document views that should avoid reparsing or rematerializing fields.
         *  Existing cell edits are copied; subsequent edits to either frame are independent.
         */
        DataFrame selected_rows(const std::vector<std::uint8_t>& include_rows) const {
            return internals::checked_dataframe([&](CSVError& error) {
                return this->try_selected_rows(include_rows, error);
            });
        }
#endif

        /** Insert a row; validation failures leave the frame unchanged. */
        bool try_insert_row(size_t index, const std::vector<std::string>& row, CSVError& error) {
            error.clear();
            if (index > this->size())
                return internals::fail_static(error, CSVErrorCode::IndexOutOfBounds, "DataFrame insert_row index out of range");
            CSVRow inserted_row = this->storage_.make_inserted_row(row, error);
            if (error) return false;
            if (this->is_keyed_) {
                if (this->key_column_index_ == CSV_NOT_FOUND)
                    return internals::fail_static(error, CSVErrorCode::UnsupportedOperation, "insert_row requires a column-keyed DataFrame");
                CSVField field = inserted_row.try_field(static_cast<size_t>(this->key_column_index_), error);
                if (error) return false;
                KeyType key{};
                CSVConversionError conversion;
                if (!field.try_get(key, conversion)) {
                    return internals::fail_static(error, CSVErrorCode::ConversionFailed, csv_conversion_error_message(conversion));
                }
                this->ensure_key_index();
                if (this->key_index_->find(key) != this->key_index_->end())
                    return internals::fail_static(error, CSVErrorCode::DuplicateKey, internals::ERROR_DUPLICATE_KEY);
                this->storage_.reserve_insert();
                reserve_for_append(this->keys_, 1);
                this->keys_.insert(this->keys_.begin() + index, std::move(key));
            } else { this->storage_.reserve_insert(); }
            this->storage_.insert_row(index, std::move(inserted_row));
            this->invalidate_key_index();
            return true;
        }

        /** Materialize the visible schema after validating the requested insertion. */
        bool try_insert_column(size_t index, const std::string& name, const std::string& value, CSVError& error) {
            if (!this->storage_.insert_column(index, name, value, this->key_column_index_, [this](CSVError& failure) {
                return !this->is_keyed_ || this->key_storage_.preserve(
                    this->keys_, [this]() { this->invalidate_key_index(); }, failure);
            }, error)) return false;
            this->invalidate_column_proxies();
            this->invalidate_json_converter();
            return true;
        }
        bool try_insert_column(size_t index, const std::string& name, CSVError& error) {
            return this->try_insert_column(index, name, std::string(), error);
        }
        bool try_append_column(const std::string& name, CSVError& error) {
            return this->try_insert_column(this->n_cols(), name, error);
        }
        bool try_append_column(const std::string& name, const std::string& value, CSVError& error) {
            return this->try_insert_column(this->n_cols(), name, value, error);
        }

        /** Selection preserves visible edits and returns an empty frame on failure. */
        DataFrame try_selected_rows(const std::vector<std::uint8_t>& mask, CSVError& error) const {
            DataFrame result;
            result.storage_ = this->storage_.selected_rows(mask, error);
            return result;
        }

        /** Access a column view by position. */
#if CSV_EXCEPTIONS_ENABLED
        DataFrameColumn<KeyType> column_view(size_t col_index) {
            return internals::checked_dataframe([&](CSVError& error) {
                return this->try_column_view(col_index, error);
            });
        }

        /** Access a column view by position. */
        DataFrameColumn<KeyType> column_view(size_t col_index) const {
            return internals::checked_dataframe([&](CSVError& error) {
                return this->try_column_view(col_index, error);
            });
        }

        /** Access a column view by name. */
        DataFrameColumn<KeyType> column_view(const std::string& name) {
            return internals::checked_dataframe([&](CSVError& error) {
                return this->try_column_view(name, error);
            });
        }

        /** Access a column view by name. */
        DataFrameColumn<KeyType> column_view(const std::string& name) const {
            return internals::checked_dataframe([&](CSVError& error) {
                return this->try_column_view(name, error);
            });
        }

        /**
         * Access a row by position with bounds checking.
         *
         * @note Disabled when KeyType is an integral type to prevent ambiguity with
         *       operator[](const KeyType&). Use at(size_t) for positional access
         *       on integer-keyed DataFrames.
         *
         * @throws std::out_of_range if index is out of bounds
         */
        template<typename K = KeyType,
            csv::enable_if_t<!std::is_integral<K>::value, int> = 0>
        DataFrameRow<KeyType> operator[](size_t i) {
            static_assert(std::is_same<K, KeyType>::value,
                "Do not explicitly instantiate this template. Use at(size_t) for positional access.");
            return this->at(i);
        }

        /** Access a row by position with bounds checking (const version).
         *  Disabled when KeyType is an integral type — use at(size_t) instead. */
        template<typename K = KeyType,
            csv::enable_if_t<!std::is_integral<K>::value, int> = 0>
        DataFrameRow<KeyType> operator[](size_t i) const {
            static_assert(std::is_same<K, KeyType>::value,
                "Do not explicitly instantiate this template. Use at(size_t) for positional access.");
            return this->at(i);
        }

        /**
         * Access a row by position with bounds checking.
         *
         * @throws std::out_of_range if index is out of bounds
         */
        DataFrameRow<KeyType> at(size_t i) {
            return internals::checked_dataframe([&](CSVError& error) { return this->try_at(i, error); });
        }

        /** Access a row by position with bounds checking (const version). */
        DataFrameRow<KeyType> at(size_t i) const {
            return internals::checked_dataframe([&](CSVError& error) { return this->try_at(i, error); });
        }

        /**
         * Access a row by its key.
         * Stored keys identify rows independently of subsequent key-column cell edits.
         *
         * @throws std::runtime_error if the DataFrame was not created with a key column
         * @throws std::out_of_range if the key is not found
         */
        DataFrameRow<KeyType> operator[](const KeyType& key) {
            return internals::checked_dataframe([&](CSVError& error) { return this->try_find(key, error); });
        }

        /** Access a row by its key (const version). */
        DataFrameRow<KeyType> operator[](const KeyType& key) const {
            return internals::checked_dataframe([&](CSVError& error) { return this->try_find(key, error); });
        }

        /**
         * Check if a key exists in the DataFrame.
         *
         * @throws std::runtime_error if the DataFrame was not created with a key column
         */
        bool contains(const KeyType& key) const {
            return internals::checked_dataframe([&](CSVError& error) { return this->try_contains(key, error); });
        }

        /**
         * Extract all values from a column with type conversion.
         * Accounts for edited values in the overlay.
         *
         * @tparam T Target type for conversion (default: std::string)
         * @throws std::out_of_range if column is not found
         */
        template<typename T = std::string>
        std::vector<T> column(const std::string& name) const {
            return internals::checked_dataframe([&](CSVError& error) {
                return this->template try_column<T>(name, error);
            });
        }
#endif

        /** Checked positional row access. Failed lookups return an unbound proxy. */
        row_type try_at(size_t index, CSVError& error) {
            if (!this->validate_row_index(index, error)) return {};
            return this->make_row_proxy(index);
        }
        row_type try_at(size_t index, CSVError& error) const {
            if (!this->validate_row_index(index, error)) return {};
            return this->make_const_row_proxy(index);
        }
        row_type try_find(const KeyType& key, CSVError& error) {
            const size_t index = this->try_position_of(key, error);
            return error ? row_type() : this->make_row_proxy(index);
        }
        row_type try_find(const KeyType& key, CSVError& error) const {
            const size_t index = this->try_position_of(key, error);
            return error ? row_type() : this->make_const_row_proxy(index);
        }
        bool try_contains(const KeyType& key, CSVError& error) const {
            error.clear();
            if (!this->require_keyed_frame(error)) return false;
            this->ensure_key_index();
            return this->key_index_->find(key) != this->key_index_->end();
        }
        column_type try_column_view(size_t index, CSVError& error) {
            if (!this->validate_column_index(index, error)) return {};
            return column_type(this, index);
        }
        column_type try_column_view(size_t index, CSVError& error) const {
            if (!this->validate_column_index(index, error)) return {};
            return column_type(this, index);
        }
        column_type try_column_view(const std::string& name, CSVError& error) {
            const size_t index = this->try_find_column(name, error);
            return error ? column_type() : column_type(this, index);
        }
        column_type try_column_view(const std::string& name, CSVError& error) const {
            const size_t index = this->try_find_column(name, error);
            return error ? column_type() : column_type(this, index);
        }
        template<typename T = std::string>
        std::vector<T> try_column(const std::string& name, CSVError& error) const {
            const auto view = this->try_column_view(name, error);
            return error ? std::vector<T>() : view.template try_to_vector<T>(error);
        }

        /** Apply a batch-oriented function to each column, potentially in parallel.
         *
         * The callback receives a lightweight column view plus a mutable per-column
         * state object from `states`.
         *
         * Callbacks may safely perform read-only access through the provided
         * column view and any explicit read-only references they already hold to
         * this batch-scoped DataFrame. Sparse-overlay cell edits through
         * `DataFrameRow` or `DataFrameCell` are synchronized at row granularity,
         * but structural mutations such as `erase()` are not thread-safe.
         *
         * @throws std::invalid_argument if `states.size() != n_cols()`
         */
#if CSV_EXCEPTIONS_ENABLED
        template<typename State, typename Fn>
        void column_parallel_apply(
            DataFrameExecutor& executor,
            std::vector<State>& states,
            Fn&& fn
        ) const {
            CSVError error;
            this->try_column_parallel_apply(executor, states, std::forward<Fn>(fn), error);
            internals::throw_dataframe_error(error);
        }
#endif

        template<typename State, typename Fn>
        bool try_column_parallel_apply(
            DataFrameExecutor& executor,
            std::vector<State>& states,
            Fn&& fn,
            CSVError& error
        ) const {
            error.clear();
            if (states.size() != this->n_cols()) {
                return internals::fail_static(error, CSVErrorCode::InvalidArgument, internals::ERROR_COLUMN_APPLY_STATE_COUNT);
            }

            executor.parallel_for(this->n_cols(), [this, &states, &fn](size_t column_index) {
                fn(column_type(this, column_index), states[column_index]);
            });
            return true;
        }

        /** Apply a batch-oriented function to a selected subset of columns, potentially in parallel.
         *
         * The callback receives a lightweight column view plus a mutable
         * per-selected-column state object from `states`.
         *
         * @throws std::invalid_argument if `states.size() != column_indices.size()`
         * @throws std::out_of_range if any column index is invalid
         */
#if CSV_EXCEPTIONS_ENABLED
        template<typename State, typename Fn>
        void column_parallel_apply(
            DataFrameExecutor& executor,
            const std::vector<size_t>& column_indices,
            std::vector<State>& states,
            Fn&& fn
        ) const {
            CSVError error;
            this->try_column_parallel_apply(executor, column_indices, states, std::forward<Fn>(fn), error);
            internals::throw_dataframe_error(error);
        }
#endif

        template<typename State, typename Fn>
        bool try_column_parallel_apply(
            DataFrameExecutor& executor,
            const std::vector<size_t>& column_indices,
            std::vector<State>& states,
            Fn&& fn,
            CSVError& error
        ) const {
            error.clear();
            if (states.size() != column_indices.size()) {
                return internals::fail_static(error, CSVErrorCode::InvalidArgument, internals::ERROR_COLUMN_APPLY_SUBSET_STATE_COUNT);
            }

            if (!this->validate_selected_columns(column_indices, error)) return false;

            executor.parallel_for(column_indices.size(), [this, &column_indices, &states, &fn](size_t selected_index) {
                const size_t column_index = column_indices[selected_index];
                fn(column_type(this, column_index), states[selected_index]);
            });
            return true;
        }

        /** Apply a read-only batch function to each column, potentially in parallel.
         *
         * This overload is for callers who do not need one explicit mutable
         * state object per column and prefer to manage any output storage
         * externally.
         */
#if CSV_EXCEPTIONS_ENABLED
        template<typename Fn>
        void column_parallel_apply(
            DataFrameExecutor& executor,
            Fn&& fn
        ) const {
            CSVError error;
            this->try_column_parallel_apply(executor, std::forward<Fn>(fn), error);
            internals::throw_dataframe_error(error);
        }
#endif

        template<typename Fn>
        bool try_column_parallel_apply(
            DataFrameExecutor& executor,
            Fn&& fn,
            CSVError& error
        ) const {
            error.clear();
            executor.parallel_for(this->n_cols(), [this, &fn](size_t column_index) {
                fn(column_type(this, column_index));
            });
            return true;
        }

        /** Apply a read-only batch function to a selected subset of columns, potentially in parallel.
         *
         * This overload is for callers who want to process only specific
         * columns and prefer to manage any output storage externally.
         *
         * @throws std::out_of_range if any column index is invalid
         */
#if CSV_EXCEPTIONS_ENABLED
        template<typename Fn>
        void column_parallel_apply(
            DataFrameExecutor& executor,
            const std::vector<size_t>& column_indices,
            Fn&& fn
        ) const {
            CSVError error;
            this->try_column_parallel_apply(executor, column_indices, std::forward<Fn>(fn), error);
            internals::throw_dataframe_error(error);
        }
#endif

        template<typename Fn>
        bool try_column_parallel_apply(
            DataFrameExecutor& executor,
            const std::vector<size_t>& column_indices,
            Fn&& fn,
            CSVError& error
        ) const {
            error.clear();
            if (!this->validate_selected_columns(column_indices, error)) return false;

            executor.parallel_for(column_indices.size(), [this, &column_indices, &fn](size_t selected_index) {
                fn(column_type(this, column_indices[selected_index]));
            });
            return true;
        }

        /**
         * Group row positions using an arbitrary grouping function.
         *
         * @tparam GroupFunc Callable that takes a DataFrameRow and returns a hashable key
         */
        template<
            typename GroupFunc,
            typename GroupKey = invoke_result_t<GroupFunc, DataFrameRow<KeyType>>,
            csv::enable_if_t<
                internals::is_hashable<GroupKey>::value &&
                internals::is_equality_comparable<GroupKey>::value,
                int
            > = 0
        >
        std::unordered_map<GroupKey, std::vector<size_t>> group_by(GroupFunc group_func) const {
            std::unordered_map<GroupKey, std::vector<size_t>> grouped;

            for (size_t i = 0; i < storage_.rows().size(); i++) {
                GroupKey group_key = group_func(this->make_const_row_proxy(i));
                grouped[group_key].push_back(i);
            }

            return grouped;
        }

        /**
         * Group row positions by the value of a column.
         *
         * @throws std::out_of_range if column is not found
         */
#if CSV_EXCEPTIONS_ENABLED
        std::unordered_map<std::string, std::vector<size_t>> group_by(const std::string& name) const {
            return internals::checked_dataframe([&](CSVError& error) { return this->try_group_by(name, error); });
        }
#endif

        /** Group visible string values, reporting lookup or short-row errors. */
        std::unordered_map<std::string, std::vector<size_t>> try_group_by(const std::string& name, CSVError& error) const {
            std::unordered_map<std::string, std::vector<size_t>> grouped;
            const size_t column = this->try_find_column(name, error);
            if (error) return grouped;
            for (size_t i = 0; i < this->size(); ++i) {
                const auto cell = this->try_make_cell(i, column, false, error);
                if (error) return {};
                grouped[std::string(cell.get_sv())].push_back(i);
            }
            return grouped;
        }

        /** Get iterator to the first row. */
        iterator begin() { return iterator(this, 0); }
        
        /** Get iterator past the last row. */
        iterator end() { return iterator(this, this->size()); }

        /** Get const iterator to the first row. */
        const_iterator begin() const { return const_iterator(this, 0); }

        /** Get const iterator past the last row. */
        const_iterator end() const { return const_iterator(this, this->size()); }

        /** Get const iterator to the first row (explicit). */
        const_iterator cbegin() const { return const_iterator(this, 0); }

        /** Get const iterator past the last row (explicit). */
        const_iterator cend() const { return const_iterator(this, this->size()); }

    private:
        /** Whether this DataFrame was created with a key. */
        bool is_keyed_ = false;
        
        internals::data_frame::DataFrameStorage storage_;

        /** Stored keys for keyed DataFrames only. Empty for unkeyed frames. */
        std::vector<KeyType> keys_;
        internals::data_frame::KeyStorage<KeyType> key_storage_;

        /** Column index used for keyed frames constructed from a named column. */
        int key_column_index_ = CSV_NOT_FOUND;

        /** Lazily-built index mapping keys to row positions (mutable for const methods). */
        mutable std::unique_ptr<std::unordered_map<KeyType, size_t>> key_index_;
        mutable internals::lazy_shared_ptr<internals::JsonConverter> json_converter_;
        std::shared_ptr<size_t> column_generation_{ new size_t(0) };

        /** Initialize an unkeyed DataFrame from a CSV reader. */
        bool init_unkeyed_from_reader(CSVReader& reader, CSVError& error) {
            error.clear();
            this->assert_fresh_storage(false);
            this->storage_.set_names(reader.col_names_ptr());
            std::vector<CSVRow> batch;
            while (reader.try_read_chunk(batch, dataframe_read_chunk_rows(), error)) {
                this->append_unkeyed_batch(batch);
            }
            return !error;
        }

        /** Initialize an unkeyed DataFrame from an existing row batch. */
        void init_unkeyed_from_rows(std::vector<CSVRow>& source_rows) {
            this->assert_fresh_storage(false);
            this->is_keyed_ = false;
            this->storage_.set_names(source_rows.empty()
                ? internals::ConstColNamesPtr(std::make_shared<internals::ColNames>())
                : source_rows.front().col_names_ptr());
            this->storage_.rows() = std::move(source_rows);
        }

        /** Initialize a keyed DataFrame from a CSV reader using column-based key extraction. */
        bool init_from_reader(CSVReader& reader, const DataFrameOptions& options, CSVError& error) {
            error.clear();
            this->assert_fresh_storage(false);
            this->is_keyed_ = true;
            this->storage_.set_names(reader.col_names_ptr());
            const std::string& name = options.get_key_column();
            if (name.empty())
                return internals::fail_static(error, CSVErrorCode::MissingKeyColumn, internals::ERROR_KEY_COLUMN_EMPTY);
            const int index = this->storage_.names()->index_of(name);
            if (index == CSV_NOT_FOUND)
                return internals::fail(error, CSVErrorCode::MissingKeyColumn, std::string(internals::ERROR_KEY_COLUMN_NOT_FOUND) + name);
            this->key_column_index_ = index;
            auto extract = [&options, &name](const CSVRow& row, KeyType& key, CSVError& failure) {
                CSVField field = row.try_field(name, failure);
                CSVConversionError conversion = CSVConversionError::None;
                if (!failure && field.try_get(key, conversion)) return true;
                if (!options.get_throw_on_missing_key()) {
                    failure.clear();
                    key = KeyType();
                    return true;
                }
                if (!failure) {
                    internals::fail_static(failure, CSVErrorCode::ConversionFailed, csv_conversion_error_message(conversion));
                }
                failure.set_context(std::string(internals::ERROR_KEY_COLUMN_VALUE) + std::string(failure.context));
                return false;
            };
            return this->build_from_key_function(reader, extract, options.get_duplicate_key_policy(), error);
        }

        template<typename KeyFunc>
        bool init_custom_from_reader(CSVReader& reader, KeyFunc& key_func, DuplicateKeyPolicy policy, CSVError& error) {
            this->storage_.set_names(reader.col_names_ptr());
            this->is_keyed_ = true;
            auto extract = [&key_func](const CSVRow& row, KeyType& key, CSVError&) {
                key = key_func(row);
                return true;
            };
            return this->build_from_key_function(reader, extract, policy, error);
        }

        /** Build keyed DataFrame using a custom key extraction function. */
        template<typename KeyFunc>
        bool build_from_key_function(
            CSVReader& reader, KeyFunc& key_func, DuplicateKeyPolicy policy, CSVError& error
        ) {
            error.clear();
            std::unordered_map<KeyType, size_t> key_to_pos;
            this->assert_fresh_storage(true);
            std::vector<CSVRow> batch;
            while (reader.try_read_chunk(batch, dataframe_read_chunk_rows(), error)) {
                if (!this->append_keyed_batch(batch, key_func, policy, key_to_pos, error)) return false;
            }
            return !error;
        }

        static size_t dataframe_read_chunk_rows() noexcept {
            return 50000;
        }

        template<typename Container>
        static void reserve_for_append(Container& container, size_t additional) {
            if (additional == 0) {
                return;
            }

            const size_t required = container.size() + additional;
            if (required <= container.capacity()) {
                return;
            }

            const size_t current = container.capacity();
            // Do not reserve exactly one batch ahead. DataFrame construction
            // appends fixed-size read_chunk() batches, so exact reserves would
            // force a reallocation on every batch for large inputs.
            size_t next = current == 0 ? additional : current * 2;
            if (next < required || next < current) {
                next = required;
            }

            container.reserve(next);
        }

        void append_unkeyed_batch(std::vector<CSVRow>& batch) {
            reserve_for_append(storage_.rows(), batch.size());

            for (auto& row : batch) {
                storage_.rows().push_back(std::move(row));
            }
        }

        template<typename KeyFunc>
        bool append_keyed_batch(
            std::vector<CSVRow>& batch, KeyFunc& key_func, DuplicateKeyPolicy policy,
            std::unordered_map<KeyType, size_t>& key_to_pos, CSVError& error
        ) {
            reserve_for_append(storage_.rows(), batch.size());
            reserve_for_append(keys_, batch.size());
            for (auto& row : batch) {
                KeyType key{};
                if (!key_func(row, key, error)) return false;
                auto existing = key_to_pos.find(key);
                if (existing != key_to_pos.end()) {
                    if (policy == DuplicateKeyPolicy::THROW)
                        return internals::fail_static(error, CSVErrorCode::DuplicateKey, internals::ERROR_DUPLICATE_KEY);
                    if (policy == DuplicateKeyPolicy::OVERWRITE)
                        storage_.rows()[existing->second] = std::move(row);
                    continue;
                }
                storage_.rows().push_back(std::move(row));
                keys_.push_back(key);
                key_to_pos[key] = storage_.rows().size() - 1;
            }
            return true;
        }

        /** Find the index of a column by name. Throws if the column is not found. */
        size_t try_find_column(const std::string& name, CSVError& error) const {
            error.clear();
            const int index = this->index_of(name);
            if (index == CSV_NOT_FOUND) {
                internals::fail(error, CSVErrorCode::ColumnNotFound, std::string(internals::ERROR_COLUMN_NOT_FOUND) + name);
                return 0;
            }
            return static_cast<size_t>(index);
        }

        bool validate_row_index(size_t index, CSVError& error) const {
            error.clear();
            return index < this->size() || internals::fail_static(error, CSVErrorCode::IndexOutOfBounds, "DataFrame row index out of range");
        }
        bool validate_column_index(size_t index, CSVError& error) const {
            error.clear();
            return index < this->n_cols() || internals::fail_static(error, CSVErrorCode::IndexOutOfBounds, internals::ERROR_COLUMN_INDEX_OUT_OF_RANGE);
        }
        DataFrameCell try_make_cell(size_t row_index, size_t column_index, bool mutable_access, CSVError& error) const {
            const auto binding = this->storage_.try_bind(row_index, column_index, error);
            if (error) return {};
            const auto* row = &this->storage_.rows()[row_index];
            return mutable_access
                ? DataFrameCell(row, binding.overlay, binding.physical_column, &this->storage_, true)
                : DataFrameCell(row, binding.overlay, binding.physical_column);
        }

        DataFrameCell make_cell(size_t row_index, size_t column_index, bool mutable_access) const {
            return this->make_cell(&this->storage_.rows()[row_index], row_index, column_index, mutable_access);
        }

        DataFrameCell make_cell(const CSVRow* row, size_t row_index, size_t column_index, bool mutable_access) const {
            const auto binding = this->storage_.bind(row_index, column_index);
            return mutable_access
                ? DataFrameCell(row, binding.overlay, binding.physical_column, &this->storage_, true)
                : DataFrameCell(row, binding.overlay, binding.physical_column);
        }

        csv::string_view cell_view(size_t row_index, size_t column_index) const {
            return this->storage_.view(row_index, column_index);
        }

        DataFrameRow<KeyType> make_row_proxy(size_t row_index) {
            const auto& row = storage_.rows()[row_index];
            return DataFrameRow<KeyType>(&row, this, row_index, static_cast<RowOverlay*>(nullptr), this->key_ptr_at(row_index));
        }

        DataFrameRow<KeyType> make_const_row_proxy(size_t row_index) const {
            const auto& row = storage_.rows()[row_index];
            return DataFrameRow<KeyType>(&row, this, row_index, static_cast<const RowOverlay*>(nullptr), this->key_ptr_at(row_index));
        }

        bool erase_column_at_index(size_t column_index, CSVError& error) {
            if (!this->storage_.erase_column(column_index, this->key_column_index_, error)) return false;
            this->invalidate_column_proxies();
            this->invalidate_json_converter();
            return true;
        }

        bool erase_at_index(size_t row_index) {
            if (row_index >= storage_.rows().size()) {
                return false;
            }

            this->storage_.erase_row(row_index);
            if (this->is_keyed_) {
                keys_.erase(keys_.begin() + row_index);
            }
            this->invalidate_key_index();
            return true;
        }

        bool validate_selected_columns(const std::vector<size_t>& column_indices, CSVError& error) const {
            error.clear();
            for (size_t index : column_indices) {
                if (index >= this->n_cols())
                    return internals::fail_static(error, CSVErrorCode::IndexOutOfBounds, internals::ERROR_COLUMN_APPLY_INVALID_INDEX);
            }
            return true;
        }

        /** Validate that this DataFrame was created with a key column. */
        bool require_keyed_frame(CSVError& error) const {
            if (!this->is_keyed_)
                return internals::fail_static(error, CSVErrorCode::UnkeyedFrame, internals::ERROR_UNKEYED_DATA_FRAME);
            return true;
        }

        /** Invalidate the lazy key index after structural changes. */
        void invalidate_key_index() {
            key_index_.reset();
        }

        /** Invalidate cached JSON column mapping after structural column changes. */
        void invalidate_json_converter() {
            json_converter_ = internals::lazy_shared_ptr<internals::JsonConverter>();
        }

        /** Invalidate outstanding column proxies after structural column changes. */
        void invalidate_column_proxies() {
            ++(*column_generation_);
        }

        /** Debug-only check that constructor helpers are starting from a pristine batch state. */
        void assert_fresh_storage(bool expected_is_keyed) const {
            CSV_DEBUG_ASSERT(this->storage_.rows().empty());
            CSV_DEBUG_ASSERT(this->keys_.empty());
            CSV_DEBUG_ASSERT(this->storage_.pristine());
            CSV_DEBUG_ASSERT(this->key_index_.get() == nullptr);
            CSV_DEBUG_ASSERT(this->json_converter_.get() == nullptr);
            CSV_DEBUG_ASSERT(this->is_keyed_ == expected_is_keyed);
        }

        /** Build the key index if it doesn't exist (lazy initialization). */
        void ensure_key_index() const {
            if (key_index_) return;

            key_index_ = std::unique_ptr<std::unordered_map<KeyType, size_t>>(
                new std::unordered_map<KeyType, size_t>()
            );

            for (size_t i = 0; i < storage_.rows().size(); i++) {
                (*key_index_)[keys_[i]] = i;
            }
        }

        /** Find the position of a key in the rows vector. */
        size_t try_position_of(const KeyType& key, CSVError& error) const {
            error.clear();
            if (!this->require_keyed_frame(error)) return 0;
            this->ensure_key_index();
            const auto found = this->key_index_->find(key);
            if (found == this->key_index_->end()) {
                internals::fail_static(error, CSVErrorCode::KeyNotFound, internals::ERROR_KEY_NOT_FOUND);
                return 0;
            }
            return found->second;
        }

        const KeyType* key_ptr_at(size_t row_index) const {
            return this->is_keyed_ ? &keys_[row_index] : nullptr;
        }
    };

#if defined(CSV_HAS_CXX20) && CSV_EXCEPTIONS_ENABLED
    static_assert(
        internals::csv_write_rows_input_range<DataFrame<>>,
        "DataFrame must remain compatible with csv::DelimWriter::write_rows()."
    );
#endif
}

#if CSV_ENABLE_THREADS
namespace csv {
    namespace internals {
        namespace parser {
        struct CallbackRecord {
            std::uint32_t start, length, first, width;
        };

        // One movable owner per slice, including a reconstructed seam.
        // Never store a pointer into the descriptor vectors while filling.
        struct CallbackBatch {
            using value_type = CallbackRecord;
            std::shared_ptr<void> owner;
            csv::string_view input;
            size_t base = 0;
            std::vector<CallbackRecord> rows;
            std::vector<CallbackSpan> fields;
            std::unique_ptr<char[]> decoded;
            size_t used = 0;
            size_t first = 0;
            size_t max_size() const { return rows.max_size(); }
            void reserve(size_t count) { rows.reserve(count); }
            void discard_first_record() { if (!rows.empty()) first = 1; }
        };

        struct CallbackQueue : ThreadSafeDeque<CallbackBatch> {
            CallbackQueue() : ThreadSafeDeque<CallbackBatch>(1) {}
            // Only the caller accesses the partially delivered batch.
            // Producers keep appending validated batches to the FIFO.
            CallbackBatch partial;
            bool has_rows() const { return partial.first < partial.rows.size() || !empty(); }

            CallbackBatch take() {
                if (partial.first >= partial.rows.size()) return pop_front();
                CallbackBatch batch;
                std::swap(batch, partial);
                return batch;
            }

            static bool next_offset(void* ptr, size_t& offset) {
                auto& queue = *static_cast<CallbackQueue*>(ptr);
                if (!queue.has_rows()) return false;
                const auto batch = queue.take();
                offset = batch.base + batch.rows[batch.first].start;
                return true;
            }
        };

        inline void csv_append_rows(CallbackQueue& queue, CallbackBatch&& batch) {
            if (batch.first < batch.rows.size()) queue.push_back(std::move(batch));
        }

        struct CallbackOutput {
            using Sink = CallbackBatch;
            Sink* batch = nullptr;
            const ParseFlagMap* flags = nullptr;
            const WhitespaceMap* trim = nullptr;

            void set_output(Sink& target) { batch = &target; }
            void release_chunk() noexcept { batch = nullptr; }
            static CSV_FORCE_INLINE size_t try_scalar(size_t, size_t) noexcept { return 0; }

            void begin_chunk(csv::string_view input, std::shared_ptr<void> owner, size_t base,
                const ParseFlagMap& map, const WhitespaceMap& whitespace, bool trimming,
                const ColNamesPtr& names) {
                batch->input = input;
                batch->owner = std::move(owner);
                batch->base = base;
                flags = &map;
                trim = trimming ? &whitespace : nullptr;
                const size_t width = names && names->size() ? names->size() : 8;
                const size_t cap = input.size() / (sizeof(CallbackSpan) / 2);
                batch->fields.reserve((std::min)(batch->rows.capacity(), cap / width) * width);
            }

            CSV_FORCE_INLINE void push_field(size_t row, size_t, size_t start, size_t length, bool doubled) {
                csv::string_view text(batch->input.data() + row + start, length);
                if (trim) text = get_trimmed(text, *trim);
                if (doubled) {
                    // Disjoint input spans bound the decoded bytes. Allocate
                    // only on the first escape and keep all views stable.
                    if (!batch->decoded) batch->decoded.reset(new char[batch->input.size()]);
                    char* out = batch->decoded.get() + batch->used;
                    const size_t n = compact_doubled_quotes(text, out, *flags);
                    // The budget guard leaves bit 31 for the decoded base.
                    batch->fields.push_back({0x80000000U | static_cast<std::uint32_t>(batch->used),
                        static_cast<std::uint32_t>(n)});
                    batch->used += n;
                }
                else {
                    const auto offset = text.empty() ? 0 : text.data() - batch->input.data();
                    batch->fields.push_back({static_cast<std::uint32_t>(offset),
                        static_cast<std::uint32_t>(text.size())});
                }
            }

            CSV_FORCE_INLINE void end_row(size_t start, size_t end, size_t width) {
                batch->rows.push_back({static_cast<std::uint32_t>(start),
                    static_cast<std::uint32_t>(end - start),
                    static_cast<std::uint32_t>(batch->fields.size() - width),
                    static_cast<std::uint32_t>(width)});
            }
        };

        inline speculative::ParallelCSVParseResult parse_callback_batches(
            const CSVSourceWindow& window, const ParseFlagMap& flags, const WhitespaceMap& ws,
            const std::shared_ptr<parallel::IndexedTaskPool>& pool,
            const std::vector<speculative::SpeculativeParseChunk>& chunks,
            const ColNamesPtr& names, CallbackQueue& queue) {
            using Scanner = CSVScanner<CallbackOutput>;
            if (!chunks.empty()) {
                speculative::ParallelChunkParser<Scanner, CallbackBatch, ColNamesPtr>
                    parser(flags, ws, pool, names);
                return parser.parse_chunks(chunks, queue, window.exhausted);
            }
            Scanner scanner(flags, ws, names);
            CallbackBatch batch;
            const auto parsed = scanner.parse_chunk(window.bytes, window.owner, batch,
                ParserChunkOptions({}, window.offset));
            if (window.exhausted) scanner.end_feed();
            csv_append_rows(queue, std::move(batch));
            speculative::ParallelCSVParseResult result;
            result.complete_prefix_length = window.exhausted ? window.bytes.size() : parsed.complete_prefix_length;
            result.ending_state = parsed.ending_state;
            return result;
        }
        }
    }
}
#endif

namespace csv {
    namespace internals {
        template<class T>
        struct is_row_callback_result : std::integral_constant<bool,
            std::is_same<T, void>::value || std::is_same<T, bool>::value ||
            std::is_same<T, CSVError>::value> {};

        template<class Callback>
        class RowVisitor {
            using Result = decltype(std::declval<Callback&>()(std::declval<CSVRowView&>()));
            using Unconditional = typename std::is_void<Result>::type;

        public:
            RowVisitor(CSVReader& reader, Callback& callback) : reader_(reader), callback_(callback) {}

            CSVError run() {
                static_assert(is_row_callback_result<Result>::value,
                    "CSVReader::for_each_row callback must return void, bool or CSVError");
                if (reader_.error_) return reader_.error_;
                // Lookahead or an earlier read may have filled the packed
                // queue. A saved callback queue already owns the next row.
                if (reader_.active_plan_ || !reader_.active_queue_) {
                    CSVRow row;
                    while (!done_ && reader_.read_buffered_row(row)) visit_packed(row);
                    if (done_ || reader_.error_) return reader_.error_;
                }
                auto& source = *reader_.parser;
                if (source.parse_worker_count() > 1) {
#if CSV_ENABLE_THREADS
                    // An extra field can follow a final delimiter. Keep local
                    // descriptor indices and offsets strictly below 2^31.
                    if (reader_._format.get_chunk_size() < (size_t(1) << 31)) visit_borrowed();
                    else
#endif
                    visit_batches();
                }
                else {
                    const parser::ParseDirectWindow parse = [this](csv::string_view bytes, size_t offset,
                        bool exhausted, const ParseFlagMap& flags, const WhitespaceMap& whitespace) {
                        CSVScanner<DirectOutput> scanner(flags, whitespace);
                        return scan(scanner, bytes, offset, exhausted, Unconditional{});
                    };
                    while (!done_ && !source.eof() && !source.error())
                        source.next_direct(parse, !Unconditional::value);
                    if (!done_ && source.error()) reader_.error_ = source.error();
                }
                return reader_.error_;
            }

        private:
#if CSV_ENABLE_THREADS
            struct Join {
                CSVReadScheduler& scheduler;
                ~Join() { scheduler.join(); }
            };

            // A single coordinator owns the source. At most one later window
            // may be in flight, and the caller joins it on every exit.
            void pipeline(parser::CallbackQueue& front, parser::CallbackQueue& back) {
                auto& source = *reader_.parser;
                auto& scheduler = reader_.read_scheduler_;
                Join join{scheduler};
                parser::CallbackQueue* active = &front;
                parser::CallbackQueue* spare = &back;
                // A stopped demand-driven scan may have left an exception
                // behind its last validated batch. Check before run clears it.
                scheduler.rethrow_exception_if_any();
                if (!reader_.source_can_read_more()) return;
                scheduler.run([this, active] { produce_borrowed(*active); });
                for (;;) {
                    scheduler.join();
                    auto failure = scheduler.take_exception();
                    const bool more = !failure && !source.error() && !source.eof();
                    if (more) scheduler.run([this, spare] { produce_borrowed(*spare); });
                    while (!done_ && !reader_.error_ && active->has_rows())
                        consume_borrowed(*active);
                    if (done_ || reader_.error_) return;
                    if (!more) {
#if CSV_EXCEPTIONS_ENABLED
                        if (failure) std::rethrow_exception(failure);
#endif
                        if (source.error()) reader_.error_ = source.error();
                        return;
                    }
                    std::swap(active, spare);
                }
            }

            void consume_borrowed(parser::CallbackQueue& queue) {
                auto batch = queue.take();
                const char* bases[] = {batch.input.data(), batch.decoded.get()};
                for (size_t i = batch.first; i < batch.rows.size(); ++i) {
                    const auto& row = batch.rows[i];
                    ++reader_.physical_record_;
                    if (!reader_.matches_nonempty_width(row.width) &&
                        !reader_.accept_width(row.width, batch.input.substr(row.start, row.length))) {
                        if (reader_.error_) break;
                        continue;
                    }
                    const auto* fields = row.width ? batch.fields.data() + row.first : nullptr;
                    invoke(CSVRowView(fields, bases, reader_.col_names.get(), row.width,
                        batch.base + row.start, row.length), Unconditional{});
                    IF_CONSTEXPR (!Unconditional::value) {
                        if (done_) {
                            if (i + 1 < batch.rows.size()) {
                                batch.first = i + 1;
                                queue.partial = std::move(batch);
                            }
                            break;
                        }
                    }
                }
            }

            void produce_borrowed(parser::CallbackQueue& queue) {
                const parser::ParseBoundWindow parse = [this, &queue](const parser::CSVSourceWindow& window,
                    const ParseFlagMap& flags, const WhitespaceMap& ws,
                    const std::shared_ptr<parallel::IndexedTaskPool>& pool,
                    const std::vector<speculative::SpeculativeParseChunk>& chunks) {
                    return parser::parse_callback_batches(window, flags, ws, pool, chunks, reader_.col_names, queue);
                };
                reader_.parser->next_callback_window(parse);
            }

            void visit_borrowed() {
                using Queue = parser::CallbackQueue;
                auto& saved = reader_.active_queue_;
                if (!saved) {
                    saved = std::make_shared<Queue>();
                    reader_.next_offset_ = Queue::next_offset;
                }
                auto& queue = *static_cast<Queue*>(saved.get());
                // A previous stoppable traversal joined its worker before
                // returning. Drain that window even if the driver is at EOF.
                while (queue.has_rows() && !done_ && !reader_.error_) consume_borrowed(queue);
                if (!done_ && !reader_.error_) {
                    if (Unconditional::value && reader_.parser->callback_prefetch_eligible()) {
                        Queue next;
                        pipeline(queue, next);
                    } else {
                        Join join{reader_.read_scheduler_};
                        const auto request = [this, &queue] { produce_borrowed(queue); };
                        while (!done_ && !reader_.error_ && reader_.ensure_queued_rows(queue, request))
                            consume_borrowed(queue);
                    }
                }
                if (reader_.error_ || !queue.has_rows()) saved.reset();
            }
#endif

            // Borrow packed records in place, after validation and seam repair.
            // Batch detachment happens before calling any user code.
            void visit_batches() {
                while (!done_ && reader_.check_for_rows()) {
                    reader_.drain_reader_batch(*reader_.records, (std::numeric_limits<size_t>::max)(),
                        [](size_t) {}, [this](const CSVRow& row) {
                            if (reader_.accept_ordinary_row(row)) visit_packed(row);
                            return !done_ && !reader_.error_;
                        });
                    // Release the borrowed records before the next detach.
                    // Replacing a populated batch under the queue lock would
                    // destroy all its shared references on the producer's path.
                    if (reader_.records->local().empty()) reader_.records->local().clear();
                }
            }

            CSV_FORCE_INLINE void visit_packed(const CSVRow& row) {
                invoke(CSVRowView(nullptr, &row, reader_.col_names.get(), row.size(),
                    row.byte_offset(), row.raw_length()), Unconditional{});
            }

            CSV_FORCE_INLINE void invoke(CSVRowView row, std::true_type) {
                ++reader_._n_rows;
                callback_(row);
            }
            CSV_FORCE_INLINE void invoke(CSVRowView row, std::false_type) {
                ++reader_._n_rows;
                handle(callback_(row));
            }

            void handle(bool more) { done_ = !more; }
            void handle(CSVError error) {
                if (error) {
                    reader_.error_ = std::move(error);
                    done_ = true;
                }
            }

            // The scanner writes directly to the array seen by the callback.
            // Wider records grow it once per capacity increase, across windows.
            void grow() {
                const size_t next = capacity_ * 2;
                std::unique_ptr<csv::string_view[]> larger(new csv::string_view[next]);
                std::copy_n(fields_, capacity_, larger.get());
                wide_ = std::move(larger);
                fields_ = wide_.get();
                capacity_ = next;
            }

            // Keep earlier fields stable when a later escape needs more room.
            // Disjoint raw fields in a record sum to at most the window size.
            csv::string_view decode(csv::string_view text, size_t window_size, const ParseFlagMap& flags) {
                char* out = scratch_;
                if (used_ + text.size() > sizeof(scratch_)) {
                    if (allocated_ < window_size) {
                        overflow_.reset(new char[window_size]);
                        allocated_ = window_size;
                    }
                    out = overflow_.get();
                }
                out += used_;
                const size_t length = compact_doubled_quotes(text, out, flags);
                used_ += length;
                return csv::string_view(out, length);
            }

            struct DirectOutput {
                using Sink = RowVisitor;
                Sink* sink = nullptr;
                csv::string_view bytes;
                size_t base = 0;
                const ParseFlagMap* flags = nullptr;
                const WhitespaceMap* trim = nullptr;

                void set_output(Sink& target) { sink = &target; }
                void begin_chunk(csv::string_view input, std::shared_ptr<void>, size_t offset,
                    const ParseFlagMap& map, const WhitespaceMap& whitespace, bool trimming, const ColNamesPtr&) {
                    bytes = input;
                    base = offset;
                    flags = &map;
                    trim = trimming ? &whitespace : nullptr;
                    sink->used_ = 0; // Discard any incomplete row on window retry.
                }
                static CSV_FORCE_INLINE size_t try_scalar(size_t, size_t) noexcept { return 0; }

                CSV_FORCE_INLINE void push_field(size_t row, size_t column, size_t start, size_t length, bool doubled) {
                    if (column == sink->capacity_) sink->grow();
                    csv::string_view value(bytes.data() + row + start, length);
                    if (trim) value = get_trimmed(value, *trim);
                    if (doubled) value = sink->decode(value, bytes.size(), *flags);
                    sink->fields_[column] = value;
                }

                CSV_FORCE_INLINE void end_row(size_t start, size_t end, size_t width) {
                    sink->used_ = 0;
                    auto& reader = sink->reader_;
                    if (sink->done_) return;
                    ++reader.physical_record_;
                    if (!reader.matches_nonempty_width(width) &&
                        !reader.accept_width(width, bytes.substr(start, end - start))) {
                        sink->done_ = static_cast<bool>(reader.error_);
                        return;
                    }
                    sink->invoke(CSVRowView(sink->fields_, nullptr, reader.col_names.get(),
                        width, base + start, end - start), Unconditional{});
                }
            };

            ParserChunkResult scan(CSVScanner<DirectOutput>& scanner, csv::string_view bytes,
                size_t offset, bool exhausted, std::true_type) {
                auto result = scanner.parse_chunk(bytes, {}, *this, offset);
                if (exhausted) {
                    scanner.end_feed();
                    result.complete_prefix_length = bytes.size();
                }
                return result;
            }

            // A stoppable callback must be able to finish at a row boundary
            // even when compiler exceptions are disabled.
            ParserChunkResult scan(CSVScanner<DirectOutput>& scanner, csv::string_view bytes,
                size_t offset, bool exhausted, std::false_type) {
                auto result = scanner.parse_prefix(bytes, {}, *this, ParserChunkOptions({}, offset), 1, exhausted);
                while (!done_ && result.complete_prefix_length && result.complete_prefix_length < bytes.size()) {
                    const auto next = scanner.resume_prefix(*this, exhausted);
                    result.ending_state = next.ending_state;
                    if (!next.complete_prefix_length) break;
                    result.complete_prefix_length += next.complete_prefix_length;
                }
                // A stop in the final window still leaves unread records.
                if (exhausted && !done_) result.complete_prefix_length = bytes.size();
                return result;
            }

            CSVReader& reader_;
            Callback& callback_;
            bool done_ = false;
            csv::string_view local_[16];
            csv::string_view* fields_ = local_;
            size_t capacity_ = 16;
            std::unique_ptr<csv::string_view[]> wide_;
            char scratch_[512];
            size_t used_ = 0;
            size_t allocated_ = 0;
            std::unique_ptr<char[]> overflow_;
        };
    }

    template<class Callback>
    CSVError CSVReader::for_each_row(Callback&& callback) {
        CSV_TRY {
            return internals::RowVisitor<Callback>(*this, callback).run();
        }
        CSV_CATCH((...), {
            internals::fail_static(error_, CSVErrorCode::ReadFailed, "Row traversal interrupted by exception.");
            throw;
        })
    }
}

namespace csv {
    namespace internals {
        /**
         * streambuf adapter over csv::string_view with no data copy.
         *
         * The underlying memory must remain valid and immutable for the entire
         * lifetime of this stream object.
         */
        class StringViewStreamBuf : public std::streambuf {
        public:
            explicit StringViewStreamBuf(csv::string_view view) {
                char* begin = const_cast<char*>(view.data());
                char* end = begin + view.size();
                this->setg(begin, begin, end);
            }

        protected:
            std::streamsize xsgetn(char* s, std::streamsize count) override {
                const std::streamsize avail = this->egptr() - this->gptr();
                const std::streamsize n = std::min(avail, count);
                if (n > 0) {
                    std::memcpy(s, this->gptr(), static_cast<size_t>(n));
                    this->gbump(static_cast<int>(n));
                }
                return n;
            }

            pos_type seekoff(off_type off, std::ios_base::seekdir dir,
                std::ios_base::openmode which = std::ios_base::in) override {
                if (!(which & std::ios_base::in)) {
                    return pos_type(off_type(-1));
                }

                const auto begin = this->eback();
                const auto curr = this->gptr();
                const auto end = this->egptr();

                off_type base = 0;
                if (dir == std::ios_base::beg) {
                    base = 0;
                }
                else if (dir == std::ios_base::cur) {
                    base = static_cast<off_type>(curr - begin);
                }
                else if (dir == std::ios_base::end) {
                    base = static_cast<off_type>(end - begin);
                }
                else {
                    return pos_type(off_type(-1));
                }

                const off_type next = base + off;
                const off_type size = static_cast<off_type>(end - begin);
                if (next < 0 || next > size) {
                    return pos_type(off_type(-1));
                }

                this->setg(begin, begin + next, end);
                return pos_type(next);
            }

            pos_type seekpos(pos_type pos,
                std::ios_base::openmode which = std::ios_base::in) override {
                return this->seekoff(off_type(pos), std::ios_base::beg, which);
            }
        };

        /**
         * Lightweight istream over csv::string_view with zero copy.
         *
         * WARNING: The caller is responsible for ensuring the backing memory
         * outlives this stream and any CSVReader parsing it.
         */
        class StringViewStream : public std::istream {
        public:
            explicit StringViewStream(csv::string_view view)
                : std::istream(nullptr), _buf(view) {
                this->rdbuf(&_buf);
            }

            StringViewStream(const StringViewStream&) = delete;
            StringViewStream(StringViewStream&&) = delete;
            StringViewStream& operator=(const StringViewStream&) = delete;
            StringViewStream& operator=(StringViewStream&&) = delete;

        private:
            StringViewStreamBuf _buf;
        };
    }
}

namespace csv {
    /** Returned by the file inspection utilities. */
    struct CSVFileInfo {
        std::string filename;               /**< Filename */
        std::vector<std::string> col_names; /**< CSV column names */
        char delim;                         /**< Delimiting character */
        size_t n_rows;                      /**< Number of rows in a file */
        size_t n_cols;                      /**< Number of columns in a CSV */
        size_t parse_worker_count;          /**< Number of parser worker threads used */
        internals::SpeculativeParseDiagnostics speculative_diagnostics;
    };

    /** @name Shorthand Parsing Functions
     *  @brief Convenience functions for parsing small strings
     */
     ///@{

    /** Parse CSV from a string view, copying the input into an owned buffer.
     *
     *  Safe for any string_view regardless of the caller's ownership of the
     *  underlying memory.
     *
     *  @par Example
     *  @snippet tests/test_read_csv.cpp Parse Example
     */
    inline std::unique_ptr<CSVReader> try_parse(
        csv::string_view in, CSVError& error, const CSVFormat& format = CSVFormat::guess_csv()
    ) {
        std::unique_ptr<std::istream> stream(new std::stringstream(std::string(in)));
        return CSVReader::try_open(std::move(stream), error, format);
    }

#if CSV_EXCEPTIONS_ENABLED
    // Check both parse results directly. MSVC can reject forced inlining
    // of checked_call for these stream factories with warning C4714.
    inline CSVReader parse(csv::string_view in, const CSVFormat& format = CSVFormat::guess_csv()) {
        CSVError error;
        auto reader = try_parse(in, error, format);
        internals::throw_error(error);
        return std::move(*reader);
    }
#endif

    /** Parse CSV from an in-memory view with zero copy.
     *
     *  WARNING: Non-owning path. The caller must ensure `in`'s backing memory
     *  remains valid and immutable while the reader may request additional rows
     *  from the source stream.
     *
     *  Rows already obtained from the reader remain valid, but unread rows
     *  still depend on the source view staying alive.
     */
    inline std::unique_ptr<CSVReader> try_parse_unsafe(
        csv::string_view in, CSVError& error, const CSVFormat& format = CSVFormat::guess_csv()
    ) {
        std::unique_ptr<std::istream> stream(new internals::StringViewStream(in));
        return CSVReader::try_open(std::move(stream), error, format);
    }

#if CSV_EXCEPTIONS_ENABLED
    inline CSVReader parse_unsafe(csv::string_view in, const CSVFormat& format = CSVFormat::guess_csv()) {
        CSVError error;
        auto reader = try_parse_unsafe(in, error, format);
        internals::throw_error(error);
        return std::move(*reader);
    }

    /** Parses a CSV string with no headers. */
    inline CSVReader parse_no_header(csv::string_view in) {
        CSVFormat format;
        format.header_row(-1);
        return parse(in, format);
    }

    /** Parse a CSV string and build a vector of `Record` in one call.
     *
     *  The counterpart to parse() for typed reads: it parses `in` and drains the
     *  reader into `Record` values. `Record` may be mapped by a
     *  csv::record_traits specialization, by reflection (with optional
     *  [[=csv::Rename]] / [[=csv::Transient]] / [[=csv::Reflectable]]
     *  annotations), or by a `static Record from_csv_row(const CSVRow&)` factory.
     *
     *  @par Example
     *  @code
     *  struct Trade { std::string symbol; int quantity; };
     *  auto trades = csv::deserialize<Trade>("symbol,quantity\nGLD,12\n");
     *  @endcode
     */
    template<class Record>
    inline std::vector<Record> deserialize(
        csv::string_view in, const CSVFormat& format = CSVFormat::guess_csv()
    ) {
        CSVReader reader = parse(in, format);
        return static_cast<std::vector<Record>>(reader);
    }

    /** Parse a RFC 4180 CSV string.
     *
     *  String literals have static storage duration, so the zero-copy path is
     *  safe here.
     *
     *  @par Example
     *  @snippet tests/test_read_csv.cpp Escaped Comma
     */
    inline CSVReader operator ""_csv(const char* in, size_t n) {
        return parse_unsafe(csv::string_view(in, n));
    }

    /** A shorthand for csv::parse_no_header().
     *
     *  String literals have static storage duration, so the zero-copy path is
     *  safe here.
     */
    inline CSVReader operator ""_csv_no_header(const char* in, size_t n) {
        CSVFormat format;
        format.header_row(-1);
        return parse_unsafe(csv::string_view(in, n), format);
    }
#endif
    ///@}

    /** @name Utility Functions */
    ///@{
    /** Infer SQL-friendly column data types from an existing CSVReader.
     *
     *  This consumes rows from `reader` using the chunked ETL path and returns
     *  one inferred `DataType` per column name.
     */
    std::unordered_map<std::string, DataType> try_csv_data_types(CSVReader& reader, CSVError& error);

    /** Infer types from a filename, borrowed stream, or owned stream, reporting I/O errors. */
    template<typename Source>
    inline auto try_csv_data_types(
        Source&& source, CSVError& error, const CSVFormat& format = CSVFormat::guess_csv()
    ) -> decltype(CSVReader::try_open(std::forward<Source>(source), error, format),
        std::unordered_map<std::string, DataType>()) {
        auto reader = CSVReader::try_open(std::forward<Source>(source), error, format);
        return reader ? try_csv_data_types(*reader, error) : std::unordered_map<std::string, DataType>();
    }

#if CSV_EXCEPTIONS_ENABLED
    inline std::unordered_map<std::string, DataType> csv_data_types(CSVReader& reader) {
        return internals::checked_dataframe([&](CSVError& error) { return try_csv_data_types(reader, error); });
    }

    /** Infer SQL-friendly column data types from any CSVReader constructor input.
     *
     *  This convenience overload forwards its arguments directly to
     *  `CSVReader`, so it supports filenames, `std::istream` sources, owned
     *  streams, and custom `CSVFormat` combinations without additional wrapper
     *  code.
     *
     *  @par Example
     *  @code
     *  std::istringstream input("name,age\nAlice,30\nBob,41\n");
     *  CSVFormat format;
     *  format.delimiter(',').header_row(0);
     *
     *  auto dtypes = csv::csv_data_types(input, format);
     *  @endcode
     */
    template<
        typename... ReaderArgs,
        csv::enable_if_t<std::is_constructible<CSVReader, ReaderArgs...>::value, int> = 0
    >
    inline std::unordered_map<std::string, DataType> csv_data_types(ReaderArgs&&... reader_args) {
        CSVReader reader(std::forward<ReaderArgs>(reader_args)...);
        return csv_data_types(reader);
    }
#endif

    namespace internals {
        // Shared batch traversal lets callers inspect joined task errors before
        // consuming another batch, including when the source never reaches EOF.
        template<typename Fn>
        inline bool try_for_each_csv_chunk(
            CSVReader& reader, Fn&& fn, CSVError& error, size_t chunk_size) {
            error.clear();
            if (chunk_size == 0)
                return fail_static(error, CSVErrorCode::InvalidArgument, ERROR_CHUNK_PARALLEL_APPLY_ZERO);
            std::vector<CSVRow> rows;
            while (reader.try_read_chunk(rows, chunk_size, error)) {
                DataFrame<> batch(std::move(rows));
                if (!fn(batch, error)) return false;
            }
            return !error;
        }
    }

    /** Apply a per-column batch function over a CSVReader using a reusable executor.
     *
     *  Reads the source in chunks, promotes each chunk into a temporary DataFrame,
     *  and applies `fn(column, states[column.index()])`.
     *
     *  Callbacks may treat each batch DataFrame as read-mostly, and sparse
     *  overlay cell edits are synchronized at row granularity. If you need more
     *  involved batch orchestration, use `CSVReader::read_chunk()` and construct
     *  a batch-scoped `DataFrame` yourself.
     *
     *  @throws std::invalid_argument if `chunk_size == 0`
     */
    template<typename State, typename Fn>
    inline bool try_chunk_parallel_apply(
        CSVReader& reader,
        DataFrameExecutor& executor,
        std::vector<State>& states,
        Fn&& fn,
        CSVError& error,
        size_t chunk_size = 50000
    ) {
        return internals::try_for_each_csv_chunk(reader,
            [&executor, &states, &fn](DataFrame<>& batch, CSVError& failure) {
                return batch.try_column_parallel_apply(executor, states, std::forward<Fn>(fn), failure);
            }, error, chunk_size);
    }

#if CSV_EXCEPTIONS_ENABLED
    template<typename State, typename Fn>
    inline void chunk_parallel_apply(
        CSVReader& reader,
        DataFrameExecutor& executor,
        std::vector<State>& states,
        Fn&& fn,
        size_t chunk_size = 50000
    ) {
        CSVError error;
        try_chunk_parallel_apply(reader, executor, states, std::forward<Fn>(fn), error, chunk_size);
        internals::throw_dataframe_error(error);
    }
#endif

    /** Apply a per-column batch function over a CSVReader with a temporary executor.
     *
     *  This is the convenience overload for the common case where callers do not
     *  need to reuse worker threads across multiple reader pipelines.
     */
    template<typename State, typename Fn>
    inline bool try_chunk_parallel_apply(
        CSVReader& reader,
        std::vector<State>& states,
        Fn&& fn,
        CSVError& error,
        size_t chunk_size = 50000
    ) {
        DataFrameExecutor executor;
        return try_chunk_parallel_apply(reader, executor, states, std::forward<Fn>(fn), error, chunk_size);
    }

#if CSV_EXCEPTIONS_ENABLED
    template<typename State, typename Fn>
    inline void chunk_parallel_apply(
        CSVReader& reader,
        std::vector<State>& states,
        Fn&& fn,
        size_t chunk_size = 50000
    ) {
        CSVError error;
        try_chunk_parallel_apply(reader, states, std::forward<Fn>(fn), error, chunk_size);
        internals::throw_dataframe_error(error);
    }
#endif

    /** Get basic information about a CSV file
     *  @include programs/csv_info.cpp
     */
    inline CSVFileInfo try_get_file_info(const std::string& filename, CSVError& error) {
        auto reader = CSVReader::try_open(filename, error);
        if (!reader) return {};

        CSVFormat format = reader->get_format();
        const char delimiter = internals::resolved_delimiter(format);

        std::vector<CSVRow> rows;
        while (reader->try_read_chunk(rows, 50000, error)) {}
        if (error) return {};

        return {
            filename,
            reader->get_col_names(),
            delimiter,
            reader->n_rows(),
            reader->get_col_names().size(),
            reader->parse_worker_count(),
            reader->speculative_diagnostics()
        };
    }

#if CSV_EXCEPTIONS_ENABLED
    inline CSVFileInfo get_file_info(const std::string& filename) {
        return internals::checked_call([&](CSVError& error) { return try_get_file_info(filename, error); });
    }
#endif

    /** Get the column names of a CSV file using just the first 500KB. */
    inline std::vector<std::string> try_get_col_names(
        csv::string_view filename, CSVError& error,
        const CSVFormat& format = CSVFormat::guess_csv()
    ) {
        auto head = internals::parser::get_csv_head(filename, error);
        if (error) return {};
        auto reader = try_parse_unsafe(head, error, format);
        return reader ? reader->get_col_names() : std::vector<std::string>();
    }

    /** Find a column position, returning CSV_NOT_FOUND for an absent name or on failure.
     *  An absent name is not an error; inspect error to distinguish an I/O failure.
     */
    inline long long try_get_col_pos(
        csv::string_view filename, csv::string_view col_name, CSVError& error,
        const CSVFormat& format = CSVFormat::guess_csv()
    ) {
        auto col_names = try_get_col_names(filename, error, format);
        if (error) return CSV_NOT_FOUND;
        const auto position = std::find(col_names.begin(), col_names.end(), col_name);
        return position == col_names.end() ? CSV_NOT_FOUND
            : static_cast<long long>(std::distance(col_names.begin(), position));
    }

#if CSV_EXCEPTIONS_ENABLED
    /** Get the column names of a CSV file using just the first 500KB. */
    inline std::vector<std::string> get_col_names(
        csv::string_view filename,
        const CSVFormat& format = CSVFormat::guess_csv()
    ) {
        return internals::checked_call([&](CSVError& error) {
            return try_get_col_names(filename, error, format);
        });
    }

    /** Find the position of a column in a CSV file or CSV_NOT_FOUND otherwise. */
    inline long long get_col_pos(
        csv::string_view filename, csv::string_view col_name,
        const CSVFormat& format = CSVFormat::guess_csv()
    ) {
        return internals::checked_call([&](CSVError& error) {
            return try_get_col_pos(filename, col_name, error, format);
        });
    }
#endif
    ///@}
}

namespace csv {
    namespace internals {
        
#if CSV_EXCEPTIONS_ENABLED
        
#endif
    }
}

namespace csv {
    namespace internals {
        inline char resolved_delimiter(const CSVFormat& format) noexcept {
            CSV_DEBUG_ASSERT(format.possible_delimiters.size() == 1);
            return format.possible_delimiters.front();
        }
    }

#if CSV_EXCEPTIONS_ENABLED
    
    inline char CSVFormat::get_delim() const {
        char value = 0;
        internals::checked_call([&](CSVError& error) { return this->try_get_delim(value, error); });
        return value;
    }
#endif

#if CSV_EXCEPTIONS_ENABLED
    
#endif

}

namespace csv {
    
#ifdef _MSC_VER
#pragma region Reading helpers
#endif
    
#ifdef _MSC_VER
#pragma endregion Reading helpers
#endif

#ifdef _MSC_VER
#pragma region Format and header helpers
#endif
    
    /** Install the active column names for this reader. */
    
#ifdef _MSC_VER
#pragma endregion Format and header helpers
#endif

#ifdef _MSC_VER
#pragma region Reading helpers
#endif
    
    inline void CSVReader::finish_special_read() {
#if CSV_ENABLE_THREADS
        if (active_queue_) {
            read_scheduler_.join();
            if (!error_) {
                size_t offset = 0;
                if (next_offset_(active_queue_.get(), offset)) {
                    // Unread records still have their original bytes in the resident window.
                    parser->resume_at_record(offset);
                    read_scheduler_.clear_exception();
                }
                read_scheduler_.rethrow_exception_if_any();
            }
            active_queue_.reset();
        }
#endif
        active_plan_.reset();
    }

#ifdef _MSC_VER
#pragma endregion Reading helpers
#endif

#ifdef _MSC_VER
#pragma region Worker reading methods
#endif

#if CSV_EXCEPTIONS_ENABLED
    
#endif
#ifdef _MSC_VER
#pragma endregion Worker reading methods
#endif
}

namespace csv {
#if CSV_EXCEPTIONS_ENABLED
    
    CSV_CONST inline CSVReader::iterator CSVReader::end() const noexcept {
        return {};
    }
#endif
}

namespace csv {
    namespace internals {
        
    }

#if CSV_EXCEPTIONS_ENABLED
    
#endif
    namespace internals {
        inline bool check_field_index(size_t index, size_t width, CSVError& error) {
            error.clear();
            return index < width || fail_static(error, CSVErrorCode::IndexOutOfBounds, CSV_ERROR_INDEX_OUT_OF_BOUNDS);
        }

        inline int checked_column_index(const ColNames* names, csv::string_view name, CSVError& error) {
            const int index = names ? names->index_of(name) : CSV_NOT_FOUND;
            if (index == CSV_NOT_FOUND)
                fail(error, CSVErrorCode::ColumnNotFound, make_prefixed_message(ERROR_COLUMN_NOT_FOUND, name));
            return index;
        }
    }

    inline CSVField CSVRow::try_field(size_t index, CSVError& error) const {
        return internals::check_field_index(index, size(), error)
            ? make_field(index) : CSVField(csv::string_view());
    }

    inline CSVField CSVRow::try_field(csv::string_view name, CSVError& error) const {
        const int index = internals::checked_column_index(data ? data->col_names.get() : nullptr, name, error);
        return index == CSV_NOT_FOUND ? CSVField(csv::string_view()) : try_field(static_cast<size_t>(index), error);
    }

    inline csv::string_view CSVRowView::try_field(size_t index, CSVError& error) const {
        return internals::check_field_index(index, size(), error) ? (*this)[index] : csv::string_view();
    }

    inline csv::string_view CSVRowView::try_field(csv::string_view name, CSVError& error) const {
        const int index = internals::checked_column_index(names_, name, error);
        return index == CSV_NOT_FOUND ? csv::string_view() : try_field(static_cast<size_t>(index), error);
    }

#if CSV_EXCEPTIONS_ENABLED
    
#endif

    inline bool CSVField::try_parse_decimal(long double& dVal, const char decimalSymbol) {
        // If field has already been parsed to empty, no need to do it aagin:
        if (this->value_.type == DataType::CSV_NULL)
                    return false;

        if (this->value_.type == DataType::UNKNOWN)
            this->get_value();

        if (this->value_.type == DataType::CSV_NULL)
            return false;

        if (this->value_.type == DataType::CSV_STRING || this->value_.type == DataType::CSV_DOUBLE) {
            double parsed_value = 0;
            if (!classify_scalar::parse_float(this->sv.data(), this->sv.data() + this->sv.size(), parsed_value, decimalSymbol)) {
                if (this->value_.type == DataType::CSV_DOUBLE)
                    this->value_.type = DataType::CSV_STRING;
                return false;
            }

            this->value_.floating = parsed_value;
            this->value_.type = DataType::CSV_DOUBLE;
        }

        // Integral types are not affected by decimalSymbol and need not be parsed again

        // Either we already had an integral type before, or we we just got any numeric type now.
        if (this->value_.type >= DataType::CSV_INT8 && this->value_.type <= DataType::CSV_DOUBLE) {
            dVal = this->numeric_value_as_long_double();
            return true;
        }

        // CSV_NULL or CSV_STRING, not numeric
        return false;
    }

    inline bool CSVField::try_parse_timestamp(std::uint64_t& out) const noexcept {
        if (this->value_.type == DataType::UNKNOWN)
            this->get_value();

        if (this->value_.type == DataType::CSV_TIMESTAMP) {
            out = this->value_.timestamp;
            return true;
        }

        if (this->stores_integral() && this->value_.integer >= 0) {
            out = static_cast<std::uint64_t>(this->value_.integer);
            return true;
        }

        return false;
    }

#ifdef _MSC_VER
#pragma region CSVRow Iterator
#endif
    
    CSV_NON_NULL(2)
    inline CSVRow::iterator::iterator(const CSVRow* row, difference_type index) noexcept
        : data_(row->data), data_start_(row->data_start),
          fields_start_(row->fields_start), row_length_(row->row_length), index_(index) {}

#ifdef _MSC_VER
#pragma endregion CSVRow Iterator
#endif
}

namespace csv {
#if CSV_EXCEPTIONS_ENABLED
    
#endif

    inline std::unordered_map<std::string, DataType> try_csv_data_types(CSVReader& reader, CSVError& error) {
        error.clear();
        std::unordered_map<std::string, DataType> csv_dtypes;
        const auto col_names = reader.get_col_names();
        std::vector<std::unordered_map<DataType, size_t>> type_counts(col_names.size());
        constexpr size_t TYPE_CHUNK_SIZE = 5000;

        // A task owns one column's count map and error slot. Collect errors only
        // after the executor joins, rather than racing on the caller's error.
        std::vector<CSVError> column_errors(col_names.size());
        auto count_column = [&column_errors](DataFrame<>::column_type column,
            std::unordered_map<DataType, size_t>& counts) {
            CSVError& column_error = column_errors[column.index()];
            for (size_t row_index = 0; row_index < column.size(); ++row_index) {
                const auto value = column.try_get_sv(row_index, column_error);
                if (column_error) return;
                counts[internals::data_type(value)]++;
            }
        };
        DataFrameExecutor executor;
        if (!internals::try_for_each_csv_chunk(reader,
            [&executor, &type_counts, &column_errors, &count_column](DataFrame<>& batch, CSVError& failure) {
                if (!batch.try_column_parallel_apply(executor, type_counts, count_column, failure)) return false;
                for (const auto& column_error : column_errors) {
                    if (column_error) {
                        failure = column_error;
                        return false;
                    }
                }
                return true;
            }, error, TYPE_CHUNK_SIZE)) return {};

        for (size_t i = 0; i < col_names.size(); i++) {
            auto& col = type_counts[i];
            auto& col_name = col_names[i];

            if (col[DataType::CSV_STRING])
                csv_dtypes[col_name] = DataType::CSV_STRING;
            else if (col[DataType::CSV_INT64])
                csv_dtypes[col_name] = DataType::CSV_INT64;
            else if (col[DataType::CSV_INT32])
                csv_dtypes[col_name] = DataType::CSV_INT32;
            else if (col[DataType::CSV_INT16])
                csv_dtypes[col_name] = DataType::CSV_INT16;
            else if (col[DataType::CSV_INT8])
                csv_dtypes[col_name] = DataType::CSV_INT8;
            else if (col[DataType::CSV_BOOL])
                csv_dtypes[col_name] = DataType::CSV_BOOL;
            else if (col[DataType::CSV_TIMESTAMP])
                csv_dtypes[col_name] = DataType::CSV_TIMESTAMP;
            else if (col[DataType::CSV_NULL])
                csv_dtypes[col_name] = DataType::CSV_NULL;
            else
                csv_dtypes[col_name] = DataType::CSV_DOUBLE;
        }

        return csv_dtypes;
    }
}

namespace csv {
    namespace internals {
        namespace parser {
#if defined(__EMSCRIPTEN__)
        // Opens the file and delegates to the template overload to avoid duplicating the read/resize logic.
        
#endif

#if !defined(__EMSCRIPTEN__)
        
#endif

        }

        namespace parser {

#ifdef _MSC_VER
#pragma region CSVParserDriverBase
#endif

        inline void CSVParserDriverBase::next(size_t bytes) {
            read_window(bytes, [&](const CSVSourceWindow& window, size_t budget) {
                return parse_orchestrator_->parse_window(window, budget, error_);
            }, false);
        }

        template<class Parse>
        bool CSVParserDriverBase::read_window(size_t bytes, const Parse& parse, bool retain_completed) {
            const size_t budget = format.format.get_chunk_size();
            // Increase a repeated short request to leave room for the unfinished record.
            if (refill_window_ && bytes < budget && window_.bytes.size() >= bytes) bytes = budget;
            while (!eof_ && !error_) {
                const bool retained = !refill_window_;
                if (!prepare_window(bytes)) return false;
                const bool short_window = retained || window_.staged_budget != 0;
                const auto result = parse(window_, bytes);
                if (error_) return false;
                const bool produced = result.completed_row();
                consume_window(result.complete_prefix_length, !produced || !retain_completed);
                if (produced) return true;
                if (!short_window && bytes < budget && result.complete_prefix_length == 0) return false;
                if (!retry_incomplete_window(bytes, short_window, result.complete_prefix_length)) return false;
            }
            return false;
        }

#if CSV_ENABLE_THREADS
        
#endif

#if CSV_ENABLE_THREADS
        
#endif

#ifdef _MSC_VER
#pragma endregion
#endif
        }
    }
}

namespace csv {
    namespace internals {
        namespace parser {
        
        }
    }
}

#if !defined(__EMSCRIPTEN__)
namespace csv {
    namespace internals {
        namespace parser {
        
        inline CSVSourceWindow MmapParser::load_window(CSVSourceWindow& remainder, size_t budget) {
            // Remap from the complete-prefix boundary so fields spanning
            // windows are kept intact (issue #280). Bound views may still retain the old mapping.
            remainder.bytes = {};
            remainder.owner.reset();
            return map_window(remainder.offset, budget, error_);
        }

        }
    }
}
#endif

#endif
