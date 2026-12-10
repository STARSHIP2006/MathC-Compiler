#include "backpatch.hpp"
#include "utils.hpp"
#include <algorithm>
#include <stdexcept>

vector<LoopList*> loop_stack;

PatchList makelist(int quad_number) { return PatchList{quad_number}; }

PatchList merge(const PatchList& first, const PatchList& second) {
    PatchList out;
    out.reserve(first.size() + second.size());
    out.insert(out.end(), first.begin(), first.end());
    out.insert(out.end(), second.begin(), second.end());
    return out;
}

void backpatch(const PatchList& pending, int target) {
    for (int quad_number : pending) {
        const int index = quad_number - FIRST_QUAD;
        if (index < 0 || index >= static_cast<int>(QT.size())) {
            fail_compile("internal error: backpatch refers to nonexistent quad " + to_string(quad_number));
        }
        Quad& q = QT[static_cast<size_t>(index)];
        if (q.operation != "jmp" && q.operation.rfind("jmp", 0) != 0) {
            fail_compile("internal error: attempting to backpatch a non-jump quad");
        }
        q.result = to_string(target);
    }
}

PatchList gen_goto() {
    return makelist(emit_quad("jmp", "", "", "_"));
}

void gen_goto_to(int target) { emit_quad("jmp", "", "", to_string(target)); }

static const char* relop_suffix(RelOp op) {
    switch (op) {
        case EQ: return "eq";
        case NEQ: return "ne";
        case GT: return "gt";
        case GEQ: return "ge";
        case LT: return "lt";
        case LEQ: return "le";
    }
    return "eq";
}

static const char* relop_symbol(RelOp op) {
    switch (op) {
        case EQ: return "==";
        case NEQ: return "!=";
        case GT: return ">";
        case GEQ: return ">=";
        case LT: return "<";
        case LEQ: return "<=";
    }
    return "?";
}

BoolList* gen_relop(collection* lhs, RelOp op, collection* rhs) {
    DataType common = static_cast<DataType>(max(address_type(lhs), address_type(rhs)));
    if (common == CPX_TYPE && op != EQ && op != NEQ) {
        fail_compile(string("'") + relop_symbol(op) + "' is not defined for complex operands");
    }
    lhs = convert(lhs, common);
    rhs = convert(rhs, common);

    const int true_jump = emit_quad(string("jmp") + type_prefix(common) + relop_suffix(op), addr_str(lhs), addr_str(rhs), "_");
    const int false_jump = emit_quad("jmp", "", "", "_");
    BoolList* result = new BoolList();
    result->truelist = makelist(true_jump);
    result->falselist = makelist(false_jump);
    return result;
}

BoolList* gen_true() {
    BoolList* result = new BoolList();
    result->truelist = gen_goto();
    return result;
}

BoolList* gen_false() {
    BoolList* result = new BoolList();
    result->falselist = gen_goto();
    return result;
}

void push_loop() { loop_stack.push_back(new LoopList()); }

LoopList* pop_loop() {
    if (loop_stack.empty()) fail_compile("internal error: loop stack underflow");
    LoopList* result = loop_stack.back();
    loop_stack.pop_back();
    return result;
}

bool in_loop() { return !loop_stack.empty(); }

PatchList gen_break() {
    if (!in_loop()) fail_compile("'break' used outside a loop");
    PatchList pending = gen_goto();
    loop_stack.back()->breaklist = merge(loop_stack.back()->breaklist, pending);
    return {};
}

PatchList gen_continue() {
    if (!in_loop()) fail_compile("'continue' used outside a loop");
    PatchList pending = gen_goto();
    loop_stack.back()->continuelist = merge(loop_stack.back()->continuelist, pending);
    return {};
}
