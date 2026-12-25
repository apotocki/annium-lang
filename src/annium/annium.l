/*=============================================================================
    Annium programming language (c) 2025 by Alexander Pototskiy
    Annium is licensed under the terms of the MIT License.
==============================================================================*/

%option header-file="annium.yy.hpp"
%option outfile="annium.yy.cpp"

/* suppresses inclusion of the non-ANSI header file unistd.h */
%option nounistd

/* %option debug */
%option 8bit

/* fast scanner table representation */
%option fast

/* multithreaded, appends the scanner param to yy functions */
%option reentrant

%option stack

/* input not interactive */
%option batch
%option never-interactive

/* use flex built-in support for line numbers */
%option yylineno

/* adds an argument yylval to yylex() */
%option bison-bridge

/* adds an argument yylloc to yylex() */
%option bison-locations

/* do not use yywrap() */
%option noyywrap

/* adds prefix to scanner functions */
%option prefix="annium_lang"

%option extra-type="sonia::lang::lex::scanner_data*"

/* to avoid C4005 warning */
%top{
#include "sonia/config.hpp"
#include <stdint.h>
}

%{

#include "parser.hpp"

using namespace sonia;
using namespace annium;

#include "annium.tab.hpp"
#define YY_DECL int annium_langlex(YYSTYPE * yylval_param, YYLTYPE * yylloc_param, parser_context & ctx, void* yyscanner)
using YYSTYPE = annium_lang::parser::semantic_type;
using YYLTYPE = annium_lang::parser::location_type;

#define ECHO do { \
	ctx.append_error(yylloc->begin.line, yylloc->begin.column, yylloc->end.line, yylloc->end.column, string_view{ yytext, (size_t) yyleng }); } while (0)

//sonia::lang::lex::undefined_lexem(yytext, (size_t) yyleng ); } while (0)

#define YY_USER_ACTION update_location(*yylloc, yytext);

// The scanner reads only the buffer annium_parser.cpp gives it (annium_lang_scan_buffer), never a FILE: yyin is
// not used, so the input is at its end as soon as flex would read more. Without this flex generates a yyread() of
// its own, read(fileno(yyin), ...), which needs <io.h> on Windows (and passes a size_t count to _read's unsigned).
#define YY_INPUT(buf, result, max_size) (result = YY_NULL)

#define text_view string_view{yytext, (size_t)yyleng}
#define location resource_location{ yylloc->begin.line, yylloc->begin.column, ctx.get_resource_id() }
#define variant_emplace(...) \
	try { \
		auto value = (__VA_ARGS__); \
		yylval->template emplace<decltype(value)>(std::move(value)); \
	} catch (std::exception const& ex) { \
		ctx.append_error(yylloc->begin.line, yylloc->begin.column, yylloc->end.line, yylloc->end.column, ex.what()); \
	}

%}

WS						[ \t\r\n]+

ASC						[\x00-\x7f]
ASCCHAR					[\x20-\x7e]
ASCN					[\x00-\t\v-\x7f]
U						[\x80-\xbf]
U2						[\xc2-\xdf]
U3						[\xe0-\xef]
U4						[\xf0-\xf4]

UANY				    {ASC}|{U2}{U}|{U3}{U}{U}|{U4}{U}{U}{U}
UEASC				    [\x80-\xff]|{U2}{U}|{U3}{U}{U}|{U4}{U}{U}{U}

ASCALPHA				[a-zA-Z]
ASCALPHANUM				[a-zA-Z0-9]
DIGIT					[0-9]
IDENTIFIER				[a-zA-Z_]+[a-zA-Z_0-9]*
CONTEXT_IDENTIFIER		${IDENTIFIER}
RESERVED_IDENTIFIER		$([$0]|([1-9][0-9]*))
CT_IDENTIFIER			#{IDENTIFIER}

INTEGER                 [0-9]+
HEX_INTEGER             0[xX][0-9a-fA-F]+
EXPONENT                [eE][+-]?[0-9]+
/*DECIMAL                 ([0-9]+"."?|[0-9]*"."[0-9]+){EXPONENT}?*/
DECIMAL                 [0-9]+"."?[0-9]*{EXPONENT}?
DECIMAL_S               "."[0-9]*{EXPONENT}?
INTEGER_INDEX			"."([0]|([1-9][0-9]*))

FN						 "fn"
TYPEFN					 "typefn"
LET						 "let"
VAR						 "var"
AS						 "as"
ENUM					 "enum"
STRUCT					 "struct"
REQUIRES                 "requires"
PROBE                    "probe"
USING					 "using"
EXTENDS					 "extends"
EXTERN                   "extern"
INCLUDE					 "include"
INLINE					 "inline"
VIABLE					 "viable"
MATCH					 "match"
NEW						 "new"

CONTINUE                 "continue"
BREAK					 "break"
RETURN                   "return"
YIELD                    "yield"

WHILE					 "while"
FOR						 "for"
IN_						 "in"
IF						 "if"
ELSE					 "else"

NIL_WORD                 "nil"
TRUE_WORD				 "true"
FALSE_WORD				 "false"

WEAK					 "weak"

TYPENAME				 "typename"
CONSTEXPR				 "constexpr"
CONSTEVAL				 "consteval"
RUNTIME					 "runtime"
REFERENCE				 "reference"

APOSTROPHE				 "`"
AT_SYMBOL				 "@"
END_STATEMENT			 ";"
COMMA					 ","
OPEN_BRACE				 "{"
CLOSE_BRACE				 "}"
OPEN_PARENTHESIS		 "("
CLOSE_PARENTHESIS		 ")"
COLON                    ":"
OPEN_SQUARE_BRACKET      "["
CLOSE_SQUARE_BRACKET     "]"
ASSIGN                   "="
POINT                    "."
UNDERSCORE               "_"
BITOR                    "|"
AMPERSAND                "&"
EXCL                     "^"
LEFTSHIFT                "<<"
RIGHTSHIFT               ">>"
EXCLPT                   "!"
QMARK                    "?"
PLUS                     "+"
MINUS                    "-"
ASTERISK                 "*"
SLASH                    "/"
PERCENT                  "%"
TILDA                    "~"
DBLCOLON                 "::"
LOGIC_OR                 "||"
LOGIC_AND                "&&"
ARROW                    "->"
ARROWEXPR                "=>"
FARROW					 "~>"
CONCAT                   ".."
EQ                       "=="
NE                       "!="
LESS					 "<"
LESS_EQ                  "<="
GREATER                  ">"
GREATER_EQ               ">="
ELLIPSIS                 "..."

/*
VOID					"void"
AUTO                    "auto"
CONST_                  "const"
THROW                   "throw"
DELETE_                 "delete"
SIZEOF                  "sizeof"


PRIVATE                 "private"
TEMPLATE                "template"
NAMESPACE               "namespace"
*/

/*


ARROWAST                "->*"
LSHIFTSSIGN             "<<="
RSHIFTSSIGN             ">>="


PTAST                   ".*"

DBLPLUS                 "++"
DBLMINUS                "--"
LE                      "<="
GE                      ">="




ADDASSIGN               "+="
SUBASSIGN               "-="
MULASSIGN               "*="
DIVASSIGN               "/="
MODASSIGN               "%="
BITANDASSIGN            "&="
BITORASSIGN             "|="
BITXORASSIGN            "^="



SLASH                   "/"
PERCENT                 "%"

TILDA                   "~"

DOLLAR                  "$"

HASHTAG					"#"

*/

%x COMMENT LINE_COMMENT STR STR2 USER_LITERAL

%%

<INITIAL>{WS} /* ignore whitespaces */

<INITIAL,COMMENT>"/*" {
	//GLOBAL_LOG_INFO() << "COMMENT at: line: " << yylloc->begin.line << ", col: " << yylloc->begin.column;
	yy_push_state(COMMENT, yyscanner);
	yyextra->loc_stack.emplace_back(location);
}
<COMMENT>{
	[^*/]+|("/"[^*/])|("*"[^/])|{UEASC}
	"*/" {
		//GLOBAL_LOG_INFO() << "COMMENT CLOSED at: line: " << yylloc->begin.line << ", col: " << yylloc->begin.column;
		yy_pop_state(yyscanner);
		yyextra->loc_stack.pop_back();
	}
}
<INITIAL,COMMENT>"//" { yy_push_state(LINE_COMMENT, yyscanner); }
<LINE_COMMENT>[^\xd\xa]*[\xd\xa]* { yy_pop_state(yyscanner); }

<INITIAL>
	\" { 
		yyextra->str_buff_begin = yytext + 1;
		yyextra->loc_stack.emplace_back(location);
		yy_push_state(STR, yyscanner);
	}
	\' { 
		yyextra->str_buff_begin = yytext + 1;
		yyextra->loc_stack.emplace_back(location);
		yy_push_state(STR2, yyscanner);
	}

<STR>{
	(([\x20-\x7e\xa\xd]{-}[\"\\])|{UEASC})+
	\\[bfnrt\\/\'\"]
	\\u[0-9a-fA-F]{4}
	\" {
		variant_emplace(annotated_string_view{string_view{yyextra->str_buff_begin, yytext}, yyextra->loc_stack.back()});
		yyextra->loc_stack.pop_back();
		yy_pop_state(yyscanner);
		return (annium_lang::parser::token::STRING);
	}
}

<STR2>{
	(([\x20-\x7e\xa\xd]{-}[\'\\])|{UEASC})+
	\\[bfnrt\\/\'\"]
	\\u[0-9a-fA-F]{4}
	\' {
		variant_emplace(annotated_string_view{string_view{yyextra->str_buff_begin, yytext}, yyextra->loc_stack.back()});
		yyextra->loc_stack.pop_back();
		yy_pop_state(yyscanner);
		return (annium_lang::parser::token::STRING);
	}
}

<INITIAL>{
	{FN} { variant_emplace(location); return (annium_lang::parser::token::FN); }
	{TYPEFN} { variant_emplace(location); return (annium_lang::parser::token::TYPEFN); }
	{LET} { return (annium_lang::parser::token::LET); }
	{VAR} { return (annium_lang::parser::token::VAR); }
	{AS} { variant_emplace(location); return (annium_lang::parser::token::AS); }
	{ENUM} { return (annium_lang::parser::token::ENUM); }
	{STRUCT} { return (annium_lang::parser::token::STRUCT); }
	{REQUIRES} { return (annium_lang::parser::token::REQUIRES); }
	{PROBE} { variant_emplace(location); return (annium_lang::parser::token::PROBE); }
	{VIABLE} { return (annium_lang::parser::token::VIABLE); }
	{MATCH} { variant_emplace(location); return (annium_lang::parser::token::MATCH); }
	{USING} { return (annium_lang::parser::token::USING); }
	{EXTENDS} { return (annium_lang::parser::token::EXTENDS); }
	{EXTERN} { return (annium_lang::parser::token::EXTERN); }
	{INCLUDE} { return (annium_lang::parser::token::INCLUDE); }
	{INLINE} { return (annium_lang::parser::token::INLINE); }
	{NEW} { variant_emplace(location); return (annium_lang::parser::token::NEW); }

	{WHILE} { return (annium_lang::parser::token::WHILE); }
	{FOR} { return (annium_lang::parser::token::FOR); }
	{IN_} { return (annium_lang::parser::token::IN_); }
	{IF} { return (annium_lang::parser::token::IF); }
	{ELSE} { return (annium_lang::parser::token::ELSE); }

	{CONTINUE} { variant_emplace(location); return (annium_lang::parser::token::CONTINUE); }
	{BREAK} { variant_emplace(location); return (annium_lang::parser::token::BREAK); }
	{RETURN} { variant_emplace(location); return (annium_lang::parser::token::RETURN); }
	{YIELD} { variant_emplace(location); return (annium_lang::parser::token::YIELD); }

	{WEAK} { return (annium_lang::parser::token::WEAK); }

	{TYPENAME} { variant_emplace(location); return (annium_lang::parser::token::TYPENAME); }
	{CONSTEXPR} { variant_emplace(location); return (annium_lang::parser::token::CONSTEXPR); }
	{CONSTEVAL}/{OPEN_PARENTHESIS} { variant_emplace(location); return (annium_lang::parser::token::CONSTEVAL_GUARD); }
	{CONSTEVAL} { variant_emplace(location); return (annium_lang::parser::token::CONSTEVAL); }
	{RUNTIME} { variant_emplace(location); return (annium_lang::parser::token::RUNTIME); }
	{REFERENCE} { variant_emplace(location); return (annium_lang::parser::token::REFERENCE); }

	{NIL_WORD} {
		variant_emplace(annotated_nil{location});
		return (annium_lang::parser::token::NIL_WORD);
	}
	{TRUE_WORD} {
		variant_emplace(annotated_bool{true, location});
		return (annium_lang::parser::token::TRUE_WORD);
	}
	{FALSE_WORD} {
		variant_emplace(annotated_bool{false, location});
		return (annium_lang::parser::token::FALSE_WORD);
	}
	
	{APOSTROPHE}			   { return (annium_lang::parser::token::APOSTROPHE); }
	{AT_SYMBOL}				   { return (annium_lang::parser::token::AT_SYMBOL); }
	{OPEN_BRACE}			   { variant_emplace(location); return (annium_lang::parser::token::OPEN_BRACE); }
	{CLOSE_BRACE}			   { return (annium_lang::parser::token::CLOSE_BRACE); }
	{OPEN_PARENTHESIS}		   { variant_emplace(location); return (annium_lang::parser::token::OPEN_PARENTHESIS); }
	{CLOSE_PARENTHESIS}		   { return (annium_lang::parser::token::CLOSE_PARENTHESIS);	}
	{END_STATEMENT}			   { return (annium_lang::parser::token::END_STATEMENT); }
	{COMMA}					   { return (annium_lang::parser::token::COMMA);	}
	{COLON}                    { return (annium_lang::parser::token::COLON); }
	{OPEN_SQUARE_BRACKET}	   { variant_emplace(location); return (annium_lang::parser::token::OPEN_SQUARE_BRACKET); }
	{CLOSE_SQUARE_BRACKET}	   { return (annium_lang::parser::token::CLOSE_SQUARE_BRACKET); }
	{ASSIGN}                   { variant_emplace(location); return (annium_lang::parser::token::ASSIGN); }
	{POINT}					   { variant_emplace(location); return (annium_lang::parser::token::POINT); }
	{UNDERSCORE}		       { variant_emplace(location); return (annium_lang::parser::token::UNDERSCORE); }
	{BITOR}				       { variant_emplace(location); return (annium_lang::parser::token::BITOR); }
	{AMPERSAND}                { variant_emplace(location); return (annium_lang::parser::token::AMPERSAND); }
	{EXCL}                     { variant_emplace(location); return (annium_lang::parser::token::EXCL); }
	{LEFTSHIFT}                { variant_emplace(location); return (annium_lang::parser::token::LEFTSHIFT); }
	{RIGHTSHIFT}               { variant_emplace(location); return (annium_lang::parser::token::RIGHTSHIFT); }
	{EXCLPT}                   { variant_emplace(location); return (annium_lang::parser::token::EXCLPT); }
	{QMARK}                    { variant_emplace(location); return (annium_lang::parser::token::QMARK); }
	{DBLCOLON}                 { return (annium_lang::parser::token::DBLCOLON); }
	{PLUS}					   { variant_emplace(location); return (annium_lang::parser::token::PLUS); }
	{MINUS}					   { variant_emplace(location); return (annium_lang::parser::token::MINUS); }
	{ASTERISK}				   { variant_emplace(location); return (annium_lang::parser::token::ASTERISK); }
	{SLASH}					   { variant_emplace(location); return (annium_lang::parser::token::SLASH); }
	{PERCENT}				   { variant_emplace(location); return (annium_lang::parser::token::PERCENT); }
	{TILDA}                    { return (annium_lang::parser::token::TILDA); }
	{LOGIC_OR}                 { variant_emplace(location); return (annium_lang::parser::token::LOGIC_OR); }
    {LOGIC_AND}                { variant_emplace(location); return (annium_lang::parser::token::LOGIC_AND); }
	{ARROW}                    { return (annium_lang::parser::token::ARROW); }
	{ARROWEXPR}				   { return (annium_lang::parser::token::ARROWEXPR); }
	{FARROW}				   { return (annium_lang::parser::token::FARROW); }
	{CONCAT}                   { variant_emplace(location); return (annium_lang::parser::token::CONCAT); }
	{EQ}					   { variant_emplace(location); return (annium_lang::parser::token::EQ); }
	{NE}					   { variant_emplace(location); return (annium_lang::parser::token::NE); }
	{LESS}                     { variant_emplace(location); return (annium_lang::parser::token::LESS); }
	{LESS_EQ}                  { variant_emplace(location); return (annium_lang::parser::token::LESS_EQ); }
	{GREATER}                  { variant_emplace(location); return (annium_lang::parser::token::GREATER); }
	{GREATER_EQ}               { variant_emplace(location); return (annium_lang::parser::token::GREATER_EQ); }
	{ELLIPSIS}                 { variant_emplace(location); return (annium_lang::parser::token::ELLIPSIS); }

	{IDENTIFIER} {
		variant_emplace(annotated_string_view{ text_view, location });
		return (annium_lang::parser::token::IDENTIFIER);
	}
	{CONTEXT_IDENTIFIER} {
		variant_emplace(annotated_string_view{ text_view, location });
		return (annium_lang::parser::token::CONTEXT_IDENTIFIER);
	}
	{RESERVED_IDENTIFIER}  {
		variant_emplace(annotated_string_view{ text_view, location });
		return (annium_lang::parser::token::RESERVED_IDENTIFIER);
	}
	{CT_IDENTIFIER} {
		variant_emplace(ctx.make_identifier(annotated_string_view{ text_view, location }));
		return (annium_lang::parser::token::CT_IDENTIFIER);
	}

	{INTEGER}|{HEX_INTEGER} {
		variant_emplace(annotated_integer_view{ ctx.make_integer_view(text_view), location });
		return (annium_lang::parser::token::INTEGER);
	}
	{INTEGER_INDEX} {
		variant_emplace(annotated_string_view{ text_view, location });
		return (annium_lang::parser::token::INTEGER_INDEX);
	}
	{DECIMAL} {
		variant_emplace(annotated_decimal_view{ ctx.make_decimal_view(text_view), location });
		return (annium_lang::parser::token::DECIMAL);
	}
	{DECIMAL_S} {
		variant_emplace(annotated_decimal_view{ctx.make_decimal_view(text_view), location});
		return (annium_lang::parser::token::DECIMAL);
	}
	/*
	
	{VOID} { return (annium_lang::parser::token::VOID_); }
	{AUTO} { return (annium_lang::parser::token::AUTO); }
	{CONST_} { return (annium_lang::parser::token::CONST_); }
	{DELETE_} { return (annium_lang::parser::token::DELETE_); }
	{SIZEOF} { return (annium_lang::parser::token::SIZEOF); }
    
	
	{PRIVATE} { return (annium_lang::parser::token::PRIVATE); }
	{TEMPLATE} { return (annium_lang::parser::token::TEMPLATE); }
	{NAMESPACE} { return (annium_lang::parser::token::NAMESPACE); }


	
	{OPERATOR_TERM0}|{OPERATOR_TERM1}|{OPERATOR_TERM2}|{OPERATOR_TERM3} {
		variant_emplace(yylval, string_view{yytext, (size_t) yyleng});
		return (annium_lang::parser::token::OPERATOR_TERM);
	}

	{HASHTAG}               { return (annium_lang::parser::token::HASHTAG); }
	*/
}

<*><<EOF>>     return (annium_lang::parser::token::END);

%%

/*
	<USER_LITERAL>{
	{UNDERSCORE} { yy_pop_state(yyscanner); return (annium_lang::parser::token::UNDERSCORE); }
	{DBLCOLON} { yy_pop_state(yyscanner); return (annium_lang::parser::token::DBLCOLON); }
	.|[\xd\xa] { yy_pop_state(yyscanner); yyless(0); }
}

DECIMAL_LITERAL			{DECIMAL}"_"



<INITIAL>{DECIMAL} {
	variant_emplace(yylval, string_view{yytext, (size_t) yyleng});
	yy_push_state(NUMERIC, yyscanner);
	return (annium_lang::parser::token::DECIMAL);
}

{DECIMAL} {
    variant_emplace(yylval, string_view{yytext, (size_t) yyleng});
	return (annium_lang::parser::token::DECIMAL);
}

{DECIMAL_LITERAL} {
	variant_emplace(yylval, string_view{yytext, (size_t) yyleng - 1});
	return (annium_lang::parser::token::DECIMAL_LITERAL);
}

<NUMERIC>{
	{UNDERSCORE} { return (annium_lang::parser::token::UNDERSCORE); }
	{DBLCOLON} { return (annium_lang::parser::token::DBLCOLON); }
	{IDENTIFIER} {
		variant_emplace(yylval, string_view{yytext, (size_t) yyleng});
		return (annium_lang::parser::token::IDENTIFIER);
	}

	.|[\xd\xa] { yy_pop_state(yyscanner); --yytext; }
}
------------------------
	//->*
	{ARROWAST}              { return (annium_lang::parser::token::ARROWAST); }

	// ~>


	// .*
	{PTAST}                 { return (annium_lang::parser::token::PTAST); }

	// ++
	{DBLPLUS}               { return (annium_lang::parser::token::DBLPLUS); }

	// --
	{DBLMINUS}              { return (annium_lang::parser::token::DBLMINUS); }

	// <<
	{LEFTSHIFT}             { return (annium_lang::parser::token::LEFTSHIFT); }

	// >>
    {RIGHTSHIFT}            { return (annium_lang::parser::token::RIGHTSHIFT); }

	// <=
	{LE}                    { return (annium_lang::parser::token::LE); }

	// >=
	{GE}                    { return (annium_lang::parser::token::GE); }

	// ==
	{EQ}                    { return (annium_lang::parser::token::EQ); }

	// !=
    {NE}                    { return (annium_lang::parser::token::NE); }

	



	// +=
	{ADDASSIGN}             { return (annium_lang::parser::token::ADDASSIGN); }

	// -=
    {SUBASSIGN}             { return (annium_lang::parser::token::SUBASSIGN); }

	// *=
    {MULASSIGN}             { return (annium_lang::parser::token::MULASSIGN); }

	// /=
    {DIVASSIGN}             { return (annium_lang::parser::token::DIVASSIGN); }

	// %=
    {MODASSIGN}             { return (annium_lang::parser::token::MODASSIGN); }

	// <<=
	{LSHIFTSSIGN}           { return (annium_lang::parser::token::LSHIFTSSIGN); }

	// >>=
    {RSHIFTSSIGN}           { return (annium_lang::parser::token::RSHIFTSSIGN); }

	// &=
	{BITANDASSIGN}          { return (annium_lang::parser::token::BITANDASSIGN); }

	// |=
    {BITORASSIGN}           { return (annium_lang::parser::token::BITORASSIGN); }

	// ^=
    {BITXORASSIGN}          { return (annium_lang::parser::token::BITXORASSIGN); }

	// +
	{PLUS}					{ return (annium_lang::parser::token::PLUS); }


	// /
	{SLASH}				    { return (annium_lang::parser::token::SLASH);	}

	// %
    {PERCENT}               { return (annium_lang::parser::token::PERCENT);	}



	// |
    {BITOR}				    { return (annium_lang::parser::token::BITOR);	}

	// ^
	{EXCL}					{ return (annium_lang::parser::token::EXCL);	}


	
	// ~
	{TILDA}					{ return (annium_lang::parser::token::TILDA);	}

	// .
	

	// $
	{DOLLAR}                { return (annium_lang::parser::token::DOLLAR); }

	// >
	{CLOSE_BROKET}			{ return (annium_lang::parser::token::CLOSE_BROKET); }
*/