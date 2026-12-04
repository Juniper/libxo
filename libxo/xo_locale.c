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
 * xo_locale.c: conversion between the locale's character set and
 * Unicode code points.  See xo_locale.h for the overview.
 *
 * Platform notes:
 *
 * - glibc and musl define __STDC_ISO_10646__, so wchar_t is UCS-4 in
 *   every locale and mbrtowc() would do, but mbrtoc32() is just as
 *   good and keeps Linux on the same path as FreeBSD.
 *
 * - FreeBSD's libc (built with the default MK_ICONV) implements
 *   mbrtoc32()/c32rtomb() with Citrus iconv, giving real code points.
 *   A WITHOUT_ICONV build forwards them to mbrtowc()/wcrtomb(), which
 *   gives runes; we catch the worst symptom (c32rtomb(U+AC00) in
 *   eucKR gives "ac 00", with an embedded NUL) by rejecting any
 *   encoding that contains a NUL.  The iconv-backed versions keep an
 *   iconv handle inside the mbstate_t and open it when the state is
 *   zero, so the states here are zeroed once and kept, never zeroed
 *   per character.
 *
 * - macOS has no <uchar.h>, and its mbrtowc() gives runes, so we use
 *   iconv(3) between nl_langinfo(CODESET) and UTF-8.  We pivot
 *   through UTF-8 instead of UTF-32 to avoid the "UTF-32" vs
 *   "UTF-32LE"/"UCS-4" naming and byte-order-mark differences.
 *
 * We assume the locale's codeset is stateless (no ISO-2022-style
 * shift sequences); none of the three platforms ships a locale with a
 * stateful codeset.  The decode and encode states are kept anyway,
 * since the standard says the two directions mustn't share one.
 */

#include "xo_config.h"

#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <limits.h>
#include <langinfo.h>
#include <wchar.h>

#ifdef HAVE_UCHAR_H
#include <uchar.h>
#endif /* HAVE_UCHAR_H */

#include "xo.h"
#include "xo_utf8.h"
#include "xo_locale.h"

#ifndef ICONV_CONST
#define ICONV_CONST
#endif /* ICONV_CONST */

#define XO_UNICODE_REPLACEMENT 0xfffd /* U+FFFD REPLACEMENT CHARACTER */

/*
 * The locale generation; bumped when the locale changes.  Zero is
 * never used, so a zeroed xo_locale_conv_t is always stale.
 */
static unsigned xo_locale_gen = 1;

void
xo_locale_conv_changed (void)
{
    if (++xo_locale_gen == 0)
        xo_locale_gen = 1;
}

/*
 * Is this a code point (not a surrogate, not past U+10FFFF)?
 */
static inline int
xo_locale_is_codepoint (unsigned long cp)
{
    return (cp <= 0x10ffff && !(cp >= 0xd800 && cp <= 0xdfff));
}

/*
 * Is the locale's codeset UTF-8?  Platforms spell it differently.
 */
int
xo_locale_codeset_is_utf8 (const char *codeset)
{
    if (codeset == NULL)
        return 0;

    return (strcmp(codeset, "UTF-8") == 0 || strcmp(codeset, "utf8") == 0
            || strcmp(codeset, "UTF8") == 0 || strcmp(codeset, "utf-8") == 0);
}

void
xo_locale_conv_close (xo_locale_conv_t *xlcp)
{
#ifdef XO_LCONV_HAVE_ICONV
    if (xlcp->xlc_mode == XO_LCONV_ICONV) {
        if (xlcp->xlc_dec_cd != (iconv_t) -1)
            iconv_close(xlcp->xlc_dec_cd);
        if (xlcp->xlc_enc_cd != (iconv_t) -1)
            iconv_close(xlcp->xlc_enc_cd);
    }
#endif /* XO_LCONV_HAVE_ICONV */

    memset(xlcp, 0, sizeof(*xlcp));
}

/*
 * Pick the conversion mode for the current locale and set up its
 * state.
 */
static void
xo_locale_conv_setup (xo_locale_conv_t *xlcp)
{
    const char *codeset = NULL;

    xo_locale_conv_close(xlcp);
    xlcp->xlc_gen = xo_locale_gen;

#ifdef CODESET
    codeset = nl_langinfo(CODESET);
#endif /* CODESET */

    if (xo_locale_codeset_is_utf8(codeset)) {
        xlcp->xlc_mode = XO_LCONV_UTF8;
        return;
    }

#if defined(XO_LCONV_HAVE_C32)
    xlcp->xlc_mode = XO_LCONV_C32;
    return;

#elif defined(__STDC_ISO_10646__)
    xlcp->xlc_mode = XO_LCONV_ISO10646;
    return;

#elif defined(XO_LCONV_HAVE_ICONV)
    if (codeset && *codeset) {
        xlcp->xlc_dec_cd = iconv_open("UTF-8", codeset);
        xlcp->xlc_enc_cd = iconv_open(codeset, "UTF-8");

        if (xlcp->xlc_dec_cd != (iconv_t) -1
                && xlcp->xlc_enc_cd != (iconv_t) -1) {
            xlcp->xlc_mode = XO_LCONV_ICONV;
            return;
        }

        if (xlcp->xlc_dec_cd != (iconv_t) -1)
            iconv_close(xlcp->xlc_dec_cd);
        if (xlcp->xlc_enc_cd != (iconv_t) -1)
            iconv_close(xlcp->xlc_enc_cd);
        xlcp->xlc_dec_cd = xlcp->xlc_enc_cd = (iconv_t) -1;
    }
#endif

    xlcp->xlc_mode = XO_LCONV_NONE;
}

unsigned
xo_locale_conv_mode (xo_locale_conv_t *xlcp)
{
    if (xlcp->xlc_mode == XO_LCONV_INIT || xlcp->xlc_gen != xo_locale_gen)
        xo_locale_conv_setup(xlcp);

    return xlcp->xlc_mode;
}

#ifdef XO_LOCALE_HAVE_USELOCALE
/*
 * gettext(3) converts each translation from the catalog's charset
 * (normally UTF-8) into the codeset of the calling thread's LC_CTYPE.
 * In a non-UTF-8 locale, that's a conversion libxo would only have
 * to undo, and it loses anything the locale can't represent.  We
 * can't use bind_textdomain_codeset(3), since it's global and would
 * change the application's own lookups.  Instead we switch just this
 * thread's LC_CTYPE to UTF-8 with uselocale(3) around our lookups.
 *
 * The UTF-8 locale is a copy of the global locale with LC_CTYPE
 * replaced, so LC_MESSAGES still picks the language.  It's built at
 * the first lookup, and rebuilt when the locale generation changes.
 * Locale names vary: we try the configure-time list (--with-utf8-locale,
 * colon-separated) and then our own list, and check that the result
 * really is UTF-8.
 */
static locale_t xo_utf8_locale;      /* Our UTF-8 locale, or zero */
static unsigned xo_utf8_locale_gen;  /* Generation it was built for */

static const char *xo_utf8_locale_names[] = {
    "C.UTF-8",                  /* glibc 2.35+, Debian, FreeBSD 13+, macOS */
    "UTF-8",                    /* macOS */
    "en_US.UTF-8",              /* Last resort, often installed */
    NULL
};

/*
 * Try one locale name.  "*basep" is the copy of the global locale we
 * build on; newlocale(3) consumes it on success, so we make another
 * copy when needed.  Returns the new locale or zero.
 */
static locale_t
xo_utf8_locale_try (locale_t *basep, const char *name)
{
    locale_t loc, old;
    int ok;

    if (*basep == (locale_t) 0) {
        *basep = duplocale(LC_GLOBAL_LOCALE);
        if (*basep == (locale_t) 0)
            return (locale_t) 0;
    }

    loc = newlocale(LC_CTYPE_MASK, name, *basep);
    if (loc == (locale_t) 0)
        return (locale_t) 0;    /* On failure, base is untouched */

    *basep = (locale_t) 0;      /* Consumed by newlocale */

    /* Make sure the name gave us UTF-8 */
    old = uselocale(loc);
    ok = (old != (locale_t) 0)
        && xo_locale_codeset_is_utf8(nl_langinfo(CODESET));
    if (old != (locale_t) 0)
        uselocale(old);

    if (ok)
        return loc;

    freelocale(loc);
    return (locale_t) 0;
}

static void
xo_utf8_locale_build (void)
{
    locale_t base = (locale_t) 0;
    locale_t loc = (locale_t) 0;
    int i;

    if (xo_utf8_locale != (locale_t) 0) {
        freelocale(xo_utf8_locale);
        xo_utf8_locale = (locale_t) 0;
    }
    xo_utf8_locale_gen = xo_locale_gen;

#ifdef XO_UTF8_LOCALES
    const char *cp = XO_UTF8_LOCALES, *ep;
    char name[128];
    size_t len;

    for (; *cp && loc == (locale_t) 0; cp = *ep ? ep + 1 : ep) {
        ep = strchr(cp, ':');
        if (ep == NULL)
            ep = cp + strlen(cp);

        len = ep - cp;
        if (len == 0 || len >= sizeof(name))
            continue;

        memcpy(name, cp, len);
        name[len] = '\0';
        loc = xo_utf8_locale_try(&base, name);
    }
#endif /* XO_UTF8_LOCALES */

    for (i = 0; loc == (locale_t) 0 && xo_utf8_locale_names[i]; i++)
        loc = xo_utf8_locale_try(&base, xo_utf8_locale_names[i]);

    if (base != (locale_t) 0)
        freelocale(base);

    xo_utf8_locale = loc;
}
#endif /* XO_LOCALE_HAVE_USELOCALE */

int
xo_locale_utf8_push (xo_locale_save_t *savep)
{
    int saved_errno = errno;
    int rc = 0;

    savep->xls_swapped = 0;

#ifdef CODESET
    if (xo_locale_codeset_is_utf8(nl_langinfo(CODESET))) {
        rc = 1;
        goto done;
    }
#endif /* CODESET */

#ifdef XO_LOCALE_HAVE_USELOCALE
    /*
     * A thread with its own locale would lose it (LC_MESSAGES and
     * all) under our copy of the global locale, so leave it alone.
     */
    if (uselocale((locale_t) 0) != LC_GLOBAL_LOCALE)
        goto done;

    if (xo_utf8_locale_gen != xo_locale_gen)
        xo_utf8_locale_build();

    if (xo_utf8_locale == (locale_t) 0)
        goto done;

    savep->xls_old = uselocale(xo_utf8_locale);
    if (savep->xls_old == (locale_t) 0)
        goto done;

    savep->xls_swapped = 1;
    rc = 1;
#endif /* XO_LOCALE_HAVE_USELOCALE */

 done:
    errno = saved_errno;
    return rc;
}

void
xo_locale_utf8_pop (xo_locale_save_t *savep)
{
#ifdef XO_LOCALE_HAVE_USELOCALE
    if (savep->xls_swapped) {
        int saved_errno = errno;

        uselocale(savep->xls_old);
        savep->xls_swapped = 0;
        errno = saved_errno;
    }
#else /* XO_LOCALE_HAVE_USELOCALE */
    (void) savep;
#endif /* XO_LOCALE_HAVE_USELOCALE */
}

/*
 * Decode one UTF-8 character.  Used for the UTF8 mode and for iconv's
 * output.
 */
static ssize_t
xo_locale_decode_utf8 (const char *buf, size_t len, xo_codepoint_t *cpp)
{
    int rlen = xo_utf8_rlen(*buf);

    if (rlen <= 0) {
        *cpp = XO_UTF8_ERR_BAD_LEN;
        return XO_LCONV_DEC_BAD;
    }

    if ((size_t) rlen > len)
        return XO_LCONV_DEC_SHORT;

    xo_codepoint_t cp = xo_utf8_codepoint(buf, len, rlen, 0);
    if (xo_utf8_iserror(cp)) {
        *cpp = cp;
        return XO_LCONV_DEC_BAD;
    }

    *cpp = cp;
    return rlen;
}

#ifdef XO_LCONV_HAVE_ICONV
/*
 * Decode one character with iconv.  We want exactly one character,
 * but iconv converts as much as it can, so we offer it one more byte
 * at a time until it produces output.  An incomplete character gives
 * EINVAL without consuming anything.  A character that maps to more
 * than one code point (a few legacy charsets have these) gives us
 * only the first.
 */
static ssize_t
xo_locale_decode_iconv (xo_locale_conv_t *xlcp, const char *buf,
                        size_t len, xo_codepoint_t *cpp)
{
    char in[16];                /* Copy, since iconv's input isn't const */
    char out[16];
    size_t used = 0;            /* Bytes iconv has consumed */
    size_t avail;               /* Bytes offered to iconv */
    size_t max = (len < sizeof(in)) ? len : sizeof(in);

    memcpy(in, buf, max);

    for (avail = 1; avail <= max; avail++) {
        ICONV_CONST char *ip = in + used;
        size_t il = avail - used;
        char *op = out;
        size_t ol = sizeof(out);

        size_t rc = iconv(xlcp->xlc_dec_cd, &ip, &il, &op, &ol);
        used = avail - il;

        if (op != out) {        /* Got a character */
            ssize_t rlen = xo_locale_decode_utf8(out, op - out, cpp);
            if (rlen <= 0) {
                *cpp = XO_UTF8_ERR_BAD_LEN;
                return XO_LCONV_DEC_BAD;
            }
            return used;
        }

        if (rc == (size_t) -1 && errno != EINVAL) {
            /* EILSEQ (bad input) or E2BIG (can't happen) */
            iconv(xlcp->xlc_dec_cd, NULL, NULL, NULL, NULL);
            *cpp = XO_UTF8_ERR_BAD_LEN;
            return XO_LCONV_DEC_BAD;
        }

        /* Incomplete, or consumed a shift sequence; offer more */
    }

    iconv(xlcp->xlc_dec_cd, NULL, NULL, NULL, NULL);
    return XO_LCONV_DEC_SHORT;
}
#endif /* XO_LCONV_HAVE_ICONV */

ssize_t
xo_locale_decode (xo_locale_conv_t *xlcp, const char *buf, size_t len,
                  xo_codepoint_t *cpp)
{
    if (len == 0)
        return XO_LCONV_DEC_SHORT;

    /*
     * C says no multibyte character may contain a NUL byte, in any
     * locale, so a NUL is always the end.
     */
    if (*buf == '\0') {
        *cpp = 0;
        return XO_LCONV_DEC_NUL;
    }

    switch (xo_locale_conv_mode(xlcp)) {
    case XO_LCONV_UTF8:
        return xo_locale_decode_utf8(buf, len, cpp);

#ifdef XO_LCONV_HAVE_C32
    case XO_LCONV_C32: {
        char32_t c32;
        size_t rc = mbrtoc32(&c32, buf, len, &xlcp->xlc_dec_state);

        if (rc == (size_t) -2) {
            /* Short input; the state holds a partial character */
            memset(&xlcp->xlc_dec_state, 0, sizeof(xlcp->xlc_dec_state));
            return XO_LCONV_DEC_SHORT;
        }

        /*
         * (size_t) -3 means "another char32_t from the last input",
         * which only happens for UTF-16; treat it as bad input.
         * The state is undefined after an error, so reset it.
         */
        if (rc == (size_t) -1 || rc == (size_t) -3
                || !xo_locale_is_codepoint(c32)) {
            memset(&xlcp->xlc_dec_state, 0, sizeof(xlcp->xlc_dec_state));
            *cpp = XO_UTF8_ERR_BAD_LEN;
            return XO_LCONV_DEC_BAD;
        }

        if (rc == 0) {          /* Can't happen; checked above */
            *cpp = 0;
            return XO_LCONV_DEC_NUL;
        }

        *cpp = c32;
        return rc;
    }
#endif /* XO_LCONV_HAVE_C32 */

#ifdef __STDC_ISO_10646__
    case XO_LCONV_ISO10646: {
        wchar_t wc;
        size_t rc = mbrtowc(&wc, buf, len, &xlcp->xlc_dec_state);

        if (rc == (size_t) -2) {
            memset(&xlcp->xlc_dec_state, 0, sizeof(xlcp->xlc_dec_state));
            return XO_LCONV_DEC_SHORT;
        }

        if (rc == (size_t) -1 || !xo_locale_is_codepoint(wc)) {
            memset(&xlcp->xlc_dec_state, 0, sizeof(xlcp->xlc_dec_state));
            *cpp = XO_UTF8_ERR_BAD_LEN;
            return XO_LCONV_DEC_BAD;
        }

        if (rc == 0) {
            *cpp = 0;
            return XO_LCONV_DEC_NUL;
        }

        *cpp = (xo_codepoint_t) wc; /* Valid: wchar_t is ISO 10646 */
        return rc;
    }
#endif /* __STDC_ISO_10646__ */

#ifdef XO_LCONV_HAVE_ICONV
    case XO_LCONV_ICONV:
        return xo_locale_decode_iconv(xlcp, buf, len, cpp);
#endif /* XO_LCONV_HAVE_ICONV */

    default: {                  /* XO_LCONV_NONE */
        if ((*buf & 0x80) == 0) {
            *cpp = (unsigned char) *buf;
            return 1;
        }

        /* Skip the character, if we can tell how long it is */
        size_t rc = mbrlen(buf, len, &xlcp->xlc_dec_state);
        if (rc == (size_t) -2) {
            memset(&xlcp->xlc_dec_state, 0, sizeof(xlcp->xlc_dec_state));
            return XO_LCONV_DEC_SHORT;
        }

        if (rc == (size_t) -1 || rc == 0) {
            memset(&xlcp->xlc_dec_state, 0, sizeof(xlcp->xlc_dec_state));
            rc = 1;
        }

        *cpp = XO_UNICODE_REPLACEMENT;
        return rc;
    }
    }
}

ssize_t
xo_locale_encode (xo_locale_conv_t *xlcp, char *buf, size_t size,
                  xo_codepoint_t cp)
{
    if (!xo_locale_is_codepoint(cp) || size == 0)
        return -1;

    switch (xo_locale_conv_mode(xlcp)) {
    case XO_LCONV_UTF8: {
        ssize_t len = xo_utf8_to_len(cp);
        if (len <= 0 || (size_t) len > size)
            return -1;

        xo_utf8_to_bytes(buf, len, cp);
        return len;
    }

#ifdef XO_LCONV_HAVE_C32
    case XO_LCONV_C32: {
        char tmp[MB_LEN_MAX];
        size_t rc = c32rtomb(tmp, (char32_t) cp, &xlcp->xlc_enc_state);

        if (rc == (size_t) -1) {
            memset(&xlcp->xlc_enc_state, 0, sizeof(xlcp->xlc_enc_state));
            return -1;
        }

        if (rc == 0 || rc > size)
            return -1;

        /*
         * A NUL in the middle of a character means c32rtomb() handed
         * the code point to wcrtomb() as if it were a rune (FreeBSD
         * built WITHOUT_ICONV).  Don't emit that.
         */
        if (cp != 0 && memchr(tmp, '\0', rc) != NULL)
            return -1;

        memcpy(buf, tmp, rc);
        return rc;
    }
#endif /* XO_LCONV_HAVE_C32 */

#ifdef __STDC_ISO_10646__
    case XO_LCONV_ISO10646: {
        char tmp[MB_LEN_MAX];
        size_t rc = wcrtomb(tmp, (wchar_t) cp, &xlcp->xlc_enc_state);

        if (rc == (size_t) -1) {
            memset(&xlcp->xlc_enc_state, 0, sizeof(xlcp->xlc_enc_state));
            return -1;
        }

        if (rc == 0 || rc > size)
            return -1;

        memcpy(buf, tmp, rc);
        return rc;
    }
#endif /* __STDC_ISO_10646__ */

#ifdef XO_LCONV_HAVE_ICONV
    case XO_LCONV_ICONV: {
        char in[4];
        ssize_t ilen = xo_utf8_to_len(cp);
        if (ilen <= 0)
            return -1;

        xo_utf8_to_bytes(in, ilen, cp);

        ICONV_CONST char *ip = in;
        size_t il = ilen;
        char *op = buf;
        size_t ol = size;

        size_t rc = iconv(xlcp->xlc_enc_cd, &ip, &il, &op, &ol);
        if (rc == (size_t) -1 || il != 0 || op == buf) {
            /* EILSEQ: the locale can't represent this code point */
            iconv(xlcp->xlc_enc_cd, NULL, NULL, NULL, NULL);
            return -1;
        }

        /*
         * Some iconv implementations quietly substitute characters
         * they can't convert and count them in the return value
         * (POSIX calls these "non-identical conversions").  Treat
         * that as a failure, so the caller's '?' is used.
         */
        if (rc > 0)
            return -1;

        return op - buf;
    }
#endif /* XO_LCONV_HAVE_ICONV */

    default:                    /* XO_LCONV_NONE */
        if (cp >= 0x80)
            return -1;

        buf[0] = (char) cp;
        return 1;
    }
}

int
xo_locale_wcwidth (xo_locale_conv_t *xlcp, xo_codepoint_t cp)
{
#ifdef __STDC_ISO_10646__
    /* wchar_t is Unicode, so the code point is what wcwidth() wants */
    (void) xlcp;
    return wcwidth((wchar_t) cp);

#else /* __STDC_ISO_10646__ */
    /*
     * In a UTF-8 locale, a rune is the code point.  Otherwise, turn
     * the code point into locale bytes, and let mbrtowc() turn those
     * into whatever wcwidth() expects.  A code point the locale
     * can't represent will print as '?', one column.
     */
    if (cp < 0x80 || xo_locale_conv_mode(xlcp) == XO_LCONV_UTF8)
        return wcwidth((wchar_t) cp);

    char buf[MB_LEN_MAX];
    ssize_t len = xo_locale_encode(xlcp, buf, sizeof(buf), cp);
    if (len <= 0)
        return 1;

    mbstate_t state;
    wchar_t wc;

    memset(&state, 0, sizeof(state));
    size_t rc = mbrtowc(&wc, buf, len, &state);
    if (rc == (size_t) -1 || rc == (size_t) -2 || rc == 0)
        return 1;

    return wcwidth(wc);
#endif /* __STDC_ISO_10646__ */
}
