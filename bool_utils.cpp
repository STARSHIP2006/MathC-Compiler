#include "bool_utils.hpp"

BoolList* bool_or(BoolList* left, int right_start, BoolList* right) {
    backpatch(left->falselist, right_start);
    BoolList* result = new BoolList();
    result->truelist = merge(left->truelist, right->truelist);
    result->falselist = right->falselist;
    return result;
}

BoolList* bool_and(BoolList* left, int right_start, BoolList* right) {
    backpatch(left->truelist, right_start);
    BoolList* result = new BoolList();
    result->truelist = right->truelist;
    result->falselist = merge(left->falselist, right->falselist);
    return result;
}

BoolList* bool_not(BoolList* value) {
    BoolList* result = new BoolList();
    result->truelist = value->falselist;
    result->falselist = value->truelist;
    return result;
}
