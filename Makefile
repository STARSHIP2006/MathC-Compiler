all : compile

compile : a.out

a.out : lex.yy.c y.tab.c utils.o ST.o backpatch.o bool_utils.o quad.o regalloc.o backend.o
		g++ lex.yy.c y.tab.c utils.o ST.o bool_utils.o backpatch.o quad.o regalloc.o backend.o -o a.out

lex.yy.c : lexer.l
	flex lexer.l

utils.o : utils.cpp utils.hpp
	g++ -o utils.o -c utils.cpp

ST.o : ST.cpp ST.hpp
	g++ -o ST.o -c ST.cpp

bool_utils.o : bool_utils.cpp bool_utils.hpp
	g++ -o bool_utils.o -c bool_utils.cpp

backpatch.o : backpatch.cpp backpatch.hpp
	g++ -o backpatch.o -c backpatch.cpp

backend.o : backend.hpp backend.cpp
	g++ -o backend.o -c backend.cpp

regalloc.o : regalloc.hpp regalloc.cpp
	g++ -o regalloc.o -c regalloc.cpp

quad.o : quad.cpp quad.hpp
	g++ -o quad.o -c quad.cpp

y.tab.c : parser.y
	yacc -d parser.y

run : a.out input.txt
	./a.out input.txt > output.txt

clean :
	rm -f *.o a.out lex.yy.c y.tab.c y.tab.h