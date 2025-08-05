#ifndef LIBNETFILES_H
#define LIBNETFILES_H

char * itos(int);
int buildsocket();
int netserverinit(char *, int);
int netopen(const char *, int);
ssize_t netread(int, void *, size_t);
ssize_t netwrite(int, const void *, size_t);
int netclose(int fd);

#define UNRESTRICTED 0
#define EXCLUSIVE 1
#define TRANSACTION 2

#endif
