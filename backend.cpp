#include "backend.hpp"
#include "regalloc.hpp"
#include "quad.hpp"
#include "utils.hpp"

#include <bits/stdc++.h>

using namespace std;

// Target code table T; not cleared per block so jump targets can be resolved.
vector<string> target_code;
bool target_code_ready = false;

struct PendingJump {
    int index;
    int ir_target;
};
static vector<PendingJump> pending_jumps;

string register_name(int number) {
    if (number < 0 || number >= register_count)
        throw runtime_error("Invalid register number");
    return "R" + to_string(number + 1);
}

// Strict literal; strtod would also accept inf, nan and hex.
bool is_numeric_literal(const string& s) {
    size_t i = 0, n = s.size();
    if (i < n && (s[i] == '+' || s[i] == '-')) i++;

    size_t digits = 0;
    while (i < n && isdigit(static_cast<unsigned char>(s[i]))) { i++; digits++; }
    if (i < n && s[i] == '.') {
        i++;
        while (i < n && isdigit(static_cast<unsigned char>(s[i]))) { i++; digits++; }
    }
    if (digits == 0) return false;

    if (i < n && (s[i] == 'e' || s[i] == 'E')) {
        i++;
        if (i < n && (s[i] == '+' || s[i] == '-')) i++;
        size_t exp_digits = 0;
        while (i < n && isdigit(static_cast<unsigned char>(s[i]))) { i++; exp_digits++; }
        if (exp_digits == 0) return false;
    }
    return i == n;
}

string immediate(const string& value) {
    return "#" + value;
}

void emit(const string& instruction) {
    target_code.push_back(instruction);
}

void append_allocator_code() {
    for (const string& instruction : take_pending_code())
        emit(instruction);
}

static int ir_jump_target(const Quad& quad) {
    return stoi(quad.result) - FIRST_QUAD;
}

// The target number is appended later by patch_jumps().
static void emit_jump(const string& text_without_target, const Quad& quad) {
    pending_jumps.push_back({static_cast<int>(target_code.size()), ir_jump_target(quad)});
    emit(text_without_target);
}

string target_operand(const string& operand, int reg) {
    if (is_numeric_literal(operand))
        return immediate(operand);
    if (reg < 0)
        throw runtime_error("Operand has no allocated register: " + operand);
    return register_name(reg);
}

string type_code(char prefix) {
    switch (prefix) {
        case 'i': return "I";
        case 'r': return "R";
        case 'f': return "F";
        case 'c': return "C";
        default:
            throw runtime_error("Unknown type prefix");
    }
}

bool is_conversion(const string& operation) {
    static const set<string> conversions = [] {
        const vector<string> types = {"int", "flt", "rtl", "cpx"};
        set<string> result;
        for (const string& from : types)
            for (const string& to : types)
                if (from != to) result.insert(from + "2" + to);
        return result;
    }();
    return conversions.count(operation) > 0;
}

string conversion_mnemonic(const string& operation) {
    size_t pos = operation.find('2');
    if (pos == string::npos)
        throw runtime_error("Invalid conversion");

    static const map<string, string> codes = {
        {"int", "I"}, {"rtl", "R"}, {"flt", "F"}, {"cpx", "C"}
    };
    return "CONV." + codes.at(operation.substr(0, pos)) + "2" +
           codes.at(operation.substr(pos + 1));
}

string arithmetic_mnemonic(const string& operation) {
    if (operation == "add") return "ADD";
    if (operation == "sub") return "SUB";
    if (operation == "mul") return "MUL";
    if (operation == "div") return "DIV";
    if (operation == "rem") return "REM";
    throw runtime_error("Unknown arithmetic operation");
}

string relation_mnemonic(const string& op) {
    string operation = op.substr(0, 3) + op.substr(4, 2);
    if (operation == "jmpeq") return "JEQ";
    if (operation == "jmpne") return "JNE";
    if (operation == "jmpgt") return "JGT";
    if (operation == "jmpge") return "JGE";
    if (operation == "jmplt") return "JLT";
    if (operation == "jmple") return "JLE";
    throw runtime_error("Unknown relational operation");
}

// T = OP A B (arithmetic and constructors)
static void translate_two_operand(const Quad& quad, const string& mnemonic) {
    bool replaced = false;
    int reg_a = get_register(quad.argument1, quad.result, {}, true, replaced);
    append_allocator_code();
    set<int> keep;
    if (reg_a >= 0) keep.insert(reg_a);

    int reg_b = get_register(quad.argument2, quad.result, keep, !replaced, replaced);
    append_allocator_code();

    int reg_t;
    // Attempt 4: reuse A's register for T only if T is its sole occupant.
    if (quad.result == quad.argument1 && reg_a >= 0 &&
        register_holds_only(reg_a, quad.result)) {
        reg_t = reg_a;
    } else {
        if (reg_b >= 0) keep.insert(reg_b);
        reg_t = get_result_register(quad.result, keep);
        append_allocator_code();
    }

    emit(mnemonic + " " + register_name(reg_t) +
         ", " + target_operand(quad.argument1, reg_a) +
         ", " + target_operand(quad.argument2, reg_b));

    record_result(quad.result, reg_t);
}

void translate_binary(const Quad& quad) {
    translate_two_operand(quad,
        arithmetic_mnemonic(quad.operation.substr(1)) + "." + type_code(quad.operation[0]));
}

void translate_constructor(const Quad& quad) {
    translate_two_operand(quad, quad.operation == "mkrtl" ? "MKRTL" : "MKCPX");
}

// T = CONV A
void translate_conversion(const Quad& quad) {
    bool replaced = false;
    int source_register = get_register(quad.argument1, quad.result, {}, true, replaced);
    append_allocator_code();

    int destination_register;
    if (quad.result == quad.argument1 && source_register >= 0 &&
        register_holds_only(source_register, quad.result)) {
        destination_register = source_register;
    } else {
        set<int> keep;
        if (source_register >= 0) keep.insert(source_register);
        destination_register = get_result_register(quad.result, keep);
        append_allocator_code();
    }

    emit(conversion_mnemonic(quad.operation) +
         " " + register_name(destination_register) +
         ", " + target_operand(quad.argument1, source_register));

    record_result(quad.result, destination_register);
}

// T = A. A constant is loaded into T's register; otherwise T shares A's
// register and no instruction is emitted. No STORE is issued here.
void translate_set(const Quad& quad) {
    if (is_numeric_literal(quad.argument1)) {
        int reg_t = get_result_register(quad.result, {});
        append_allocator_code();

        emit("MOV." + type_code(quad.operation[0]) +
             " " + register_name(reg_t) +
             ", " + immediate(quad.argument1));

        record_result(quad.result, reg_t);
        return;
    }
    bool replaced = false;
    int reg_a = get_register(quad.argument1, "", {}, false, replaced);
    append_allocator_code();

    record_alias(quad.result, reg_a);
}

void translate_temporary_set(const Quad& quad) {
    translate_set(quad);
}

void translate_scalar_store(const Quad& quad) {
    translate_set(quad);
}

void translate_array_read(const Quad& quad) {
    bool replaced = false;
    int offset_register = get_register(quad.argument2, quad.result, {}, false, replaced);
    append_allocator_code();

    set<int> keep;
    if (offset_register >= 0) keep.insert(offset_register);

    int result_register = get_result_register(quad.result, keep);
    append_allocator_code();

    emit("LOADARR." + type_code(quad.operation[0]) +
         " " + register_name(result_register) +
         ", [ARR:" + quad.argument1 +
         " + " + target_operand(quad.argument2, offset_register) + "]");

    record_result(quad.result, result_register);
}

void translate_array_write(const Quad& quad) {
    bool replaced = false;
    int value_register = get_register(quad.argument1, "", {}, true, replaced);
    append_allocator_code();

    set<int> keep;
    if (value_register >= 0) keep.insert(value_register);

    int offset_register = get_register(quad.argument2, "", keep, !replaced, replaced);
    append_allocator_code();

    emit("STOREARR." + type_code(quad.operation[0]) +
         " [ARR:" + quad.result +
         " + " + target_operand(quad.argument2, offset_register) + "], " +
         target_operand(quad.argument1, value_register));

    // The name is now an array; drop any pending scalar value so it is never stored.
    detach_name(quad.result);
    ensure_address(quad.result).in_memory = true;
}

void translate_conditional_jump(const Quad& quad) {
    bool replaced = false;
    int reg_a = get_register(quad.argument1, "", {}, true, replaced);
    append_allocator_code();

    set<int> keep;
    if (reg_a >= 0) keep.insert(reg_a);

    int reg_b = get_register(quad.argument2, "", keep, !replaced, replaced);
    append_allocator_code();

    // Stores must come before the jump, or they are skipped when it is taken.
    write_back_block();
    append_allocator_code();

    emit_jump(relation_mnemonic(quad.operation) +
              " " + target_operand(quad.argument1, reg_a) +
              ", " + target_operand(quad.argument2, reg_b) +
              ", ", quad);
}

void translate_unconditional_jump(const Quad& quad) {
    write_back_block();
    append_allocator_code();
    emit_jump("JMP ", quad);
}

void translate_halt(const Quad& quad) {
    (void)quad;
    write_back_block();
    append_allocator_code();
    emit("HALT");
}

void translate_quad(const Quad& quad) {
    const string& operation = quad.operation;

    if (operation == "halt") { translate_halt(quad); return; }
    if (operation == "jmp")  { translate_unconditional_jump(quad); return; }
    if (operation.rfind("jmp", 0) == 0) { translate_conditional_jump(quad); return; }

    if (operation == "mkrtl" || operation == "mkcpx") { translate_constructor(quad); return; }
    if (is_conversion(operation)) { translate_conversion(quad); return; }

    if (operation.size() >= 2) {
        string suffix = operation.substr(1);

        if (suffix == "add" || suffix == "sub" || suffix == "mul" ||
            suffix == "div" || suffix == "rem") { translate_binary(quad); return; }
        if (suffix == "set")    { translate_temporary_set(quad); return; }
        if (suffix == "str")    { translate_scalar_store(quad); return; }
        if (suffix == "getarr") { translate_array_read(quad); return; }
        if (suffix == "strarr") { translate_array_write(quad); return; }
    }

    throw runtime_error("Unsupported IR operation: " + operation);
}

// Replaces IR jump targets with target-code instruction numbers.
static void patch_jumps(const vector<int>& block_start) {
    map<int, int> block_of_leader;
    for (int b = 0; b < static_cast<int>(blocks.size()); b++)
        block_of_leader[blocks[b].first_index] = b;

    for (const PendingJump& jump : pending_jumps) {
        int destination;
        if (jump.ir_target == static_cast<int>(QT.size())) {
            destination = static_cast<int>(target_code.size());
        } else {
            auto it = block_of_leader.find(jump.ir_target);
            if (it == block_of_leader.end())
                throw runtime_error("Jump target is not the start of a basic block");
            destination = block_start[it->second];
        }
        target_code[jump.index] += to_string(FIRST_QUAD + destination);
    }
    pending_jumps.clear();
}

static void print_target_code(const vector<int>& block_start) {
    for (int b = 0; b < static_cast<int>(block_start.size()); b++) {
        int end = (b + 1 < static_cast<int>(block_start.size()))
                      ? block_start[b + 1]
                      : static_cast<int>(target_code.size());
        cout << "Block " << b + 1 << " :" << endl;
        for (int i = block_start[b]; i < end; i++)
            cout << "\t" << FIRST_QUAD + i << ": " << target_code[i] << endl;
    }
}

void generate_target_code() {
    target_code.clear();
    pending_jumps.clear();
    target_code_ready = false;

    initialize_register_allocator(register_count);
    divide_into_blocks();

    vector<int> block_start(blocks.size());

    for (int block_id = 0; block_id < static_cast<int>(blocks.size()); block_id++) {
        block_start[block_id] = static_cast<int>(target_code.size());

        begin_block(block_id);
        append_allocator_code();

        const BasicBlock& block = blocks[block_id];
        for (int i = block.first_index; i <= block.last_index; i++) {
            set_current_instruction(i);
            translate_quad(QT[i]);
            append_allocator_code();
        }

        end_block();
        append_allocator_code();
    }

    patch_jumps(block_start);
    print_target_code(block_start);
    target_code_ready = true;
}