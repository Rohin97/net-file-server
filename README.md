Overarching structure of the program:

Once the client initiates a connection with the server(using netserverinit()), and sends netopen()/ netread()/netwrite()/netclose() commands to it, the server creates a new thread and the command is sent to the perform() function. In the perform() function the server figures out what does the client want to have done, and respectively passes the commands to doopen()/ doread()/dowrite()/doclose().

The doopen()/doread()/dowrite()/doclose() functions read the command and serve to the clients'€™ needs. After reading the commands and getting viable information to perform the action, the server does the needed and responds to the client to let it know that the request was successfully completed. In the process the doopen()/doread()/dowrite()/doclose() functions use the table we created to keep track of the open functions, so once the client opens a file it is added to the table and once the file is closed it is deleted from the table. The table is just a way for the server to keep track of the files that are being worked with.

Functions Client Side:

-char *itos(int): This is a helper function to transform integers to strings for the purpose of sending messages back and forth between the client and the server.

-int buildsocket(): This function is responsible for creating a socket and connecting with the server using socket() and connect().

-int netserverinit(char *, int): This function is responsible getting the server machine'€™s information to be able interact with it.

-int netopen(const char *, int): This function sends a command to the server asking it to open a file, and gets file descriptor back if the event is successful.

-ssize*t netread(int, void *, size_t): This function sends a command to the server asking it to read a certain amount of bytes from a file, and returns the number of bytes read upon success.

-ssize*t netwrite(int, const void *, size_t): This function sends a command to the server asking it to write certain amount of bytes to file and returns the number of bytes written upon success.

-int netclose(int fd): This function sends a command to the server asking it to close a certain file and returns 0 upon success.

Functions Server Side:

-FTentry * FTsearch_fd(int fd): Searches a file using its file descriptor in the file table.

-FTentry * FTsearch_fp(char *fp): Searches a file using its pathname in the file table.

-int addFT(FTentry *entry): Adds a file entry to the table.

-int removeFT(int netFD): Deletes a file entry from the table.

-char* doopen(char *command): Gets the client's command about open and opens the file and
sends the file descriptor to the client.

-char* doclose(char* command): Gets the clientâ€™s command about close and closes the file and sends 0 to the client upon success.

-char \_ dowrite(char \*command): Gets the clientâ€™s command about write and writes to the file and sends a message back to the client upon success.

-char \_ doread(char \*command): Gets the clientâ€™s command about read and reads to the file and sends a message back to the client upon success.

-void* perform(void *input): Sorts the message received and sends it to the correct do function.
