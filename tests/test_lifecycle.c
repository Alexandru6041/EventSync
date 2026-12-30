#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>
#include "evsync_user.h"

static int failed;

static void check(const char *name, int ok)
{
	printf("%s: %s\n", ok ? "ok" : "FAIL", name);
	if (!ok)
		failed = 1;
}

static int gives(long ret, int err)
{
	return ret == -1 && errno == err;
}

static void test_open_close(void)
{
	long a = eventopen(0);
	long b = eventopen(0);

	check("ids are positive and different", a > 0 && b > 0 && a != b);
	check("open negative id", gives(eventopen(-1), EINVAL));
	check("open missing id", gives(eventopen(b + 1000), ENOENT));
	check("close invalid id", gives(eventclose(0), EINVAL));
	check("close missing id", gives(eventclose(b + 1000), ENOENT));
	check("attach returns the same id", eventopen(a) == a);
	check("first close keeps the event", eventclose(a) == 0 && eventopen(a) == a);
	check("last close removes it", eventclose(a) == 0 && eventclose(a) == 0 &&
	      gives(eventopen(a), ENOENT));
	a = eventopen(0);
	check("ids are not reused", a > b);
	eventclose(a);
	eventclose(b);
}

static void test_child(void)
{
	long id = eventopen(0);
	pid_t pid = fork();
	int st = -1;
	if (pid < 0) {
    perror("fork");
    eventclose(id);
    failed = 1;
    return;}

	if (pid == 0) {
		if (!gives(eventclose(id), EPERM))
			_exit(1);
		if (eventopen(id) != id)
			_exit(2);
		_exit(0);
	}
	check("child must attach first", waitpid(pid, &st, 0) == pid && st == 0);
	check("event survives the child", eventopen(id) == id);
	eventclose(id);
	eventclose(id);
}

static void test_exit(int sig)
{
	int p[2], st = -1;
	long id = -1;
	pid_t pid;

	if (pipe(p) == -1) {
    perror("pipe");
    failed = 1;
    return;
	}

	pid = fork();

	if (pid < 0) {
		perror("fork");
		close(p[0]);
		close(p[1]);
		failed = 1;
		return;
	}
	if (pid == 0) {
		id = eventopen(0);
		eventopen(id);
		if (write(p[1], &id, sizeof(id)) != sizeof(id))
			_exit(1);
		if (sig)
			pause();
		_exit(0);
	}
	close(p[1]);
	if (read(p[0], &id, sizeof(id)) != sizeof(id))
		id = -1;
	close(p[0]);
	if (sig)
		kill(pid, sig);
	waitpid(pid, &st, 0);
	check(sig ? "cleanup after SIGKILL" : "cleanup after exit",
	      id > 0 && gives(eventopen(id), ENOENT));
}

static void test_limit(void)
{
	pid_t pid = fork();
	int n = 0, st = -1;
	if (pid < 0) {
    perror("fork");
    failed = 1;
    return;
	}
	if (pid == 0) {
		while (n < 1000 && eventopen(0) > 0)
			n++;
		_exit(n == 128 && errno == ENOSPC ? 0 : 1);
	}
	check("limit is 128 events", waitpid(pid, &st, 0) == pid && st == 0);
	st = eventopen(0);
	check("limit is freed on exit", st > 0);
	eventclose(st);
}

int main(void)
{
	setbuf(stdout, NULL);
	test_open_close();
	test_child();
	test_exit(0);
	test_exit(SIGKILL);
	test_limit();
	printf("%s\n", failed ? "FAILED" : "PASSED");
	return failed;
}
