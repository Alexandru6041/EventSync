#ifndef EVSYNC_USER_H
#define EVSYNC_USER_H

#include <unistd.h>

#define eventopen(id) syscall(470, id)
#define eventclose(id) syscall(471, id)
#define eventwait(id) syscall(472, id)
#define eventsignal(id) syscall(473, id)

#endif
