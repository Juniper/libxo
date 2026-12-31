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

/*
 * Print the parse tree at 'id' (and its xn_next chain), one node per
 * line.  Node ids are left out, so trees built in different parse
 * data can be compared.
 */
static void
print_tree_fp (FILE *fp, xo_xparse_data_t *xdp, xo_xparse_node_id_t id,
	       int indent)
{
    xo_xparse_node_t *xnp;

    for ( ; id; id = xnp->xn_next) {
	xnp = xo_xparse_node(xdp, id);
	const char *str = xo_xparse_str(xdp, xnp->xn_str);

	fprintf(fp, "%*s%s%s%s%s%s\n", indent, "",
		xo_xparse_token_name(xnp->xn_type),
		str ? " [" : "", str ?: "", str ? "]" : "",
		(xnp->xn_flags & XXPF_USES_DOT) ? " uses-dot" : "");

	if (xnp->xn_contents)
	    print_tree_fp(fp, xdp, xnp->xn_contents, indent + 4);
    }
}

static void
print_tree (xo_xparse_data_t *xdp, xo_xparse_node_id_t id, int indent)
{
    print_tree_fp(stderr, xdp, id, indent);
}

/*
 * Print the paths in xd_paths[] from 'start' on, and the XDF_ALL_*
 * flags, into a malloc'd string.  It has no node ids, so it compares
 * across parse data.
 */
static char *
paths_text (xo_xparse_data_t *xdp, uint32_t start)
{
    char *buf = NULL;
    size_t len = 0;
    FILE *fp = open_memstream(&buf, &len);
    if (fp == NULL)
	xo_err(1, "open_memstream failed");

    for (uint32_t i = start; i < xdp->xd_paths_cur; i++) {
	fprintf(fp, "    path %u:\n", i - start);
	print_tree_fp(fp, xdp, xdp->xd_paths[i], 6);
    }

    fprintf(fp, "    flags:%s%s\n",
	    (xdp->xd_flags & XDF_ALL_NOTS) ? " all-nots" : "",
	    (xdp->xd_flags & XDF_ALL_ABS) ? " all-abs" : "");
    fclose(fp);

    return buf;
}

/* Print the xo_eval_path_steps view of the path at 'id' */
static void
print_steps (xo_xparse_data_t *xdp, xo_xparse_node_id_t id)
{
    static const char *axes[] = {
	"?", "self", "child", "attribute", "parent", "ancestor",
	"ancestor-or-self", "descendant", "descendant-or-self",
	"following-sibling", "preceding-sibling",
    };
    static const char *ntests[] = {
	"?", "name", "star", "text", "node", "comment", "pi", "name-any-ns",
    };
    xo_eval_step_t steps[16];
    int abs;

    ssize_t count = xo_eval_path_steps(xdp, id, steps, 16, &abs);
    if (count < 0) {
	fprintf(stderr, "    steps: none\n");
	return;
    }

    fprintf(stderr, "    steps: %zd%s\n", count, abs ? " absolute" : "");

    for (ssize_t i = 0; i < count && i < 16; i++) {
	xo_eval_step_t *xesp = &steps[i];

	fprintf(stderr, "      %zd: node %zd, %s%s::%s",
		i, xesp->xes_node,
		(xesp->xes_flags & XESF_DESCENDANT) ? "// " : "",
		axes[xesp->xes_axis], ntests[xesp->xes_ntest]);
	if (xesp->xes_prefix)
	    fprintf(stderr, " prefix '%.*s'",
		    (int) xesp->xes_prefix_len, xesp->xes_prefix);
	if (xesp->xes_name)
	    fprintf(stderr, " name '%s'", xesp->xes_name);
	if (xesp->xes_pred_count)
	    fprintf(stderr, ", preds %d from %zd",
		    xesp->xes_pred_count, xesp->xes_pred);
	fprintf(stderr, "\n");
    }
}

/*
 * Handle the "v" command: parse an expression (M_PARSE_XPATH), print
 * its tree, and print the views libxo gives of it: its kind, its
 * union alternatives, and each alternative's steps.  With "debug",
 * also print the tree a filter path list (M_PARSE_FULL) gives.
 */
static void
do_view (xo_handle_t *xop, const char *expr)
{
    static const char *kinds[] = {
	"other", "literal", "number", "variable", "path", "call", "union",
    };

    fprintf(stderr, "view: '%s'\n", expr);

    xo_xparse_data_t *vdp = xo_xparse_create();
    if (vdp == NULL)
	xo_errx(1, "allocation of parse data failed");

    if (opt_debug) {
	int rc = xo_xparse_parse_string(xop, vdp, expr, M_PARSE_FULL);
	if (rc != 0)
	    fprintf(stderr, "  full: parse failed: %d\n", rc);

	for (uint32_t j = 0; j < vdp->xd_paths_cur; j++) {
	    fprintf(stderr, "  full %u:\n", j);
	    print_tree(vdp, vdp->xd_paths[j], 4);
	}

	xo_xparse_destroy(vdp);
	vdp = xo_xparse_create();
	if (vdp == NULL)
	    xo_errx(1, "allocation of parse data failed");
    }

    uint32_t start = vdp->xd_paths_cur;
    int rc = xo_xparse_parse_string(xop, vdp, expr, M_PARSE_XPATH);
    if (rc != 0 || vdp->xd_paths_cur <= start) {
	fprintf(stderr, "  parse failed: %d\n", rc);
	xo_xparse_destroy(vdp);
	return;
    }

    xo_xparse_node_id_t root = vdp->xd_paths[start];
    print_tree(vdp, root, 2);

    xo_eval_expr_info_t xex;
    if (xo_eval_expr_info(vdp, root, &xex) < 0)
	fprintf(stderr, "  info: failed\n");
    else {
	fprintf(stderr, "  info: %s, node %zd", kinds[xex.xex_kind],
		xex.xex_node);
	if (xex.xex_name)
	    fprintf(stderr, ", name '%s'", xex.xex_name);
	if (xex.xex_kind == XO_EKIND_CALL)
	    fprintf(stderr, ", argc %d", xex.xex_argc);
	fprintf(stderr, "\n");
    }

    xo_xparse_node_id_t alts[8];
    ssize_t count = xo_eval_union_alts(vdp, root, alts, 8);

    fprintf(stderr, "  alts: %zd\n", count);
    for (ssize_t i = 0; i < count && i < 8; i++) {
	fprintf(stderr, "    alt %zd: node %zd\n", i, alts[i]);
	print_steps(vdp, alts[i]);
    }

    xo_xparse_destroy(vdp);
}

/* Print one xo_eval_walk record, with a path's steps */
static int
print_walk (void *opaque, const xo_eval_walk_t *xewp)
{
    static const char *kinds[] = { "?", "path", "call", "lpath", "var",
				    "union" };
    xo_xparse_data_t *xdp = opaque;

    fprintf(stderr, "  %s: node %zd, %u:%u",
            kinds[xewp->xew_kind], xewp->xew_node,
            xewp->xew_line, xewp->xew_col);
    if (xewp->xew_var)
        fprintf(stderr, ", var '%s'", xewp->xew_var);
    if (xewp->xew_func)
        fprintf(stderr, ", func '%s'", xewp->xew_func);
    if (xewp->xew_kind == XO_EVAL_WALK_CALL)
        fprintf(stderr, ", args %d", xewp->xew_args);
    if (xewp->xew_steps)
        fprintf(stderr, ", steps");
    fprintf(stderr, "\n");

    if (xewp->xew_kind == XO_EVAL_WALK_LPATH)
        print_steps(xdp, xewp->xew_node);

    return 0;
}

/*
 * Handle the "w" command: parse an expression (M_PARSE_XPATH) and
 * print what xo_eval_walk reports for it.
 */
static void
do_walk (xo_handle_t *xop, const char *expr)
{
    fprintf(stderr, "walk: '%s'\n", expr);

    xo_xparse_data_t *vdp = xo_xparse_create();
    if (vdp == NULL)
        xo_errx(1, "allocation of parse data failed");

    uint32_t start = vdp->xd_paths_cur;
    int rc = xo_xparse_parse_string(xop, vdp, expr, M_PARSE_XPATH);
    if (rc != 0 || vdp->xd_paths_cur <= start) {
        fprintf(stderr, "  parse failed: %d\n", rc);
        xo_xparse_destroy(vdp);
        return;
    }

    (void) xo_eval_walk(vdp, vdp->xd_paths[start], print_walk, vdp);
    xo_xparse_destroy(vdp);
}

/*
 * Add 'expr' to the filter from a parse tree: parse it as an
 * expression into parse data of its own, and add each union
 * alternative with xo_filter_add_parsed.  Then add the same string to
 * a fresh filter, and say whether the two added the same paths.
 */
static void
do_add_parsed (xo_handle_t *xop, xo_filter_t *xfp, const char *expr)
{
    fprintf(stderr, "add parsed: '%s'\n", expr);

    xo_xparse_data_t *vdp = xo_xparse_create();
    if (vdp == NULL)
	xo_errx(1, "allocation of parse data failed");

    uint32_t vstart = vdp->xd_paths_cur;
    int rc = xo_xparse_parse_string(xop, vdp, expr, M_PARSE_XPATH);
    if (rc != 0 || vdp->xd_paths_cur <= vstart) {
	fprintf(stderr, "  parse failed: %d\n", rc);
	xo_xparse_destroy(vdp);
	return;
    }

    xo_xparse_node_id_t alts[16];
    ssize_t count = xo_eval_union_alts(vdp, vdp->xd_paths[vstart], alts, 16);
    if (count < 0 || count > 16) {
	fprintf(stderr, "  alts failed: %zd\n", count);
	xo_xparse_destroy(vdp);
	return;
    }

    xo_xparse_data_t *xdp = xo_filter_xparse_data(xop, xfp);
    uint32_t start = xdp->xd_paths_cur;

    for (ssize_t i = 0; i < count; i++) {
	rc = xo_filter_add_parsed(xop, xfp, vdp, alts[i], 0, 0.0, 0);
	fprintf(stderr, "  alt %zd: added: %d\n", i, rc);
    }

    xo_xparse_destroy(vdp);

    char *parsed = paths_text(xdp, start);

    xo_filter_t *ref = xo_filter_create_standalone();
    if (ref == NULL)
	xo_errx(1, "allocation of filter failed");

    rc = xo_filter_walk_add(NULL, ref, expr);
    xo_xparse_data_t *rdp = xo_filter_xparse_data(NULL, ref);
    char *string = paths_text(rdp, 0);

    fprintf(stderr, "%s", parsed);
    if (strcmp(parsed, string) == 0)
	fprintf(stderr, "  string add (%d): same\n", rc);
    else
	fprintf(stderr, "  string add (%d): DIFFER\n%s", rc, string);

    free(parsed);
    free(string);
    xo_filter_destroy_standalone(ref);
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

	case 'p':		/* Add a filter from its parse tree */
	    if (opt_filter)
		break;		/* Ignore if there's a command-line filter */

	    do_add_parsed(xop, xfp, trim(cp + 1));
	    break;

	case 'v':		/* View the parse trees */
	    do_view(xop, trim(cp + 1));
	    break;

	case 'w':		/* Walk a parse tree */
	    do_walk(xop, trim(cp + 1));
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
