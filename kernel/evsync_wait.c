#include <linux/evsync.h>
#include <linux/syscalls.h>

SYSCALL_DEFINE1(eventwait, int, id)
{
	return 0;
}

SYSCALL_DEFINE1(eventsignal, int, id)
{
	return 0;
}
