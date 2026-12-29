#ifndef _LINUX_EVSYNC_H
#define _LINUX_EVSYNC_H

#include <linux/list.h>
#include <linux/mutex.h>
#include <linux/pid.h>
#include <linux/wait.h>

#define EVSYNC_MAX 128

struct evsync_owner {
	struct list_head eo_entry;
	struct pid *eo_tgid;
};

struct evsync {
	struct list_head es_entry;
	struct list_head es_owners;
	wait_queue_head_t es_wq;
	int es_id;
	int es_refs;
	unsigned int es_gen;
	bool es_closing;
};

extern struct mutex evsync_lock;

struct evsync *evsync_find(int id);
void evsync_put(struct evsync *es);
void evsync_exit(void);

#endif
