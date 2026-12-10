#include <bits/stdc++.h>
#include "regalloc.hpp"
#include "quad.hpp"
using namespace std;

vector<RegisterDescriptor> register_descriptors;     // register -> names it holds
map<string, AddressDescriptor> address_descriptors;  // name -> where it lives
map<string, int> spill_slots;                        // temporary -> spill slot
vector<string> pending_code;                         // generated, not yet emitted
int register_count = ALLOCATABLE_REGISTER_COUNT;     // usable registers (main() may override)
int next_spill_slot = 0;                             // next free spill slot
int current_block = -1;                              // active basic block
int current_instruction = -1;                        // active quad index

void initialize_register_allocator(int count)
{
    // T = A op B needs A, B and T in registers at the same time (A and B are
    // protected while T is chosen), so fewer than 3 registers cannot work.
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

// True if `argument` is read at curr_inst or later in the block (empty = treated as used).
// The scan starts AT curr_inst (not after it): a temporary that is an operand of the
// quad being translated is still needed. Starting after it let attempt 5 free the
// register of operand B while A was being loaded, and B (an unsaved temporary)
// could then no longer be reloaded.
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

// Reset register state at block start
void begin_block(int block_id)
{
    if (block_id < 0 || block_id >= (int)blocks.size())
        throw out_of_range("Invalid basic block");
    current_block = block_id;
    current_instruction = blocks[block_id].first_index;
    for (int i = 0; i < register_count; i++) free_register(i);
    for (auto &[name, address] : address_descriptors) address.registers.clear();
}

// Write back dirty variables and release registers at block end
void end_block()
{
    write_back_block();
    for (int i = 0; i < register_count; i++)
        free_register(i);
    current_block = -1;
    current_instruction = -1;
}

// Get a register holding `operand` (attempts 1-6).
// Attempt 4 (T == A and only T in its register) is applied by the caller: attempt 1
// already returns A's register, and the backend reuses it for T only when
// register_holds_only() is true. A separate attempt 4 here could never fire.
int get_register(const string &operand, const string &destination,
                 const set<int> &protected_registers, bool allow_in_place)
{
    (void)destination;
    (void)allow_in_place;

    if (is_constant(operand)) return -1;                                        // constants need no register

    int reg = find_existing_register(operand);                                  // 1: already in a register
    if (reg != -1) return reg;

    reg = find_free_register(protected_registers);                              // 2: empty register
    if (reg == -1)                                                              // 3: all values safe in memory
    {
        reg = find_clean_memory_register(protected_registers);
        if (reg != -1) free_register(reg);
    }
    if (reg == -1)                                                              // 5: only dead temporaries
    {
        reg = find_dead_temporary_register(protected_registers);
        if (reg != -1) free_register(reg);
    }
    if (reg == -1)                                                              // 6: lowest score, spill it
    {
        reg = choose_least_score_register(protected_registers);
        if (reg != -1) spill_register(reg);
    }
    if (reg == -1) throw runtime_error("No register available");

    load_into(operand, reg);
    attach_name(operand, reg);
    return reg;
}

// Get a register for the result (attempts 1-3, 5, 6; no attempt 4; old value is not loaded)
int get_result_register(const string &destination, const set<int> &protected_registers)
{
    // 1: T's own register, but only if T is its sole occupant. If the register is
    //    shared (e.g. after `x = t`), overwriting it would destroy the other names'
    //    latest values, so a different register is chosen instead.
    int reg = find_existing_register(destination);
    if (reg != -1 && register_descriptors[reg].names.size() == 1) return reg;

    reg = find_free_register(protected_registers);                              // 2: empty register
    if (reg == -1)                                                              // 3: all values safe in memory
    {
        reg = find_clean_memory_register(protected_registers);
        if (reg != -1) free_register(reg);
    }
    if (reg == -1)                                                              // 5: only dead temporaries
    {
        reg = find_dead_temporary_register(protected_registers);
        if (reg != -1) free_register(reg);
    }
    if (reg == -1)                                                              // 6: lowest score, spill it
    {
        reg = choose_least_score_register(protected_registers);
        if (reg != -1) spill_register(reg);
    }
    if (reg == -1) throw runtime_error("No register available");
    return reg;
}

// Result lives only in the register (memory copy is stale)
void record_result(const string &destination, int register_number)
{
    if (register_number < 0 || register_number >= register_count)
        throw out_of_range("Invalid result register");
    detach_name(destination);                                                   // old register copies are now stale
    free_register(register_number);                                             // callers guarantee it holds nothing else
    attach_name(destination, register_number);
    ensure_address(destination).in_memory = false;
}

// T = A with A in a register: T shares A's register, no instruction is emitted.
// T's old locations are stale; A stays in the register.
void record_alias(const string &name, int register_number)
{
    if (register_number < 0 || register_number >= register_count)
        throw out_of_range("Invalid alias register");
    if (register_descriptors[register_number].names.count(name))                // `x = x`: nothing changes
        return;
    detach_name(name);
    attach_name(name, register_number);
    ensure_address(name).in_memory = false;                                     // memory copy is out of date
}

// True if `name` is the only value held in the register
bool register_holds_only(int register_number, const string &name)
{
    if (register_number < 0 || register_number >= register_count) return false;
    const set<string> &names = register_descriptors[register_number].names;
    return names.size() == 1 && names.count(name) == 1;
}

// After a store: memory is current, register copy (if any) stays valid
void record_store(const string &name, int source_register)
{
    detach_name(name);
    ensure_address(name).in_memory = true;
    if (source_register >= 0)
        attach_name(name, source_register);
}

// End-of-block write-back: store every modified VARIABLE that is not yet in memory.
// Temporaries are never written back (they are not used across blocks).
void write_back_block()
{
    for (int reg = 0; reg < register_count; reg++)
    {
        for (const string &name : register_descriptors[reg].names)
        {
            if (is_temporary(name)) continue;
            AddressDescriptor &address = ensure_address(name);
            if (!address.in_memory)
            {
                pending_code.push_back("STORE " + memory_location(name) + ", " + register_name(reg));
                address.in_memory = true;                                       // makes this idempotent
            }
        }
    }
}

// Empty a register and update address descriptors
void free_register(int register_number)
{
    if (register_number < 0 || register_number >= register_count)
        return;
    for (const string &name : register_descriptors[register_number].names)
        ensure_address(name).registers.erase(register_number);
    register_descriptors[register_number].names.clear();
}

// Store unsaved values (variables AND temporaries: both are still needed), then free it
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

// Emit a LOAD (value must be in memory)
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

// Remove name from all registers
void detach_name(const string &name)
{
    auto found = address_descriptors.find(name);
    if (found == address_descriptors.end())
        return;
    for (int reg : found->second.registers)
        register_descriptors[reg].names.erase(name);
    found->second.registers.clear();
}

// Record that a register holds name
void attach_name(const string &name, int register_number)
{
    register_descriptors[register_number].names.insert(name);
    ensure_address(name).registers.insert(register_number);
}

// Get (or create) the name's address descriptor.
// A new variable starts out in memory (it is a program variable); a new temporary
// does not exist anywhere yet. Relying on a default-constructed descriptor made
// the first load of any variable throw "Value unavailable in memory".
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

// Attempt 1: register already holding name
int find_existing_register(const string &name)
{
    auto found = address_descriptors.find(name);
    if (found == address_descriptors.end()) return -1;
    if (found->second.registers.empty()) return -1;
    return *found->second.registers.begin();
}

// Attempt 2: empty register
int find_free_register(const set<int> &protected_registers)
{
    for (int i = 0; i < register_count; i++)
    {
        if (protected_registers.count(i)) continue;
        if (register_descriptors[i].names.empty()) return i;
    }
    return -1;
}

// Attempt 3: non-empty register whose values are all in memory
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

// Attempt 5: register holding only dead temporaries
int find_dead_temporary_register(const set<int> &protected_registers)
{
    for (int i = 0; i < register_count; i++)
    {
        if (protected_registers.count(i)) continue;
        if (contains_only_dead_temporaries(i)) return i;
    }
    return -1;
}

// True if register is non-empty and holds only dead temporaries
bool contains_only_dead_temporaries(int register_number)
{
    if (register_descriptors[register_number].names.empty()) return false;
    if (current_block < 0) return false;
    int last_idx = blocks[current_block].last_index;
    for (string name : register_descriptors[register_number].names)
    {
        if (!is_temporary(name)) return false;
        if (used(name, current_instruction, last_idx)) return false;
    }
    return true;
}

// Number of values in the register not yet in memory
int register_score(int register_number)
{
    int score = 0;
    for (const string &name : register_descriptors[register_number].names)
        if (!ensure_address(name).in_memory) score++;
    return score;
}

// Attempt 6: register with the fewest unsaved values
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

// Return and clear generated code
vector<string> take_pending_code()
{
    vector<string> result;
    result.swap(pending_code);
    return result;
}

// Temporaries are named $1, $2, ... (the assignment's convention). A user variable
// called t1 must NOT be mistaken for a temporary.
bool is_temporary(const string &name)
{
    if (name.size() < 2 || name[0] != 't') return false;
    for (size_t i = 1; i < name.size(); i++)
        if (!isdigit(static_cast<unsigned char>(name[i]))) return false;
    return true;
}

// One definition of "constant" shared with the backend (strtod accepted inf/nan/hex)
bool is_constant(const string &value)
{
    return is_numeric_literal(value);
}