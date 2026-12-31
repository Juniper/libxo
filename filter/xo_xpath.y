%{
/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2006-2026, Juniper Networks, Inc.
 * All rights reserved.
 * This SOFTWARE is licensed under the LICENSE provided in the
 * ../Copyright file. By downloading, installing, copying, or otherwise
 * using the SOFTWARE, you agree to be bound by the terms of that
 * LICENSE.
 * Phil Shafer, July 2023 (based on libslax's slaxparser.y)
 *
 * This is an implementation of XPath, suitable for filtering libxo nodes.
 * I'm hoping for something small and efficient.....
 */
%}

%{
%}

/*
 * Single-character aliases stay in comments: byacc makes a quoted
 * single character into a char-literal token numbered by its ASCII
 * value, which then shares a yytname[] slot with our token of that
 * number (e.g. "!" (33) with K_COMMENT).
 */

/*
 * Literal tokens which may _not_ precede the multiplication operator
 */
%token L_ASSIGN		    1  /* ":=" */
%token L_AT		    2  /* "@" */
%token L_CBRACE		    3  /* "}" */
%token L_COMMA		    4  /* "," */
%token L_COLON		    5  /* ":" */
%token L_DAMPER		    6  /* "&&" */
%token L_DCOLON		    7  /* "::" */
%token L_DEQUALS	    8  /* "==" */
%token L_DOTDOT		    9  /* ".." */
%token L_DOTDOTDOT	    10 /* "..." */
%token L_DSLASH		    11 /* "//" */
%token L_DVBAR		    12 /* "||" */
%token L_EOS		    13 /* ";" */
%token L_EQUALS		    14 /* "=" */
%token L_GRTR		    15 /* ">" */
%token L_GRTREQ		    16 /* ">=" */
%token L_LESS		    17 /* "<" */
%token L_LESSEQ		    18 /* "<=" */
%token L_MINUS		    19 /* "-" */
%token L_NOT		    20 /* "!" */
%token L_NOTEQUALS	    21 /* "!=" */
%token L_OBRACE		    22 /* "{" */
%token L_OBRACK		    23 /* "[" */
%token L_OPAREN		    24 /* "(" */
%token L_PLUS		    25 /* "+" */
%token L_PLUSEQUALS	    26 /* "+=" */
%token L_QUESTION	    27 /* "?" */
%token L_SLASH		    28 /* "/" */
%token L_STAR		    29 /* "*" */
%token L_UNDERSCORE	    30 /* "_" */
%token L_VBAR		    31 /* "|" */

%token L_LAST		    32 /* Last literal token value */

/*
 * Keyword tokens
 */
%token K_COMMENT	    33 "comment"
%token K_ID		    34 "id"
%token K_KEY		    35 "key"
%token K_NODE		    36 "node"
%token K_PROCESSING_INSTRUCTION 37 "processing-instruction"
%token K_TEXT		    38 "text"


/*
 * Operator keyword tokens, which might be NCNames if they appear inside an
 * XPath expression
 */
%token M_OPERATOR_FIRST	    39 /* Magic marker: first operator keyword */
%token K_AND		    40 "and"
%token K_DIV		    41 "div"
%token K_MOD		    42 "mod"
%token K_OR		    43 "or"
%token M_OPERATOR_LAST	    44 /* Magic marker: last operator keyword */

/*
 * Literal tokens which _may_ precede the multiplication operator
 */
%token M_MULTIPLICATION_TEST_LAST 45 /* Magic marker: highest token number */
%token L_ASTERISK	    46 /* "*" */
%token L_CBRACK		    47 /* "]" */
%token L_CPAREN		    48 /* ")" */
%token L_DOT		    49 /* "." */

/*
 * Token types: generic tokens (returned via ss_token)
 */
%token T_AXIS_NAME	    50 /* a built-in axis name */
%token T_BARE		    51 /* a bare word string (bare-word) */
%token T_FUNCTION_NAME	    52 /* a function name (bare-word) */
%token T_NUMBER		    53 /* a number (4) */
%token T_QUOTED		    54 /* a quoted string ("foo") */
%token T_VAR		    55 /* a variable name ($foo) */

/*
 * Magic tokens (used for special purposes).  M_* tokens are used to
 * trigger explicit behavior in the parser.  These tokens are never
 * really parsed, and the lexer will never return them, except for
 * M_ERROR.
 */
%token M_SEQUENCE	    56 /* A $x...$y sequence */
%token M_CONCAT		    57 /* underscore -> concat mapping */
%token M_TERNARY	    58 /* "?:" -> <xsl:choose> mapping */
%token M_TERNARY_END	    59 /* End of a M_TERNARY chain */
%token M_ERROR		    60 /* An error was detected in the lexer */
%token M_XPATH		    61 /* Building an XPath expression */
%token M_PARSE_FULL	    62 /* Parse a slax document */
%token M_PARSE_SLAX	    63 /* Parse a SLAX-style XPath expression */
%token M_PARSE_XPATH	    64 /* Parse an XPath expression */
%token M_PARSE_PARTIAL	    65 /* Parse partial SLAX contents */
%token M_JSON		    66 /* Parse a JSON document */

/*
 * 'Constructs' refer to high-level constructs, as we move from lexing
 * to semantics.  This is meant to make processing easier.
 */
%token C_ABSOLUTE	    67 /* An absolute path */
%token C_ATTRIBUTE	    68 /* Attribute axis ('@') */
%token C_DESCENDANT	    69 /* Absolute child ("//tag") */
%token C_ELEMENT	    70 /* Path element */
%token C_EXPR		    71 /* Parenthetical expression (nested) */
%token C_INDEX		    72 /* Index value ('foo[4]') */
%token C_NOT		    73 /* Negation of path */
%token C_PATH		    74 /* Path of elements */
%token C_PREDICATE	    75 /* Node contains a predicate */
%token C_TEST		    76 /* Node test (e.g. node()) */
%token C_UNION		    77 /* Union of two paths */
%token C_INT64		    78 /* Signed 64-bit integer */
%token C_UINT64		    79 /* Unsigned 64-bit integer */
%token C_FLOAT		    80 /* Floating point number (double) */
%token C_STRING		    81 /* String value (const char *) */
%token C_BOOLEAN	    82 /* Boolean value */
%token C_DSTRING	    83 /* String value that is dynamically allocated */
%token C_NESTED_PREDICATES  84 /* Predicates inside predicates: a[b[c]] */
%token C_PREDICATE_PATHS    85 /* Multi-element paths in predicates a[b/c] */
%token C_UNI_MINUS	    86 /* Unary minus */
%token C_NAN		    87 /* Not a number (XPath's NaN) */
%token C_NODESET	    88 /* Node-set, as a backend handle */
%token C_SIBLING_AXES	    89 /* Sibling axes (following-sibling::) */
/* Note: Add new names to xo_xparse_ttname_map[] in xo_xparse.c */

/*
 * Use a pure (reentrant) parser
 */
/* %define api.pure full */
%token-table
%pure-parser

%{

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <unistd.h>
#include <stddef.h>
#include <wchar.h>
#include <locale.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/param.h>
#include <stdarg.h>
#include <string.h>
#include <errno.h>
#include <limits.h>
#include <ctype.h>
#include <wctype.h>
#include <getopt.h>

#include "xo_config.h"
#include "xo.h"
#include "xo_encoder.h"
#include "xo_buf.h"
#include "xo_xpath.h"
#include "xo_xparse.h"

/*
 * This is a pure parser, allowing this library to link with other users
 * of yacc. To allow this, we pass our data structure (xpath_data_t)
 * to yyparse as the argument.
 */
#define yyparse xo_xpath_yyparse
#define YYPARSE_PARAM_TYPE xo_xparse_data_t *
#define YYPARSE_PARAM xparse_data
#define YYLEX_PARAM_TYPE xo_xparse_data_t *
#define YYLEX_PARAM xparse_data

#define YYSTYPE xo_xparse_node_id_t

#define YYERROR_VERBOSE

/*
 * To save space, we use our own YYINT instead of the standard "int"
 * definition.  Sadly, this isn't an easy replacement, so we use
 * "SED_OPTS" in Makefile.am to remove the original typedef.
 */
#define YYINT int16_t

/*
 * With a "pure" parser, these are all local variables so we don't
 * need to have them #defined into "long" version (with the prefix),
 * so we nuke the #defines and use the real/old names.
 */
#undef yyerrflag
#undef yychar
#undef yyval
#undef yylval
#undef yynerrs
#undef yyloc
#undef yylloc

#undef yyerror
#define yyerror(_str) \
    xo_xpath_yyerror(xparse_data, _str, yystate)

/*
 * Our yylex() wrapper also snapshots the parser's state stack, so
 * that xo_xparse_expecting_error() can see the stack as it was
 * when the offending token was lexed, before any reductions made
 * using that token as lookahead.  The macro expands inside yyparse(),
 * so "yystack" is in scope.
 */
static int
xo_xpath_yylex_snap (xo_xparse_data_t *xdp, YYSTYPE *lvalp,
		     const YYINT *s_base, const YYINT *s_mark);

#undef yylex
#define yylex(_lvalp, _param) \
    xo_xpath_yylex_snap(_param, _lvalp, yystack.s_base, yystack.s_mark)

#define yytname xo_xpath_yyname
#define yypact xo_xpath_yydefred
#define yydebug xo_xpath_yydebug

/*
 * Even if we don't want debug printfs, we still need the arrays with
 * names for our own nefarious purposes.
 */
#undef YYDEBUG
#ifdef XO_YYDEBUG
#define YYDEBUG 1		/* Enable debug output */
/* Log via our function */
#define YYFPRINTF(_fp, _fmt...) xo_xparse_yyprintf(xparse_data, _fmt)
#else /* XO_YYDEBUG */
#define YYDEBUG 1		/* Needed for yytname[] */
#define YYFPRINTF xo_dont_bother /* Don't log via our function */
#define fprintf xo_dont_bother
#define getenv(_x) NULL		/* Don't let it fetch "YYDEBUG" */

static inline void UNUSED
xo_dont_bother (FILE *fp UNUSED, const char *fmt UNUSED, ...)
{
    return;
}

#endif /* XO_YYDEBUG */

%}

/* -------------------------------------------------------------------
 */

%start start

%%

start :
        M_PARSE_FULL xpath_union_expression
		{
		    $$ = xo_xparse_yyval(xparse_data, $2);
		    if (xo_xparse_results(xparse_data, $2) < 0) {
			yyerror("out of memory");
			YYABORT;
		    }
		    xparse_data->xd_errors = yynerrs;
		}

        | M_PARSE_XPATH xpath_expression
		{
		    $$ = xo_xparse_yyval(xparse_data, $2);
		    if (xo_xparse_result_expr(xparse_data, $2) < 0) {
			yyerror("out of memory");
			YYABORT;
		    }
		    xparse_data->xd_errors = yynerrs;
		}

	;

q_name :
        T_BARE
		{ $$ = xo_xparse_yyval(xparse_data, $1); }
        ;

xpath_value :
        xpath_expression
                { $$ = xo_xparse_yyval(xparse_data, $1); }
        ;

xpath_expression :
	xp_expr
		{ $$ = xo_xparse_yyval(xparse_data, $1); }
	;

xpath_union_expression :
	xp_union_expr
		{ $$ = xo_xparse_yyval(xparse_data, $1); }
	;

/* ---------------------------------------------------------------------- */

and_operator :
	K_AND
		{ $$ = xo_xparse_yyval(xparse_data, $1); }

	| L_DAMPER
		{
		    xo_xparse_node_set_type(xparse_data, $1, K_AND);
		    $$ = xo_xparse_yyval(xparse_data, $1);
		}
	;

or_operator :
	K_OR
		{ $$ = xo_xparse_yyval(xparse_data, $1); }

	| L_DVBAR
		{
		    xo_xparse_node_set_type(xparse_data, $1, K_OR);
		    $$ = xo_xparse_yyval(xparse_data, $1);
		}
	;

equals_operator :
	L_EQUALS
		{ $$ = xo_xparse_yyval(xparse_data, $1); }

	| L_DEQUALS
		{
		    xo_xparse_node_set_type(xparse_data, $1, L_EQUALS);
		    $$ = xo_xparse_yyval(xparse_data, $1);
		}
	;

xp_location_path :
	xpc_relative_location_path
		{ $$ = xo_xparse_yyval(xparse_data, $1); }

	| xp_absolute_location_path
		{ $$ = xo_xparse_yyval(xparse_data, $1); }
	;

xp_absolute_location_path :
	L_SLASH xp_relative_location_path_optional
		{
		    xo_xparse_node_set_type(xparse_data, $1, C_ABSOLUTE);
		    xo_xparse_node_set_next(xparse_data, $1, $2);
		    $$ = xo_xparse_yyval(xparse_data, $1);
		}

	| xpc_abbreviated_absolute_location_path
		{ $$ = xo_xparse_yyval(xparse_data, $1); }
	;

xp_expr :
	xp_ternary_expr
		{ $$ = xo_xparse_yyval(xparse_data, $1); }
	;

xp_ternary_expr :
	xp_or_expr
		{ $$ = xo_xparse_yyval(xparse_data, $1); }

	| xp_or_expr L_QUESTION xp_or_expr L_COLON xp_ternary_expr
		{
		    xo_xparse_ternary_rewrite(xparse_data, &$$, &$1, &$2, &$3, &$4, &$5);
		}

	| xp_or_expr L_QUESTION L_COLON xp_ternary_expr
		{
		    xo_xparse_ternary_rewrite(xparse_data, &$$, &$1, &$2, NULL, &$3, &$4);
		}
	;

xp_primary_expr :
	L_OPAREN xpc_expr L_CPAREN
		{
		    xo_xparse_node_set_type(xparse_data, $1, C_EXPR);
		    xo_xparse_node_set_contents(xparse_data, $1, $2);
		    $$ = xo_xparse_yyval(xparse_data, $1);
		}

	| xpc_variable_reference
		{ $$ = xo_xparse_yyval(xparse_data, $1); }

	| xpc_literal
		{ $$ = xo_xparse_yyval(xparse_data, $1); }

	| xpc_number
		{ $$ = xo_xparse_yyval(xparse_data, $1); }

	| xpc_function_call
		{ $$ = xo_xparse_yyval(xparse_data, $1); }
	;

xp_union_expr :
	xp_not_expr
		{ $$ = xo_xparse_yyval(xparse_data, $1); }

	| xp_union_expr L_VBAR xp_not_expr
		{
		    if (xo_xparse_node_type(xparse_data, $1) == C_UNION) {
			
			xo_xparse_node_set_next(xparse_data,
				xo_xparse_node_contents(xparse_data, $1),
						$3);
			$$ = xo_xparse_yyval(xparse_data, $1);
		    } else {
			xo_xparse_node_set_type(xparse_data, $2, C_UNION);
			xo_xparse_node_set_contents(xparse_data, $2, $1);
			xo_xparse_node_set_next(xparse_data, $1, $3);
			$$ = xo_xparse_yyval(xparse_data, $2);
		    }
		}
	;

xp_not_expr :
	xp_path_expr
		{
		    xo_xparse_node_id_t id = $1;

		    /*
		     * Every location path gets a C_PATH wrapper, so the
		     * steps of "/a/b", "../x" or "$v/x" stay together
		     * instead of being spliced into the enclosing list
		     * (union operands, function arguments) as siblings.
		     * A lone "." or "@x" is left bare; so is any other
		     * single-node primary (number, literal, call).
		     */
		    if (xo_xparse_path_needs_wrapper(xparse_data, $1)) {
			id = xo_xparse_node_new(xparse_data);
			if (id == 0) {
			    yyerror("out of memory");
			    YYABORT;
			}

			xo_xparse_node_set_type(xparse_data, id, C_PATH);
			xo_xparse_node_set_contents(xparse_data, id, $1);
		    }

		    $$ = xo_xparse_yyval(xparse_data, id);
		}

	| L_NOT xp_path_expr
		{
		    xo_xparse_node_set_type(xparse_data, $1, C_NOT);
		    xo_xparse_node_set_contents(xparse_data, $1, $2);
		    $$ = xo_xparse_yyval(xparse_data, $1);
		}
	;

xp_path_expr :
	xp_location_path
		{ $$ = xo_xparse_yyval(xparse_data, $1); }

	| xp_filter_expr
		{ $$ = xo_xparse_yyval(xparse_data, $1); }

	| xp_filter_expr L_SLASH xpc_relative_location_path
		{
		    xo_xparse_node_set_next(xparse_data, $1, $2);
		    xo_xparse_node_set_next(xparse_data, $2, $3);
		    $$ = xo_xparse_yyval(xparse_data, $1);
		}

	| xp_filter_expr L_DSLASH xpc_relative_location_path
		{
		    xo_xparse_node_set_type(xparse_data, $2, C_DESCENDANT);
		    xo_xparse_node_set_next(xparse_data, $1, $2);
		    xo_xparse_node_set_next(xparse_data, $2, $3);
		    $$ = xo_xparse_yyval(xparse_data, $1);
		}
	;

xp_filter_expr :
	xp_primary_expr
		{ $$ = xo_xparse_yyval(xparse_data, $1); }

	| xp_filter_expr xpc_predicate
		{
		    xo_xparse_node_set_next(xparse_data, $1, $2);
		    $$ = xo_xparse_yyval(xparse_data, $1);
		}
	;

xp_or_expr :
	xp_and_expr
		{ $$ = xo_xparse_yyval(xparse_data, $1); }

	| xp_or_expr or_operator xp_and_expr
		{
		    xo_xparse_node_set_contents(xparse_data, $2, $1);
		    xo_xparse_node_set_next(xparse_data, $1, $3);
		    $$ = xo_xparse_yyval(xparse_data, $2);
		}
	;

xp_and_expr :
	xp_equality_expr
		{
		    $$ = xo_xparse_yyval(xparse_data, $1);
		}

	| xp_and_expr and_operator xp_equality_expr
		{
		    xo_xparse_node_set_contents(xparse_data, $2, $1);
		    xo_xparse_node_set_next(xparse_data, $1, $3);
		    $$ = xo_xparse_yyval(xparse_data, $2);
		}
	;

xp_equality_expr :
	xp_relational_expr
		{ $$ = xo_xparse_yyval(xparse_data, $1); }

	| xp_equality_expr equals_operator xp_relational_expr
		{
		    xo_xparse_node_set_contents(xparse_data, $2, $1);
		    xo_xparse_node_set_next(xparse_data, $1, $3);
		    $$ = xo_xparse_yyval(xparse_data, $2);
		}

	| xp_equality_expr L_NOTEQUALS xp_relational_expr
		{
		    xo_xparse_node_set_contents(xparse_data, $2, $1);
		    xo_xparse_node_set_next(xparse_data, $1, $3);
		    $$ = xo_xparse_yyval(xparse_data, $2);
		}
	;

xp_concative_expr :
	xp_additive_expr
		{ $$ = xo_xparse_yyval(xparse_data, $1); }

	| xp_concative_expr L_UNDERSCORE xp_additive_expr
		{
		    xo_xparse_concat_rewrite(xparse_data, &$$, &$1, &$2, &$3);
		}
	;

xp_additive_expr :
	xp_multiplicative_expr
		{ $$ = xo_xparse_yyval(xparse_data, $1); }

	| xp_additive_expr L_PLUS xp_multiplicative_expr
		{
		    xo_xparse_node_set_contents(xparse_data, $2, $1);
		    xo_xparse_node_set_next(xparse_data, $1, $3);
		    $$ = xo_xparse_yyval(xparse_data, $2);
		}

	| xp_additive_expr L_MINUS xp_multiplicative_expr
		{
		    xo_xparse_node_set_contents(xparse_data, $2, $1);
		    xo_xparse_node_set_next(xparse_data, $1, $3);
		    $$ = xo_xparse_yyval(xparse_data, $2);
		}
	;

xp_multiplicative_expr :
	xp_unary_expr
		{ $$ = xo_xparse_yyval(xparse_data, $1); }

	| xp_multiplicative_expr L_STAR xp_unary_expr
		{
		    xo_xparse_node_set_contents(xparse_data, $2, $1);
		    xo_xparse_node_set_next(xparse_data, $1, $3);
		    $$ = xo_xparse_yyval(xparse_data, $2);
		}

	| xp_multiplicative_expr K_DIV xp_unary_expr
		{
		    xo_xparse_node_set_contents(xparse_data, $2, $1);
		    xo_xparse_node_set_next(xparse_data, $1, $3);
		    $$ = xo_xparse_yyval(xparse_data, $2);
		}

	| xp_multiplicative_expr K_MOD xp_unary_expr
		{
		    xo_xparse_node_set_contents(xparse_data, $2, $1);
		    xo_xparse_node_set_next(xparse_data, $1, $3);
		    $$ = xo_xparse_yyval(xparse_data, $2);
		}
	;

xp_unary_expr :
	xp_union_expr
		{ $$ = xo_xparse_yyval(xparse_data, $1); }

	| L_MINUS xp_unary_expr
		{
		    xo_xparse_node_set_type(xparse_data, $1, C_UNI_MINUS);
		    xo_xparse_node_set_contents(xparse_data, $1, $2);
		    $$ = xo_xparse_yyval(xparse_data, $1);
		}
	;

/* ------------------------------------------------------------------- */

xp_relative_location_path_optional :
	/* empty */
		{ $$ = xo_xparse_yyval(xparse_data, 0); }

	| xpc_relative_location_path
		{ $$ = xo_xparse_yyval(xparse_data, $1); }
	;

xpc_function_call :
	T_FUNCTION_NAME L_OPAREN xpc_argument_list_optional L_CPAREN
		{
		    xo_xparse_node_set_contents(xparse_data, $1, $3);
		    $$ = xo_xparse_yyval(xparse_data, $1);
		}
	;

xpc_argument_list_optional :
	/* empty */
		{ $$ = xo_xparse_yyval(xparse_data, 0); }

	| xpc_argument_list
		{ $$ = xo_xparse_yyval(xparse_data, $1); }
	;

xpc_argument_list :
	xpc_argument
		{ $$ = xo_xparse_yyval(xparse_data, $1); }

	| xpc_argument_list L_COMMA xpc_argument
		{
		    xo_xparse_node_set_next(xparse_data, $1, $3);
		    $$ = xo_xparse_yyval(xparse_data, $1);
		}
	;

xpc_argument :
	xpath_value
		{ $$ = xo_xparse_yyval(xparse_data, $1); }

	;

xpc_axis_specifier_optional :
	/* empty */
		{ $$ = xo_xparse_yyval(xparse_data, 0); }

	| T_AXIS_NAME L_DCOLON
		{
		    xo_xparse_check_axis_name(xparse_data, $1);
		    $$ = xo_xparse_yyval(xparse_data, $1);
		}

	| xpc_abbreviated_axis_specifier
		{ $$ = xo_xparse_yyval(xparse_data, $1); }
	;

xpc_predicate_list :
	/* empty */
		{ $$ = xo_xparse_yyval(xparse_data, 0); }

	| xpc_predicate_list xpc_predicate
		{
		    xo_xparse_node_set_next(xparse_data, $1, $2);
		    $$ = xo_xparse_yyval(xparse_data, $1 ?: $2);
		}
	;

xpc_predicate :
	L_OBRACK xpath_expression L_CBRACK
		{
		    xo_xparse_node_set_type(xparse_data, $1, C_PREDICATE);
		    xo_xparse_node_set_str(xparse_data, $1, 0);
		    if (xo_xparse_node_type(xparse_data, $2) == T_NUMBER)
			xo_xparse_node_set_type(xparse_data, $2, C_INDEX);
		    xo_xparse_node_set_contents(xparse_data, $1, $2);
		    /* Flag predicates that read the node's own value */
		    if (xo_xparse_node_contains_dot(xparse_data, $2))
			xo_xparse_node_set_flags(xparse_data, $1, XXPF_USES_DOT);
		    $$ = xo_xparse_yyval(xparse_data, $1);
		}
	;

xpc_relative_location_path :
	xpc_step
		{ $$ = xo_xparse_yyval(xparse_data, $1); }

	| xpc_relative_location_path L_SLASH xpc_step
		{
		    xo_xparse_node_set_next(xparse_data, $1, $3);
		    $$ = xo_xparse_yyval(xparse_data, $1);
		}

	| xpc_abbreviated_relative_location_path
		{ $$ = xo_xparse_yyval(xparse_data, $1); }
	;

xpc_step :
	xpc_axis_specifier_optional xpc_node_test xpc_predicate_list
		{
		    if (xo_xparse_node_type(xparse_data, $1) == L_AT
			|| xo_xparse_node_is_attr_axis(xparse_data, $1)) {
			xo_xparse_node_set_type(xparse_data, $2, C_ATTRIBUTE);
		    } else {
			xo_xparse_node_set_contents(xparse_data, $2, $1);
		    }
		    xo_xparse_node_set_contents(xparse_data, $2, $3);
		    $$ = xo_xparse_yyval(xparse_data, $2);
		}

	| xpc_abbreviated_step
		{ $$ = xo_xparse_yyval(xparse_data, $1); }
	;

xpc_abbreviated_absolute_location_path :
	L_DSLASH xpc_relative_location_path
		{
		    xo_xparse_node_set_type(xparse_data, $1, C_DESCENDANT);
		    xo_xparse_node_set_next(xparse_data, $1, $2);
		    $$ = xo_xparse_yyval(xparse_data, $1);
		}
	;

xpc_abbreviated_relative_location_path :
	xpc_relative_location_path L_DSLASH xpc_step
		{
		    xo_xparse_node_set_type(xparse_data, $2, C_DESCENDANT);
		    xo_xparse_node_set_next(xparse_data, $1, $2);
		    xo_xparse_node_set_next(xparse_data, $2, $3);
		    $$ = xo_xparse_yyval(xparse_data, $1 ?: $2);
		}
	;

xpc_literal :
	T_QUOTED
		{ $$ = xo_xparse_yyval(xparse_data, $1); }
	;

xpc_literal_optional :
	/* Empty */
		{ $$ = xo_xparse_yyval(xparse_data, 0); }

	| xpc_literal
		{ $$ = xo_xparse_yyval(xparse_data, $1); }
	;

xpc_number :
	T_NUMBER
		{ $$ = xo_xparse_yyval(xparse_data, $1); }
	;

xpc_variable_reference :
	T_VAR
		{ $$ = xo_xparse_yyval(xparse_data, $1); }
	;

xpc_node_test :
	xpc_name_test	
		{ $$ = xo_xparse_yyval(xparse_data, $1); }

	| xpc_node_type L_OPAREN L_CPAREN
		{ $$ = xo_xparse_yyval(xparse_data, $1); }

	| K_PROCESSING_INSTRUCTION L_OPAREN xpc_literal_optional L_CPAREN
		{
		    xo_xparse_node_set_contents(xparse_data, $1, $3);
		    $$ = xo_xparse_yyval(xparse_data, $1);
		}
	;

xpc_name_test :
	q_name
		{
		    xo_xparse_node_set_type(xparse_data, $1, C_ELEMENT);
		    $$ = xo_xparse_yyval(xparse_data, $1);
		}

	| L_ASTERISK /* L_STAR */
		{ $$ = xo_xparse_yyval(xparse_data, $1); }
	;

xpc_node_type :
	K_COMMENT
		{ $$ = xo_xparse_yyval(xparse_data, $1); }

	| K_TEXT
		{ $$ = xo_xparse_yyval(xparse_data, $1); }

	| K_NODE
		{ $$ = xo_xparse_yyval(xparse_data, $1); }
	;

xpc_abbreviated_step :
	L_DOT
		{ $$ = xo_xparse_yyval(xparse_data, $1); }

	| L_DOTDOT
		{ $$ = xo_xparse_yyval(xparse_data, $1); }
	;

xpc_abbreviated_axis_specifier :
	L_AT
		{ $$ = xo_xparse_yyval(xparse_data, $1); }
	;

/*
 * This production gives a mechanism for slaxparser-xp.y to refer to
 * the "real" expr production, rather than the "lite" version.
 */
xpc_expr :
	xp_expr
		{ $$ = xo_xparse_yyval(xparse_data, $1); }
	;

/*
 * There's another ambiguity between SLAX and attribute value templates
 * involving the use of ">" in an expression, like:
 *
 *      <problem child=one > two>;
 *
 * The conflict is between ">" as an operator in an XPath expression
 * and the closing character of a tag.  Fortunately, an expression
 * like this makes no sense in the attribute context, so we simply
 * block the use of relational operators inside "xpl" expressions.
 */

xp_relational_expr :
	xp_concative_expr
		{ $$ = xo_xparse_yyval(xparse_data, $1); }

	| xp_relational_expr L_LESS xp_concative_expr
		{
		    xo_xparse_node_set_contents(xparse_data, $2, $1);
		    xo_xparse_node_set_next(xparse_data, $1, $3);
		    $$ = xo_xparse_yyval(xparse_data, $2);
		}

	| xp_relational_expr L_GRTR xp_concative_expr
		{
		    xo_xparse_node_set_contents(xparse_data, $2, $1);
		    xo_xparse_node_set_next(xparse_data, $1, $3);
		    $$ = xo_xparse_yyval(xparse_data, $2);
		}

	| xp_relational_expr L_LESSEQ xp_concative_expr
		{
		    xo_xparse_node_set_contents(xparse_data, $2, $1);
		    xo_xparse_node_set_next(xparse_data, $1, $3);
		    $$ = xo_xparse_yyval(xparse_data, $2);
		}

	| xp_relational_expr L_GRTREQ xp_concative_expr
		{
		    xo_xparse_node_set_contents(xparse_data, $2, $1);
		    xo_xparse_node_set_next(xparse_data, $1, $3);
		    $$ = xo_xparse_yyval(xparse_data, $2);
		}
	;

%%

#ifndef XO_YYDEBUG
#undef yydebug
#define yydebug 0
#endif /* XO_YYDEBUG */

/*
 * These definitions need values and defines that are internal to
 * yacc, so they must be placed here.
 */

#ifndef YYNTOKENS
#ifdef YYMAXTOKEN
#define YYNTOKENS (YYMAXTOKEN+1)
#else
#error unknown value for YYNTOKENS
#endif /* YYMAXTOKEN */
#endif /* YYNTOKENS */

#ifndef YYLAST
/* YYLAST -- Last index in YYTABLE.  */
#define YYLAST ((sizeof(yytable) / sizeof(yytable[0])) - 1)
#endif /* YYLAST */

const int xo_xparse_num_tokens = YYNTOKENS;
const char *xo_xparse_keyword_string[YYNTOKENS];
const char *xo_xparse_token_name_fancy[YYNTOKENS];

/*
 * Return a human-readable name for a given token type
 */
const char *
xo_xparse_token_name (xo_xparse_token_t ttype)
{
    if (ttype >= YYNTOKENS)
	return "unknown";

    return yytname[YYTRANSLATE(ttype)];
}

const char *
xo_xparse_fancy_token_name (xo_xparse_token_t ttype)
{
    if (ttype >= YYNTOKENS)
	return "unknown";

    return xo_xparse_token_name_fancy[YYTRANSLATE(ttype)];
}

/*
 * Expose YYTRANSLATE outside the yacc file
 */
xo_xparse_token_t
xo_xparse_token_translate (xo_xparse_token_t ttype)
{
    return YYTRANSLATE(ttype);
}

#ifndef YYTERROR
#define YYTERROR YYSYMBOL_YYerror /* the new enum */
#endif /* YYTERROR */

static int
xo_xparse_is_unsupported_token (xo_xparse_data_t *xdp, int token)
{
    for (const int *ip = xdp->xd_unsupported_tokens; ip && *ip; ip++) {
	if (*ip == token)
	    return TRUE;
    }
    return FALSE;
}

/*
 * Snapshotting the parser stack costs a copy per token; this flag
 * turns it off, so we can measure that cost.  Without a snapshot,
 * xo_xparse_expecting_error() falls back to looking at yystate alone.
 */
int xo_xparse_snap_stack = TRUE;

/*
 * Our yylex() wrapper (see the "#define yylex" above): copy the
 * parser's state stack into xd_stack[], then lex the next token.
 * The buffer is reused, so the steady state is a single memcpy.
 */
static int
xo_xpath_yylex_snap (xo_xparse_data_t *xdp, YYSTYPE *lvalp,
		     const YYINT *s_base, const YYINT *s_mark)
{
    xdp->xd_stack_count = 0;

    if (xo_xparse_snap_stack && s_base != NULL) {
	uint32_t depth = (uint32_t) (s_mark - s_base) + 1;

	if (depth > xdp->xd_stack_max) {
	    uint32_t new_max = xdp->xd_stack_max ? xdp->xd_stack_max : 64;
	    while (new_max < depth)
		new_max <<= 1;

	    int16_t *sp = xo_realloc(xdp->xd_stack, new_max * sizeof(*sp));
	    if (sp) {
		xdp->xd_stack = sp;
		xdp->xd_stack_max = new_max;
	    }
	}

	if (depth <= xdp->xd_stack_max) {
	    memcpy(xdp->xd_stack, s_base, depth * sizeof(*s_base));
	    xdp->xd_stack_count = depth;
	}
    }

    return xo_xpath_yylex(xdp, lvalp);
}

/*
 * Limits for xo_xparse_token_ok()'s simulation.  Each step either
 * reduces or decides, so XO_SIM_MAX_STEPS just guards against a
 * table loop we don't expect to have.
 */
#define XO_SIM_LOCAL_DEPTH 64	/* Simulated stack held on the C stack */
#define XO_SIM_MAX_STEPS 1000	/* Max reductions per simulation */

/*
 * Would 'token' be shifted (or accepted) if the parser read it with
 * the snapshot stack in xd_stack[]?  We run the parser's own
 * table logic (see yyloop/yyreduce in the generated parser), doing
 * the reductions on a scratch copy of the stack, until 'token' is
 * shifted (TRUE) or hits an error (FALSE).  Unlike looking at a
 * single state, this ignores the extra lookaheads that LALR state
 * merging gives to reductions, so the answer depends only on the
 * grammar and the input, not on how the tables were built.
 */
static int
xo_xparse_token_ok (xo_xparse_data_t *xdp, int token)
{
    int16_t local[XO_SIM_LOCAL_DEPTH];
    int16_t *stack = local;
    uint32_t stack_max = XO_SIM_LOCAL_DEPTH;
    uint32_t depth = xdp->xd_stack_count;
    int rc = FALSE;
    int steps, yyn, state;

    /* Leave room for one push past the snapshot (empty rules) */
    if (depth + 1 > stack_max) {
	stack_max = depth + XO_SIM_LOCAL_DEPTH;
	stack = xo_realloc(NULL, stack_max * sizeof(*stack));
	if (stack == NULL)
	    return FALSE;
    }

    memcpy(stack, xdp->xd_stack, depth * sizeof(*stack));

    for (steps = 0; steps < XO_SIM_MAX_STEPS; steps++) {
	state = stack[depth - 1];

	yyn = yydefred[state];
	if (yyn == 0) {
	    /* Shift?  Then the token is acceptable */
	    yyn = yysindex[state];
	    if (yyn != 0 && (yyn += token) >= 0 && yyn <= YYTABLESIZE
		&& yycheck[yyn] == (YYINT) token) {
		rc = TRUE;
		break;
	    }

	    /* Reduce?  If not, then it's an error */
	    yyn = yyrindex[state];
	    if (yyn != 0 && (yyn += token) >= 0 && yyn <= YYTABLESIZE
		&& yycheck[yyn] == (YYINT) token) {
		yyn = yytable[yyn];
	    } else {
		break;
	    }
	}

	/* Reduce by rule yyn: pop the rhs, then push the goto state */
	uint32_t len = (uint32_t) yylen[yyn];
	if (len >= depth)	/* Can't happen */
	    break;
	depth -= len;
	state = stack[depth - 1];

	int lhs = yylhs[yyn];
	if (state == 0 && lhs == 0) {
	    /* Reduced to the start symbol; only end-of-input works now */
	    rc = (token == YYEOF);
	    break;
	}

	yyn = yygindex[lhs];
	if (yyn != 0 && (yyn += state) >= 0 && yyn <= YYTABLESIZE
	    && yycheck[yyn] == (YYINT) state)
	    state = yytable[yyn];
	else
	    state = yydgoto[lhs];

	if (depth >= stack_max)	/* Empty rules can grow the stack */
	    break;
	stack[depth++] = (int16_t) state;
    }

    if (stack != local)
	xo_free(stack);

    return rc;
}

/*
 * Is 'token' a valid lookahead for 'yystate', looking only at that
 * single state's table entries?  This is the fallback for when we
 * have no stack snapshot.  bison exposes this via a single
 * action-offset table (yypact); byacc splits it into a shift-index
 * table (yysindex) and a reduce-index table (yyrindex).
 */
static int
xo_xparse_token_ok_state (int yystate, int token)
{
    int base = yysindex[yystate];
    int idx = base + token;

    if (base != 0 && idx >= 0 && idx <= YYTABLESIZE
	&& yycheck[idx] == (YYINT) token)
	return TRUE;

    base = yyrindex[yystate];
    idx = base + token;
    return (base != 0 && idx >= 0 && idx <= YYTABLESIZE
	    && yycheck[idx] == (YYINT) token);
}

/*
 * Return a better error message listing the tokens that would have
 * been valid when the offending token was read.  When we have a
 * snapshot of the parser stack (xd_stack[], from xo_xpath_yylex_snap),
 * each token is tested by simulating the parser on that stack (see
 * xo_xparse_token_ok); otherwise we look only at yystate, which can
 * list fewer tokens, since the parser may already have made reductions
 * that LALR state merging allowed on the offending token.  Returns
 * NULL when nothing useful can be said, so the caller can fall back
 * to a generic message.  'lead' is the lead-in phrase the caller wants
 * ("unexpected input" / "unexpected end-of-expression" / etc).
 */
char *
xo_xparse_expecting_error (xo_xparse_data_t *xdp, const char *token,
			   int yystate, const char *lead)
{
#define MAX_EXPECT 5
    char buf[BUFSIZ], *cp = buf, *ep = buf + sizeof(buf);
    int expect = 0, expecting[MAX_EXPECT + 1];
    int use_stack = (xdp->xd_stack_count > 0);
    int i, ok;

    for (i = 1; i <= YYMAXTOKEN; i++) {
	if (i >= YYNTOKENS || xo_xparse_token_name_fancy[i] == NULL)
	    continue;

	if (xo_xparse_is_unsupported_token(xdp, i))
	    continue;

	ok = use_stack ? xo_xparse_token_ok(xdp, i)
	    : xo_xparse_token_ok_state(yystate, i);
	if (!ok)
	    continue;

	expecting[expect++] = i;
	if (expect > MAX_EXPECT)
	    break;
    }

    if (expect == 0)
	return NULL;

    if (expect > MAX_EXPECT)
	expect += 1;

    SNPRINTF(cp, ep, "%s", lead);
    if (token)
	SNPRINTF(cp, ep, ": %s", token);

    for (i = 0; i < expect; i++) {
	const char *pre = (i == 0) ? "; expected"
	    : (i == expect - 1) ? " or" : ",";
	const char *value = xo_xparse_token_name_fancy[expecting[i]];
	if (value)
	    SNPRINTF(cp, ep, "%s %s", pre, value);

	if (i >= MAX_EXPECT) {
	    SNPRINTF(cp, ep, ", etc.");
	    break;
	}
    }

    return xo_strdup(buf);
}
