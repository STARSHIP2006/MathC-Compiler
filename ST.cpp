#include "ST.hpp"
#include <stdexcept>
#include <iostream>
#include <unordered_map>

map<stref, symentry> symboltable;
int next_stref = 0;
static unordered_map<string, stref> ref_by_name;

stref store(const string& name, DataType type) {
    auto found = ref_by_name.find(name);
    if (found != ref_by_name.end()) {
        symentry& entry = symboltable.at(found->second);
        entry.type = type;
        return found->second;
    }
    const stref ref = next_stref++;
    symboltable.emplace(ref, symentry{name, type, INT_TYPE});
    ref_by_name.emplace(name, ref);
    return ref;
}

stref store_array(const string& name, DataType element_type) {
    auto found = ref_by_name.find(name);
    if (found != ref_by_name.end()) {
        symentry& entry = symboltable.at(found->second);
        entry.type = ARRAY_TYPE;
        entry.element_type = element_type;
        return found->second;
    }
    const stref ref = next_stref++;
    symboltable.emplace(ref, symentry{name, ARRAY_TYPE, element_type});
    ref_by_name.emplace(name, ref);
    return ref;
}

stref fetch(const string& name) {
    auto found = ref_by_name.find(name);
    return found == ref_by_name.end() ? -1 : found->second;
}

DataType fetch_type(stref ref) {
    auto found = symboltable.find(ref);
    if (found == symboltable.end()) throw out_of_range("Invalid symbol-table reference");
    return found->second.type;
}

DataType fetch_element_type(stref ref) {
    auto found = symboltable.find(ref);
    if (found == symboltable.end()) throw out_of_range("Invalid symbol-table reference");
    if (found->second.type != ARRAY_TYPE) throw logic_error("Symbol is not an array");
    return found->second.element_type;
}

const string& fetch_name(stref ref) {
    auto found = symboltable.find(ref);
    if (found == symboltable.end()) throw out_of_range("Invalid symbol-table reference");
    return found->second.name;
}

void print_ST() {
    for (const auto& [ref, entry] : symboltable) {
        if (entry.type == ARRAY_TYPE) {
            const char* element = entry.element_type == INT_TYPE ? "int" :
                                  entry.element_type == RTL_TYPE ? "rtl" :
                                  entry.element_type == FLT_TYPE ? "flt" : "cpx";
            cout << "ST[" << ref << "] " << entry.name << " arr(" << element << ")\n";
        } else {
            const char* type = entry.type == INT_TYPE ? "int" : entry.type == RTL_TYPE ? "rtl" :
                               entry.type == FLT_TYPE ? "flt" : "cpx";
            cout << "ST[" << ref << "] " << entry.name << " " << type << "\n";
        }
    }
}
