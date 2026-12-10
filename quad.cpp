#include "quad.hpp"
#include "utils.hpp"
#include <bits/stdc++.h>
using namespace std;

vector<Quad> QT;
vector<int> boundary;
vector<BasicBlock> blocks;
int current = 0;

int nextinstr() { return FIRST_QUAD + static_cast<int>(QT.size()); }

int emit_quad(const string& operation, const string& arg1, const string& arg2, const string& result) {
    QT.push_back(Quad{operation, arg1, arg2, result});
    return FIRST_QUAD + static_cast<int>(QT.size()) - 1;
}

void emit_halt() { emit_quad("halt"); }

void validate_code() {
    const int last = FIRST_QUAD + static_cast<int>(QT.size()) - 1;
    for (size_t i = 0; i < QT.size(); ++i) {
        const Quad& q = QT[i];
        const bool jump = q.operation == "jmp" || q.operation.rfind("jmp", 0) == 0;
        if (!jump) continue;
        try {
            size_t used = 0;
            const int target = stoi(q.result, &used);
            if (used != q.result.size() || target < FIRST_QUAD || target > last) {
                fail_compile("internal error: invalid or unpatched jump target at quad " + to_string(FIRST_QUAD + i));
            }
        } catch (const invalid_argument&) {
            fail_compile("internal error: unpatched jump at quad " + to_string(FIRST_QUAD + i));
        } catch (const out_of_range&) {
            fail_compile("internal error: invalid jump target at quad " + to_string(FIRST_QUAD + i));
        }
    }
}

bool check_jump(Quad q)
{
    string s = q.operation;
    if(s.substr(0, 3) == "jmp") return true;
    return false;
}
bool is_unconditional_jump(Quad q)
{
    if(q.operation == "jmp") return true;
    else return false;
}
static void add_edge(int from, int to)
{
    auto& s = blocks[from].successors;
    if (find(s.begin(), s.end(), to) != s.end()) return;  // no duplicates
    s.push_back(to);
    blocks[to].predecessors.push_back(from);
}

void divide_into_blocks()
{
    blocks.clear();
    const int n = (int)QT.size();
    if (n == 0) return;

    // 1. Find leaders
    set<int> leaders = {0};
    for (int i = 0; i < n; i++)
    {
        if (!check_jump(QT[i])) continue;
        int target = stoi(QT[i].result) - FIRST_QUAD;
        if (target >= 0 && target < n) leaders.insert(target);
        if (i + 1 < n) leaders.insert(i + 1);
    }

    // 2. Build blocks
    vector<int> positions(leaders.begin(), leaders.end());
    map<int, int> leader_map;
    for (int i = 0; i < (int)positions.size(); i++)
    {
        int last = (i + 1 < (int)positions.size()) ? positions[i + 1] - 1 : n - 1;
        blocks.push_back({positions[i], last, {}, {}});
        leader_map[positions[i]] = i;
    }

    // 3. Build edges
    for (int i = 0; i < (int)blocks.size(); i++)
    {
        const auto& q = QT[blocks[i].last_index];
        bool falls_through = true;

        if (check_jump(q))
        {
            int target = stoi(q.result) - FIRST_QUAD;
            auto it = leader_map.find(target);
            if (it != leader_map.end()) add_edge(i, it->second);
            if (is_unconditional_jump(q)) falls_through = false;
        }

        if (falls_through && i + 1 < (int)blocks.size())
            add_edge(i, i + 1);
    }
}

void mark_boundaries()
{
    boundary.push_back(static_cast<int>(QT.size()));
}

void print_code() {
    for(auto x : boundary)
    {
        cout<<"---------------------------------------------------------------------------------"<<endl;
        cout <<setw(8)<<""<<setw(16)<<"Operation       Argument 1          Argument 2          Result\n";
        cout<<"---------------------------------------------------------------------------------"<<endl;
        for (int i = current; i < x; ++i) {
            const Quad& q = QT[i];
            cout << right << setw(5) << i + FIRST_QUAD<< ":   "
                << left << setw(16) << q.operation
                << setw(20) << q.argument1
                << setw(20) << q.argument2
                << q.result << '\n';
        }
        cout << right;
        current = x;
    }
}