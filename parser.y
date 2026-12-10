%{
#include <bits/stdc++.h>
#include "data.hpp"
#include "utils.hpp"
#include "bool_utils.hpp"
#include "backpatch.hpp"
#include "ST.hpp"
#include "regalloc.hpp"
#include "backend.hpp"
using namespace std;

extern int yylex(void);
void yyerror(const char* message);
extern FILE* yyin;
extern int yylineno;
%}

%define parse.trace
%define parse.error verbose

%union {
    int int_val;
    double float_val;
    char* str;
    collection* c;
    PatchList* lst;
    BoolList* b;
    RelOp op;
}

%token DOUBLE_DIV IF WHILE ELSE DO T F AND OR FOR BREAK CONTINUE TO INVALID
%token<op> LT_EQ GT_EQ EQUAL NOT_EQUAL
%token<int_val> INTCONST
%token<float_val> FLTCONST
%token<str> ID

%type<c> EXPR TERM FACTOR REAL COMPLEX RATIONAL RCOMP REALCONST
%type<lst> PROG STMTLIST STMT IFSTMT WHILESTMT DOSTMT FORSTMT BLOCK ASGN N BRKSTMT CONTSTMT
%type<int_val> M LM
%type<b> BOOL BTERM BNOT BPRIM
%type<op> RELOP
%start PROG

%%

PROG
    : STMTLIST                 { backpatch(*$1, nextinstr()); 
                                 emit_halt(); 
                                 validate_code(); 
                                 $$ = $1; 
                                 //print_code();
                                 generate_target_code();
                                 mark_boundaries();
                                }
    ;

STMTLIST
    : STMTLIST M STMT          { backpatch(*$1, $2); $$ = $3; mark_boundaries();}
    | STMT                     { $$ = $1; mark_boundaries();}
    ;

STMT
    : ASGN                     { $$ = $1; }
    | IFSTMT                   { $$ = $1; }
    | WHILESTMT                { $$ = $1; }
    | DOSTMT                   { $$ = $1; }
    | FORSTMT                  { $$ = $1; }
    | BLOCK                    { $$ = $1; }
    | BRKSTMT                  { $$ = $1; }
    | CONTSTMT                 { $$ = $1; }
    ;

BLOCK
    : '{' STMTLIST '}'         { $$ = $2; }
    ;

M
    :                          { $$ = nextinstr(); }
    ;

N
    :                          { $$ = new PatchList(gen_goto()); }
    ;

LM
    :                          { push_loop(); $$ = nextinstr(); }
    ;

IFSTMT
    : IF '(' BOOL ')' M STMT
        { backpatch($3->truelist, $5); $$ = new PatchList(merge($3->falselist, *$6)); }
    | IF '(' BOOL ')' M STMT N ELSE M STMT
        { backpatch($3->truelist, $5); backpatch($3->falselist, $9);
          $$ = new PatchList(merge(merge(*$6, *$7), *$10)); }
    ;

WHILESTMT
    : WHILE M '(' BOOL ')' LM STMT
        { LoopList* ctx = pop_loop();
          backpatch(*$7, $2); backpatch(ctx->continuelist, $2);
          backpatch($4->truelist, $6); gen_goto_to($2);
          $$ = new PatchList(merge($4->falselist, ctx->breaklist)); }
    ;

DOSTMT
    : DO LM STMT WHILE M '(' BOOL ')' ';'
        { LoopList* ctx = pop_loop();
          backpatch(*$3, $5); backpatch(ctx->continuelist, $5);
          backpatch($7->truelist, $2);
          $$ = new PatchList(merge($7->falselist, ctx->breaklist)); }
    ;

FORSTMT
    : FOR '(' ASGN M BOOL ';' M ID '=' EXPR { assign($8, $10); free($8); gen_goto_to($4); } ')' LM STMT
        { LoopList* ctx = pop_loop();
          backpatch(*$3, $4); backpatch($5->truelist, $13);
          backpatch(*$14, $7); backpatch(ctx->continuelist, $7);
          gen_goto_to($7);
          $$ = new PatchList(merge($5->falselist, ctx->breaklist)); }
    ;

BRKSTMT
    : BREAK ';'               { if (!in_loop()) fail_compile("'break' used outside a loop"); $$ = new PatchList(gen_break()); }
    ;

CONTSTMT
    : CONTINUE ';'            { if (!in_loop()) fail_compile("'continue' used outside a loop"); $$ = new PatchList(gen_continue()); }
    ;

BOOL
    : BOOL OR M BTERM         { $$ = bool_or($1, $3, $4); }
    | BTERM                   { $$ = $1; }
    ;

BTERM
    : BTERM AND M BNOT        { $$ = bool_and($1, $3, $4); }
    | BNOT                    { $$ = $1; }
    ;

BNOT
    : '!' BNOT                { $$ = bool_not($2); }
    | BPRIM                   { $$ = $1; }
    ;

BPRIM
    : '(' BOOL ')'            { $$ = $2; }
    | EXPR RELOP EXPR         { $$ = gen_relop($1, $2, $3); }
    | T                       { $$ = gen_true(); }
    | F                       { $$ = gen_false(); }
    ;

RELOP
    : '<'                     { $$ = LT; }
    | LT_EQ                   { $$ = LEQ; }
    | '>'                     { $$ = GT; }
    | GT_EQ                   { $$ = GEQ; }
    | EQUAL                   { $$ = EQ; }
    | NOT_EQUAL               { $$ = NEQ; }
    ;

ASGN
    : ID '=' EXPR ';'
        { assign($1, $3); free($1); $$ = new PatchList(); }
    | ID '=' BOOL ';'
        { int true_target = nextinstr(); backpatch($3->truelist, true_target);
          assign_const_int($1, 1); PatchList skip = gen_goto();
          int false_target = nextinstr(); backpatch($3->falselist, false_target);
          assign_const_int($1, 0); free($1); $$ = new PatchList(skip); }
    | ID '[' EXPR ']' '=' EXPR ';'
        { assign_array($1, $3, $6); free($1); $$ = new PatchList(); }
    | ID '=' ID '[' EXPR TO EXPR ']' ';'
        { copy_array_band($1, nullptr, $3, $5, $7); free($1); free($3); $$ = new PatchList(); }
    | ID '+' EXPR '=' ID '[' EXPR TO EXPR ']' ';'
        { copy_array_band($1, $3, $5, $7, $9); free($1); free($5); $$ = new PatchList(); }
    ;

/* The for-loop step is an assignment without its trailing semicolon. */
EXPR
    : EXPR '+' TERM          { $$ = genop($1, '+', $3); }
    | EXPR '-' TERM          { $$ = genop($1, '-', $3); }
    | TERM                   { $$ = $1; }
    ;

TERM
    : TERM '*' FACTOR        { $$ = genop($1, '*', $3); }
    | TERM '/' FACTOR        { $$ = genop($1, '/', $3); }
    | TERM '%' FACTOR        { $$ = genmod($1, $3); }
    | FACTOR                 { $$ = $1; }
    ;

FACTOR
    : ID                     { $$ = get_rvalue($1); free($1); }
    | ID '[' EXPR ']'        { $$ = get_array_rvalue($1, $3); free($1); }
    | '(' EXPR ')'           { $$ = $2; }
    | REAL                   { $$ = $1; }
    | COMPLEX                { $$ = $1; }
    ;

REAL
    : REALCONST              { $$ = $1; }
    | RATIONAL               { $$ = $1; }
    ;

REALCONST
    : INTCONST               { $$ = set_collection_intconst($1); }
    | FLTCONST               { $$ = set_collection_flconst($1); }
    ;

RATIONAL
    : RCOMP DOUBLE_DIV RCOMP { $$ = genrtl($1, $3); }
    ;

COMPLEX
    : RCOMP '@' RCOMP        { $$ = gencomplex($1, $3); }
    ;

RCOMP
    : REALCONST              { $$ = $1; }
    | ID                     { $$ = get_rvalue($1); free($1); }
    | ID '[' EXPR ']'        { $$ = get_array_rvalue($1, $3); free($1); }
    | '(' EXPR ')'           { $$ = $2; }
    ;

%%

void yyerror(const char* message) {
    if (!compile_failed) {
        compile_failed = true;
        cerr << "Error (line " << yylineno << "): " << message << '\n';
    }
}

int main(int argc, char* argv[]) {
    if (argc > 1) yyin = (FILE *)fopen(argv[1],"r");
    yyparse();
    if (argc > 1) fclose(yyin);
    //print_code();
    return 0;
}
