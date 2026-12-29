#include <linux/evsync.h>
#include <linux/syscalls.h>

DEFINE_MUTEX(evsync_lock);

struct evsync *evsync_find(int id)
{
	return NULL;
}

void evsync_put(struct evsync *es)
{
}

void evsync_exit(void)
{
}

SYSCALL_DEFINE1(eventopen, int, id)
{
	return 0;
}

SYSCALL_DEFINE1(eventclose, int, id)
{
	return 0;
}
