/* Stub wolfssh/keygen.h for sshd_sim */
#ifndef WOLFSSH_KEYGEN_H
#define WOLFSSH_KEYGEN_H 1
#include "wolfssh/ssh.h"
#define WOLFSSH_ECDSAKEY_PRIME256 256
#define WOLFSSH_ED25519KEY 25519
int wolfSSH_MakeEcdsaKey(byte *out, word32 outSz, word32 size);
int wolfSSH_MakeEd25519Key(byte *out, word32 outSz, word32 size);
#endif
