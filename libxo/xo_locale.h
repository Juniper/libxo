/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026, Juniper Networks, Inc.
 * All rights reserved.
 * This SOFTWARE is licensed under the LICENSE provided in the
 * ../Copyright file. By downloading, installing, copying, or otherwise
 * using the SOFTWARE, you agree to be bound by the terms of that
 * LICENSE.
 * Phil Shafer, December 2026
 *
 * xo_locale.h: conversion between the locale's character set and
 * Unicode code points.
 *
 * libxo works in code points (xo_codepoint_t).  On glibc and musl,
 * wchar_t values are code points, but on FreeBSD and macOS, in a
 * non-UTF-8 locale, mbrtowc() returns a "rune" built from the
 * locale's bytes (EUC packs the bytes; single-byte charsets use the
 * byte value).  These helpers hide that: they turn locale bytes into
 * real code points and back, using the best tool the platform has:
 *
 *   XO_LCONV_UTF8      codeset is UTF-8; done by hand, no libc
 *   XO_LCONV_C32       mbrtoc32()/c32rtomb() (Linux, FreeBSD)
 *   XO_LCONV_ISO10646  mbrtowc()/wcrtomb() when __STDC_ISO_10646__
 *   XO_LCONV_ICONV     iconv(3), pivoting through UTF-8 (macOS)
 *   XO_LCONV_NONE      ASCII only; anything else is U+FFFD or '?'
 *
 * A rune never leaves these helpers.  Outside them, the only wchar_t
 * in libxo is the caller's "%ls" argument, which is Unicode by
 * contract.
 */

#ifndef XO_LOCALE_H
#define XO_LOCALE_H

#include <sys/types.h>
#include <wchar.h>

#include "xo_utf8.h"

/*
 * POSIX 2008 per-thread locales, used to run gettext lookups under a
 * UTF-8 LC_CTYPE (see xo_locale_utf8_push).  macOS declares them in
 * <xlocale.h>.
 */
#if defined(HAVE_NEWLOCALE) && defined(HAVE_USELOCALE) \
    && defined(HAVE_DUPLOCALE) && defined(HAVE_FREELOCALE) \
    && !defined(XO_NO_UTF8_LOCALE)
#define XO_LOCALE_HAVE_USELOCALE 1
#include <locale.h>
#ifdef HAVE_XLOCALE_H
#include <xlocale.h>
#endif /* HAVE_XLOCALE_H */
#endif

#if defined(HAVE_UCHAR_H) && defined(HAVE_MBRTOC32) && defined(HAVE_C32RTOMB)
#define XO_LCONV_HAVE_C32 1
#endif

/* We only need iconv when we can't use the c32 functions */
#if !defined(XO_LCONV_HAVE_C32) && defined(HAVE_ICONV)
#define XO_LCONV_HAVE_ICONV 1
#include <iconv.h>
#endif

#define XO_LCONV_INIT       0   /* Not set up yet (or locale changed) */
#define XO_LCONV_UTF8       1   /* Codeset is UTF-8 */
#define XO_LCONV_C32        2   /* mbrtoc32()/c32rtomb() */
#define XO_LCONV_ISO10646   3   /* mbrtowc()/wcrtomb(); wchar_t is Unicode */
#define XO_LCONV_ICONV      4   /* iconv(3) to/from UTF-8 */
#define XO_LCONV_NONE       5   /* No conversion available */

/*
 * Per-handle conversion state.  It lives in the handle (not in a
 * global) because mbstate_t and iconv_t carry state and aren't
 * thread-safe.  A zeroed structure is a valid, not-yet-set-up state.
 */
typedef struct xo_locale_conv_s {
    unsigned xlc_mode;          /* XO_LCONV_* */
    unsigned xlc_gen;           /* Locale generation we were set up for */
    mbstate_t xlc_dec_state;    /* Decode state (C32, ISO10646, NONE) */
    mbstate_t xlc_enc_state;    /* Encode state (C32, ISO10646) */
#ifdef XO_LCONV_HAVE_ICONV
    iconv_t xlc_dec_cd;         /* CODESET -> UTF-8 */
    iconv_t xlc_enc_cd;         /* UTF-8 -> CODESET */
#endif /* XO_LCONV_HAVE_ICONV */
} xo_locale_conv_t;

/* Return values from xo_locale_decode() */
#define XO_LCONV_DEC_NUL    0   /* Hit a NUL character */
#define XO_LCONV_DEC_BAD    (-1) /* Invalid input */
#define XO_LCONV_DEC_SHORT  (-2) /* Input ends mid-character */

/*
 * Note that the locale has changed (setlocale was called), so every
 * handle's conversion state must be rebuilt before its next use.
 */
void
xo_locale_conv_changed (void);

/*
 * Is the given codeset name one of the spellings of UTF-8?
 */
int
xo_locale_codeset_is_utf8 (const char *codeset);

/*
 * Decode one character of locale bytes (at most 'len' bytes from
 * 'buf') into a code point.  Returns the number of bytes consumed
 * (> 0), or one of the XO_LCONV_DEC_* values.  On XO_LCONV_DEC_BAD,
 * *cpp is set to an XO_UTF8_ERR_* value.
 */
ssize_t
xo_locale_decode (xo_locale_conv_t *xlcp, const char *buf, size_t len,
                  xo_codepoint_t *cpp);

/*
 * Encode one code point into locale bytes, writing at most 'size'
 * bytes into 'buf' ('size' should be at least MB_LEN_MAX).  Returns
 * the number of bytes written (> 0), or -1 if the locale can't
 * represent the code point.
 */
ssize_t
xo_locale_encode (xo_locale_conv_t *xlcp, char *buf, size_t size,
                  xo_codepoint_t cp);

/*
 * Return the conversion mode (XO_LCONV_*) for the current locale,
 * setting up the conversion state if needed.
 */
unsigned
xo_locale_conv_mode (xo_locale_conv_t *xlcp);

/*
 * Return the system wcwidth() of a code point, for builds without
 * libxo's own width table (--disable-wcwidth).  The system wcwidth()
 * takes the platform's wchar_t, which may be a rune, so we convert
 * the code point into one when needed.  Returns -1 for unprintable
 * characters, like wcwidth().
 */
int
xo_locale_wcwidth (xo_locale_conv_t *xlcp, xo_codepoint_t cp);

/*
 * Drop any conversion state (closing iconv descriptors).  The
 * structure is left zeroed, so it's safe to use again.
 */
void
xo_locale_conv_close (xo_locale_conv_t *xlcp);

/*
 * Saved state for xo_locale_utf8_push/pop.
 */
typedef struct xo_locale_save_s {
#ifdef XO_LOCALE_HAVE_USELOCALE
    locale_t xls_old;           /* Thread's locale before the push */
#endif /* XO_LOCALE_HAVE_USELOCALE */
    int xls_swapped;            /* Did we change the thread's locale? */
} xo_locale_save_t;

/*
 * Make the calling thread's LC_CTYPE UTF-8, so gettext(3) returns
 * UTF-8, until xo_locale_utf8_pop().  Only this thread is affected;
 * the global locale is untouched.  Returns non-zero if LC_CTYPE is
 * now UTF-8 (including when it already was), or zero if we couldn't
 * do it (no UTF-8 locale, no uselocale(3), or the thread has its own
 * locale), in which case the lookup's result is in the locale's
 * codeset.  Always call xo_locale_utf8_pop() afterwards.
 */
int
xo_locale_utf8_push (xo_locale_save_t *savep);

void
xo_locale_utf8_pop (xo_locale_save_t *savep);

/*
 * Is the code point a control character (C0, DEL, or C1)?  This
 * replaces iswcntrl(), which wants a wchar_t, not a code point.
 */
static inline int
xo_codepoint_iscntrl (xo_codepoint_t cp)
{
    return (cp < 0x20 || (cp >= 0x7f && cp < 0xa0));
}

#endif /* XO_LOCALE_H */
