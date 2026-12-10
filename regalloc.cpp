#include <bits/stdc++.h>
#include "regalloc.hpp"
#include "quad.hpp"
using namespace std;

vector<RegisterDescriptor> register_descriptors;
map<string, AddressDescriptor> address_descriptors;
map<string, int> spill_slots;
vector<string> pending_code;
int register_count = ALLOCATABLE_REGISTER_COUNT;     // main() may override
int next_spill_slot = 0;
int current_block = -1;
int current_instruction = -1;

void initialize_register_allocator(int count)
{
    // A, B and T must be in registers at the same time.
    if (count < 3)
        throw invalid_argument("At least 3 registers are required");
    register_count = count;

    register_descriptors.clear();
    register_descriptors.resize(register_count);

    address_descriptors.clear();
    spill_slots.clear();
    pending_code.clear();

    next_spill_slot = 0;
    current_block = -1;
    current_instruction = -1;
}

void set_current_instruction(int inst)
{
    current_instruction = inst;
}

// True if `argument` is read at curr_inst or later in the block.
// The scan includes curr_inst: operands of the current quad are still needed.
bool used(string &argument, int curr_inst, int last_idx)
{
    if (!argument.empty())
    {
        for (int j = curr_inst; j <= last_idx; j++)
            if (QT[j].argument1 == argument or QT[j].argument2 == argument)
                return true;
        return false;
    }
    return true;
}

// True if some path leaving the current block reads `name` before redefining it.
static bool live_out_of_block(const string &name)
{
    if (current_block < 0) return false;
    vector<bool> visited(blocks.size(), false);
    vector<int> work(blocks[current_block].successors.begin(),
                     blocks[current_block].successors.end());
    while (!work.empty())
    {
        int b = work.back();
        work.pop_back();
        if (visited[b]) continue;
        visited[b] = true;

        bool killed = false;
        for (int j = blocks[b].first_index; j <= blocks[b].last_index; j++)
        {
            if (QT[j].argument1 == name || QT[j].argument2 == name)
                return true;
            if (QT[j].result == name) { killed = true; break; }
        }
        if (!killed)
            for (int succ : blocks[b].successors) work.push_back(succ);
    }
    return false;
}

void begin_block(int block_id)
{
    if (block_id < 0 || block_id >= (int)blocks.size())
        throw out_of_range("Invalid basic block");
    current_block = block_id;
    current_instruction = blocks[block_id].first_index;
    for (int i = 0; i < register_count; i++) free_register(i);
    for (auto &[name, address] : address_descriptors) address.registers.clear();
}

void end_block()
{
    write_back_block();
    for (int i = 0; i < register_count; i++)
        free_register(i);
    current_block = -1;
    current_instruction = -1;
}

// Attempts 1-6 for `operand`. allow_in_place enables attempt 4: reuse the
// destination's register when it is the destination's sole occupant.
int get_register(const string &operand, const string &destination,
                 const set<int> &protected_registers, bool allow_in_place, bool &replaced)
{
    if (is_constant(operand)) return -1;

    int reg = find_existing_register(operand);                                  // attempt 1
    if (reg != -1) return reg;

    reg = find_free_register(protected_registers);                              // attempt 2
    if (reg == -1)                                                              // attempt 3
    {
        reg = find_clean_memory_register(protected_registers);
        if (reg != -1) free_register(reg);
    }
    if(reg == -1 and allow_in_place)                                            // attempt 4
    {
        reg = find_existing_register(destination);
        if(reg != -1 and register_descriptors[reg].names.size() == 1) 
        {
            free_register(reg);
            replaced = true;
        }
    }
    if (reg == -1)                                                              // attempt 5
    {
        reg = find_dead_temporary_register(protected_registers);
        if (reg != -1) free_register(reg);
    }
    if (reg == -1)                                                              // attempt 6
    {
        reg = choose_least_score_register(protected_registers);
        if (reg != -1) spill_register(reg);
    }
    if (reg == -1) throw runtime_error("No register available");

    load_into(operand, reg);
    attach_name(operand, reg);
    return reg;
}

// Attempts 1-3, 5, 6; the old value is not loaded.
int get_result_register(const string &destination, const set<int> &protected_registers)
{
    // Reuse T's register only if T is its sole occupant; a shared register
    // (e.g. after `x = t`) holds other names' latest values.
    int reg = find_existing_register(destination);
    if (reg != -1 && register_descriptors[reg].names.size() == 1) return reg;

    reg = find_free_register(protected_registers);
    if (reg == -1)
    {
        reg = find_clean_memory_register(protected_registers);
        if (reg != -1) free_register(reg);
    }
    if (reg == -1)
    {
        reg = find_dead_temporary_register(protected_registers);
        if (reg != -1) free_register(reg);
    }
    if (reg == -1)
    {
        reg = choose_least_score_register(protected_registers);
        if (reg != -1) spill_register(reg);
    }
    if (reg == -1) throw runtime_error("No register available");
    return reg;
}

// The result lives only in the register; its memory copy is stale.
void record_result(const string &destination, int register_number)
{
    if (register_number < 0 || register_number >= register_count)
        throw out_of_range("Invalid result register");
    detach_name(destination);
    free_register(register_number);
    attach_name(destination, register_number);
    ensure_address(destination).in_memory = false;
}

// T = A: T shares A's register and no code is emitted.
void record_alias(const string &name, int register_number)
{
    if (register_number < 0 || register_number >= register_count)
        throw out_of_range("Invalid alias register");
    if (register_descriptors[register_number].names.count(name))
        return;
    detach_name(name);
    attach_name(name, register_number);
    ensure_address(name).in_memory = false;
}

bool register_holds_only(int register_number, const string &name)
{
    if (register_number < 0 || register_number >= register_count) return false;
    const set<string> &names = register_descriptors[register_number].names;
    return names.size() == 1 && names.count(name) == 1;
}

void record_store(const string &name, int source_register)
{
    detach_name(name);
    ensure_address(name).in_memory = true;
    if (source_register >= 0)
        attach_name(name, source_register);
}

// Store modified variables not yet in memory. A temporary is stored only if
// it is live-out of the block.
void write_back_block()
{
    for (int reg = 0; reg < register_count; reg++)
    {
        for (const string &name : register_descriptors[reg].names)
        {
            if (is_temporary(name) && !live_out_of_block(name)) continue;
            AddressDescriptor &address = ensure_address(name);
            if (!address.in_memory)
            {
                pending_code.push_back("STORE " + memory_location(name) + ", " + register_name(reg));
                address.in_memory = true;
            }
        }
    }
}

void free_register(int register_number)
{
    if (register_number < 0 || register_number >= register_count)
        return;
    for (const string &name : register_descriptors[register_number].names)
        ensure_address(name).registers.erase(register_number);
    register_descriptors[register_number].names.clear();
}

// Store unsaved variables and temporaries, then free the register.
void spill_register(int register_number)
{
    for (const string &name : register_descriptors[register_number].names)
    {
        AddressDescriptor &address = ensure_address(name);
        if (!address.in_memory)
        {
            pending_code.push_back("STORE " + memory_location(name) + ", " + register_name(register_number));
            address.in_memory = true;
        }
    }
    free_register(register_number);
}

void load_into(const string &name, int register_number)
{
    if (!ensure_address(name).in_memory)
        throw runtime_error("Value unavailable in memory: " + name);
    pending_code.push_back("LOAD " + register_name(register_number) + ", " + memory_location(name));
}

// Variable -> [VAR:x], temporary -> [SPILL:n]
string memory_location(const string &name)
{
    if (!is_temporary(name))
        return "[VAR:" + name + "]";
    if (!spill_slots.count(name))
        spill_slots[name] = next_spill_slot++;
    return "[SPILL:" + to_string(spill_slots[name]) + "]";
}

void detach_name(const string &name)
{
    auto found = address_descriptors.find(name);
    if (found == address_descriptors.end())
        return;
    for (int reg : found->second.registers)
        register_descriptors[reg].names.erase(name);
    found->second.registers.clear();
}

void attach_name(const string &name, int register_number)
{
    register_descriptors[register_number].names.insert(name);
    ensure_address(name).registers.insert(register_number);
}

// A new variable starts in memory; a new temporary does not exist anywhere yet.
AddressDescriptor &ensure_address(const string &name)
{
    auto it = address_descriptors.find(name);
    if (it == address_descriptors.end())
    {
        AddressDescriptor fresh;
        fresh.in_memory = !is_temporary(name);
        it = address_descriptors.emplace(name, fresh).first;
    }
    return it->second;
}

int find_existing_register(const string &name)
{
    auto found = address_descriptors.find(name);
    if (found == address_descriptors.end()) return -1;
    if (found->second.registers.empty()) return -1;
    return *found->second.registers.begin();
}

int find_free_register(const set<int> &protected_registers)
{
    for (int i = 0; i < register_count; i++)
    {
        if (protected_registers.count(i)) continue;
        if (register_descriptors[i].names.empty()) return i;
    }
    return -1;
}

// Non-empty register whose values are all in memory.
int find_clean_memory_register(const set<int> &protected_registers)
{
    for (int i = 0; i < register_count; i++)
    {
        if (protected_registers.count(i)) continue;
        if (register_descriptors[i].names.empty()) continue;
        bool clean = true;
        for (const string &name : register_descriptors[i].names)
        {
            if (!ensure_address(name).in_memory)
            {
                clean = false;
                break;
            }
        }
        if (clean) return i;
    }
    return -1;
}

int find_dead_temporary_register(const set<int> &protected_registers)
{
    for (int i = 0; i < register_count; i++)
    {
        if (protected_registers.count(i)) continue;
        if (contains_only_dead_temporaries(i)) return i;
    }
    return -1;
}

// Non-empty register holding only temporaries that are never read again.
bool contains_only_dead_temporaries(int register_number)
{
    if (register_descriptors[register_number].names.empty()) return false;
    if (current_block < 0) return false;
    int last_idx = blocks[current_block].last_index;
    for (string name : register_descriptors[register_number].names)
    {
        if (!is_temporary(name)) return false;
        if (used(name, current_instruction, last_idx)) return false;
        if (live_out_of_block(name)) return false;
    }
    return true;
}

// Number of values in the register not yet in memory.
int register_score(int register_number)
{
    int score = 0;
    for (const string &name : register_descriptors[register_number].names)
        if (!ensure_address(name).in_memory) score++;
    return score;
}

int choose_least_score_register(const set<int> &protected_registers)
{
    int best_register = -1;
    int minimum_score = INT_MAX;
    for (int i = 0; i < register_count; i++)
    {
        if (protected_registers.count(i)) continue;
        int score = register_score(i);
        if (score < minimum_score)
        {
            minimum_score = score;
            best_register = i;
        }
    }
    return best_register;
}

vector<string> take_pending_code()
{
    vector<string> result;
    result.swap(pending_code);
    return result;
}

// Temporary names have the form t<digits>.
bool is_temporary(const string &name)
{
    if (name.size() < 2 || name[0] != 't') return false;
    for (size_t i = 1; i < name.size(); i++)
        if (!isdigit(static_cast<unsigned char>(name[i]))) return false;
    return true;
}

bool is_constant(const string &value)
{
    return is_numeric_literal(value);
}