%option yylineno noyywrap
%{
#include <cstdlib>
#include <cstring>
#include <iostream>
#include "data.hpp"
#include "y.tab.h"
using namespace std;
extern bool compile_failed;
%}

DIGIT       [0-9]
SIGN        [+-]?
EXPONENT    [eE][+-]?{DIGIT}+
INTEGER     {SIGN}{DIGIT}+
FLOAT       {SIGN}(({DIGIT}+\.{DIGIT}*|\.{DIGIT}+){EXPONENT}?|{DIGIT}+{EXPONENT})
IDENTIFIER  [_a-zA-Z][_a-zA-Z0-9]*

%%

[ \t\r\n]+                 {}
"if"                       { return IF; }
"else"                     { return ELSE; }
"while"                    { return WHILE; }
"do"                       { return DO; }
"for"                      { return FOR; }
"break"                    { return BREAK; }
"continue"                 { return CONTINUE; }
"true"                     { return T; }
"false"                    { return F; }
"to"                       { return TO; }
"&&"                       { return AND; }
"||"                       { return OR; }
"<="                       { return LT_EQ; }
">="                       { return GT_EQ; }
"=="                       { return EQUAL; }
"!="                       { return NOT_EQUAL; }
"//"                       { return DOUBLE_DIV; }
"!"                        { return '!'; }
"<"                        { return '<'; }
">"                        { return '>'; }
"{"                        { return '{'; }
"}"                        { return '}'; }
"["                        { return '['; }
"]"                        { return ']'; }
"+"                        { return '+'; }
"-"                        { return '-'; }
"*"                        { return '*'; }
"%"                        { return '%'; }
"/"                        { return '/'; }
"@"                        { return '@'; }
"="                        { return '='; }
"("                        { return '('; }
")"                        { return ')'; }
";"                        { return ';'; }
{FLOAT}                    { yylval.float_val = strtod(yytext, nullptr); return FLTCONST; }
{INTEGER}                  { yylval.int_val = static_cast<int>(strtol(yytext, nullptr, 10)); return INTCONST; }
{IDENTIFIER}               { yylval.str = strdup(yytext); return ID; }
"&"|"|"                    { if (!compile_failed) cerr << "Error (line " << yylineno << "): lone '" << yytext << "' is invalid\n"; compile_failed = true; return INVALID; }
.                          { if (!compile_failed) cerr << "Error (line " << yylineno << "): invalid character '" << yytext << "'\n"; compile_failed = true; return INVALID; }

%%

