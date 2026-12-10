#pragma once

#include <bits/stdc++.h>
#include "data.hpp"
#include "quad.hpp"

using namespace std;

constexpr int ALLOCATABLE_REGISTER_COUNT = 5;
struct RegisterDescriptor
{
    set<string> names;
};

struct AddressDescriptor
{
    bool in_memory = true;
    set<int> registers;
};

extern vector<RegisterDescriptor> register_descriptors;
extern map<string, AddressDescriptor> address_descriptors;
extern map<string, int> spill_slots;
extern vector<string> pending_code;
extern int register_count;
extern int next_spill_slot;
extern int current_block;
extern int current_instruction;


// default follows the (possibly overridden) register_count instead of the constant 5
void initialize_register_allocator(int count = register_count);
void build_basic_blocks(const vector<Quad> &quads);
void begin_block(int block_id);

int get_register(const string &operand, const string &destination, const set<int> &protected_registers, bool allow_in_place, bool &replaced);
int get_result_register(const string &destination, const set<int> &protected_registers);

void record_result(const string &destination,int register_number);
void record_store(const string &name,int source_register);
void record_alias(const string &name, int register_number);          
bool register_holds_only(int register_number, const string &name);

void write_back_block();
void spill_register(int register_number);
void free_register(int register_number);
void load_into(const string &name,int register_number);
string memory_location(const string &name);
vector<string> take_pending_code();
void end_block();

int find_existing_register(const string &name);
int find_free_register(const set<int> &protected_registers);
int find_clean_memory_register(const set<int> &protected_registers);
int find_dead_temporary_register(const set<int> &protected_registers);
int choose_least_score_register(const set<int> &protected_registers);
int register_score(int register_number);
bool contains_only_dead_temporaries(int register_number);
bool used(string &argument, int curr_inst, int last_idx);

AddressDescriptor &ensure_address(const string &name);
void attach_name(const string &name, int register_number);
void detach_name(const string &name);

bool is_temporary(const string &name);
bool is_constant(const string &value);
bool is_numeric_literal(const string &value);
string register_name(int number);
void print_register_allocation(ostream &output);
void set_current_instruction(int inst);