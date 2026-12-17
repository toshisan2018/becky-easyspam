#ifndef EASYSPAM_SENDER_H
#define EASYSPAM_SENDER_H
#include <stddef.h>
/* Conservative ASCII dot-atom mailbox parser. Ambiguous From headers fail closed. */
int spam_sender(const char *message, char out[255]);
#endif
