#
# $Id$
#
# See ./INSTALL for more info
#

#
# Release numbering: even numbered dot releases are official ones, and
# odd numbers are development ones.  The svn version of this file will
# only (ONLY!) ever (EVER!) contain odd numbers, so I'll always know if
# a particular user has the dist or svn release.
#

AC_PREREQ([2.69])
AC_INIT([libxo],[2.3.0],[phil@juniper.net])
AM_INIT_AUTOMAKE([-Wall -Werror foreign -Wno-portability])

# Support silent build rules.  Requires at least automake-1.11.
# Disable with "configure --disable-silent-rules" or "make V=1"
m4_ifdef([AM_SILENT_RULES], [AM_SILENT_RULES([yes])])

AC_PROG_CC
AC_PROG_INSTALL
AC_CONFIG_MACRO_DIR([m4])
AC_PROG_LN_S

# Must be after AC_PROG_AR
LT_INIT([dlopen shared])

AC_PATH_PROG(BASENAME, basename, /usr/bin/basename)
dnl Not AC_PATH_PROG(BASH, ...): when configure runs under bash, BASH
dnl is already set (to the running shell, e.g. /bin/sh on macOS), so
dnl the search is skipped and the wrong path is used.
AC_PATH_PROG(BASH_PATH, bash, /bin/bash)
AC_SUBST([BASH], [$BASH_PATH])
AC_PATH_PROG(CAT, cat, /bin/cat)
AC_PATH_PROG(CHMOD, chmod, /bin/chmod)
AC_PATH_PROG(CP, cp, /bin/cp)
AC_PATH_PROG(DIFF, diff, /usr/bin/diff)
AC_PATH_PROG(MKDIR, mkdir, /bin/mkdir)
AC_PATH_PROG(MV, mv, /bin/mv)
AC_PATH_PROG(RM, rm, /bin/rm)
AC_PATH_PROG(SED, sed, /bin/sed)

# Checks for typedefs, structures, and compiler characteristics.
AC_C_INLINE
AC_TYPE_SIZE_T

# Checks for library functions.
AC_FUNC_ALLOCA
AC_FUNC_MALLOC
AC_FUNC_REALLOC

AC_CHECK_FUNCS([__flbf])
AC_CHECK_FUNCS([asprintf])
AC_CHECK_FUNCS([bzero])
AC_CHECK_FUNCS([ctime])
AC_CHECK_FUNCS([dlfunc])
AC_CHECK_FUNCS([fdopen])
AC_CHECK_FUNCS([flock])
AC_CHECK_FUNCS([getpass])
AC_CHECK_FUNCS([getprogname])
AC_CHECK_FUNCS([getrusage])
AC_CHECK_FUNCS([gettimeofday])
AC_CHECK_FUNCS([memmove])
AC_CHECK_FUNCS([memrchr])
AC_CHECK_FUNCS([srand])
AC_CHECK_FUNCS([sranddev])
AC_CHECK_FUNCS([strchr])
AC_CHECK_FUNCS([strchrnul])
AC_CHECK_FUNCS([strcspn])
AC_CHECK_FUNCS([strerror])
AC_CHECK_FUNCS([strlcpy])
AC_CHECK_FUNCS([strspn])
AC_CHECK_FUNCS([sysctlbyname])
AC_CHECK_FUNCS([uexterr_gettext])

dnl
dnl Locale charset conversion (libxo/xo_locale.c).  mbrtoc32() and
dnl c32rtomb() give real code points on Linux and FreeBSD; macOS lacks
dnl <uchar.h>, so it uses iconv(3).
dnl
AC_CHECK_HEADERS([uchar.h])
AC_CHECK_FUNCS([mbrtoc32 c32rtomb])

dnl
dnl Find iconv(3), in libc (glibc, FreeBSD) or in -liconv (macOS).
dnl We link with <iconv.h> included, since GNU libiconv's header
dnl renames the functions (iconv_open becomes libiconv_open), so the
dnl header and library must match.  This is a hand-rolled check,
dnl rather than gettext's AM_ICONV, which would drag config.rpath
dnl and five gettext m4 files into the tree.
dnl
HAVE_ICONV=no
LIBICONV=
AC_CHECK_HEADERS([iconv.h])
if test "$ac_cv_header_iconv_h" = "yes"; then
  AC_CACHE_CHECK([for library containing iconv_open], [xo_cv_lib_iconv],
    [xo_cv_lib_iconv=no
     xo_save_LIBS="$LIBS"
     for xo_lib in "" "-liconv"; do
       LIBS="$xo_save_LIBS $xo_lib"
       AC_LINK_IFELSE([AC_LANG_PROGRAM([[#include <stdlib.h>
#include <iconv.h>]],
           [[iconv_t cd = iconv_open("UTF-8", "ISO-8859-1");
             iconv(cd, NULL, NULL, NULL, NULL);
             iconv_close(cd);]])],
         [xo_cv_lib_iconv="${xo_lib:-none required}"])
       test "$xo_cv_lib_iconv" != "no" && break
     done
     LIBS="$xo_save_LIBS"])

  if test "$xo_cv_lib_iconv" != "no"; then
    HAVE_ICONV=yes
    test "$xo_cv_lib_iconv" != "none required" && LIBICONV="$xo_cv_lib_iconv"
    AC_DEFINE([HAVE_ICONV], [1], [Define if you have iconv(3)])

    dnl POSIX and macOS say "char **inbuf"; older glibc and Solaris
    dnl say "const char **inbuf".  Redeclaring it the POSIX way
    dnl fails to compile on the const ones.
    AC_CACHE_CHECK([whether iconv takes a const input buffer],
      [xo_cv_iconv_const],
      [AC_COMPILE_IFELSE([AC_LANG_PROGRAM([[#include <stdlib.h>
#include <iconv.h>
extern size_t iconv (iconv_t cd, char **inbuf, size_t *inbytesleft,
                     char **outbuf, size_t *outbytesleft);]], [[]])],
         [xo_cv_iconv_const=no], [xo_cv_iconv_const=yes])])
    if test "$xo_cv_iconv_const" = "yes"; then
      AC_DEFINE([ICONV_CONST], [const],
                [Define as const if iconv's input buffer is const])
    else
      AC_DEFINE([ICONV_CONST], [],
                [Define as const if iconv's input buffer is const])
    fi
  fi
fi
AC_SUBST(LIBICONV)

dnl
dnl gettext(3) converts translations into the codeset of the calling
dnl thread's LC_CTYPE.  libxo wants UTF-8 without touching the
dnl application's locale (or bind_textdomain_codeset), so it does its
dnl lookups under a thread-local UTF-8 LC_CTYPE via uselocale(3).
dnl --with-utf8-locale gives a colon-separated list of locale names to
dnl try before the built-in ones (C.UTF-8, UTF-8, en_US.UTF-8).
dnl --without-utf8-locale turns this off, so translations are
dnl converted to UTF-8 by hand.
dnl
AC_CHECK_HEADERS([xlocale.h])
AC_CHECK_FUNCS([newlocale uselocale duplocale freelocale])

AC_ARG_WITH(utf8-locale,
    [AS_HELP_STRING([--with-utf8-locale=NAMES],
        [Colon-separated UTF-8 locale names to try first for gettext lookups])],
    [XO_UTF8_LOCALES=$withval],
    [XO_UTF8_LOCALES=])

case "$XO_UTF8_LOCALES" in
    no)
        XO_UTF8_LOCALES=disabled
        AC_DEFINE([XO_NO_UTF8_LOCALE], [1],
                  [Don't use a thread-local UTF-8 locale for gettext])
        ;;
    yes)
        XO_UTF8_LOCALES=
        ;;
esac
if test "$XO_UTF8_LOCALES" != "disabled"; then
    AC_DEFINE_UNQUOTED([XO_UTF8_LOCALES], ["$XO_UTF8_LOCALES"],
        [Colon-separated UTF-8 locale names to try first])
fi

AC_CHECK_HEADERS([bsd/string.h])
AC_CHECK_HEADERS([ctype.h])
AC_CHECK_HEADERS([dlfcn.h])
AC_CHECK_HEADERS([errno.h])
AC_CHECK_HEADERS([exterr.h])
AC_CHECK_HEADERS([langinfo.h])
AC_CHECK_HEADERS([monitor.h])
AC_CHECK_HEADERS([stdio.h])
AC_CHECK_HEADERS([stdio_ext.h])
AC_CHECK_HEADERS([stdlib.h])
AC_CHECK_HEADERS([stdtime/tzfile.h])
AC_CHECK_HEADERS([string.h])
AC_CHECK_HEADERS([sys/exterrvar.h])
AC_CHECK_HEADERS([sys/param.h])
AC_CHECK_HEADERS([sys/queue.h], , [AC_MSG_ERROR([Could not find <sys/queue.h>])])
AC_CHECK_HEADERS([sys/sysctl.h])
AC_CHECK_HEADERS([sys/time.h])
AC_CHECK_HEADERS([threads.h])
AC_CHECK_HEADERS([tzfile.h])
AC_CHECK_HEADERS([unistd.h ])

dnl
dnl Some packages need to be checked against version numbers so we
dnl define a function here for later use
dnl
AC_DEFUN([VERSION_TO_NUMBER],
[`$1 | sed -e 's/lib.* //' | awk 'BEGIN { FS = "."; } { printf "%d", ([$]1 * 1000 + [$]2) * 1000 + [$]3;}'`])

dnl humanize_number(3) is a great function, but it's not standard.
dnl Note Macosx has the function in libutil.a but doesn't ship the
dnl header file, so I'll need to carry my own implementation.  See:
dnl    https://devforums.apple.com/thread/271121
AC_CHECK_HEADERS([libutil.h])
AC_CHECK_LIB([util], [humanize_number],
     [HAVE_HUMANIZE_NUMBER=$ac_cv_header_libutil_h],
     [HAVE_HUMANIZE_NUMBER=no])

AC_MSG_CHECKING([humanize_number results])
AC_MSG_RESULT(:${HAVE_HUMANIZE_NUMBER}:${ac_cv_header_libutil_h}:)

if test "$HAVE_HUMANIZE_NUMBER" = "yes"; then
    AC_DEFINE([HAVE_HUMANIZE_NUMBER], [1], [humanize_number(3)])
fi

AM_CONDITIONAL([HAVE_HUMANIZE_NUMBER], [test "$HAVE_HUMANIZE_NUMBER" = "yes"])

AC_CHECK_LIB([bsd], [strlcpy],
     [HAVE_LIBBSD=yes],
     [HAVE_LIBBSD=no])
AM_CONDITIONAL([HAVE_LIBBSD], [test "$HAVE_LIBBSD" = "yes"])

AC_MSG_CHECKING([exterr results])

if test "$ac_cv_header_exterr_h" = "yes" -a "$ac_cv_func_uexterr_gettext" = "yes"; then
    HAVE_EXTERR=yes
    AC_DEFINE([HAVE_EXTERR], [1], [Have extended error infra: uexterr_gettext(2)])
fi

AC_MSG_RESULT(:${HAVE_EXTERR}:${ac_cv_header_exterr_h}:${ac_cv_func_uexterr_gettext}:)

AM_CONDITIONAL([HAVE_EXTERR], [test "$HAVE_EXTERR" = "yes"])

AC_ARG_WITH(llvm-config,
        [  --with-llvm-config=[PFX]        Specify location of llvm-config],
        [LLVM_CONFIG=$withval],
	[LLVM_CONFIG="no"])

AC_MSG_CHECKING([llvm-config])
if test ${LLVM_CONFIG} = "no"; then
    AC_MSG_RESULT([no llvm-config, so llvm-plugins are disabled])
elif ! test -x ${LLVM_CONFIG} ; then
    AC_MSG_FAILURE("could not find llvm-config tool")
else
    AC_DEFINE([HAVE_VALIDATE], [1], [generate plugin for llvm to validate libxo format strings])
    LLVM_BINDIR=`${LLVM_CONFIG} --bindir 2>/dev/null`
    LLVM_CLANG=${LLVM_BINDIR}/clang
    LLVM_CMAKE_DIR=`${LLVM_CONFIG} --cmakedir 2>/dev/null`
    CLANG_CMAKE_DIR=`dirname ${LLVM_CMAKE_DIR}`/clang

    AC_MSG_CHECKING([for Clang cmake config])
    if test -f "${CLANG_CMAKE_DIR}/ClangConfig.cmake"; then
        AC_MSG_RESULT([${CLANG_CMAKE_DIR}])
    else
        AC_MSG_RESULT([not found])
        LLVM_PREFIX_DIR=`dirname ${LLVM_BINDIR}`
        LLVM_VER=`basename ${LLVM_PREFIX_DIR} | sed 's/^llvm-//'`
        case ${LLVM_PREFIX_DIR} in
          /opt/local/libexec/llvm-*)
            AC_MSG_FAILURE([
Clang's cmake package config was not found at:
    ${CLANG_CMAKE_DIR}/ClangConfig.cmake

llvm-${LLVM_VER} is installed via MacPorts, but its companion clang-${LLVM_VER}
package (which provides ClangConfig.cmake) is not installed.  Install it
with:

    sudo port install clang-${LLVM_VER}

and re-run configure.])
            ;;
          *)
            AC_MSG_FAILURE([
Clang's cmake package config was not found at:
    ${CLANG_CMAKE_DIR}/ClangConfig.cmake

llvm-config (${LLVM_CONFIG}) reports its cmake directory as
${LLVM_CMAKE_DIR}, but the sibling "clang" cmake directory is missing or
incomplete.  Install the Clang development/cmake package matching your
LLVM installation (on MacPorts this is the "clang-<version>" port; on
other systems it may be "libclang-dev", "clang-cmake", or similar), then
re-run configure.])
            ;;
        esac
    fi

    CLANG_VERSION=`${LLVM_CONFIG} --version 2>/dev/null`
    CLANG_VERSION_NUMBER=VERSION_TO_NUMBER(echo $CLANG_VERSION)

    AC_DEFINE_UNQUOTED(CLANG_VERSION_NUMBER, [$CLANG_VERSION_NUMBER], [clang version as a number])

    AC_PATH_PROG([CMAKE_COMMAND], [cmake], [cmake])
    HAVE_VALIDATE=yes
fi

AM_CONDITIONAL([HAVE_VALIDATE], [test "${HAVE_VALIDATE}" = "yes"])
AC_SUBST(LLVM_CONFIG)
AC_SUBST(LLVM_BINDIR)
AC_SUBST(LLVM_CLANG)
AC_SUBST(LLVM_CMAKE_DIR)
AC_SUBST(CLANG_CMAKE_DIR)
AC_SUBST(CMAKE_COMMAND)
AC_SUBST(CLANG_VERSION)
AC_SUBST(CLANG_VERSION_NUMBER)

dnl On macOS the cmake plugin build must match the libxo build architecture.
dnl Derive this from host_cpu so the right -DCMAKE_OSX_ARCHITECTURES flag is
dnl baked into the Makefile at configure time.  This ensures the plugin is
dnl built correctly even when cmake itself runs under Rosetta (x86_64 emulation)
dnl at make time, which would otherwise cause cmake to auto-detect x86_64.
CMAKE_OSX_ARCHITECTURES=
case $host_cpu in
    arm64 | aarch64)
        CMAKE_OSX_ARCHITECTURES=arm64
        ;;
    x86_64)
        CMAKE_OSX_ARCHITECTURES=x86_64
        ;;
esac
AC_SUBST(CMAKE_OSX_ARCHITECTURES)

dnl macOS SDK path for the non-Apple clang used by the validate plugin.
dnl On darwin, auto-detected via xcrun; override with --with-sdk-path=PATH
dnl or suppress with --with-sdk-path=no.
AC_ARG_WITH(sdk-path,
        [  --with-sdk-path=[PATH]   Specify macOS SDK path for validate plugin (default: auto)],
        [SDK_PATH=$withval],
        [SDK_PATH=auto])

if test "${SDK_PATH}" = "auto"; then
    case $host_os in
        darwin*)
            AC_PATH_PROG([XCRUN], [xcrun], [none])
            if test "${XCRUN}" != "none"; then
                SDK_PATH=`${XCRUN} --show-sdk-path 2>/dev/null`
            else
                SDK_PATH=
            fi
            ;;
        *)
            SDK_PATH=
            ;;
    esac
elif test "${SDK_PATH}" = "no" -o "${SDK_PATH}" = "none"; then
    SDK_PATH=
fi
AC_SUBST(SDK_PATH)

AC_ARG_ENABLE([gettext],
    [  --disable-gettext  Turn off support for gettext],
    [GETTEXT_ENABLE=$enableval],
    [GETTEXT_ENABLE=yes])

dnl Looking for gettext(), assumably in libintl
AC_ARG_WITH(gettext,
        [  --with-gettext=[PFX]           Specify location of gettext installation],
        [GETTEXT_PREFIX=$withval],
	[GETTEXT_PREFIX=/usr],
)

HAVE_GETTEXT=no

if test "$GETTEXT_ENABLE" != "no"; then

  dnl glibc provides gettext in libc; only link -lintl when a separate
  dnl libintl is required (e.g. macOS, *BSD), so detection also works on glibc.
  GETTEXT_INTL=-lintl
  AC_LINK_IFELSE([AC_LANG_SOURCE([[#include <libintl.h>]
             [#include <stddef.h>]
             [int main() {char *cp = dgettext(NULL, "xx"); return 0; }]])],
                 [GETTEXT_INTL=])

  AC_MSG_CHECKING([gettext in ${GETTEXT_PREFIX}])

  _save_cflags="$CFLAGS"
  CFLAGS="$CFLAGS -I${GETTEXT_PREFIX}/include -L${GETTEXT_PREFIX}/lib -Werror ${GETTEXT_INTL}"
  AC_LINK_IFELSE([AC_LANG_SOURCE([[#include <libintl.h>]
             [#include <stddef.h>]
             [int main() {char *cp = dgettext(NULL, "xx"); return 0; }]])],
             [HAVE_GETTEXT=yes],
             [HAVE_GETTEXT=no])
  CFLAGS="$_save_cflags"

  if test "$HAVE_GETTEXT" != "yes"; then
      GETTEXT_PREFIX=/opt/local
      AC_MSG_CHECKING([gettext in ${GETTEXT_PREFIX}])

      _save_cflags="$CFLAGS"
      CFLAGS="$CFLAGS -I${GETTEXT_PREFIX}/include -L${GETTEXT_PREFIX}/lib -Werror ${GETTEXT_INTL}"
      AC_LINK_IFELSE([AC_LANG_SOURCE([[#include <libintl.h>]
             [#include <stddef.h>]
                 [int main() {char *cp = dgettext(NULL, "xx"); return 0; }]])],
                 [HAVE_GETTEXT=yes],
                 [HAVE_GETTEXT=no])
      CFLAGS="$_save_cflags"

      AC_MSG_RESULT([$HAVE_GETTEXT])
  fi

  if test "$HAVE_GETTEXT" != "yes"; then
      GETTEXT_PREFIX=/usr/local
      AC_MSG_CHECKING([gettext in ${GETTEXT_PREFIX}])

      _save_cflags="$CFLAGS"
      CFLAGS="$CFLAGS -I${GETTEXT_PREFIX}/include -L${GETTEXT_PREFIX}/lib -Werror ${GETTEXT_INTL}"
      AC_LINK_IFELSE([AC_LANG_SOURCE([[#include <libintl.h>]
             [#include <stddef.h>]
                 [int main() {char *cp = dgettext(NULL, "xx"); return 0; }]])],
                 [HAVE_GETTEXT=yes],
                 [HAVE_GETTEXT=no])
      CFLAGS="$_save_cflags"

      AC_MSG_RESULT([$HAVE_GETTEXT])
  fi
fi

if test "$HAVE_GETTEXT" = "yes"; then
    AC_DEFINE([HAVE_GETTEXT], [1], [gettext(3)])
    GETTEXT_CFLAGS="-I${GETTEXT_PREFIX}/include"
    GETTEXT_LIBS="-L${GETTEXT_PREFIX}/lib ${GETTEXT_INTL}"
else
    GETTEXT_PREFIX=none
    GETTEXT_CFLAGS=
    GETTEXT_LIBS=
fi
AC_SUBST(GETTEXT_CFLAGS)
AC_SUBST(GETTEXT_LIBS)

GETTEXT_LIBDIR=${GETTEXT_PREFIX}/lib
AC_SUBST(GETTEXT_LIBDIR)
if test "$HAVE_GETTEXT" != "yes"; then
    GETTEXT_BINDIR=
elif test -x ${GETTEXT_PREFIX}/bin/msgfmt ; then
    GETTEXT_BINDIR=${GETTEXT_PREFIX}/bin
elif test -x ${GETTEXT_PREFIX}/local/bin/msgfmt ; then
    GETTEXT_BINDIR=${GETTEXT_PREFIX}/local/bin
else
    dnl gettext may live in libc (glibc); msgfmt can be elsewhere on PATH
    AC_PATH_PROG([MSGFMT], [msgfmt])
    AS_IF([test -n "$MSGFMT"], [GETTEXT_BINDIR=`AS_DIRNAME([$MSGFMT])`],
          [HAVE_GETTEXT=no])
fi

AC_MSG_CHECKING([final result for gettext])
AC_MSG_RESULT([$HAVE_GETTEXT])
AC_SUBST(GETTEXT_BINDIR)

AM_CONDITIONAL([HAVE_GETTEXT], [test "$HAVE_GETTEXT" = "yes"])

dnl Python 3.10 or later runs the tests for the rtoon python package
AC_ARG_WITH(python,
        [  --with-python=[PATH]           Python for rtoon tests (check)],
        [WITH_PYTHON=$withval],
        [WITH_PYTHON=check],
)

HAVE_PYTHON=no
PYTHON3=
if test "$WITH_PYTHON" != "no"; then
    if test "$WITH_PYTHON" = "yes" -o "$WITH_PYTHON" = "check"; then
        AC_PATH_PROGS([PYTHON3], [python3])
    else
        PYTHON3="$WITH_PYTHON"
    fi

    AC_MSG_CHECKING([for python 3.10 or later])
    if test -n "$PYTHON3" && "$PYTHON3" -c \
            'import sys; sys.exit(sys.version_info < (3, 10))' \
            >/dev/null 2>&1; then
        HAVE_PYTHON=yes
    fi
    AC_MSG_RESULT([$HAVE_PYTHON])

    if test "$HAVE_PYTHON" != "yes"; then
        if test "$WITH_PYTHON" = "check"; then
            AC_MSG_NOTICE([python 3.10+ not found; rtoon-py tests disabled])
        else
            AC_MSG_ERROR([python 3.10 or later not found (${PYTHON3:-none})])
        fi
    fi
fi

AC_SUBST(PYTHON3)
AM_CONDITIONAL([HAVE_PYTHON], [test "$HAVE_PYTHON" = "yes"])

dnl Looking for how to do thread-local variables
AC_ARG_WITH(threads,
        [  --with-threads=[STYLE]           Specify style of thread-local support (none)],
        [THREAD_LOCAL=$withval],
	[THREAD_LOCAL=unknown],
)

AC_MSG_CHECKING([thread-locals are ${THREAD_LOCAL}])

if test "$THREAD_LOCAL" = "unknown"; then
     AC_LINK_IFELSE([AC_LANG_SOURCE([[]
           [__thread int foo; int main() { foo++; return foo; }]])],
           [THREAD_LOCAL=before],
           [THREAD_LOCAL=unknown])

    AC_MSG_RESULT([$THREAD_LOCAL])
fi

if test "$THREAD_LOCAL" = "unknown"; then
    AC_LINK_IFELSE([AC_LANG_SOURCE([[]
           [int __thread foo; int main() { foo++; return foo; }]])],
           [THREAD_LOCAL=after],
           [THREAD_LOCAL=unknown])
    AC_MSG_RESULT([$THREAD_LOCAL])
fi

if test "$THREAD_LOCAL" = "unknown"; then
    AC_LINK_IFELSE([AC_LANG_SOURCE([[]
           [__declspec(thread) int foo; int main() { foo++; return foo; }]])],
           [THREAD_LOCAL=declspec],
           [THREAD_LOCAL=unknown])
    AC_MSG_RESULT([$THREAD_LOCAL])
fi

if test "$THREAD_LOCAL" != "unknown"; then
    AC_DEFINE_UNQUOTED([HAVE_THREAD_LOCAL], 
              THREAD_LOCAL_${THREAD_LOCAL}, [thread-local setting])
fi

AC_CHECK_MEMBER([struct sockaddr_un.sun_len],
    [HAVE_SUN_LEN=yes ;
        AC_DEFINE([HAVE_SUN_LEN], [1], [Have struct sockaddr_un.sun_len])],
    [HAVE_SUN_LEN=no], [[#include <sys/un.h>]])

AC_CHECK_DECLS([__isthreaded], [], [], [#include <stdio.h>])
HAVE_ISTHREADED=${ac_cv_have_decl___isthreaded}

AC_MSG_CHECKING([whether to build with warnings])
AC_ARG_ENABLE([warnings],
    [  --enable-warnings    Turn on compiler warnings],
    [LIBXO_WARNINGS=$enableval],
    [LIBXO_WARNINGS=no])
AC_MSG_RESULT([$LIBXO_WARNINGS])
AM_CONDITIONAL([LIBXO_WARNINGS_HIGH], [test "$LIBXO_WARNINGS" != "no"])

AC_MSG_CHECKING([whether to build with debugging])
AC_ARG_ENABLE([debug],
    [  --enable-debug    Turn on debugging],
    [LIBXO_DEBUG=$enableval],
    [LIBXO_DEBUG=no])
AC_MSG_RESULT([$LIBXO_DEBUG])
dnl AC_ARG_ENABLE's action-if-given also runs for --disable-FOO, so
dnl the --enable options here define their macros from the value, not
dnl from the option's presence.
AS_IF([test "$LIBXO_DEBUG" != "no"],
  [AC_DEFINE([LIBXO_DEBUG], [1], [Enable debugging])])
AM_CONDITIONAL([LIBXO_DEBUG], [test "$LIBXO_DEBUG" != "no"])

AC_MSG_CHECKING([whether to use int return codes])
AC_ARG_ENABLE([int-return-codes],
    [  --enable-int-return-codes    Use int return codes (instead of ssize_t)],
    [USE_INT_RETURN_CODES=$enableval],
    [USE_INT_RETURN_CODES=no])
AC_MSG_RESULT([$USE_INT_RETURN_CODES])
AS_IF([test "$USE_INT_RETURN_CODES" != "no"],
  [AC_DEFINE([USE_INT_RETURN_CODES], [1], [Use int return codes])])

AC_MSG_CHECKING([whether to build with text-only rendering])
AC_ARG_ENABLE([text-only],
    [  --enable-text-only    Turn on text-only rendering],
    [LIBXO_TEXT_ONLY=$enableval],
    [LIBXO_TEXT_ONLY=no])
AC_MSG_RESULT([$LIBXO_TEXT_ONLY])
AS_IF([test "$LIBXO_TEXT_ONLY" != "no"],
  [AC_DEFINE([LIBXO_TEXT_ONLY], [1], [Enable text-only rendering])])
AM_CONDITIONAL([LIBXO_TEXT_ONLY], [test "$LIBXO_TEXT_ONLY" != "no"])

AC_MSG_CHECKING([whether to build with local wcwidth implementation])
AC_ARG_ENABLE([wcwidth],
    [  --disable-wcwidth        Disable local wcwidth implementation],
    [LIBXO_WCWIDTH=$enableval],
    [LIBXO_WCWIDTH=yes])
AC_MSG_RESULT([$LIBXO_WCWIDTH])
if test "${LIBXO_WCWIDTH}" != "no"; then
  AC_DEFINE([LIBXO_WCWIDTH], [1], [Enable local wcwidth implementation])
fi

dnl The filter's XPath ceiling() and floor() need libm.  AC_CHECK_LIB
dnl adds -lm to LIBS but sets no shell variable of its own, so the
dnl conditional tests its cache variable.
AC_CHECK_LIB([m], [lrint])
AM_CONDITIONAL([HAVE_LIBM], [test "$ac_cv_lib_m_lrint" = "yes"])

AC_MSG_CHECKING([compiler for gcc])
HAVE_GCC=no
if test "${CC}" != ""; then
    HAVE_GCC=`${CC} --version 2>&1 | grep -i GCC`
    if test "${HAVE_GCC}" != ""; then
        HAVE_GCC=yes
	AC_DEFINE([HAVE_GCC], [1], [Using real gcc])
    else
        HAVE_GCC=no
    fi
fi
AC_MSG_RESULT([$HAVE_GCC])
AM_CONDITIONAL([HAVE_GCC], [test "$HAVE_GCC" = "yes"])
AC_SUBST(HAVE_GCC)

AC_MSG_CHECKING([compiler for clang])
HAVE_CLANG=no
if test "${CC}" != ""; then
    HAVE_CLANG=`${CC} --help 2>&1 | head -1 | grep -i clang`
    if test "${HAVE_CLANG}" != ""; then
        HAVE_CLANG=yes
    else
        HAVE_CLANG=no
    fi
fi
AC_MSG_RESULT([$HAVE_CLANG])
AM_CONDITIONAL([HAVE_CLANG], [test "$HAVE_CLANG" = "yes"])

AC_MSG_CHECKING([whether to build with printflike])
AC_ARG_ENABLE([printflike],
    [  --enable-printflike    Enable use of GCC __printflike attribute],
    [HAVE_PRINTFLIKE=$enableval],
    [HAVE_PRINTFLIKE=no])
AC_MSG_RESULT([$HAVE_PRINTFLIKE])
AS_IF([test "$HAVE_PRINTFLIKE" != "no"],
  [AC_DEFINE([HAVE_PRINTFLIKE], [1], [Support printflike])])
AM_CONDITIONAL([HAVE_PRINTFLIKE], [test "$HAVE_PRINTFLIKE" != "no"])

dnl LIBXO_OPTIONS is deprecated: libxo no longer reads it, so
dnl the option is accepted (for existing build scripts) but ignored.
AC_ARG_ENABLE([libxo-options],
    [  --disable-libxo-options  Deprecated; has no effect],
    [AC_MSG_WARN([--enable/disable-libxo-options is deprecated and has no effect])])

AC_MSG_CHECKING([whether to support filters])
AC_ARG_ENABLE([filters],
    [  --enable-filters      Support xpath-like filters],
    [LIBXO_NEED_FILTERS=$enableval],
    [LIBXO_NEED_FILTERS=no])
AC_MSG_RESULT([$LIBXO_NEED_FILTERS])
AS_IF([test "$LIBXO_NEED_FILTERS" != "no"],
  [AC_DEFINE([LIBXO_NEED_FILTERS], [1], [Enable xpath-like filters])])
AM_CONDITIONAL([LIBXO_NEED_FILTERS], [test "$LIBXO_NEED_FILTERS" != "no"])
AC_SUBST(LIBXO_NEED_FILTERS)

dnl The XPath grammar relies on byacc extensions (a reentrant parser
dnl exposing yystate and byacc-generated tables) that GNU bison does not
dnl provide, so require byacc instead of silently using an incompatible bison.
dnl Only the filter library is built from a grammar, so a build without
dnl filters needs no yacc at all.
AS_IF([test "$LIBXO_NEED_FILTERS" != "no"], [
  AC_CHECK_PROGS(YACC, [byacc yacc], )
  AS_IF([test -z "$YACC"],
    [AC_MSG_ERROR([byacc is required to build the XPath filter; please install byacc])])
  AS_IF([$YACC --version 2>/dev/null | grep -qi bison],
    [AC_MSG_ERROR([byacc is required to build the XPath filter; the detected yacc is GNU bison, which is not compatible. Please install byacc])])
  AC_DEFINE([HAVE_BYACC], [1], [Define to 1 if the parser is built with byacc])
])

dnl libxo dlopen()s encoders and the filter library.  Older glibc keeps
dnl dlopen() in libdl, which goes in LIBS (after the objects) rather than
dnl LDFLAGS; elsewhere it's in libc and this adds nothing.
AC_SEARCH_LIBS([dlopen], [dl])

dnl xo_finish_atexit() walks a list of live handles under a lock.  Older
dnl glibc keeps the pthread functions in libpthread; elsewhere they're
dnl in libc.  Without pthreads, the list is unlocked.
AC_CHECK_HEADERS([pthread.h])
AC_SEARCH_LIBS([pthread_mutex_lock], [pthread])

case $host_os in
     darwin*)
        LIBTOOL=glibtool
	XO_LIBEXT=dylib
	;;
     Linux*|linux*)
        CPPFLAGS="-D_GNU_SOURCE $CPPFLAGS"
	XO_LIBEXT=so
	;;
     cygwin*|CYGWIN*)
	LDFLAGS="$LDFLAGS -no-undefined"
	XO_LIBEXT=dll
	;;
esac

case $prefix in
     NONE)
	prefix=/usr/local
	;;
esac

XO_LIBS=-lxo
XO_SRCDIR=${srcdir}
XO_LIBDIR=${libdir}
XO_BINDIR=${bindir}
XO_INCLUDEDIR=${includedir}
XO_CFLAGS="${CFLAGS}"

AC_SUBST(XO_LIBS)
AC_SUBST(XO_SRCDIR)
AC_SUBST(XO_BINDIR)
AC_SUBST(XO_INCLUDEDIR)
AC_SUBST(XO_LIBEXT)
AC_SUBST(XO_CFLAGS)

AC_SUBST(XO_LIBDIR)
XO_LIBDIR=`echo $XO_LIBDIR | sed "s;\\${exec_prefix};$prefix;"`

AC_ARG_WITH(encoder-dir,
        [  --with-encoder-dir=[DIR]           Specify location of encoder libraries],
        [XO_ENCODERDIR=$withval],
        [XO_ENCODERDIR=$libdir/libxo/encoder]
)
AC_SUBST(XO_ENCODERDIR)

AC_ARG_WITH(filter-dir,
        [  --with-filter-dir=[DIR]           Specify location of filter libraries],
        [XO_FILTERDIR=$withval],
        [XO_FILTERDIR=$libdir/libxo]
)
AC_SUBST(XO_FILTERDIR)

AC_ARG_WITH(share-dir,
        [  --with-share-dir=[DIR]           Specify location of shared files],
        [XO_SHAREDIR=$withval],
        [XO_SHAREDIR=$datarootdir/libxo]
)
XO_SHAREDIR=`echo $XO_SHAREDIR | sed "s;\\${prefix};$prefix;"`
AC_SUBST(XO_SHAREDIR)

XO_LLVMDIR=`echo $XO_LIBDIR | sed "s;\\${exec_prefix};$prefix;"`/libxo
AC_SUBST(XO_LLVMDIR)

dnl libxo.pc only advertises llvmdir when the plugins are built, so
dnl "pkg-config --variable=llvmdir libxo" is empty when nothing is there.
if test "${HAVE_VALIDATE}" = "yes"; then
    XO_PC_LLVMDIR='llvmdir=${libdir}/libxo'
else
    XO_PC_LLVMDIR=
fi
AC_SUBST(XO_PC_LLVMDIR)

dnl for the spec file
RELDATE=`date +'%Y-%m-%d%n'`
AC_SUBST(RELDATE)

AC_MSG_RESULT(Using configure dir $ac_abs_confdir)

if test -d $ac_abs_confdir/.git ; then
  extra=`(cd $ac_abs_confdir && git branch) | awk '/\*/ { print $2 }'`
  if test "$extra" != "" -a "$extra" != "master"
  then
      LIBXO_VERSION_EXTRA="-git-$extra"
  fi
fi

LIBXO_VERSION=$PACKAGE_VERSION
LIBXO_VERSION_NUMBER=VERSION_TO_NUMBER(echo $PACKAGE_VERSION)
AC_SUBST(LIBXO_VERSION)
AC_SUBST(LIBXO_VERSION_NUMBER)
AC_SUBST(LIBXO_VERSION_EXTRA)

AC_DEFINE_UNQUOTED(LIBXO_VERSION, ["$LIBXO_VERSION"],
    [Version number as dotted value])
AC_DEFINE_UNQUOTED(LIBXO_VERSION_NUMBER, [$LIBXO_VERSION_NUMBER],
    [Version number as a number])
AC_DEFINE_UNQUOTED(LIBXO_VERSION_STRING, ["$LIBXO_VERSION_NUMBER"],
    [Version number as string])
AC_DEFINE_UNQUOTED(LIBXO_VERSION_EXTRA, ["$LIBXO_VERSION_EXTRA"],
    [Version number extra information])

AC_CONFIG_HEADERS([libxo/xo_config.h])

AC_CONFIG_FILES([
     Makefile
     libxo-config.sh
     xohtml/xohtml.sh
     libxo/Makefile
     filter/Makefile
     format/Makefile
     libxo/add.man
     bin/Makefile
     encoder/Makefile
     encoder/cbor/Makefile
     encoder/csv/Makefile
     encoder/fdr/Makefile
     encoder/fullpath/Makefile
     encoder/rtoon/Makefile
     encoder/test/Makefile
     llvm-plugins/Makefile
     llvm-plugins/xocc.sh
     xo/Makefile
     xo-logger/Makefile
     xolint/Makefile
     xohtml/Makefile
     skills/Makefile
     xopo/Makefile
     packaging/libxo.pc
     doc/Makefile
     doc/top-link.html
     tests/Makefile
     tests/benchmark/Makefile
     tests/core/Makefile
     tests/gettext/Makefile
     tests/xo/Makefile
     tests/xo-logger/Makefile
     tests/xpath/Makefile
     tests/utf8/Makefile
     tests/llvm-plugins/Makefile
     tests/rtoon-py/Makefile
     packaging/libxo.spec
])
AC_OUTPUT

AC_MSG_NOTICE([summary of build options:

  libxo version:    ${VERSION} ${LIBXO_VERSION_EXTRA}
  host type:        ${host} / ${host_os}
  install prefix:   ${prefix}
  srcdir:           ${XO_SRCDIR}
  libdir:           ${XO_LIBDIR}
  bindir:           ${XO_BINDIR}
  includedir:       ${XO_INCLUDEDIR}
  share dir:        ${XO_SHAREDIR}
  extensions dir:   ${XO_ENCODERDIR}
  filter dir:       ${XO_FILTERDIR}

  compiler:         ${CC} (gcc: ${HAVE_GCC:-no}) (clang: ${HAVE_CLANG:-no})
  compiler flags:   ${CFLAGS}
  library types:    Shared=${enable_shared}, Static=${enable_static}

  warnings:         ${LIBXO_WARNINGS:-no}
  debug:            ${LIBXO_DEBUG:-no}
  printf-like:      ${HAVE_PRINTFLIKE:-no}
  text-only:        ${LIBXO_TEXT_ONLY:-no}
  gettext:          ${HAVE_GETTEXT:-no} (${GETTEXT_PREFIX})
  iconv:            ${HAVE_ICONV:-no} (${LIBICONV:-libc})
  utf8 locales:     ${XO_UTF8_LOCALES:-default}
  python:           ${HAVE_PYTHON:-no} (${PYTHON3:-none})
  isthreaded:       ${HAVE_ISTHREADED:-no}
  thread-local:     ${THREAD_LOCAL:-no}
  local wcwidth:    ${LIBXO_WCWIDTH:-no}
  have exterr:      ${HAVE_EXTERR:-no}
  yacc:             ${YACC}
  filters:          ${LIBXO_NEED_FILTERS}
  clang version:    ${CLANG_VERSION:-none}:${CLANG_VERSION_NUMBER:-none}
  validate:         ${LLVM_CONFIG}:${LLVM_BINDIR:-none}:${LLVM_CMAKE_DIR:-none}
  sdk path:         ${SDK_PATH:-none}
])
