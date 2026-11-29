#ifndef XCMD_PLATFORM_H
#define XCMD_PLATFORM_H

#include <sys/types.h>
#include <termios.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>

void linux_cmd_init(void);

#endif /* XCMD_PLATFORM_H */
