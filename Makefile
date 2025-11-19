# compiling

mysh: clean
	gcc -Wall -Werror -fsanitize=address,undefined -g mysh.c -o mysh

clean:
	rm -f mysh test_output.txt

debug:
	gcc -Wall -Werror -fsanitize=address,undefined -g -DDEBUG=1 mysh.c -o mysh

test:
	gcc -Wall -Werror -fsanitize=address,undefined -g -DTEST=1 mysh.c -o mysh

# testing

test1:
	./mysh test1.sh

testStd: 
	./mysh