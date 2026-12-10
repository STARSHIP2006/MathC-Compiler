#pragma once
#include <bits/stdc++.h>
#include "data.hpp"
using namespace std;

extern vector<Quad> QT;
extern vector<BasicBlock> blocks;
extern vector<int> boundary;
int emit_quad(const string& operation, const string& arg1 = "",
              const string& arg2 = "", const string& result = "");
void divide_into_blocks();
void mark_boundaries();
int nextinstr();
void emit_halt();
void print_code();
void validate_code();