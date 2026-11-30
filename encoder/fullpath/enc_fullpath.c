/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2015-2026, Juniper Networks, Inc.
 * All rights reserved.
 * This SOFTWARE is licensed under the LICENSE provided in the
 * ../Copyright file. By downloading, installing, copying, or otherwise
 * using the SOFTWARE, you agree to be bound by the terms of that
 * LICENSE.
 * Phil Shafer, March 2024
 */

#include <unistd.h>
#include <stdint.h>
#include <string.h>

#include "xo.h"
#include "xo_encoder.h"
#include "xo_private.h"

#pragma GCC diagnostic ignored "-Waggregate-return"

#define FALLTHRU __attribute__((__fallthrough__))

/*
 * One frame per open container/instance: the leader length to restore
 * on close, and the fp_data length to truncate back to on DEADEND.
 */
typedef struct fullpath_frame_s {
    xo_off_t ff_leader_off;	/* Length of fp_leader before the open */
    xo_off_t ff_data_off;	/* Length of fp_data before the open */
} fullpath_frame_t;

typedef struct fullpath_private_s {
    uint32_t fp_flags;		/* Flags for the structure (FPF_*) */
    xo_buffer_t fp_data;
    xo_buffer_t fp_leader;
    fullpath_frame_t *fp_stack;
    fullpath_frame_t *fp_stack_cur;
    uint32_t fp_stack_size;
} fullpath_private_t;

/* Flags for fp_flags */
#define FPF_SLAX	(1<<0)	/* Make slax-like output */
#define FPF_FLUSH	(1<<1)	/* Flush each line */

#define XO_FP_DEFAULT_STACK_SIZE 16

/*
 * Create the private data for this handle, initialize it, and record
 * the pointer in the handle.
 */
static int
fullpath_create (xo_handle_t *xop)
{
    fullpath_private_t *fpp = xo_realloc(NULL, sizeof(*fpp));
    if (fpp == NULL)
	return -1;

    bzero(fpp, sizeof(*fpp));
    xo_buf_init(&fpp->fp_data);
    xo_buf_init(&fpp->fp_leader);

    xo_buf_append_val(&fpp->fp_leader, "/", 1); /* Start with leading '/' */

    fullpath_frame_t *sp = xo_realloc(NULL,
				      XO_FP_DEFAULT_STACK_SIZE * sizeof(*sp));
    if (sp == NULL) {
	xo_buf_cleanup(&fpp->fp_data);
	xo_buf_cleanup(&fpp->fp_leader);
	xo_free(fpp);
	return -1;
    }

    fpp->fp_stack_cur = fpp->fp_stack = sp;
    fpp->fp_stack_size = XO_FP_DEFAULT_STACK_SIZE;

    xo_set_private(xop, fpp);

    return 0;
}

static void
fullpath_stack_push (fullpath_private_t *fpp, xo_off_t leader_off,
		     xo_off_t data_off)
{
    if (fpp->fp_stack_cur - fpp->fp_stack >= fpp->fp_stack_size) {
	uint32_t new_size = fpp->fp_stack_size * 2;
	fullpath_frame_t *sp = xo_realloc(fpp->fp_stack,
					  new_size * sizeof(*sp));
	if (sp == NULL)
	    return;
	fpp->fp_stack_cur = fpp->fp_stack_cur - fpp->fp_stack + sp;
	fpp->fp_stack = sp;
	fpp->fp_stack_size = new_size;
    }

    xo_dbg(NULL, "fullpath_stack_push: pushing %u/%u (%u)",
	   (unsigned) leader_off, (unsigned) data_off,
	   (unsigned) (fpp->fp_stack_cur - fpp->fp_stack));

    fpp->fp_stack_cur->ff_leader_off = leader_off;
    fpp->fp_stack_cur->ff_data_off = data_off;
    fpp->fp_stack_cur += 1;
}

static fullpath_frame_t
fullpath_stack_pop (fullpath_private_t *fpp)
{
    fullpath_frame_t frame = { 0, 0 };

    if (fpp->fp_stack_cur != fpp->fp_stack)
	frame = *--fpp->fp_stack_cur;

    xo_dbg(NULL, "fullpath_stack_pop: popping %u/%u (%u)",
	   (unsigned) frame.ff_leader_off, (unsigned) frame.ff_data_off,
	   (unsigned) (fpp->fp_stack_cur - fpp->fp_stack));

    return frame;
}

/*
 * Clean up and release any data in use by this handle
 */
static void
fullpath_destroy (xo_handle_t *xop, fullpath_private_t *fpp)
{
    /* Clean up */
    xo_buf_cleanup(&fpp->fp_data);
    xo_buf_cleanup(&fpp->fp_leader);

    if (fpp->fp_stack)
	xo_free(fpp->fp_stack);

    xo_free(fpp);
    xo_set_private(xop, NULL);
}

/*
 * Extract the option values.  The format is:
 *    -libxo encoder=csv:kw=val:kw=val:kw=val,pretty
 *    -libxo encoder=csv+kw=val+kw=val+kw=val,pretty
 */
static int
fullpath_options (xo_handle_t *xop, fullpath_private_t *fpp,
	     const char *raw_opts, char opts_char)
{
    ssize_t len = strlen(raw_opts);
    char *options = alloca(len + 1);
    memcpy(options, raw_opts, len);
    options[len] = '\0';

    char *cp, *ep, *np, *vp;
    for (cp = options, ep = options + len + 1; cp && cp < ep; cp = np) {
	np = strchr(cp, opts_char);
	if (np)
	    *np++ = '\0';

	vp = strchr(cp, '=');
	if (vp)
	    *vp++ = '\0';

	if (xo_streq(cp, "slax")) {
	    fpp->fp_flags |= FPF_SLAX;

	} else if (xo_streq(cp, "flush")) {
	    fpp->fp_flags |= FPF_FLUSH;

	} else {
	    xo_warn_hc(xop, -1,
		       "unknown encoder option value: '%s'", cp);
	    return -1;
	}
    }

    return 0;
}

/*
 * Append a value to a buffer, escaped so it can sit inside the quotes
 * of our xpath expression.  Quotes and backslashes get a backslash,
 * and control characters are spelled out so each value stays on one
 * line.  Bytes with the high bit set are parts of UTF-8 characters
 * and pass thru untouched, which is why the tests are made on an
 * unsigned value.
 */
static void
fullpath_append_escaped (xo_buffer_t *xbp, const char *str)
{
    const char *cp, *sp;	/* 'sp' is the start of the unwritten run */
    char esc[8];

    for (sp = cp = str; *cp; cp++) {
	unsigned char ch = (unsigned char) *cp;

	if (ch == '\\' || ch == '\'' || ch == '"')
	    snprintf(esc, sizeof(esc), "\\%c", ch);
	else if (ch == '\n')
	    snprintf(esc, sizeof(esc), "\\n");
	else if (ch == '\r')
	    snprintf(esc, sizeof(esc), "\\r");
	else if (ch == '\t')
	    snprintf(esc, sizeof(esc), "\\t");
	else if (ch < 0x20 || ch == 0x7f)
	    snprintf(esc, sizeof(esc), "\\u%04x", ch);
	else
	    continue;		/* Nothing to escape; extend the run */

	xo_buf_append(xbp, sp, cp - sp);
	xo_buf_append_str(xbp, esc);
	sp = cp + 1;
    }

    xo_buf_append(xbp, sp, cp - sp);
}

static int
fullpath_handler (XO_ENCODER_HANDLER_ARGS)
{
    int rc = 0;
    fullpath_private_t *fpp = private;

    xo_dbg(xop, "fullpath: op %s: [%s] [%s]",
	   xo_encoder_op_name(op), name ?: "", value ?: "");
    fflush(stdout);

    /* If we don't have private data, we're sunk */
    if (fpp == NULL && op != XO_OP_CREATE)
	return -1;

    xo_buffer_t *fp_xbp = fpp ? &fpp->fp_data : NULL; /* Our internal buf */
    xo_buffer_t *leader = fpp ? &fpp->fp_leader : NULL; /* Leading string */
    xo_buffer_t *xbp = bufp ?: fp_xbp;		      /* The whiteboard buf */

    if (leader)
	xo_dbg(xop, "fullpath (enter) op %s: '%s' leader '%s'",
	       xo_encoder_op_name(op), name ?: "", leader->xb_bufp ?: "");

    switch (op) {
    case XO_OP_CREATE:		/* Called when the handle is init'd */
	rc = fullpath_create(xop);
	break;

    case XO_OP_OPTIONS:
	rc = fullpath_options(xop, fpp, value, ':');
	break;

    case XO_OP_OPTIONS_PLUS:
	rc = fullpath_options(xop, fpp, value, '+');
	break;

    case XO_OP_OPEN_LIST:
    case XO_OP_OPEN_LEAF_LIST:
	/*
	 * Lists add nothing to the leader, but libxo can DEADEND them,
	 * so they need a frame of their own to pop.
	 */
	fullpath_stack_push(fpp, xo_buf_len(leader), xo_buf_len(fp_xbp));
	break;

    case XO_OP_CLOSE_LIST:
    case XO_OP_CLOSE_LEAF_LIST:
	fullpath_stack_pop(fpp);
	break;

    case XO_OP_OPEN_CONTAINER:
    case XO_OP_OPEN_INSTANCE:
	fullpath_stack_push(fpp, xo_buf_len(leader), xo_buf_len(fp_xbp));
	xo_buf_append_str(leader, name);
	xo_buf_append_val(leader, "/", 1);
	xo_buf_force_nul(leader);
	break;

    case XO_OP_CLOSE_CONTAINER:
    case XO_OP_CLOSE_INSTANCE:
	xo_buf_set_len(leader, fullpath_stack_pop(fpp).ff_leader_off);
	xo_buf_force_nul(leader);
	xo_dbg(xop, "fullpath: new leader '%s'", leader->xb_bufp);
	break;

    case XO_OP_DEADEND: {
	/*
	 * The scope being closed was tentative and its filter failed.
	 * DEADEND replaces the close, so pop our frame and drop every
	 * line written since the matching open.
	 */
	fullpath_frame_t frame = fullpath_stack_pop(fpp);
	xo_buf_set_len(leader, frame.ff_leader_off);
	xo_buf_force_nul(leader);
	if (frame.ff_data_off < xo_buf_len(fp_xbp))
	    xo_buf_set_len(fp_xbp, frame.ff_data_off);
	xo_dbg(xop, "fullpath: deadend: leader '%s'", leader->xb_bufp);
	break;
    }

    case XO_OP_STRING:		   /* Quoted UTF-8 string */
    case XO_OP_CONTENT:		   /* Other content */
	if (flags & XFF_DISPLAY_ONLY)
	    break;

	int is_pretty = xo_isset_flags(xop, XOF_PRETTY);

	if (flags & XFF_KEY) {	 /* Keys turn into predicates */
	    const char *equals = (fpp->fp_flags & FPF_SLAX)
		? (is_pretty ? " == '" : "=='")
		: (is_pretty ? " = '" : "='");

	    xo_buf_trim(leader, 1); /* Trim trailing '/' */
	    xo_buf_append_val(leader, "[", 1);
	    xo_buf_append_str(leader, name);
	    xo_buf_append_str(leader, equals);
	    fullpath_append_escaped(leader, value);
	    xo_buf_append_str(leader, "']/");
	    xo_buf_force_nul(leader);
	    break;
	}

	/* Non-keys are values */
	xo_buf_append_buf(xbp, leader); /* Start with our leading string */
	xo_buf_append_str(xbp, name);
	xo_buf_append_str(xbp, is_pretty ? " = '" : "='");
	fullpath_append_escaped(xbp, value);
	xo_buf_append_str(xbp, "'\n");

	if (!(fpp->fp_flags & FPF_FLUSH))
	    break;

	FALLTHRU;

    case XO_OP_FLUSH:		   /* Clean up function */
	rc = write(1, fp_xbp->xb_bufp, fp_xbp->xb_curp - fp_xbp->xb_bufp);
	if (rc > 0)
	    rc = 0;

	xo_buf_reset(fp_xbp);

	/*
	 * What's written is gone; a later DEADEND can only drop what
	 * came after this point, so open frames now start at zero.
	 */
	for (fullpath_frame_t *ffp = fpp->fp_stack;
	     ffp < fpp->fp_stack_cur; ffp++)
	    ffp->ff_data_off = 0;
	break;

    case XO_OP_FINISH:		   /* Clean up function */
	break;

    case XO_OP_DESTROY:		   /* Clean up function */
	fullpath_destroy(xop, fpp);
	leader = NULL;		/* It lived in the data we just freed */
	break;

    case XO_OP_ATTRIBUTE:	   /* Attribute name/value */
	break;

    case XO_OP_VERSION:		/* Version string */
	break;

    }

    if (leader)
	xo_dbg(xop, "fullpath (exit) op %s: '%s' leader '%s'",
	       xo_encoder_op_name(op), name ?: "", leader->xb_bufp ?: "");

    return rc;
}

int
xo_encoder_library_init (XO_ENCODER_INIT_ARGS)
{
    /* Caller's version is older than we need; report ours and fail */
    if (arg->xei_version < XO_ENCODER_VERSION) {
	arg->xei_version = XO_ENCODER_VERSION;
	return -1;
    }

    arg->xei_version = XO_ENCODER_VERSION;
    arg->xei_handler = fullpath_handler;

    /*
     * We want tentative content and XO_OP_DEADEND: without it, libxo
     * can only drop fields emitted before a predicate resolves (e.g.
     * "protocol" ahead of "path" in socket[!contains(path, ...)]).
     * Our output sits in fp_data until FLUSH, and each frame records
     * where it started, so a DEADEND just truncates back to it.
     */
    arg->xei_flags |= XEIF_FILTER_AWARE | XEIF_FILTER_NOTIFY_DEADEND;

    return 0;
}
