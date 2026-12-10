#pragma once
#include "data.hpp"
#include "backpatch.hpp"
BoolList* bool_and(BoolList* left, int right_start, BoolList* right);
BoolList* bool_or(BoolList* left, int right_start, BoolList* right);
BoolList* bool_not(BoolList* value);
