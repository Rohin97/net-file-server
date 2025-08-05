#include <sys/socket.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdlib.h>
#include <sys/types.h>
#include <unistd.h>
#include <fcntl.h>

#define UNRESTRICTED 0
#define EXCLUSIVE 1
#define TRANSACTION 2

typedef struct _parameters{
  int connectionfd; // client unique connection socket fd
  char* service; // the service the client desires. it is the message read from the buffer.
}parameters;

char* itos(int integer){
  char* retval = (char*) malloc(14);
  sprintf(retval, "%d", integer);
  return retval;
}

typedef struct FTentry{ //file table entry
  char * filepath;
  int filemode; //modes can be either unrestricted, exclusive, or transaction as noted in the above preprocessing statements
  int flags;
  
  int serverFD;
  int clientFD; //negative version of serverFD, this is what is returned to the client
}FTentry;

FTentry * fileTable[1000 * sizeof(FTentry)]; //fileTable maintains a list of files that are open and locks threads out of entering race conditions
const int FTsize = sizeof(fileTable)/sizeof(fileTable[0]);
pthread_mutex_t FTmutex = PTHREAD_MUTEX_INITIALIZER;

FTentry * FTsearch_fd(int fd){ //utility function to search through fileTable by file descriptor

  int i;
  for(i = 0; i < FTsize; i++){
    if(fileTable[i] != NULL){
      if((*fileTable[i]).clientFD == fd)
	return fileTable[i];
    }
  }
  
  return NULL; //entry not found
}

FTentry * FTsearch_fp(char * fp){ //utility function to search through fileTable by filepath

  int i;
  for(i = 0; i < FTsize; i++){
    if(fileTable[i] != NULL){
      if(strcmp((*fileTable[i]).filepath, fp) == 0)
	return fileTable[i];
    }
  }

  return NULL; //entry not found
}

//add entry to fileTable, 0 on success, -1 on error
int addFT(FTentry * entry){
  pthread_mutex_lock(&FTmutex);
  
  if(FTsearch_fd((*entry).serverFD) != NULL){ //duplicate entry attempted, error
    printf("ERROR: file already open\n");
    pthread_mutex_unlock(&FTmutex);
    return -1;
  }

  int i;
  for(i = 0; i < FTsize; i++){ //loop to find empty table entry
    if(fileTable[i] == NULL){ //empty spot found
      fileTable[i] = (FTentry *) malloc(sizeof(FTentry));

      (* fileTable[i]).filepath = (* entry).filepath;
      (* fileTable[i]).filemode = (* entry).filemode;
      (* fileTable[i]).flags = (* entry).flags;
      
      (* fileTable[i]).serverFD = (* entry).serverFD;
      (* fileTable[i]).clientFD = (* entry).clientFD;
      
      pthread_mutex_unlock(&FTmutex);
      return 0; //successful exit
    }
  }
  
  printf("ERROR: too many files open at once\n");
  pthread_mutex_unlock(&FTmutex);
  return -1; //table full, error
}

//remove entry from fileTable, 0 on success, -1 on error
int removeFT(int netFD){
  pthread_mutex_lock(&FTmutex);

  int i;
  for(i = 0; i < FTsize; i++){ //loop to find matching table entry
    if(fileTable[i] == NULL) continue;
    if((*fileTable[i]).clientFD == netFD){ //matching entry found
      fileTable[i] = NULL;
      pthread_mutex_unlock(&FTmutex);
      return 0;
    }
  }

  printf("ERROR: file not found/inactive\n");
  pthread_mutex_unlock(&FTmutex);
  return -1;
}

char* doopen(char* command){//"open:" + <pathname> + ":" + <flags> + ":" + <filemode> + '\0'
  char* command_cpy = malloc((strlen(command)+1));
  strcpy(command_cpy, command);
  char* pathname = (char*) malloc(strlen(command_cpy)+1);
  int flags = 0;
  int filemode = 0;
  char* token = strtok(command_cpy, ":");//token = "open"
  
  //get information from the client message for the service
  int numtoken = 0;
  while(token != NULL){
    token = strtok(NULL, ":");
    if(numtoken == 0){
      strcpy(pathname, token);
      strcat(pathname, "\0");
    }else if(numtoken == 1){
      flags = atoi(token);
    }else if(numtoken == 2){
      filemode = atoi(token);
    }
    numtoken++;
  }
  
  if(filemode == UNRESTRICTED){
    int i;
    for(i = 0; i < FTsize; i++){
      if(fileTable[i] != NULL){
	FTentry curr = (*fileTable[i]);

	if(strcmp(curr.filepath, pathname) == 0){
	  if(curr.flags == O_RDWR || curr.flags == O_WRONLY){//already open in write
	    if(curr.filemode == EXCLUSIVE || curr.filemode == TRANSACTION){//not in UNRESTRICTED mode
	      //ERROR
	      char* errormsg = malloc(100);
	      sprintf(errormsg, "ERROR: %d", EACCES);
	      return errormsg;
	    }
	  }
	}
      }
    }
  }else if(filemode == EXCLUSIVE){
    if(flags == O_RDWR || flags == O_WRONLY){
      int i;
      for(i = 0; i < FTsize; i++){
	FTentry curr = (*fileTable[i]);

	if(strcmp(curr.filepath, pathname) == 0){
	  if(curr.flags == O_RDWR || curr.flags == O_WRONLY){//already open in write
	    //ERROR
	    char* errormsg = malloc(100);
	    sprintf(errormsg, "ERROR: %d", EACCES);
	    return errormsg;
	  }
	}
      }
    }
  }else if(filemode == TRANSACTION){
    FTentry* already_open = FTsearch_fp(pathname);
    if(already_open != NULL){
      //ERROR
      char* errormsg = malloc(100);
      sprintf(errormsg, "ERROR: %d", EACCES);
      return errormsg;
    }
  }

  int serverfd = open(pathname, flags);
  int clientfd = -serverfd;

  if(serverfd == -1){
    char* errormsg = malloc(100);
    sprintf(errormsg, "ERROR: %d", errno);
    return errormsg;
  }

  else if(serverfd == 1){
    do{
      clientfd = -((rand() % 500) + 2);
    } while(FTsearch_fd(clientfd) != NULL);
  }
  
  FTentry* entry = calloc(1, sizeof(FTentry));
  entry->serverFD = serverfd;
  entry->clientFD = clientfd;
  entry->filepath = pathname;
  entry->flags = flags;
  entry->filemode = filemode;

  addFT(entry);
  return itos(clientfd);
}

char* doclose(char* command){//"close:" + <fd>
  char* command_cpy = (char *) malloc(strlen(command)+1);
  strcpy(command_cpy, command);
  char* token = strtok(command_cpy, ":");
  token = strtok(NULL, ":");
  int clientfd = atoi(token);

  FTentry* curr = FTsearch_fd(clientfd);

  if(curr == NULL){
    //ERROR
    char* errormsg = malloc(100);
    sprintf(errormsg, "ERROR: %d", EBADF);
    return errormsg;
  }

  if((close(curr->serverFD)) == -1){
    //ERROR
    char* errormsg = malloc(100);
    sprintf(errormsg, "ERROR: %d", errno);
    return errormsg;
  }
  removeFT(curr->clientFD);
  return itos(0);
}

char * dowrite(char * command){//"write:" + <filedes> + ":" + nbyte + ":" + buf
  char* command_cpy = (char *) malloc(strlen(command)+1);
  strcpy(command_cpy, command);
  char* token = strtok(command_cpy, ":");
  token = strtok(NULL, ":");
  int filedes = atoi(token);
  token = strtok(NULL, ":");
  int nbyte = atoi(token);
  token = strtok(NULL, ":");
  char* buf = (char *) malloc(strlen(token)+1);
  strcpy(buf, token);

  struct FTentry* file = FTsearch_fd(filedes);
  if(file == NULL){
    char* errormsg = malloc(100);
    sprintf(errormsg, "ERROR: file not open/invalid file descriptor\n");
    return errormsg;
  }
  int numBytesWritten = write((* file).serverFD, buf, nbyte);
  if(numBytesWritten == -1){
    char* errormsg = malloc(100);
    sprintf(errormsg, "ERROR: write failed\n");
    return errormsg;
  }

  return itos(numBytesWritten);
}

char * doread(char * command){//"read:" + fildes + ":" + nbyte
  char* command_cpy = (char *) malloc(strlen(command)+1);
  strcpy(command_cpy, command);
  char* token = strtok(command_cpy, ":");
  token = strtok(NULL, ":");
  int filedes = atoi(token);
  token = strtok(NULL, ":");
  int nbyte = atoi(token);
  token = strtok(NULL, ":");

  struct FTentry* file = FTsearch_fd(filedes);
  if(file == NULL){
    char* errormsg = malloc(100);
    sprintf(errormsg, "ERROR: file not open/invalid file descriptor\n");
    return errormsg;
  }
  
  char* buffer = (char *) malloc(nbyte+1);
  int nbyteRead = read((*file).serverFD, buffer, nbyte);

  if(nbyteRead == -1){
    char* errormsg = malloc(100);
    sprintf(errormsg, "ERROR: file could not be read\n");
    return errormsg;
  }

  else if(nbyteRead == 0){
    return "0:\0";
  }

  char* readStr = malloc(nbyte+16);
  strcat(readStr, itos(nbyte));
  strcat(readStr, ":");
  strcat(readStr, buffer);
  
  return readStr;
}

void* perform(void *input){
  parameters* client = input;
  char* service = malloc(512);
  strcpy(service, client->service);

  char* service_cpy = (char*) malloc(strlen(service)+1); //the working copy of service so that strtok doesn't affect service
  strcpy(service_cpy, service);

  char* first_word_token = strtok(service_cpy, ":");
  char* response = "";
  if(strcmp(first_word_token, "open") == 0){
    response = doopen(service);
  }else if(strcmp(first_word_token, "read") == 0){
    response = doread(service);
  }else if(strcmp(first_word_token, "write") == 0){
    response = dowrite(service);
  }else if(strcmp(first_word_token, "close") == 0){
    response = doclose(service);
  }else{
    response = "ERROR: invalid operation\n"; //operation not recognized, error
  }

  //send response to the client
  write(client->connectionfd, response, strlen(response)+1);
  close(client->connectionfd);

  pthread_exit(NULL);

  return NULL;
}

int main(){
  int port = 32768;
  int newsockfd;
  char buffer[4000];
  struct sockaddr_in serveraddr, clientaddr;
  int addrlen = sizeof(clientaddr);

  int sockfd = socket(AF_INET, SOCK_STREAM, 0);
  if(sockfd == -1){
    perror("ERROR: opening socket failed");
    exit(1);
  }

  if(setsockopt(sockfd, SOL_SOCKET, SO_REUSEADDR, &(int){1}, sizeof(int)) < 0){
    perror("ERROR: socket reuse port option select failed");
    exit(1);
  }

  //clear out bits
  bzero((char*) &serveraddr, sizeof(serveraddr));
  serveraddr.sin_family = AF_INET;
  serveraddr.sin_addr.s_addr = INADDR_ANY;
  serveraddr.sin_port = htons((unsigned short) port);

  if(bind(sockfd, (struct sockaddr *) &serveraddr, sizeof(serveraddr)) < 0){
    perror("ERROR: socket binding failed");
    exit(1);
  }

  if(listen(sockfd, 10) < 0){
    perror("ERROR: socket listen failed");
    exit(1);
  }

  while(1){
    newsockfd = accept(sockfd, (struct sockaddr*) &clientaddr, (socklen_t *)&addrlen);
    if(newsockfd < 0){
      perror("ERROR: socket accept failed");
      exit(1);
    }

    bzero(buffer, 4000);
    int numBytesRead = read(newsockfd, buffer, 3999);
    if(numBytesRead < 0){
      perror("ERROR: reading from socket failed");
      exit(1);
    }
    
    parameters* arg = calloc(1, sizeof(parameters));
    arg->connectionfd = newsockfd;
    arg->service = buffer;

    pthread_t client_thread;
    pthread_create(&client_thread, NULL, perform, arg);
  }

  return 0;
}
