#pragma once
#include "data.hpp"
#include "utils.hpp"

int nextinstr();
PatchList makelist(int quad_number);
PatchList merge(const PatchList& first, const PatchList& second);
void backpatch(const PatchList& pending, int target);
PatchList gen_goto();
void gen_goto_to(int target);
BoolList* gen_relop(collection* lhs, RelOp op, collection* rhs);
BoolList* gen_true();
BoolList* gen_false();
void push_loop();
LoopList* pop_loop();
bool in_loop();
PatchList gen_break();
PatchList gen_continue();
