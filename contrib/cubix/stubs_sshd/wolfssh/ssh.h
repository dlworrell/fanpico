/* Stub wolfssh/ssh.h for sshd_sim */
#ifndef WOLFSSH_SSH_H
#define WOLFSSH_SSH_H 1
#include <stdint.h>
typedef unsigned char byte;
typedef uint32_t word32;
#define WS_SUCCESS 0
#define WOLFSSH_FORMAT_ASN1 1
#define WOLFSSH_USERAUTH_PASSWORD 1
#define WOLFSSH_USERAUTH_PUBLICKEY 2
int wolfSSH_Init(void);
#endif
