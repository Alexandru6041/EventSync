#include <linux/evsync.h>
#include <linux/sched.h>
#include <linux/slab.h>
#include <linux/syscalls.h>

DEFINE_MUTEX(evsync_lock);
static LIST_HEAD(evsync_list);
static int evsync_count;
static int evsync_last_id;

struct evsync *evsync_find(int id)
{
	struct evsync *es;

	list_for_each_entry(es, &evsync_list, es_entry) {
		if (es->es_id == id)
			return es;
	}
	return NULL;
}

void evsync_put(struct evsync *es)
{
	if (--es->es_refs == 0)
		kfree(es);
}

static struct evsync *evsync_create(void)
{
	struct evsync *es;

	if (evsync_count >= EVSYNC_MAX || evsync_last_id == INT_MAX)
		return ERR_PTR(-ENOSPC);

	es = kzalloc(sizeof(*es), GFP_KERNEL_ACCOUNT);
	if (!es)
		return ERR_PTR(-ENOMEM);

	INIT_LIST_HEAD(&es->es_owners);
	init_waitqueue_head(&es->es_wq);
	es->es_id = ++evsync_last_id;
	list_add_tail(&es->es_entry, &evsync_list);
	evsync_count++;
	return es;
}

static void evsync_drop_owner(struct evsync *es, struct evsync_owner *eo)
{
	list_del(&eo->eo_entry);
	put_pid(eo->eo_tgid);
	kfree(eo);

	if (list_empty(&es->es_owners)) {
		list_del(&es->es_entry);
		evsync_count--;
		WRITE_ONCE(es->es_closing, true);
		wake_up_all(&es->es_wq);
	}
	evsync_put(es);
}

void evsync_exit(void)
{
	struct pid *tgid = task_tgid(current);
	struct evsync_owner *eo, *next_eo;
	struct evsync *es, *next_es;

	if (list_empty(&evsync_list))
		return;

	mutex_lock(&evsync_lock);
	list_for_each_entry_safe(es, next_es, &evsync_list, es_entry) {
		es->es_refs++;
		list_for_each_entry_safe(eo, next_eo, &es->es_owners, eo_entry) {
			if (eo->eo_tgid == tgid)
				evsync_drop_owner(es, eo);
		}
		evsync_put(es);
	}
	mutex_unlock(&evsync_lock);
}

SYSCALL_DEFINE1(eventopen, int, id)
{
	struct evsync_owner *eo;
	struct evsync *es;
	int ret;

	if (id < 0)
		return -EINVAL;

	eo = kmalloc(sizeof(*eo), GFP_KERNEL_ACCOUNT);
	if (!eo)
		return -ENOMEM;

	mutex_lock(&evsync_lock);
	if (id == 0) {
		es = evsync_create();
	} else {
		es = evsync_find(id);
		if (!es)
			es = ERR_PTR(-ENOENT);
	}
	if (IS_ERR(es)) {
		ret = PTR_ERR(es);
		kfree(eo);
		goto out;
	}

	eo->eo_tgid = get_pid(task_tgid(current));
	list_add(&eo->eo_entry, &es->es_owners);
	es->es_refs++;
	ret = es->es_id;
out:
	mutex_unlock(&evsync_lock);
	return ret;
}

SYSCALL_DEFINE1(eventclose, int, id)
{
	struct pid *tgid = task_tgid(current);
	struct evsync_owner *eo;
	struct evsync *es;
	int ret = -ENOENT;

	if (id <= 0)
		return -EINVAL;

	mutex_lock(&evsync_lock);
	es = evsync_find(id);
	if (!es)
		goto out;

	ret = -EPERM;
	list_for_each_entry(eo, &es->es_owners, eo_entry) {
		if (eo->eo_tgid == tgid) {
			evsync_drop_owner(es, eo);
			ret = 0;
			break;
		}
	}
out:
	mutex_unlock(&evsync_lock);
	return ret;
}
