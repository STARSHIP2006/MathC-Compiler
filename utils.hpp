#pragma once
#include <string>
#include "data.hpp"
#include "quad.hpp"

collection* set_collection_intconst(int value);
collection* set_collection_flconst(double value);
collection* get_rvalue(const char* name);
collection* get_array_rvalue(const char* name, collection* index);
collection* convert(collection* value, DataType target);
collection* genop(collection* lhs, char op, collection* rhs);
collection* genmod(collection* lhs, collection* rhs);
collection* genrtl(collection* lhs, collection* rhs);
collection* gencomplex(collection* lhs, collection* rhs);
void initialize_temp(collection* target, collection* value);
void assign(const char* name, collection* value);
void assign_const_int(const char* name, int value);
void assign_array(const char* name, collection* index, collection* value);
void copy_array_band(const char* destination, collection* destination_index,
                     const char* source, collection* first, collection* last);
const char* type_name(DataType type);
char type_prefix(DataType type);
int type_width(DataType type);
string addr_str(const collection* address);
DataType address_type(const collection* address);
void fail_compile(const string& message);
