all: asst3

asst3: netfileserver.c test.c
	gcc -Wall -Werror -fsanitize=address netfileserver.c -pthread -o server

clean:
	rm server client
