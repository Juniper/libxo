/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2023-2026, Juniper Networks, Inc.
 * All rights reserved.
 * This SOFTWARE is licensed under the LICENSE provided in the
 * ../Copyright file. By downloading, installing, copying, or otherwise
 * using the SOFTWARE, you agree to be bound by the terms of that
 * LICENSE.
 */

#ifndef XO_FILTER_H
#define XO_FILTER_H

#include <stdarg.h>
#include <stdint.h>
#include <sys/types.h>

#include "xo.h"
#include "xo_encoder.h"

#define XO_FILTER_OPS_VERSION 2	/* Current API version number */

#define XO_FILTER_MISS	1	/* Missing information, might work later */
#define XO_FILTER_FAIL	2	/* Test failed; will never succeed */

/*
 * Feature ids for xo_filter_set_unsupported_features().  These are stable,
 * hand-assigned ids for optional bits of XPath grammar that a filter
 * consumer may choose to reject at compile time.  They are independent of
 * (and much smaller than) the internal, bison-generated token numbers in
 * xo_xpath.h, which is a build-private header not exposed here; the
 * translation from one of these ids to the matching internal token is done
 * inside xo_filter.c.
 *
 * libxo's own default list (xo_filter_default_unsupported_features, in
 * xo_filter.c), which every filter starts with, rejects all of these.
 * A caller like libpin, which drives its own
 * xo_eval-compiled-program evaluation rather than libxo's trie matcher, can
 * support a different subset (e.g. allow XO_XPF_PREDICATE_PATHS) by
 * building its own zero-terminated array of these ids and passing it to
 * xo_filter_set_unsupported_features().
 */
#define XO_XPF_DOTDOT			1 /* parent axis ('..') */
#define XO_XPF_DOTDOTDOT		2 /* sequence operator ('...') */
#define XO_XPF_COMMENT			3 /* 'comment()' node test */
#define XO_XPF_ID			4 /* 'id()' function */
#define XO_XPF_KEY			5 /* 'key()' function */
#define XO_XPF_NODE			6 /* 'node()' node test */
#define XO_XPF_PROCESSING_INSTRUCTION	7 /* 'processing-instruction()' */
#define XO_XPF_TEXT			8 /* 'text()' node test */
#define XO_XPF_DSLASH			9 /* descendant operator ('//') */
#define XO_XPF_AXIS_NAME		10 /* built-in axis name ('child::') */
#define XO_XPF_VAR			11 /* variable reference ('$name') */
#define XO_XPF_SEQUENCE			12 /* sequence (comma) expressions */
#define XO_XPF_DESCENDANT		13 /* descendant child ('one//two') */
#define XO_XPF_TEST			14 /* node test (e.g. 'node()') */
#define XO_XPF_UNION			15 /* union of two paths ('one|two') */
#define XO_XPF_NESTED_PREDICATES	16 /* predicates inside predicates */
#define XO_XPF_PREDICATE_PATHS		17 /* multi-element paths in predicates */
#define XO_XPF_SIBLING_AXES		18 /* following- and preceding-sibling */

struct xo_xparse_data_s;

/*
 * We treat xo_filter_t structure as opaque in the core of libxo, so we
 * just need the opaque definition here.
 */
struct xo_filter_s;
typedef struct xo_filter_s xo_filter_t;

/*
 * Opaque compiled-expression program and trie-walk frame, both defined
 * inside xo_filter.c.  A non-libxo backend (e.g. libpin) that compiles
 * its own select=/test= expressions against the xo_eval engine (see
 * xo_eval_compile() / xo_eval_prog_run_simple() below) holds an
 * xo_eval_prog_t * but never looks inside it.  xo_tframe_t only matters
 * to libxo's own trie walk; a caller with no trie frame (e.g. libpin,
 * evaluating a standalone scalar expression) always passes NULL for it.
 */
struct xo_eval_prog_s;
typedef struct xo_eval_prog_s xo_eval_prog_t;
struct xo_tframe_s;
typedef struct xo_tframe_s xo_tframe_t;

/*
 * Opaque data context: only the implementation outside xo_filter.so knows
 * the real layout.  libxo's own implementation (using heap + xparse string
 * table) defines struct xo_filter_data_s inside filter/xo_filter.c.
 * Alternative backends (e.g. libpin, using parrotdb/paistr atoms) define
 * their own struct xo_filter_data_s in their own translation unit.
 */
struct xo_filter_data_s;
typedef struct xo_filter_data_s xo_filter_data_t;

/*
 * Strongly-typed interned name id stored inside trie nodes.  The core
 * never interprets ni_id; only the data implementation does.  For the
 * default backend ni_id is an xo_xparse_str_id_t (string-table offset).
 * For a libpin backend ni_id would be a paistr atom.
 */
typedef struct { uint32_t ni_id; } xo_name_id_t;

/*
 * Filter status type and values.  Also defined in libxo/xo_private.h for
 * internal use; duplicated here so external consumers (e.g. libpin) can
 * compare status values without pulling in the private header.
 */
#ifndef XO_STATUS_ZERO
typedef uint32_t xo_filter_status_t;
#define XO_STATUS_ZERO  0   /* not enabled / no filter loaded */
#define XO_STATUS_FULL  1   /* fully matched: let output flow */
#define XO_STATUS_TRACK 2   /* tracking path, no data output yet */
#define XO_STATUS_PRED  3   /* matched path; waiting for predicate data */
#define XO_STATUS_DEAD  4   /* no match possible under this subtree */
#define XO_STATUS_COND  5   /* FULL, if a pending predicate passes */
#define XO_STATUS_LIVE  6   /* a pending predicate passed (return only) */
#endif /* XO_STATUS_ZERO */

/*
 * Data operations vtable -- the "inner" ops (filter -> data representation),
 * complementing the existing "outer" ops (caller -> filter: open/close/status).
 *
 * xfdo_realloc / xfdo_free: replace xo_realloc/xo_free for trie storage.
 *     Routing trie allocation through the data context lets a pin backend
 *     place the compiled trie in an mmap region for persistence.
 *
 * xfdo_name_intern (optional, may be NULL):
 *     Called once per path step at trie-compile time to convert a name
 *     string into an xo_name_id_t.  If NULL, the core wraps the raw
 *     xparse string-table offset directly (correct for the default backend).
 *
 * xfdo_name_eq (required):
 *     Called in the hot path of xo_tmatch_open to compare a stored
 *     xo_name_id_t against an incoming tag string.  For the default backend
 *     this resolves the string-table offset and calls xo_streqn; for a
 *     pin backend it interns the tag and compares atoms.
 *
 * xfdo_error (optional, may be NULL):
 *     Called to report a compile-time or evaluation-time error for the
 *     expression owned by this data context ('fmt'/'vap' are a printf-style
 *     message).  When NULL, no error is reported for that data context.
 *
 * xfdo_find_function (optional, may be NULL):
 *     Called by xo_eval_compile_function() when 'name' (the literal token
 *     text, e.g. "slax:printf") does not match any built-in in
 *     xo_eval_functions[].  A backend that supports dynamically-loaded
 *     extension functions resolves the prefix, loads the extension if
 *     needed, looks up 'name', and returns an xo_eval_ext_fn_t ready to
 *     call, along with the function's arity ('*nargs', '*min_args', using
 *     the same -1/min_args convention as xo_eval_func_map_t).  Returns NULL
 *     if nothing resolves the name (compile then fails exactly as it does
 *     today).  When NULL, no such fallback is attempted.
 */
typedef uint32_t xo_eval_ext_vtype_t;
#define XO_EVAL_EXT_STRING  0
#define XO_EVAL_EXT_NUMBER  1
#define XO_EVAL_EXT_BOOLEAN 2
#define XO_EVAL_EXT_MISSING 3
#define XO_EVAL_EXT_NODESET 4
#define XO_EVAL_EXT_ERROR   5	/* Call failed; xee_str is a message or NULL */

/*
 * Node-sets are owned by the backend.  libxo holds a node-set as an
 * opaque handle and a node as an opaque id; 0 means "none" for both.
 */
typedef uint32_t xo_eval_ns_t;
typedef uint32_t xo_eval_node_t;

typedef struct xo_eval_ext_value_s {
    xo_eval_ext_vtype_t xee_type;
    union {
        const char *xee_str;	/* STRING; ERROR's optional message */
        double      xee_num;
        int         xee_bool;
        xo_eval_ns_t xee_ns;	/* XO_EVAL_EXT_NODESET; caller owns it */
    };
} xo_eval_ext_value_t;

/* Axes for xfdo_step */
typedef uint8_t xo_eval_axis_t;
#define XO_AXIS_SELF			1
#define XO_AXIS_CHILD			2
#define XO_AXIS_ATTRIBUTE		3
#define XO_AXIS_PARENT			4
#define XO_AXIS_ANCESTOR		5
#define XO_AXIS_ANCESTOR_OR_SELF	6
#define XO_AXIS_DESCENDANT		7
#define XO_AXIS_DESCENDANT_OR_SELF	8
#define XO_AXIS_FOLLOWING_SIBLING	9
#define XO_AXIS_PRECEDING_SIBLING	10

/*
 * Node tests for xfdo_step.  For XO_NTEST_NAME, xfdo_step gets the
 * name as written ("ns:a"); for XO_NTEST_NAME_ANY_NS, just the local
 * name ("a" from "*:a"), which matches a node of that local name in
 * any namespace or none.  For XO_NTEST_PI, it gets the target from
 * processing-instruction("t"), or NULL for any target.
 */
typedef uint8_t xo_eval_ntest_t;
#define XO_NTEST_NAME	1	/* A name */
#define XO_NTEST_STAR	2	/* "*" */
#define XO_NTEST_TEXT	3	/* "text()" */
#define XO_NTEST_NODE	4	/* "node()" */
#define XO_NTEST_COMMENT 5	/* "comment()" */
#define XO_NTEST_PI	6	/* "processing-instruction()" */
#define XO_NTEST_NAME_ANY_NS 7	/* "*:name": the local name, any namespace */

/*
 * The XPath context for xo_eval_prog_run_ctx and xo_eval_prog_run_nodes:
 * the context node, its position and the context size.  "." reads the
 * node, and position() and last() read the other two.
 */
typedef struct xo_eval_ctx_s {
    xo_eval_node_t xec_node;
    uint32_t xec_position;
    uint32_t xec_size;
} xo_eval_ctx_t;

typedef xo_eval_ext_value_t
    (*xo_eval_ext_fn_t)(xo_filter_data_t *dp, int argc, const char **argv);

/*
 * An extension function that takes typed arguments.  libxo owns the
 * arguments: strings and node-sets are valid only during the call, and
 * the function must not free them.
 */
typedef xo_eval_ext_value_t
    (*xo_eval_ext_fn2_t)(xo_filter_data_t *dp, int argc,
			 const xo_eval_ext_value_t *argv);

#define XO_FILTER_DATA_OPS_VERSION 9

typedef struct xo_filter_data_ops_s {
    uint32_t       xfdo_version;
    void        *(*xfdo_realloc)(xo_filter_data_t *, void *, size_t);
    void         (*xfdo_free)(xo_filter_data_t *, void *);
    xo_name_id_t (*xfdo_name_intern)(xo_filter_data_t *,
				     const char *, ssize_t);	/* optional */
    int          (*xfdo_name_eq)(xo_filter_data_t *, xo_name_id_t,
				 const char *, ssize_t);
    /*
     * xfdo_value_of (optional, may be NULL):
     *     Called by xo_eval_attribute / xo_eval_path to look up the value
     *     of a named field in the current element context.  'name' may be
     *     a single name or a '/'-separated compound path (e.g. "life-span/born").
     *     Returns a NUL-terminated string valid until the next xfdo_value_of
     *     call, or NULL if the field is not present.  When NULL, the core
     *     falls back to xo_filter_attr_find / xo_filter_key_find (xtf_keys).
     */
    const char *(*xfdo_value_of)(xo_filter_data_t *, const char *, ssize_t);
    /*
     * xfdo_variable_of (optional, may be NULL):
     *     Called by xo_eval_variable to resolve an XPath variable reference
     *     ($name) to its current string value.  'name' is the variable name
     *     with the leading '$' already stripped.  Returns a NUL-terminated
     *     string valid until the next xfdo_variable_of call, or NULL if the
     *     variable is unbound.  When NULL (the default backend has no
     *     notion of variables), a $name reference always evaluates as
     *     missing.
     */
    const char *(*xfdo_variable_of)(xo_filter_data_t *, const char *, ssize_t);
    /*
     * xfdo_event_open / xfdo_event_close (optional, may be NULL):
     *     Called by xo_filter immediately after pushing / popping a frame,
     *     with the same tag and tlen that triggered the event.  The backend
     *     can maintain a parallel depth-tracking stack so xfdo_value_of
     *     knows which retained node is current.  Both are NULL-checked before
     *     calling; existing backends that do not set them are unaffected.
     */
    void (*xfdo_event_open)(xo_filter_data_t *, const char *, ssize_t);
    void (*xfdo_event_close)(xo_filter_data_t *, const char *, ssize_t);
    /*
     * xfdo_destroy (optional, may be NULL):
     *     Called with the data context once, when the owning filter is
     *     destroyed (xo_filter_destroy_standalone / the "destroy" op),
     *     after the trie and all other filter-owned state have already
     *     been freed.  Lets a backend release whatever heap state it
     *     keeps inside its xo_filter_data_t (and, if it allocated the
     *     struct itself, the struct too).  See xo_filter_create_with_data.
     */
    void (*xfdo_destroy)(xo_filter_data_t *);
    void (*xfdo_error)(xo_filter_data_t *, const char *fmt, va_list vap);
    xo_eval_ext_fn_t (*xfdo_find_function)(xo_filter_data_t *,
                                            const char *name,
                                            int *nargs, int *min_args);

    /*
     * Version 7: node-sets.  A backend that sets these gives libxo real
     * node-sets: xfdo_ns_alloc, xfdo_ns_free, xfdo_ns_append,
     * xfdo_ns_count, xfdo_ns_get and xfdo_string_value are needed
     * together, and the rest are optional.  libxo reads them only
     * when xfdo_version is 7 or more.
     *
     * xfdo_ns_copy may share the set (with a reference count), since
     * libxo never changes a set after it's built.  xfdo_ns_get's index
     * is 0-based.  xfdo_step appends the nodes on "axis" from "node"
     * that pass the test, in axis order, and returns -1 on failure.
     * xfdo_string_value and xfdo_node_name return a string valid until
     * the next call to the same op.  xfdo_variable_value is used before
     * xfdo_variable_of when set; it gives XO_EVAL_EXT_ERROR for a name
     * with no binding, which fails the evaluation ("the variable '$x'
     * is undefined", with xee_str as an optional note).
     */
    xo_eval_ns_t (*xfdo_ns_alloc)(xo_filter_data_t *);
    void (*xfdo_ns_free)(xo_filter_data_t *, xo_eval_ns_t);
    int (*xfdo_ns_append)(xo_filter_data_t *, xo_eval_ns_t, xo_eval_node_t);
    uint32_t (*xfdo_ns_count)(xo_filter_data_t *, xo_eval_ns_t);
    xo_eval_node_t (*xfdo_ns_get)(xo_filter_data_t *, xo_eval_ns_t,
				  uint32_t);
    xo_eval_ns_t (*xfdo_ns_copy)(xo_filter_data_t *, xo_eval_ns_t);
    int (*xfdo_step)(xo_filter_data_t *, xo_eval_node_t, xo_eval_axis_t,
		     xo_eval_ntest_t, const char *name, ssize_t len,
		     xo_eval_ns_t);
    const char *(*xfdo_string_value)(xo_filter_data_t *, xo_eval_node_t);
    const char *(*xfdo_node_name)(xo_filter_data_t *, xo_eval_node_t);
    int (*xfdo_doc_compare)(xo_filter_data_t *, xo_eval_node_t,
			    xo_eval_node_t);
    xo_eval_ext_value_t (*xfdo_variable_value)(xo_filter_data_t *,
					       const char *, ssize_t);

    /*
     * Version 8: typed extension functions.  xfdo_find_function2 is
     * xfdo_find_function with typed arguments: numbers, booleans and
     * missing values keep their types, and a node-set is passed as the
     * backend's own handle (when the backend has node-set ops).  It's
     * tried before xfdo_find_function.  libxo reads it only when
     * xfdo_version is 8 or more.
     */
    xo_eval_ext_fn2_t (*xfdo_find_function2)(xo_filter_data_t *,
					     const char *name,
					     int *nargs, int *min_args);

    /*
     * Version 9: xfdo_node_ns_uri (optional, may be NULL) returns the
     * namespace URI of a node, for namespace-uri(), or "" (or NULL)
     * when it has none.  Like xfdo_node_name, which gives the node's
     * qualified name, the string is valid until the next call.  libxo
     * reads it only when xfdo_version is 9 or more.
     */
    const char *(*xfdo_node_ns_uri)(xo_filter_data_t *, xo_eval_node_t);
} xo_filter_data_ops_t;

/* Default data ops: heap allocation + xparse string-table name resolution */
extern xo_filter_data_ops_t xo_filter_data_ops_default;

/*
 * The string value of a typed argument, as XPath's string() makes it
 * and as the string-only hook gets it.  A node-set needs the backend's
 * node-set ops in 'ops'.  A missing value is "".  The caller frees the
 * result with xo_free().
 */
char *
xo_eval_ext_string (xo_filter_data_t *dp, xo_filter_data_ops_t *ops,
		    const xo_eval_ext_value_t *xeep);

#define XO_FILTER_DEFAULT_ARGS xop, xfp
#define XO_FILTER_DEFAULT_SIGNATURE \
    xo_handle_t *xop XO_UNUSED, xo_filter_t *xfp XO_UNUSED

#define XO_FILTER_DEFAULT_TAG_ARGS xop, xfp, tag
#define XO_FILTER_DEFAULT_TAG_SIGNATURE \
    xo_handle_t *xop XO_UNUSED, xo_filter_t *xfp XO_UNUSED, \
	const char *tag XO_UNUSED

/*
 * The outer ops (caller -> filter: open_container/close/key/get_status/...)
 * reference internal libxo types (xo_filter_status_t, XO_ENCODER_HANDLER_ARGS)
 * that are not available to external consumers.  Guard the include so that
 * code outside xo_filter.so can include this header for the data-ops types
 * without pulling in the internal ops declarations.
 */
#include "xo_filter_ops.h"

void
xo_set_filter_data (xo_handle_t *xop, xo_filter_t *);

struct xo_filter_s *
xo_get_filter_data (xo_handle_t *xop, int create);

xo_filter_t *
xo_filter_create (xo_handle_t *xop);

/*
 * Create a filter with a caller-supplied data context and ops vtable.
 * Used by non-libxo consumers (e.g. libpin) that want to plug in their
 * own name interning and trie storage.  The caller owns the data struct
 * and ops; the filter never frees either directly, though it does call
 * ops->xfdo_destroy(dp), if set, when the filter itself is destroyed, so
 * the backend can release heap state it keeps inside the data struct
 * (and free the struct itself, if the backend allocated it).
 */
xo_filter_t *
xo_filter_create_with_data (xo_handle_t *xop, xo_filter_data_t *dp,
			     xo_filter_data_ops_t *ops);

struct xo_xparse_data_s *
xo_filter_xparse_data (xo_handle_t *xop, xo_filter_t *xfp);

/*
 * Send the filter's parse and compile warnings (including why a path
 * was refused) to 'func' instead of the handle; NULL restores that.
 */
typedef void (*xo_filter_warn_func_t)(void *data, const char *fmt,
				      va_list vap);

void
xo_filter_set_warn_func (xo_filter_t *xfp, xo_filter_warn_func_t func,
			 void *data);

/*
 * Parse expr as a single XPath expression (rather than the usual union
 * of location paths) into xfp's parse data.  Returns the root node id
 * of the expression, suitable as the 'root' for xo_eval_compile(), or
 * -1 on failure.
 */
ssize_t
xo_filter_parse_expr (xo_handle_t *xop, xo_filter_t *xfp, const char *expr);

/*
 * After a failed xo_filter_parse_expr, the byte offset in the
 * expression of the token where the first error was found (the
 * expression's length for an unexpected end).  Returns -1 if no
 * error was recorded.
 */
ssize_t
xo_filter_parse_error_offset (xo_filter_t *xfp);

/* Return the opaque data pointer set by xo_filter_create_with_data. */
xo_filter_data_t *
xo_filter_get_data_ptr (xo_filter_t *xfp);

/*
 * Return TRUE if 'name' is one of the evaluator's own functions, for
 * a backend's function-available().  The node-set functions count
 * only for a backend with node-set ops ('ops').
 */
int
xo_eval_func_is_builtin (xo_filter_data_ops_t *ops, const char *name);

/*
 * A number as XPath's string() writes it ("2", "0.1", "NaN").  The
 * caller frees the result.
 */
char *
xo_eval_number_string (double val);

/*
 * The XPath context of the evaluation now running: an extension
 * function uses it to find the context node it was called at.
 */
const xo_eval_ctx_t *
xo_filter_eval_context (xo_filter_t *xfp);

/* Return the ops vtable set by xo_filter_create_with_data. */
xo_filter_data_ops_t *
xo_filter_get_data_ops (xo_filter_t *xfp);

#ifdef LIBXO_NEED_FILTERS
#define XO_FILTER_INIT_RETURN_TYPE int
#define XO_FILTER_INIT_SIGNATURE int version UNUSED, xo_filter_ops_t *ops UNUSED

typedef XO_FILTER_INIT_RETURN_TYPE
    (*xo_filter_init_func_t)(XO_FILTER_INIT_SIGNATURE);

#define XO_FILTER_INIT_FUNC "xo_filter_init"

XO_FILTER_INIT_RETURN_TYPE
xo_filter_init (XO_FILTER_INIT_SIGNATURE);

void
xo_setup_filter_lib_test (int version, xo_filter_ops_t *ops);

void
xo_filter_setup_test (void);
#endif /* LIBXO_NEED_FILTERS */

/*
 * Direct-call filter ops for non-libxo callers (e.g. libpin) that hold an
 * xo_filter_t * from xo_filter_create_with_data() and drive the FSM
 * themselves rather than going through the dlopen vtable.
 *
 * xop may be NULL; it is only used for debug logging inside the filter.
 *
 * xo_filter_walk_open / xo_filter_walk_close:
 *   Must be called in exact sync with the element stream (every open needs
 *   a matching close) to keep the filter's frame-stack depth correct.
 *   xo_filter_walk_close force-resolves a predicate still pending on the
 *   closing element and returns FULL if it matched, or XO_STATUS_LIVE if
 *   it passed a predicate on a path that continues below the element.
 *
 * xo_filter_walk_open_field:
 *   Like xo_filter_walk_open, for a leaf element with its value, so a
 *   predicate on the leaf itself (e.g. "cost[. > 450]") can be decided;
 *   one still pending is resolved at once.  Close it with
 *   xo_filter_walk_close.
 *
 * xo_filter_walk_key:
 *   Feed a key/attribute name+value so predicates can be evaluated when
 *   xfdo_value_of is NULL.  When xfdo_value_of is set, the backend handles
 *   value lookup directly and xo_filter_walk_key need not be called.
 *   Returns the status after the key, or XO_STATUS_LIVE as for
 *   xo_filter_walk_close.
 *
 * XO_STATUS_LIVE (a return value only, never the status) means content
 * seen under the element while its predicate was pending (status COND)
 * is now wanted.
 *
 * xo_filter_walk_status:
 *   Query the current match status after xo_filter_walk_open.
 *   XO_STATUS_FULL  -> subtree matched; keep it.
 *   XO_STATUS_TRACK -> on a partial path; continue tracking.
 *   XO_STATUS_PRED  -> path matched; waiting for predicate data.
 *   XO_STATUS_DEAD  -> no match possible; discard the subtree.
 *   XO_STATUS_COND  -> matched, if an enclosing pending predicate passes.
 *
 * xo_filter_walk_add:
 *   Parse and compile an XPath match expression into the filter.
 *   May be called multiple times; each call accumulates another pattern.
 */
int xo_filter_walk_open (xo_handle_t *xop, xo_filter_t *xfp,
			  const char *tag, ssize_t tlen);
int xo_filter_walk_open_field (xo_handle_t *xop, xo_filter_t *xfp,
				const char *tag, ssize_t tlen,
				const char *value, ssize_t vlen);
int xo_filter_walk_close (xo_handle_t *xop, xo_filter_t *xfp,
			   const char *tag, ssize_t tlen);
int xo_filter_walk_key (xo_handle_t *xop, xo_filter_t *xfp,
			 const char *tag, ssize_t tlen,
			 const char *value, ssize_t vlen);
int xo_filter_walk_attr (xo_handle_t *xop, xo_filter_t *xfp,
			  const char *tag, ssize_t tlen,
			  const char *value, ssize_t vlen);
xo_filter_t *xo_filter_create_standalone (void);
void xo_filter_destroy_standalone (xo_filter_t *xfp);
xo_filter_status_t xo_filter_walk_status (xo_handle_t *xop, xo_filter_t *xfp);
int xo_filter_walk_add (xo_handle_t *xop, xo_filter_t *xfp, const char *xpath);

/*
 * Like xo_filter_walk_add but associates a backend-opaque action id with
 * the pattern's terminal trie node.  When the filter reports XO_STATUS_FULL,
 * xo_filter_walk_get_action() returns that id so the caller can dispatch
 * directly without consulting a secondary rulebook.  action==0 means "no
 * action attached" (same as xo_filter_walk_add).
 */
int xo_filter_walk_add_with_action (xo_handle_t *xop, xo_filter_t *xfp,
				     const char *xpath, uint32_t action);

/*
 * Like xo_filter_walk_add_with_action but also records the XSLT priority and
 * import precedence of this pattern.  When two patterns registered into the
 * same filter collide on the same trie node (same tag name/position, e.g.
 * "author" and "author[life-span/born]", or the same pattern redefined by
 * an importing stylesheet), XSLT's conflict-resolution rule decides which
 * one's action/predicate wins the node: higher import_prec wins outright;
 * only when import_prec ties does priority decide.  The loser still matches
 * structurally, so a caller that also keeps a separate by-name fallback (as
 * libpin's Patricia tree does) can still dispatch it when the winner's
 * predicate resolves false.
 */
int xo_filter_walk_add_with_action_priority (xo_handle_t *xop, xo_filter_t *xfp,
					     const char *xpath, uint32_t action,
					     double priority, int16_t import_prec);

/*
 * Like xo_filter_walk_add_with_action_priority, but for a pattern
 * that's already parsed: 'alt' is a node in 'src_xdp' (one alternative
 * from xo_eval_union_alts, or a whole union).  The tree is copied into
 * the filter's own parse data, so 'src_xdp' can be the filter's own or
 * another's, and needn't outlive the call.  A filter sees only
 * elements, so a node() step of the pattern goes in as "*".
 */
int
xo_filter_add_parsed (xo_handle_t *xop, xo_filter_t *xfp,
		      struct xo_xparse_data_s *src_xdp, ssize_t alt,
		      uint32_t action, double priority, int16_t import_prec);

/*
 * Return the action id recorded when the last XO_STATUS_FULL status was
 * computed.  Valid to call immediately after xo_filter_walk_status returns
 * XO_STATUS_FULL.  Returns 0 if no action was attached to the matched node.
 */
uint32_t xo_filter_walk_get_action (xo_handle_t *xop, xo_filter_t *xfp);

/*
 * Return the action id of the pattern whose predicate is being
 * evaluated, or 0 when none is.  A backend's xfdo_error can call it
 * to learn which pattern a run-time error came from.
 */
uint32_t xo_filter_pred_action (xo_filter_t *xfp);

/*
 * Return TRUE if the element just opened by xo_filter_walk_open matched
 * a pattern itself.  XO_STATUS_FULL also covers the descendants of a
 * matched element, which keep its action; this tells them apart.
 */
int
xo_filter_walk_matched (xo_handle_t *xop, xo_filter_t *xfp);

/*
 * Override the set of XPath grammar features this filter rejects at
 * compile time, replacing the library's own default list
 * (xo_filter_default_unsupported_features).  'features' is a
 * zero-terminated array of XO_XPF_* ids (see above); pass NULL to restore
 * the default list, or an empty list ({ 0 }) to reject nothing.  Must be
 * called before xo_filter_walk_add() / xo_filter_walk_add_with_action[_priority]()
 * to affect that call's compile.  Returns 0 on success, -1 on an unknown
 * feature id or allocation failure (the previous setting, if any, is left
 * in place on failure).
 */
int xo_filter_set_unsupported_features (xo_filter_t *xfp,
					  const int *features);

/*
 * Remove 'features' (a zero-terminated array of XO_XPF_* ids) from the
 * filter's current list of rejected features, so a caller can start
 * from the default list and allow a few.  An id not in the list is
 * ignored.  Returns 0 on success, -1 on an unknown feature id (the
 * list is then left unchanged).
 */
int
xo_filter_allow_features (xo_filter_t *xfp, const int *features);

/*
 * xo_eval_compile() / xo_eval_prog_destroy() / xo_eval_prog_run_simple():
 * the xo_eval engine's entry points for a non-libxo backend (e.g. libpin)
 * that wants to compile and run its own select=/test= scalar expressions
 * against the same XPath evaluator libxo's own predicate matcher uses,
 * without going through the trie/filter-walk machinery above.
 *
 * xo_eval_compile:
 *   Compile the expression rooted at 'root' (as produced by
 *   xo_xparse_parse_string(), declared in xo_xparse.h) into a flat,
 *   replayable program.  Returns NULL on a compile failure (unknown
 *   function, wrong arity, unsupported node type).  'dp'/'ops' are the
 *   same data-context pair passed to xo_filter_create_with_data(); a
 *   failure specific enough to explain is reported through ops->xfdo_error
 *   (if non-NULL), the same way evaluation-time errors are.  Pass NULL
 *   for both if there's no data context to report through (compile still
 *   fails the same way; it's just silent).  'root' is declared here as a
 *   plain ssize_t to avoid requiring "xo_xparse.h" in this header; it is
 *   numerically an xo_xparse_node_id_t (itself just a typedef of
 *   xo_off_t/ssize_t), as returned by xo_xparse_parse_string() -- a caller
 *   compiling its own expressions includes "xo_xparse.h" for that
 *   function and passes its result straight through.
 *
 * xo_eval_prog_destroy:
 *   Free a program returned by xo_eval_compile().  NULL-safe.
 *
 * xo_eval_prog_run_simple:
 *   Run a compiled program against 'xfp' (the filter whose data context
 *   supplies xfdo_value_of / xfdo_variable_of) and reduce its result to
 *   plain C types, so the caller never needs the internal xo_eval_value_t
 *   layout:
 *     - If the result is missing/invalid/unsupported (e.g. an unbound
 *       variable), returns NULL and sets *is_missingp (if non-NULL).
 *     - If the result is a native boolean (e.g. from a comparison or a
 *       boolean-returning function), returns NULL and sets *is_booleanp
 *       and *bool_valuep (if non-NULL), so a caller applying XPath
 *       truthiness (rather than "string is non-empty") can tell the two
 *       apart.
 *     - Otherwise returns a malloc'd, NUL-terminated string holding the
 *       XPath string-value of the result; the caller must free() it.
 *   'framep' is almost always NULL for a non-libxo backend; it only
 *   matters to expressions evaluated during libxo's own trie walk.
 */
xo_eval_prog_t *
xo_eval_compile (struct xo_xparse_data_s *xdp, ssize_t root,
		  xo_filter_data_t *dp, xo_filter_data_ops_t *ops);

/*
 * Line/col (1-based; 0 means unknown) of the AST node a failed
 * xo_eval_compile() call most recently blamed, stashed internally by
 * xo_eval_compile_fail() regardless of whether ops->xfdo_error is set.
 * For a caller (e.g. libpin) that invokes xo_eval_compile() directly
 * and gets only a bare failure return, this is the only way to recover
 * *where* in the source expression the failure points; call it
 * immediately after a failing xo_eval_compile() returns NULL.  The
 * location is per-thread and is cleared by each xo_eval_compile() call.
 */
void
xo_eval_compile_fail_location (unsigned *linep, unsigned *colp);

/*
 * The run-time twin of xo_eval_compile_fail_location(), for a backend's
 * xfdo_error or a caller just after a run: the line/col (relative to
 * the expression's text; 0 means unknown) of the node the most recent
 * run-time failure on this thread blamed, and its message as a head
 * (e.g. "function 'str:padding' failed") and a note (the reason), each
 * NULL when not known.  The strings are good until the next failure.
 */
void
xo_eval_run_fail_info (unsigned *linep, unsigned *colp, const char **headp,
		       const char **notep);

void
xo_eval_prog_destroy (xo_eval_prog_t *prog);

/*
 * xo_eval_reach:
 *   Report which part of the document the expression rooted at 'root'
 *   can read, relative to its context node, for a streaming backend
 *   that has to decide what to keep.  The result is a mask of
 *   XO_REACH_* bits; XO_REACH_SELF (0) means only the context node's
 *   name and attributes.  XO_REACH_OTHER means anything past the
 *   context node's subtree and its ancestors' names and attributes:
 *   other axes, an absolute path, a step down from an ancestor, an
 *   ancestor's string value, or key() or id().  For it,
 *   *whyp (if non-NULL) names the first such use, and *linep and
 *   *colp locate it.  'value' says the result's string value is used, as
 *   opposed to only its existence.  document() reads only its
 *   arguments, since its nodes are in another tree; so does a path
 *   that starts with a call to it.
 */
typedef uint8_t xo_eval_reach_t;
#define XO_REACH_SELF		0	/* Context node and its attributes */
#define XO_REACH_SUBTREE	(1<<0)	/* Descendants of the context node */
#define XO_REACH_SPINE		(1<<1)	/* Ancestors' names and attributes */
#define XO_REACH_OTHER		(1<<2)	/* Anything else */
#define XO_REACH_MISC		(1<<3)	/* Only from xrh_body: the body
					   reads comments or PIs */

/* 'value' for nodes that are copied, so their subtrees' misc is read */
#define XO_REACH_VALUE_COPY	2

xo_eval_reach_t
xo_eval_reach (struct xo_xparse_data_s *xdp, ssize_t root, int value,
		const char **whyp, unsigned *linep, unsigned *colp);

/*
 * xo_eval_reach_set_hook:
 *   Give xo_eval_reach a way to learn what a function's body reads,
 *   for a backend with functions of its own (e.g. func:function).
 *   For each call by name, other than key(), id() and document(),
 *   xrh_body returns the body's reach relative to the call's context
 *   node, which is added to the reach of the arguments; it returns
 *   XO_REACH_SELF for a function it doesn't know.  For XO_REACH_OTHER,
 *   it may set *whyp to say why.  XO_REACH_MISC says the body reads
 *   misc (see xrn_misc_fn), which counts as all misc in the call's
 *   context's subtree.  The hook is not copied, so it must
 *   outlive its use; NULL removes it.
 */
typedef xo_eval_reach_t (*xo_eval_reach_body_func_t)(void *opaque,
						    const char *name,
						    const char **whyp);

typedef struct xo_eval_reach_hook_s {
    xo_eval_reach_body_func_t xrh_body; /* Reach of a function's body */
    void *xrh_opaque;		/* Passed to xrh_body */
} xo_eval_reach_hook_t;

void
xo_eval_reach_set_hook (struct xo_xparse_data_s *xdp,
			const xo_eval_reach_hook_t *hookp);

/*
 * xo_eval_reach_depth:
 *   xo_eval_reach for a context node that lies at least 'depth'
 *   levels below the node the reach is measured from (a loop item,
 *   from its template's context), so a ".." that stays at or below
 *   that node is in the subtree, as is a sibling of a node below it.
 *   If 'levelp' is non-NULL, it gets the least level of the result's
 *   nodes below that node, when the expression is a path that stays
 *   at or below it, and -1 otherwise.
 *
 *   'doc_depth' is the base node's depth in the document (0 for the
 *   document node), or -1 if unknown.  An absolute path starts that
 *   many levels above the base, and its step to the root element
 *   reads the spine; a leading "//" is allowed only from the document
 *   node.
 *
 *   If 'xrnp' is non-NULL, its function is told which nodes below the
 *   base node the expression reads, by their names from the base down:
 *   (names, count, FALSE) for the element at the end of that path, and
 *   (names, count, TRUE) for its whole subtree.  xrn_names holds the
 *   context's names on entry, and the result's on return, with
 *   xrn_known saying how many are known; a deeper level's read is
 *   reported as the whole subtree at the last known one.  Nothing is
 *   reported for a path that starts at a variable.
 *
 *   If xrn_misc_fn is set, it is told which comments and processing
 *   instructions ("misc") the expression reads.  A path reads misc
 *   when its last step is comment(), processing-instruction() or
 *   node() on the child axis, giving (names, count, FALSE) for the
 *   misc children of the step's parent, or on a descendant axis,
 *   giving (names, count, TRUE) for all misc in its subtree.  With
 *   XO_REACH_VALUE_COPY, a path's nodes are copied, so all misc in
 *   their subtrees is read.  A count of -1 means the place isn't
 *   known: 'var' then names the variable (without "$") the nodes
 *   come from, or is NULL for a read that may lie anywhere.  On
 *   entry, xrn_var names the variable the context's nodes come from,
 *   when xrn_known is -1; on return, the variable the result comes
 *   from.  Either may be NULL.
 *
 *   If xrn_star is set, a "*" step on the child axis is named "*",
 *   as if it were a name, instead of reading its parent's subtree;
 *   the caller takes "*" to match any element.
 */
typedef void (*xo_eval_reach_fn_t)(void *opaque, const char **names,
				   int count, int all);
typedef void (*xo_eval_reach_misc_func_t)(void *opaque, const char **names,
					  int count, int all,
					  const char *var);

#define XO_REACH_NAMES_MAX 32	/* Levels named below the base node */

typedef struct xo_eval_reach_names_s {
    xo_eval_reach_fn_t xrn_fn;	/* Called for each read */
    void *xrn_opaque;		/* Passed to xrn_fn */
    const char **xrn_names;	/* XO_REACH_NAMES_MAX entries */
    int xrn_known;		/* Names known in xrn_names, or -1 for none */
    xo_eval_reach_misc_func_t xrn_misc_fn; /* Called for each misc read */
    const char *xrn_var;	/* Variable the nodes come from, or NULL */
    int xrn_star;		/* Name a "*" child step "*" */
} xo_eval_reach_names_t;

xo_eval_reach_t
xo_eval_reach_depth (struct xo_xparse_data_s *xdp, ssize_t root, int value,
		      int depth, int doc_depth, int *levelp,
		      xo_eval_reach_names_t *xrnp,
		      const char **whyp, unsigned *linep, unsigned *colp);

/*
 * xo_eval_walk:
 *   Walk the expression rooted at 'root', calling 'fn' for each use a
 *   backend may need to check or rewrite:
 *
 *   - XO_EVAL_WALK_PATH: a path or filter expression whose base is a
 *     variable or a function call, with steps or predicates after it
 *     ("$v/a", "($v)[1]", "f($x)/b").  xew_var is the variable's name
 *     (no "$"), seen through parentheses, or xew_func the function's
 *     name, as written.  xew_steps says steps follow the base, as
 *     opposed to only predicates.
 *   - XO_EVAL_WALK_CALL: a call of a function by name.  xew_func is
 *     its name, as written, and xew_args its argument count; xew_var
 *     is the variable's name when the only argument is a bare
 *     variable, seen through parentheses.  xew_str is the first
 *     argument's value when it's a string literal.
 *   - XO_EVAL_WALK_LPATH: a location path, relative or absolute,
 *     or a lone step ("@x", ".").  xew_node is the path, for
 *     xo_eval_path_steps.  The steps of a path aren't reported on
 *     their own, but their predicates are walked.
 *   - XO_EVAL_WALK_VAR: a variable reference.  xew_var is its name
 *     (no "$").
 *   - XO_EVAL_WALK_UNION: a bare variable that is an operand of "|"
 *     ("$v | a"), seen through parentheses.  xew_var is its name (no
 *     "$").  It's reported before the operand's own XO_EVAL_WALK_VAR.
 *
 *   xew_node is the node reported (the base, for a path), and
 *   xew_line and xew_col locate it.  A non-zero return from 'fn' stops
 *   the walk, and xo_eval_walk returns it; otherwise it returns 0.
 */
#define XO_EVAL_WALK_PATH	1	/* A path from a variable or call */
#define XO_EVAL_WALK_CALL	2	/* A function call */
#define XO_EVAL_WALK_LPATH	3	/* A location path */
#define XO_EVAL_WALK_VAR	4	/* A variable reference */
#define XO_EVAL_WALK_UNION	5	/* A variable operand of "|" */

typedef struct xo_eval_walk_s {
    int xew_kind;		/* XO_EVAL_WALK_* */
    const char *xew_var;	/* Variable name, or NULL */
    const char *xew_func;	/* Function name, or NULL */
    const char *xew_str;	/* First argument, if a literal (CALL) */
    int xew_args;		/* Argument count (CALL) */
    int xew_steps;		/* Steps follow the base (PATH) */
    ssize_t xew_node;		/* Node reported */
    unsigned xew_line;		/* Line of xew_node */
    unsigned xew_col;		/* Column of xew_node */
} xo_eval_walk_t;

typedef int (*xo_eval_walk_func_t)(void *opaque, const xo_eval_walk_t *xewp);

int
xo_eval_walk (struct xo_xparse_data_s *xdp, ssize_t root,
	      xo_eval_walk_func_t fn, void *opaque);

/*
 * xo_eval_copy_tree:
 *   Copy the tree at 'root' into the same parse data, so a caller can
 *   change the copy and leave the original as it is.  Returns the
 *   copy's id, or -1.
 *
 * xo_eval_set_func_name:
 *   Give the function call at 'id' (an XO_EVAL_WALK_CALL's xew_node)
 *   a new name.  Don't call it from inside xo_eval_walk, since the
 *   walk's strings may move.  Returns 0, or -1 if 'id' isn't a call.
 */
ssize_t
xo_eval_copy_tree (struct xo_xparse_data_s *xdp, ssize_t root);

int
xo_eval_set_func_name (struct xo_xparse_data_s *xdp, ssize_t id,
		       const char *name);

/*
 * Read-only views of a parse tree, so a caller can ask what an
 * expression is without scanning its text.  Node ids belong to the
 * parse data the expression was parsed into, and the strings returned
 * point into it, so they last as long as it does.
 *
 * xo_eval_expr_info:
 *   Fill in *xexp with the kind of the expression at 'root', seen
 *   through parentheses.  xex_node is the node the kind was taken
 *   from.  For a literal, xex_name is its value (no quotes); for a
 *   number, its text; for a
 *   variable, its name (no "$"); for a call, the function's name, as
 *   written, with its argument count in xex_argc.  A path is a
 *   location path, a lone step ("@x", "."), or a path or filter
 *   expression with a primary base ("$v/a", "f()[1]").  Returns -1 for
 *   a bad root, else 0.
 *
 * xo_eval_union_alts:
 *   Store up to 'max' alternatives of the union at 'root' in 'ids' and
 *   return the number there are, which may be more than 'max'.  An
 *   expression that isn't a union is its own single alternative.
 *
 * xo_eval_call_args:
 *   Store up to 'max' argument expressions of the function call at
 *   'call' in 'ids', first one first, and return the number there
 *   are, or -1 if 'call' isn't a call.
 *
 * xo_eval_filter_parts:
 *   For a filter expression, a primary base with only predicates
 *   after it ("(a/b)[1]", "$v[2]"), store the base in *basep and up
 *   to 'max' predicate expressions in 'ids', and return the number of
 *   predicates.  Returns -1 for anything else, such as a location
 *   path or a base with steps after it.
 *
 * xo_eval_step_preds:
 *   Store up to 'max' predicate expressions of the step 'xesp' (from
 *   xo_eval_path_steps) in 'ids', first one first, and return the
 *   number there are.  Each is the predicate's expression, not its
 *   brackets, so it can go to xo_eval_reach or xo_eval_walk.
 *
 * xo_eval_path_steps:
 *   Describe the location path at 'path' (a C_PATH or a lone step),
 *   storing up to 'max' steps in 'steps' and returning the number
 *   there are.  *absp says the path starts at the root, with "/" or
 *   "//".  A "//" isn't a step: XESF_DESCENDANT marks the step after
 *   it.  A name is split at its prefix ("ns:a" gives xes_prefix "ns",
 *   xes_prefix_len 2, xes_name "a").  "*:a" gives XO_NTEST_NAME_ANY_NS,
 *   with xes_name "a" and no prefix.  Returns -1 for a path with a
 *   primary base ("$v/a", "(a|b)/c") or a step we can't describe.
 */
typedef uint8_t xo_eval_kind_t;
#define XO_EKIND_OTHER		0 /* Anything else (operators, ...) */
#define XO_EKIND_LITERAL	1 /* A quoted string */
#define XO_EKIND_NUMBER		2 /* A number */
#define XO_EKIND_VARIABLE	3 /* A variable reference */
#define XO_EKIND_PATH		4 /* A location path or path expression */
#define XO_EKIND_CALL		5 /* A function call */
#define XO_EKIND_UNION		6 /* A union of alternatives */

typedef struct xo_eval_expr_info_s {
    xo_eval_kind_t xex_kind;	/* XO_EKIND_* */
    int xex_argc;		/* Argument count (CALL) */
    const char *xex_name;	/* Literal, variable or function name */
    ssize_t xex_node;		/* Node the kind was taken from */
} xo_eval_expr_info_t;

typedef uint8_t xo_xesf_flags_t;
#define XESF_DESCENDANT	(1<<0)	/* A "//" comes before this step */

typedef struct xo_eval_step_s {
    ssize_t xes_node;		/* The step's node */
    xo_eval_axis_t xes_axis;	/* XO_AXIS_* */
    xo_eval_ntest_t xes_ntest;	/* XO_NTEST_* */
    xo_xesf_flags_t xes_flags;	/* XESF_* */
    const char *xes_prefix;	/* Namespace prefix, or NULL */
    size_t xes_prefix_len;	/* Length of xes_prefix */
    const char *xes_name;	/* Local name (NTEST_NAME*), a PI's
				   target (NTEST_PI), or NULL */
    ssize_t xes_pred;		/* First predicate, or 0 */
    int xes_pred_count;		/* Number of predicates */
} xo_eval_step_t;

int
xo_eval_expr_info (struct xo_xparse_data_s *xdp, ssize_t root,
		   xo_eval_expr_info_t *xexp);

ssize_t
xo_eval_union_alts (struct xo_xparse_data_s *xdp, ssize_t root,
		    ssize_t *ids, ssize_t max);

ssize_t
xo_eval_call_args (struct xo_xparse_data_s *xdp, ssize_t call,
		   ssize_t *ids, ssize_t max);

ssize_t
xo_eval_filter_parts (struct xo_xparse_data_s *xdp, ssize_t root,
		      ssize_t *basep, ssize_t *ids, ssize_t max);

ssize_t
xo_eval_path_steps (struct xo_xparse_data_s *xdp, ssize_t path,
		    xo_eval_step_t *steps, ssize_t max, int *absp);

ssize_t
xo_eval_step_preds (struct xo_xparse_data_s *xdp,
		    const xo_eval_step_t *xesp, ssize_t *ids, ssize_t max);

/*
 * xo_eval_compile_pattern:
 *   Compile the match pattern alternative at 'alt' (one alternative;
 *   split a union with xo_eval_union_alts) into a program that tests
 *   the context node, giving a boolean.  Steps are matched from the
 *   last one up through the node's ancestors; a "//" between steps
 *   tries each ancestor.  An absolute pattern ("/a/b") requires the
 *   first step's node to have no element parent.  Only child-axis
 *   steps with a name, "*", text(), node() or comment() test are
 *   supported.  Needs a backend with node-set ops (xfdo_step).
 *   Returns NULL on failure, reported through (dp, ops).
 */
xo_eval_prog_t *
xo_eval_compile_pattern (struct xo_xparse_data_s *xdp, ssize_t alt,
			 xo_filter_data_t *dp, xo_filter_data_ops_t *ops);

char *
xo_eval_prog_run_simple (xo_handle_t *xop, xo_filter_t *xfp,
			  xo_tframe_t *framep, struct xo_xparse_data_s *xdp,
			  xo_eval_prog_t *prog,
			  int *is_booleanp, int *bool_valuep,
			  int *is_missingp);

/*
 * xo_eval_prog_run_ctx:
 *   xo_eval_prog_run_simple with no frame and the given XPath context,
 *   for a backend with node-set ops.  A node-set result is reduced to
 *   its string value.
 *
 * xo_eval_prog_run_nodes:
 *   Run a program whose result should be a node-set and return its
 *   handle, which the caller owns and frees with xfdo_ns_free.  If the
 *   result is not a node-set, returns 0 and sets *not_nodesetp (if
 *   non-NULL); a missing or invalid result sets *is_missingp.
 *
 * xo_eval_prog_run_value:
 *   Run a program and return its result as a node-set (whose handle the
 *   caller owns), a boolean, a number, missing, or a string.  A string
 *   is malloc'd and also returned in *strp, which the caller frees.  A
 *   number also gives its XPath string value in *strp.  *strp is NULL
 *   for any other result.
 */
char *
xo_eval_prog_run_ctx (xo_handle_t *xop, xo_filter_t *xfp,
		       struct xo_xparse_data_s *xdp, xo_eval_prog_t *prog,
		       const xo_eval_ctx_t *ctxp,
		       int *is_booleanp, int *bool_valuep,
		       int *is_missingp);

xo_eval_ns_t
xo_eval_prog_run_nodes (xo_handle_t *xop, xo_filter_t *xfp,
			 struct xo_xparse_data_s *xdp, xo_eval_prog_t *prog,
			 const xo_eval_ctx_t *ctxp,
			 int *not_nodesetp, int *is_missingp);

xo_eval_ext_value_t
xo_eval_prog_run_value (xo_handle_t *xop, xo_filter_t *xfp,
			 struct xo_xparse_data_s *xdp, xo_eval_prog_t *prog,
			 const xo_eval_ctx_t *ctxp, char **strp);

#endif /* XO_FILTER_H */
