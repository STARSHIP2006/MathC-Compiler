#pragma once
#include<bits/stdc++.h>
using namespace std;

// MathC's scalar widening order is INT < RTL < FLT < CPX.
enum DataType { INT_TYPE = 0, RTL_TYPE = 1, FLT_TYPE = 2, CPX_TYPE = 3, ARRAY_TYPE = 4 };
enum AddressCategory { INT_CONST, FLT_CONST, TEMP, VAR };
enum RelOp { EQ, GT, GEQ, NEQ, LT, LEQ };

using stref = int;
using PatchList = vector<int>; // Contains quad numbers, not vector indices.
constexpr int FIRST_QUAD = 1000;

struct collection {
    AddressCategory category = INT_CONST;
    DataType type = INT_TYPE;
    int int_val = 0;
    double float_val = 0.0;
    int temp_num = 0;
    stref st = -1;
};

struct Quad {
    string operation;
    string argument1;
    string argument2;
    string result;
};

struct BoolList {
    PatchList truelist;
    PatchList falselist;
};

struct LoopList {
    PatchList breaklist;
    PatchList continuelist;
};

struct BasicBlock
{
    int first_index = -1;
    int last_index = -1;

    vector<int> successors;
    vector<int> predecessors;
};

extern vector<Quad> QT;
extern vector<LoopList*> loop_stack;
/*
The loop stack handles which enclosing loop owns each break and continue. 
Nested loops require separate contexts because their exit and continuation destinations differ.
*/
extern bool compile_failed;
