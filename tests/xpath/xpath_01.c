/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2023-2026, Juniper Networks, Inc.
 * All rights reserved.
 * This SOFTWARE is licensed under the LICENSE provided in the
 * ../Copyright file. By downloading, installing, copying, or otherwise
 * using the SOFTWARE, you agree to be bound by the terms of that
 * LICENSE.
 */

#include <stdint.h>
#include <stdio.h>
#include <ctype.h>
#include <errno.h>
#include <assert.h>
#include <sys/param.h>

#include "xo_config.h"

#include <libxo/xo.h>
#include <libxo/xo_encoder.h>
#include <libxo/xo_buf.h>

#define LIBXO_NEED_FILTER

#include "xo_xpath.h"
#include "xo_xparse.h"
#include "xo_filter.h"

static int opt_debug;
static int opt_case;
static int opt_skip;
static int opt_quiet;
static const char *opt_filter;
int this_case = 1;

static char *
trim (char *cp)
{
    while (isspace(*cp))
	cp += 1;

    char *ep = cp + strlen(cp);

    for (ep--; ep > cp && isspace(*ep); ep--)
	continue;
    *++ep = '\0';		/* Drop trailing spaces; quote a value to keep them */

    return cp;
}

static char *
clean_token (char *cp)
{
    while (*cp && !isspace(*cp))
	cp += 1;

    if (*cp == '\0')
	return cp;

    *cp++ = '\0';

    while (isspace(*cp))
	cp += 1;

    char *ep = cp + strlen(cp);

    for (ep--; ep > cp && isspace(*ep); ep--)
	continue;
    *++ep = '\0';		/* Drop trailing spaces; quote a value to keep them */

    return cp;
}

/*
 * A line with no value is skipped, so an empty value is written as
 * "", as in '$ name ""', to make a field that exists but has no
 * content.  More generally, a value in double quotes has its quotes
 * removed and its escapes (\\, \", \n, \r, \t, and \xHH) decoded,
 * allowing values with leading or trailing spaces, newlines, or
 * other control characters.  The fdr encoder writes values this way.
 */
static char *
unquote_token (char *cp)
{
    size_t len = strlen(cp);

    if (len < 2 || cp[0] != '"' || cp[len - 1] != '"')
	return cp;

    cp[len - 1] = '\0';

    char *rp, *wp;
    for (rp = wp = cp + 1; *rp; rp++) {
	if (*rp != '\\' || rp[1] == '\0') {
	    *wp++ = *rp;
	    continue;
	}

	switch (*++rp) {
	case 'n':
	    *wp++ = '\n';
	    break;
	case 'r':
	    *wp++ = '\r';
	    break;
	case 't':
	    *wp++ = '\t';
	    break;
	case 'x': {
	    int val = 0, i;
	    for (i = 0; i < 2 && isxdigit((unsigned char) rp[1]); i++, rp++)
		val = val * 16 + (isdigit((unsigned char) rp[1])
				  ? rp[1] - '0'
				  : tolower((unsigned char) rp[1]) - 'a' + 10);
	    *wp++ = i ? val : 'x';
	    break;
	}
	default:		/* Includes \\ and \" */
	    *wp++ = *rp;
	}
    }

    *wp = '\0';
    return cp + 1;
}

/* Names for the "f" command, which allows features */
static struct {
    const char *name;
    int feature;
} feature_names[] = {
    { "dotdot", XO_XPF_DOTDOT },
    { "text", XO_XPF_TEXT },
    { "predicate-paths", XO_XPF_PREDICATE_PATHS },
    { "nested-predicates", XO_XPF_NESTED_PREDICATES },
    { "axis-name", XO_XPF_AXIS_NAME },
    { "sibling-axes", XO_XPF_SIBLING_AXES },
    { NULL, 0 }
};

/*
 * Allow the features named in 'names' (space-separated) in the
 * handle's filter, starting from its current list
 */
static void
do_allow_features (xo_handle_t *xop, char *names)
{
    xo_filter_t *xfp = xo_get_filter_data(xop, TRUE);
    if (xfp == NULL)
	xo_errx(1, "allocation of filter failed");

    for (char *name = strtok(names, " "); name; name = strtok(NULL, " ")) {
	int i;
	for (i = 0; feature_names[i].name; i++)
	    if (xo_streq(feature_names[i].name, name))
		break;

	if (feature_names[i].name == NULL) {
	    fprintf(stderr, "main: unknown feature: '%s'\n", name);
	    continue;
	}

	int features[] = { feature_names[i].feature, 0 };
	if (xo_filter_allow_features(xfp, features) < 0)
	    fprintf(stderr, "main: allow failed: '%s'\n", name);
    }
}

static int
do_add_filter (xo_handle_t *xop, xo_xparse_data_t *xdp, const char *filter)
{
    int xof_debug = xo_isset_flags(xop, XOF_DEBUG);
    if (opt_debug)
	xo_set_flags(xop, XOF_DEBUG);

    if (!opt_quiet)
	fprintf(stderr, "adding filter: '%s'\n", filter);

    int rc = xo_add_filter(xop, filter);

    if (!opt_quiet)
	fprintf(stderr, "added filter: %d\n", rc);

    /*
     * We really _should_ fail here, but it's really wonderful
     * to see the dumps of the internal data structures, so we
     * ignore the return code an continue on.
     */

    int bad_horse[] = { C_DESCENDANT, 0 };

    xo_xpath_feature_warn("test", xdp, bad_horse, "+");

    if (!opt_quiet && !opt_debug && !xof_debug) {
	xo_set_flags(xop, XOF_DEBUG);
	xo_xparse_dump(xdp);
    }

    if (!opt_debug && !xof_debug)
	xo_clear_flags(xop, XOF_DEBUG);

    return rc;
}

static void
do_work (xo_handle_t *xop, xo_filter_t *xfp, xo_xparse_data_t *xdp,
	 const char *filename, FILE *in)
{
    char *cp, buf[BUFSIZ];
    char incfile[MAXPATHLEN];
    const char *lastslash = filename ? rindex(filename, '/') : NULL;
    char *field, *value;
    int rc;
    int done = FALSE;
    const char *rolmod = "";

    for (rc = 0; !done; rc = 0) {
	cp = fgets(buf, sizeof(buf), in);
	if (cp == NULL)
	    break;

	cp = trim(cp);

	if (*cp == 'r') {
	    if (opt_skip)
		opt_skip -= 1;
	    this_case += 1;
	}

	if ((opt_case && opt_case != this_case) || opt_skip)
	    continue;		/* Skip on skipping on */
	    
	if (!opt_quiet)
	    fprintf(stderr, "main: input '%s'\n", cp ?: "");

	switch (*cp) {
	case '#':
	case ' ':
	case '\0':
	    continue;

	case '?':
	    if (opt_filter)
		break;		/* Ignore if there's a command-line filter */

	    cp = trim(cp + 1);

	    do_add_filter(xop, xdp, cp);
	    break;

	case 'f':		/* Allow features */
	    if (opt_filter)
		break;		/* Ignore if there's a command-line filter */

	    do_allow_features(xop, trim(cp + 1));
	    break;

	case '+':
	    rc = xo_open_container_h(xop, trim(cp + 1));
	    break;

	case '-':
	    rc = xo_close_container_h(xop, trim(cp + 1));
	    break;

	case '{':
	    rc = xo_open_list_h(xop, trim(cp + 1));
	    break;

	case '}':
	    rc = xo_close_list_h(xop, trim(cp + 1));
	    break;

	case '<':
	    rc = xo_open_instance_h(xop, trim(cp + 1));
	    break;

	case '>':
	    rc = xo_close_instance_h(xop, trim(cp + 1));
	    break;

	case '[':
	    field = trim(cp + 1);
	    if (!*field)
		break;

	    if (!opt_quiet)
		fprintf(stderr, "main: open leaf list: '%s'\n", field);

	    rolmod = "l";
	    break;

	case ']':
	    field = trim(cp + 1);
	    if (!*field)
		break;

	    if (!opt_quiet)
		fprintf(stderr, "main: close leaf list: '%s'\n", field);

	    rolmod = "";
	    break;

	case '=':		/* Non-key field */
	    field = trim(cp + 1);
	    value = clean_token(field);
	    if (!*field || !*value)
		break;
	    value = unquote_token(value);

	    if (!opt_quiet)
		fprintf(stderr, "main: field: '%s'='%s'\n", field, value);

	    rc = xo_emit_field_h(xop, rolmod, field, "%s", NULL, value);
	    break;

	case '$':
	    field = trim(cp + 1);
	    value = clean_token(field);
	    if (!*field || !*value)
		break;
	    value = unquote_token(value);

	    if (!opt_quiet)
		fprintf(stderr, "main: key: '%s'='%s'\n", field, value);

	    rc = xo_emit_field_h(xop, "k", field, "%s", NULL, value);
	    break;

	case '@':
	    field = trim(cp + 1);
	    value = clean_token(field);
	    if (!*field || !*value)
		break;
	    value = unquote_token(value);

	    if (!opt_quiet)
		fprintf(stderr, "main: attr: '%s'='%s'\n", field, value);

	    rc = xo_attr_h(xop, field, "%s", value);
	    break;

	case 'i':		/* Include */
	    value = trim(cp + 1);

	    if (value == NULL) {
		fprintf(stderr, "main: include: missing filename\n");
		continue;
	    }

	    /* If the path isn't absolute, base it on the previous path */
	    if (*value != '/' && lastslash) {
		snprintf(incfile, sizeof(incfile), "%.*s/%s",
			 (int)(lastslash - filename), filename, value);
		value = incfile;
	    }

	    if (!opt_quiet)
		fprintf(stderr, "main: include: '%s'\n", value);
	    FILE *newp = fopen(value, "r");
	    if (newp == NULL) {
		fprintf(stderr, "main: include: could not open file '%s'\n",
			value);
		continue;
	    }

	    do_work(xop, xfp, xdp, incfile, newp);

	    fclose(newp);
	    break;

	case 'r':		/* Reset */
	    if (opt_filter)
		break;		/* Ignore if there's a command-line filter */

	    /* Out with the old */
	    xo_filter_destroy(xop, xfp);

	    /* In with the new */
	    xfp = xo_get_filter_data(xop, TRUE);
	    if (xfp == NULL)
		xo_errx(1, "allocation of filter failed");

	    xdp = xo_filter_xparse_data(xop, xfp);

	    rc = 0;
	    break;

	case 'q':
	    done = TRUE;
	    break;

	default:
	    fprintf(stderr, "main: work: invalid line '%s'\n", cp);
	    
	}

	if (!opt_quiet && rc != 0)
	    fprintf(stderr, "main: work: rc: %d\n", rc);

	if (!opt_quiet)
	    fprintf(stderr, "main: status: %s\n",
		    xo_filt_status_name(xo_filter_get_status(xop, xfp)));

    }
}

static inline const char *
get_arg (const char *arg, const char *msg)
{
    if (arg == NULL)
	xo_errx(1, "missing arg: %s", msg);

    return arg;
}

int
main (int argc, char **argv)
{
    int i;
    const char *opt_input = NULL;

    argc = xo_parse_args(argc, argv);
    if (argc < 0)
        return 1;

    for (i = 1; argv[i]; i++) {
	if (xo_streq(argv[i], "debug"))
	    opt_debug = 1;
	else if (xo_streq(argv[i], "filter"))
	    opt_filter = get_arg(argv[++i], "filter name");
	else if (xo_streq(argv[i], "input"))
	    opt_input = get_arg(argv[++i], "input file");
	else if (xo_streq(argv[i], "case")) /* Execute only the nth case */
	    opt_case = atoi(get_arg(argv[++i], "case number"));
	else if (xo_streq(argv[i], "skip")) /* Skip the first n cases */
	    opt_case = atoi(get_arg(argv[++i], "skip count"));
	else if (xo_streq(argv[i], "quiet"))
	    opt_quiet = 1;
	else if (xo_streq(argv[i], "yydebug"))
	    xo_xpath_yydebug = 1;
    }

    if (opt_debug)
	xo_set_flags(NULL, XOF_DEBUG);

    xo_xparse_node_t *xnp UNUSED;

    xo_filter_setup_test();

    xo_handle_t *xop = NULL;	/* Use default output handle */
    xo_filter_t *xfp = xo_get_filter_data(xop, TRUE);
    if (xfp == NULL)
	xo_errx(1, "allocation of filter failed");

    xo_xparse_data_t *xdp = xo_filter_xparse_data(xop, xfp);

    FILE *in = opt_input ? fopen(opt_input, "r") : stdin;
    if (in == NULL)
	xo_err(1, "could not open file '%s'", opt_input);

    if (opt_filter)
	if (do_add_filter(xop, xdp, opt_filter))
	    return 1;

    do_work(xop, xfp, xdp, opt_input, in);

    xo_finish_h(xop);

    return 0;
}
