# compiling

mysh: clean
	gcc -Wall -Werror -fsanitize=address,undefined -g mysh.c -o mysh

clean:
	rm -f mysh

debug:
	gcc -Wall -Werror -fsanitize=address,undefined -g -DDEBUG=1 mysh.c -o mysh



# testing

test1:
	./mysh test1.sh

testStd: 
	./mysh