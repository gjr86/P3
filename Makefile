# compiling

mysh: clean
	gcc -Wall -Werror -fsanitize=address,undefined -g mysh.c -o mysh

clean:
	rm -f mysh test_output.txt ok.txt output.txt

debug:
	gcc -Wall -Werror -fsanitize=address,undefined -g -DDEBUG=1 mysh.c -o mysh

test:
	gcc -Wall -Werror -fsanitize=address,undefined -g -DTEST=1 mysh.c -o mysh

# testing

test1:
	./mysh test1.sh

test2:
	./mysh test2.sh

test3:
	./mysh test3.sh

test4:
	./mysh test4.sh

test5:
	./mysh test5.sh

test6:
	./mysh test6.sh

testStd: 
	./mysh