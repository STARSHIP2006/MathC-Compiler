#include "utils.hpp"
#include "ST.hpp"
#include "backpatch.hpp"
#include <bits/stdc++.h>

using namespace std;
bool compile_failed = false;
static int next_temp = 1;

void fail_compile(const string& message) {
    compile_failed = true;
    throw runtime_error(message);
}

const char* type_name(DataType type) {
    switch (type) {
        case INT_TYPE: return "int";
        case RTL_TYPE: return "rtl";
        case FLT_TYPE: return "flt";
        case CPX_TYPE: return "cpx";
        case ARRAY_TYPE: return "arr";
    }
    return "unknown";
}

char type_prefix(DataType type) {
    switch (type) {
        case INT_TYPE: return 'i';
        case RTL_TYPE: return 'r';
        case FLT_TYPE: return 'f';
        case CPX_TYPE: return 'c';
        case ARRAY_TYPE: break;
    }
    fail_compile("array values do not have a scalar type prefix");
}

int type_width(DataType type) {
    switch (type) {
        case INT_TYPE: return 4;
        case RTL_TYPE: return 8;
        case FLT_TYPE: return 8;
        case CPX_TYPE: return 16;
        case ARRAY_TYPE: break;
    }
    fail_compile("array elements must have a basic type");
}

DataType address_type(const collection* address) {
    if (!address) fail_compile("internal error: null address");
    if (address->category == VAR) {
        if (address->type == ARRAY_TYPE) fail_compile("an array cannot be used as a scalar value");
        return address->type;
    }
    return address->type;
}

string addr_str(const collection* address) {
    if (!address) fail_compile("internal error: null address");
    ostringstream out;
    switch (address->category) {
        case INT_CONST: out << address->int_val; break;
        case FLT_CONST: out << fixed << setprecision(6) << address->float_val; break;
        case TEMP: out << 't' << address->temp_num; break;
        case VAR: out << fetch_name(address->st); break;
    }
    return out.str();
}

static collection* make_temp(DataType type) {
    if (type == ARRAY_TYPE) fail_compile("internal error: array temporary requested");
    collection* value = new collection();
    value->category = TEMP;
    value->type = type;
    value->temp_num = next_temp++;
    return value;
}

collection* set_collection_intconst(int value) {
    collection* result = new collection();
    result->category = INT_CONST;
    result->type = INT_TYPE;
    result->int_val = value;
    return result;
}

collection* set_collection_flconst(double value) {
    collection* result = new collection();
    result->category = FLT_CONST;
    result->type = FLT_TYPE;
    result->float_val = value;
    return result;
}

collection* convert(collection* value, DataType target) {
    DataType source = address_type(value);
    if (source == target) return value;
    if (target == ARRAY_TYPE || source == ARRAY_TYPE) fail_compile("cannot convert an array as a scalar");
    collection* result = make_temp(target);
    emit_quad(string(type_name(source)) + "2" + type_name(target), addr_str(value), "", addr_str(result));
    return result;
}

collection* get_rvalue(const char* name) {
    stref ref = fetch(name);
    if (ref == -1) return set_collection_intconst(0);
    if (fetch_type(ref) == ARRAY_TYPE) {
        return set_collection_intconst(0);
    }
    collection* result = new collection();
    result->category = VAR;
    result->type = fetch_type(ref);
    result->st = ref;
    return result;
}

static collection* offset_for(collection* index, DataType element_type) {
    collection* integer_index = convert(index, INT_TYPE);
    return genop(integer_index, '*', set_collection_intconst(type_width(element_type)));
}

collection* get_array_rvalue(const char* name, collection* index) {
    stref ref = fetch(name);
    if (ref == -1 || fetch_type(ref) != ARRAY_TYPE) return set_collection_intconst(0);
    DataType element_type = fetch_element_type(ref);
    collection* offset = offset_for(index, element_type);
    collection* result = make_temp(element_type);
    emit_quad(string(1, type_prefix(element_type)) + "getarr", name, addr_str(offset), addr_str(result));
    return result;
}

static collection* generate_constructor(collection* lhs, collection* rhs,
                                        DataType component_type, DataType result_type,
                                        const string& operation) {
    lhs = convert(lhs, component_type);
    rhs = convert(rhs, component_type);
    collection* result = make_temp(result_type);
    emit_quad(operation, addr_str(lhs), addr_str(rhs), addr_str(result));
    return result;
}

collection* genop(collection* lhs, char op, collection* rhs) {
    DataType lhs_type = address_type(lhs);
    DataType rhs_type = address_type(rhs);
    DataType result_type = static_cast<DataType>(max(lhs_type, rhs_type));
    lhs = convert(lhs, result_type);
    rhs = convert(rhs, result_type);
    string opname;
    switch (op) {
        case '+': opname = "add"; break;
        case '-': opname = "sub"; break;
        case '*': opname = "mul"; break;
        case '/': opname = "div"; break;
        default: fail_compile("unsupported arithmetic operator");
    }
    collection* result = make_temp(result_type);
    emit_quad(string(1, type_prefix(result_type)) + opname, addr_str(lhs), addr_str(rhs), addr_str(result));
    return result;
}

collection* genmod(collection* lhs, collection* rhs) {
    lhs = convert(lhs, INT_TYPE);
    rhs = convert(rhs, INT_TYPE);
    collection* result = make_temp(INT_TYPE);
    emit_quad("irem", addr_str(lhs), addr_str(rhs), addr_str(result));
    return result;
}

collection* genrtl(collection* lhs, collection* rhs) {
    return generate_constructor(lhs, rhs, INT_TYPE, RTL_TYPE, "mkrtl");
}

collection* gencomplex(collection* lhs, collection* rhs) {
    return generate_constructor(lhs, rhs, FLT_TYPE, CPX_TYPE, "mkcpx");
}

void initialize_temp(collection* target, collection* value) {
    if (!target || target->category != TEMP) fail_compile("internal error: pset destination is not a temporary");
    const DataType value_type = address_type(value);
    if (target->type != value_type) fail_compile("internal error: pset type mismatch");
    emit_quad(string(1, type_prefix(value_type)) + "set", addr_str(value), "", addr_str(target));
}

void assign(const char* name, collection* value) {
    DataType value_type = address_type(value);
    store(name, value_type);
    emit_quad(string(1, type_prefix(value_type)) + "str", addr_str(value), "", name);
}

void assign_const_int(const char* name, int value) {
    store(name, INT_TYPE);
    emit_quad("istr", to_string(value), "", name);
}

void assign_array(const char* name, collection* index, collection* value) {
    DataType value_type = address_type(value);
    stref ref = fetch(name);
    DataType element_type;
    if (ref == -1 || fetch_type(ref) != ARRAY_TYPE) {
        store_array(name, value_type);
        element_type = value_type;
    } else {
        element_type = fetch_element_type(ref);
        value = convert(value, element_type);
    }
    collection* offset = offset_for(index, element_type);
    emit_quad(string(1, type_prefix(element_type)) + "strarr", addr_str(value), addr_str(offset), name);
}

static collection* gen_inplace_add(collection* value, int amount) {
    // Offsets are integer byte counts. Update the same temporary, matching the LA9 examples.
    const string name = addr_str(value);
    emit_quad("iadd", name, to_string(amount), name);
    return value;
}

void copy_array_band(const char* destination, collection* destination_index,
                     const char* source, collection* first, collection* last) {
    stref source_ref = fetch(source);
    if (source_ref == -1 || fetch_type(source_ref) != ARRAY_TYPE) {
        extern int yylineno;
        cerr << "Warning (line " << yylineno << "): cannot copy a band from '" << source
             << "' because it is not currently an array; no copying code generated.\n";
        return;
    }

    const DataType source_type = fetch_element_type(source_ref);
    stref destination_ref = fetch(destination);
    DataType destination_type;
    if (destination_ref == -1 || fetch_type(destination_ref) != ARRAY_TYPE) {
        store_array(destination, source_type);
        destination_type = source_type;
    } else {
        destination_type = fetch_element_type(destination_ref);
    }

    collection* destination_offset;
    if (destination_index) {
        destination_offset = offset_for(destination_index, destination_type);
    } else {
        destination_offset = make_temp(INT_TYPE);
        initialize_temp(destination_offset, set_collection_intconst(0));
    }

    const int source_width = type_width(source_type);
    const int destination_width = type_width(destination_type);
    collection* source_offset = genop(convert(first, INT_TYPE), '*', set_collection_intconst(source_width));
    collection* source_last = genop(convert(last, INT_TYPE), '*', set_collection_intconst(source_width));

    const int begin = nextinstr();
    const int exit_jump = emit_quad("jmpigt", addr_str(source_offset), addr_str(source_last), "_");
    collection* element = make_temp(source_type);
    emit_quad(string(1, type_prefix(source_type)) + "getarr", source, addr_str(source_offset), addr_str(element));
    if (source_type != destination_type) element = convert(element, destination_type);
    emit_quad(string(1, type_prefix(destination_type)) + "strarr", addr_str(element),
              addr_str(destination_offset), destination);
    gen_inplace_add(destination_offset, destination_width);
    gen_inplace_add(source_offset, source_width);
    emit_quad("jmp", "", "", to_string(begin));
    backpatch(PatchList{exit_jump}, nextinstr());
}

