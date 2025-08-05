#include <sys/socket.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <stdlib.h>
#include <sys/types.h>
#include <unistd.h>
#include <fcntl.h>
#include "libnetfiles.h"

struct hostent *hp = NULL;
int port = 32768;
int fmode = -1;

char* itos(int integer){
  char* retval = (char*) malloc(14);
  sprintf(retval, "%d", integer);
  return retval;
}

int buildsocket(){
  int sockfd;
  struct sockaddr_in server;
  sockfd = socket(AF_INET, SOCK_STREAM, 0);

  if(sockfd < 0){
    return -1;
  }

  //clear bits
  bzero((char *) &server, sizeof(server));
  server.sin_family = AF_INET;
  //occupy bits with server address
  bcopy((char *) hp->h_addr, (char *) &server.sin_addr.s_addr, hp->h_length);
  server.sin_port = htons(port);

  if((connect(sockfd, (struct sockaddr *) &server, sizeof(server))) < 0){
    printf("ERROR: could not connect to server\n");
    return -1;
  }
  
  return sockfd;
}

int netserverinit(char *hostname, int filemode){
  if(filemode < 0 || filemode > 2){
    printf("ERROR: invalid filemode specified\n");
    errno = EACCES;
    return -1;
  }
  fmode = filemode;
  if((hp = gethostbyname(hostname)) == NULL){
    printf("ERROR: hostname %s doesn't exist\n", hostname);
    h_errno = HOST_NOT_FOUND;
    return -1;
  }
  return 0;
}

int netopen(const char *pathname, int flags){
  //error check

  if(flags != O_RDONLY && flags != O_WRONLY && flags != O_RDWR){
    printf("ERROR: invalid flag specified, flag is %d\n", flags);
    errno = EACCES;
    return -1;
  }

  if(hp == NULL){
    h_errno = HOST_NOT_FOUND;
    return -1;
  }
  
  int sockfd = buildsocket();
  if(sockfd == -1){
    return -1;
  }

  //write the open command to send to server
  //"open:" + <pathname> + ":" + <flags> + '\0'
  char* command = (char*)malloc(9+strlen(pathname)+strlen(itos(flags)));

  strcat(command, "open:");
  strcat(command, pathname);
  strcat(command, ":");
  strcat(command, itos(flags));
  strcat(command, ":");
  strcat(command, itos(fmode));
  strcat(command, "\0");
  
  //send command to server
  int numBytesWritten = write(sockfd, command, strlen(command));
  if(numBytesWritten == -1){
    return -1;
  }

  //get the server's response to the command sent
  char response[4000] = "";
  int numBytesRead = read(sockfd, response, 3999);
  if(numBytesRead == -1){
    return -1;
  }

  char* first_token_response = strtok(response, ":");
  if(strcmp(first_token_response, "ERROR") == 0){
    errno = atoi(strtok(NULL, " "));
    return -1;
  }
  
  int fd = atoi(first_token_response);
  close(sockfd);
  
  return fd;
}

ssize_t netread(int fildes, void *buf, size_t nbyte){
  //error check
  
  if(hp == NULL){
    h_errno = HOST_NOT_FOUND;
    return -1;
  }
  
  int sockfd = buildsocket();
  if(sockfd == -1){
    return -1;
  }

  //write the read command to send to server
  //"read:" + fildes + ":" + nbyte
  char* fildes_str = itos(fildes);
  char* nbyte_str = itos(nbyte);

  char* command = (char*) malloc(9 + strlen(fildes_str) + strlen(nbyte_str));

  strcat(command,"read:");
  strcat(command, fildes_str);
  strcat(command, ":");
  strcat(command, nbyte_str);
  strcat(command, "\0");

  //send command to server
  int numBytesWritten = write(sockfd, command, strlen(command));
  if(numBytesWritten == -1){
    return -1;
  }

  //get server's response: <num_bytes_read> + ":" + <buf>
  char response[4000] = "";
  int numBytesRead = read(sockfd, response, 3999);
  if(numBytesRead == -1){
    return -1;
  }

  char *first_token_response = (char *)malloc(strlen(response));
  strncpy(first_token_response, response, strlen(response));
  strtok(response, ":");
  char* serverResponse = strtok(NULL, ":");
    
  if (strcmp(first_token_response, "ERROR") == 0) {
    errno = atoi(serverResponse);
    return -1;
  }
  
  if(strcmp(response, "") == 0){
    errno = ECONNRESET;
    return -1;
  }
  // Copy message into buffer
  strncpy(buf, serverResponse, strlen(serverResponse));
  
  return numBytesRead;
}

ssize_t netwrite(int fildes, const void *buf, size_t nbyte){
  //error check
  
  if(hp == NULL){
    h_errno = HOST_NOT_FOUND;
    return -1;
  }
  
  int sockfd = buildsocket();
  if(sockfd == -1){
    return -1;
  }

  //write the write command to send to the server
  //"write:" + fildes + ":" + nbyte + ":" + buf
  char* fildes_str = itos(fildes);
  char* nbyte_str = itos(nbyte);

  char* command = (char*)malloc(9+strlen(fildes_str)+strlen(nbyte_str)+strlen(buf));

  strcat(command, "write:");
  strcat(command, fildes_str);
  strcat(command, ":");
  strcat(command, nbyte_str);
  strcat(command, ":");
  strcat(command, buf);
  strcat(command, "\0");

  //send command to server
  int numBytesWritten = write(sockfd, command, strlen(command));
  if(numBytesWritten == -1){
    return -1;
  }

  //get the server's response: <num_bytes_written>
  char* response = (char*)malloc(4000);
  int numBytesRead = read(sockfd, response, 3999);
  if(numBytesRead == -1){
    return -1;
  }

  char* first_token_response = strtok(response, ":");
  if(strcmp(first_token_response, "ERROR") == 0){
    errno = atoi(strtok(NULL, ":"));
  }
  if(strcmp(response, "") == 0){
    errno = ECONNRESET;
    return -1;
  }
  
  numBytesWritten = atoi(first_token_response);
  
  return numBytesWritten;
}

int netclose(int fd){
  //error check
  
  if(hp == NULL){
    h_errno = HOST_NOT_FOUND;
    return -1;
  }
  
  int sockfd = buildsocket();
  if(sockfd == -1){
    return -1;
  }

  //write the close command to send to the server
  //"close:" + <fd>
  char* fd_str = itos(fd);

  char* command = malloc(7+strlen(fd_str));

  strcat(command, "close:");
  strcat(command, fd_str);
  strcat(command, "\0");

  write(sockfd, command, strlen(command));
  
  //get the server's response: 0 or "ERROR: ...""
  char response[50];
  read(sockfd, response, 49);
 
  char * first_token_response = strtok(response, ":");
  if(strcmp(first_token_response, "ERROR") == 0){
    errno = atoi(strtok(NULL, ":"));
    return -1;
  }
  
  return atoi(first_token_response);
}
