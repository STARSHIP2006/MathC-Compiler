#pragma once
#include <map>
#include <string>
#include "data.hpp"

struct symentry {
    string name;
    DataType type = INT_TYPE;
    DataType element_type = INT_TYPE; // Used only when type == ARRAY_TYPE.
};

extern map<stref, symentry> symboltable;
extern int next_stref;

stref store(const string& name, DataType type);
stref store_array(const string& name, DataType element_type);
stref fetch(const string& name);
DataType fetch_type(stref ref);
DataType fetch_element_type(stref ref);
const string& fetch_name(stref ref);
void print_ST();
