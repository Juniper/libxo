/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2023-2026, Juniper Networks, Inc.
 * All rights reserved.
 * This SOFTWARE is licensed under the LICENSE provided in the
 * ../Copyright file. By downloading, installing, copying, or otherwise
 * using the SOFTWARE, you agree to be bound by the terms of that
 * LICENSE.
 * Phil Shafer, July 2023
 */

#ifndef XO_XPARSE_H
#define XO_XPARSE_H

#include <ctype.h>
#include "xo_private.h"

/*
 * We do all our allocation in a single blob, so we use offsets to
 * items in the blob, since we know it can be realloced (moved).
 */

typedef uint16_t xo_xparse_token_t;
typedef uint16_t xo_xparse_flags_t;
typedef xo_off_t xo_xparse_str_id_t;
typedef xo_off_t xo_xparse_node_id_t;

typedef void (*xo_xpath_warn_func_t)(void *data, const char *, va_list);

typedef struct xo_xparse_node_s {
    xo_xparse_token_t xn_type;	/* Type of this node (token) */
    xo_xparse_flags_t xn_flags;	/* Flags of this node (XXPF_*) */
    xo_off_t xn_str;		/* String value (in xd_str_buf) */
    xo_xparse_node_id_t xn_contents; /* Child node (main) (in xd_node_buf) */
    xo_xparse_node_id_t xn_next; /* Next node (in xd_node_buf) */
    xo_xparse_node_id_t xn_prev; /* Previous node (in xd_node_buf) */
    unsigned xn_line;		/* 1-based source line of this token */
    unsigned xn_col;		/* 1-based source column of this token */
} xo_xparse_node_t;

/* Flags for xn_flags */
#define XXPF_USES_DOT  (1<<0)	/* A predicate that uses "." or text() */

typedef struct xo_xparse_data_s {
    xo_handle_t *xd_xop;	/* libxo handle */

    int xd_errors;              /* Number of errors seen */
    int xd_err_set;             /* xd_err_off is valid */
    xo_off_t xd_err_off;        /* Byte offset of the first error */
    char xd_filename[MAXPATHLEN]; /* Path of current file */
    char *xd_buf;		/* XPath contents */
    unsigned xd_line;           /* Line number */
    unsigned xd_col;		/* Column number */
    unsigned xd_col_start;	/* First column of current line */
    int xd_last;		/* Last token returned (-1 for EOF) */
    xo_xparse_token_t xd_ttype;	/* Magic token to return */

    xo_xparse_node_id_t *xd_paths;  /* Root of each parse tree */
    uint32_t xd_paths_cur;	/* Current depth of xf_paths[] */
    uint32_t xd_paths_max;	/* Max depth of xf_paths[] */

    xo_off_t xd_len;            /* Last valid byte in xd_buf (+1) */
    xo_off_t xd_start;          /* Next valid byte in xd_buf */
    xo_off_t xd_cur;            /* Current byte in xd_buf */
    xo_off_t xd_size;           /* Size of xd_buf */

    unsigned xd_flags;          /* Flags */
    xo_buffer_t xd_str_buf;	/* Buffer for allocating string data */
    xo_buffer_t xd_node_buf;    /* Buffer for allocating node data */
    xo_off_t xd_last_node;	/* Node offset of last allocated node */
    xo_off_t xd_last_str;	/* Node offset of last allocated string */

    xo_xpath_warn_func_t xd_warn_func; /* Function to emit warnings */
    void *xd_warn_data;	       /* Opaque data passed to xd_warn_func */

    const int *xd_unsupported_tokens; /* Tokens that we don't support */
    const struct xo_eval_reach_hook_s *xd_reach_hook; /* For xo_eval_reach */

    int16_t *xd_stack;		/* Parser state stack at last yylex() */
    uint32_t xd_stack_count;	/* Number of entries in xd_stack[] */
    uint32_t xd_stack_max;	/* Size of xd_stack[] (in entries) */
} xo_xparse_data_t;

/*
 * Should yylex() snapshot the parser stack, giving better "expected"
 * messages on syntax errors?  Defaults to TRUE.
 */
extern int xo_xparse_snap_stack;

/* Flags for xd_flags */
#define XDF_EOF                 (1<<0)  /* EOF seen */
#define XDF_NO_SLAX_KEYWORDS    (1<<1)  /* Do not allow slax keywords */
#define XDF_NO_XPATH_KEYWORDS   (1<<2)  /* Do not allow xpath keywords */
#define XDF_OPEN_COMMENT        (1<<3)  /* EOF with open comment */

#define XDF_ALL_NOTS		(1<<4)	/* All the paths are "not"s */
#define XDF_ALL_ABS		(1<<5)	/* All the paths are absolute paths */
#define XDF_LEX_ERROR		(1<<6)	/* Lexer has reported an error */

extern const int xo_xparse_num_tokens;
extern const char *xo_xparse_keyword_string[];
extern const char *xo_xparse_token_name_fancy[];
extern int xo_xpath_yydebug;

static inline int
xo_xparse_is_bare_char (int ch)
{
    return (isalnum(ch) || (ch == ':') || (ch == '_') || (ch == '.')
            || (ch == '-') || (ch & 0x80));
}

/*
 * Return a pointer to a string in the string buffer
 * Note: the lifetime of the pointer ends when a new allocation is made
 */
static inline const char *
xo_xparse_str (xo_xparse_data_t *xdp, xo_xparse_str_id_t off)
{
    return off ? xo_buf_data(&xdp->xd_str_buf, off) : NULL;
}

/*
 * Return a node pointer in the node buffer
 * Note: the lifetime of the pointer ends when a new allocation is made
 */
static inline xo_xparse_node_t *
xo_xparse_node (xo_xparse_data_t *xdp, xo_xparse_node_id_t id)
{
    if (id == 0)
	return NULL;

    xo_off_t off = id * sizeof(xo_xparse_node_t);
    return (void *) xo_buf_data(&xdp->xd_node_buf, off);
}

/*
 * Return a node pointer in the node buffer
 * Note: the lifetime of the pointer ends when a new allocation is made
 */
extern xo_xparse_node_t xo_xparse_dead_node;

static inline xo_xparse_node_t *
xo_xparse_node_ok (xo_xparse_data_t *xdp, xo_xparse_node_id_t id)
{
    if (id == 0)
	return &xo_xparse_dead_node;

    xo_off_t off = id * sizeof(xo_xparse_node_t);
    return (void *) xo_buf_data(&xdp->xd_node_buf, off);
}

static inline xo_xparse_node_id_t
xo_xparse_node_new (xo_xparse_data_t *xdp)
{
    xo_off_t new_node = xdp->xd_last_node + 1;
    xo_buffer_t *xbp = &xdp->xd_node_buf;
    xo_off_t off = new_node * sizeof(xo_xparse_node_t);

    /* xb_curp stays at the start, so room must reach the node's end */
    if (!xo_buf_has_room(xbp, off + sizeof(xo_xparse_node_t)))
	return 0;

    /* We don't need to move xb_cur along since our test new_node * sz */
    xdp->xd_last_node = new_node;
    bzero(xo_buf_data(xbp, off), sizeof(xo_xparse_node_t));

    return new_node;
}

/*
 * Report a parser error (aka yyerror)
 */
int
xo_xpath_yyerror (xo_xparse_data_t *, const char *, int yystate);

XO_PRINTFLIKE(2, 3)
void
xo_xparse_yyprintf(xo_xparse_data_t *xdp, const char *fmt, ...);

int
xo_xpath_yyparse (xo_xparse_data_t *);

int
xo_xpath_yylex (xo_xparse_data_t *, xo_xparse_node_id_t *);

int
xo_xparse_ternary_rewrite (xo_xparse_data_t *, xo_xparse_node_id_t *result,
			  xo_xparse_node_id_t *cond, xo_xparse_node_id_t *question,
			  xo_xparse_node_id_t *then, xo_xparse_node_id_t *colon,
			  xo_xparse_node_id_t *alt);

int
xo_xparse_concat_rewrite (xo_xparse_data_t *, xo_xparse_node_id_t *result,
			 xo_xparse_node_id_t *left, xo_xparse_node_id_t *op,
			 xo_xparse_node_id_t *right);

void
xo_xparse_check_axis_name (xo_xparse_data_t *, xo_xparse_node_id_t id);

int
xo_xpath_parse (xo_xparse_data_t *);

/*
 * Return a human-readable name for a given token type
 */
const char *
xo_xparse_token_name (xo_xparse_token_t ttype);

/*
 * Expose YYTRANSLATE outside the yacc file
 */
xo_xparse_token_t
xo_xparse_token_translate (xo_xparse_token_t ttype);

/*
 * Return a better class of error message
 */
char *
xo_xparse_expecting_error (xo_xparse_data_t *xdp, const char *token,
			   int yystate, const char *lead);

/*
 * Is the given character valid inside variable names (T_VAR)?
 */
static inline int
xo_xparse_is_var_char (int ch)
{
    return (isalnum(ch) || ch == '-' || ch == '_' || ch == '.' || ch == ':');
}

static inline void
xo_xparse_node_set_type (xo_xparse_data_t *xdp, xo_xparse_node_id_t id,
			 unsigned type)
{
    if (id) {
	xo_xparse_node_t *xnp = xo_xparse_node(xdp, id);
	xnp->xn_type = type;
    }
}

static inline void
xo_xparse_node_set_str (xo_xparse_data_t *xdp, xo_xparse_node_id_t id,
			xo_xparse_node_id_t value)
{
    if (id) {
	xo_xparse_node_t *xnp = xo_xparse_node(xdp, id);
	xnp->xn_str = value;
    }
}

static inline void
xo_xparse_node_set_flags (xo_xparse_data_t *xdp, xo_xparse_node_id_t id,
			  xo_xparse_flags_t flags)
{
    if (id) {
	xo_xparse_node_t *xnp = xo_xparse_node(xdp, id);
	xnp->xn_flags |= flags;
    }
}

/*
 * Return TRUE if the subtree rooted at 'id' contains a context-node
 * reference ('.', L_DOT).
 */
int
xo_xparse_node_contains_dot (xo_xparse_data_t *xdp, xo_xparse_node_id_t id);

/*
 * Return TRUE if the path expression rooted at 'id' needs a C_PATH
 * wrapper (see xo_xparse.c).
 */
int
xo_xparse_path_needs_wrapper (xo_xparse_data_t *xdp, xo_xparse_node_id_t id);

void
xo_xparse_node_set_next (xo_xparse_data_t *xdp, xo_xparse_node_id_t id,
			 xo_xparse_node_id_t value);

void
xo_xparse_node_set_contents (xo_xparse_data_t *xdp, xo_xparse_node_id_t id,
			     xo_xparse_node_id_t value);

static inline xo_xparse_node_id_t
xo_xparse_node_contents (xo_xparse_data_t *xdp, xo_xparse_node_id_t id)
{
    if (id == 0)
	return 0;

    xo_xparse_node_t *xnp = xo_xparse_node(xdp, id);
    return xnp->xn_contents;
}

static inline xo_xparse_token_t
xo_xparse_node_type (xo_xparse_data_t *xdp, xo_xparse_node_id_t id)
{
    if (id == 0)
	return 0;

    xo_xparse_node_t *xnp = xo_xparse_node(xdp, id);
    return xnp->xn_type;
}

static inline xo_xparse_str_id_t
xo_xparse_node_str (xo_xparse_data_t *xdp, xo_xparse_node_id_t id)
{
    if (id == 0)
	return 0;

    xo_xparse_node_t *xnp = xo_xparse_node(xdp, id);
    return xnp->xn_str;
}

/*
 * Fetch the string from inside a node.
 *
 * Note this is very different turning a string id into a string, like
 * xo_xparse_str() does.
 */
static inline const char *
xo_xparse_node_extract_string (xo_xparse_data_t *xdp, xo_xparse_node_id_t id)
{
    xo_xparse_str_id_t sid = xo_xparse_node_str(xdp, id);
    if (sid == 0)
	return NULL;

    return xo_xparse_str(xdp, sid);
}

xo_xparse_str_id_t
xo_xparse_str_new (xo_xparse_data_t *, xo_xparse_token_t);

void
xo_xparse_init (xo_xparse_data_t *xdp);

void
xo_xparse_clean (xo_xparse_data_t *xdp);

xo_xparse_data_t *
xo_xparse_create (void);

void
xo_xparse_destroy (xo_xparse_data_t *xdp);

void
xo_xparse_dump (xo_xparse_data_t *xdp);

int
xo_xparse_yyval (xo_xparse_data_t *xdp, xo_xparse_node_id_t id);

const char *
xo_xparse_fancy_token_name (xo_xparse_token_t id);

/*
 * Report a problem with an expression through the warn function set by
 * xo_xpath_set_warn_func (or libxo's warning, by default)
 */
void
xo_xparse_warn (xo_xparse_data_t *xdp, const char *fmt, ...)
    XO_PRINTFLIKE(2, 3);

int
xo_xpath_feature_warn_since (const char *tag, xo_xparse_data_t *xdp,
			     uint32_t start,
			     const int *tokens, const char *bytes);

int
xo_xpath_feature_warn (const char *tag, xo_xparse_data_t *xdp,
		       const int *tokens, const char *bytes);

static inline void
xo_xpath_set_warn_func (xo_xparse_data_t *xdp, xo_xpath_warn_func_t func,
			void *data)
{
    xdp->xd_warn_func = func;
    xdp->xd_warn_data = data;
}

static inline int
xo_xparse_node_is_attr_axis (xo_xparse_data_t *xdp, xo_xparse_node_id_t id)
{
    if (id == 0)
	return 0;

    if (xo_xparse_node_type(xdp, id) != T_AXIS_NAME)
	return 0;

    const char *str = xo_xparse_node_extract_string(xdp, id);
    if (str == NULL)
	return 0;

    return xo_streq(str, "attribute");
}

int
xo_xparse_results (xo_xparse_data_t *xdp, xo_xparse_node_id_t id);

int
xo_xparse_result_expr (xo_xparse_data_t *xdp, xo_xparse_node_id_t id);

/*
 * Copy the tree rooted at 'id' in 'src' into 'dst' (which may be the
 * same parse data), with its strings.  The root's own next and prev
 * are not followed, so a node from inside a chain copies alone.
 * Returns the new root's id, or 0 on allocation failure.
 */
xo_xparse_node_id_t
xo_xparse_copy_tree (xo_xparse_data_t *dst, xo_xparse_data_t *src,
		     xo_xparse_node_id_t id);

void
xo_xparse_dump_one_node (xo_xparse_data_t *xdp, xo_xparse_node_id_t id,
			 int indent, const char *title);

void
xo_xparse_dump_node (xo_xparse_data_t *xdp, xo_xparse_node_id_t id, int indent);

void
xo_xparse_set_input (xo_xparse_data_t *xdp, const char *buf, xo_ssize_t len);

int
xo_xparse_parse_string (xo_handle_t *xop, xo_xparse_data_t *xdp,
			const char *input, int style);
void
xo_xparse_set_unsupported_tokens (xo_xparse_data_t *xdp,
				  int *unsupported_tokens);

#endif /* XO_XPARSE_H */
