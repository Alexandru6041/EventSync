#include <stdio.h>
#include <errno.h>
#include "evsync_user.h"
#include <unistd.h>
#include <sys/wait.h>
#include <signal.h>

static int passed = 0;
static int failed = 0;

// verificam daca syscallu returneaza eroarea asteptata
static void check_error(const char *name, long result, int expected)
{
    int actual = errno;
    if (result == -1 && actual == expected) {
        printf("[PASS] %s\n", name);
        passed++;
    } else {
        printf("[FAIL] %s - result=%ld, errno=%d, expected=%d\n",
               name, result, actual, expected);
        failed++;
    }
}

// ID-uri invalide
static void test_invalid_ids(void)
{
    printf("\n=INVALID ID=\n");
    check_error("eventsignal(-1)", eventsignal(-1), EINVAL);
    check_error("eventsignal(0)", eventsignal(0), EINVAL);
    check_error("eventwait(-1)", eventwait(-1), EINVAL);
    check_error("eventwait(0)", eventwait(0), EINVAL);
}

// accesare event inexistent
static void test_nonexistent_event(void)
{
    printf("\n=NONEXISTENT EVENT=\n");

    check_error("eventsignal(999)", eventsignal(999), ENOENT);
    check_error("eventwait(999)", eventwait(999), ENOENT);
}

// sincronizare parent-child
static void test_single_waiter(void)
{
    printf("\n=SINGLE WAITER=\n");

    int id = eventopen(0);

    if (id <= 0) {
        printf("[FAIL] eventopen\n");
        failed++;
        return;
    }

    // cream childu
    pid_t pid = fork();

    if (pid < 0) {
        perror("fork");
        eventclose(id);
        failed++;
        return;
    }

    // cod executat de child
    if (pid == 0) {
    alarm(5);

    long result = eventwait(id);
    _exit(result == 0 ? 0 : 1);
}   

    // cod executat de parent
    int status;
    int success = 0;
    usleep(100000); // copilul primeste timp sa intre in asteptare
    pid_t result = waitpid(pid, &status, WNOHANG); // verificam daca procesul copil inca ruleaza

    if (result == 0) {

        // incercam semnalizarea timp de aproximativ 2 secunde
        for (int i = 0; i < 20; i++) {
            if (eventsignal(id) == -1)
                break;

            usleep(100000);
            result = waitpid(pid, &status, WNOHANG);
            if (result == pid) {
                if (WIFEXITED(status) && WEXITSTATUS(status) == 0)
                    success = 1;

                break;
            }
        }
    }

    // evitam blocarea permanenta a testului
    if (result == 0) {
        kill(pid, SIGKILL);
        waitpid(pid, &status, 0);
    }

    if (success) {
        printf("[PASS] Child received event\n");
        passed++;
    } else {
        printf("[FAIL] Child synchronization\n");
        failed++;
    }

    eventclose(id);
}

// verificam daca un singur semnal trezeste 3 procese
static void test_multiple_waiters(void)
{
    printf("\n=MULTIPLE WAITERS=\n");

    int id = eventopen(0);

    if (id <= 0) {
        printf("[FAIL] eventopen\n");
        failed++;
        return;
    }

    pid_t children[3];
    int created = 0;
    int success = 0;
    int signal_ok = 0;

    // cream 3 procese copil
    for (int i = 0; i < 3; i++) {
        pid_t pid = fork();

        if (pid < 0) {
            perror("fork");
            break;
        }

        if (pid == 0) {
            // limita de timp pentru fiecare copil
            alarm(5);

            long result = eventwait(id);

            _exit(result == 0 ? 0 : 1);
        }

        // salvam PID-ul fiecarui copil
        children[created++] = pid;
    }

    // acordam timp copiilor sa intre in asteptare
    usleep(300000);

    // verificam daca vreun copil a terminat prematur
    int ready = (created == 3);

    for (int i = 0; i < created; i++) {
        int status;
        pid_t result = waitpid(children[i], &status, WNOHANG);

        if (result != 0) {
            ready = 0;

            if (result == children[i])
                children[i] = -1;
        }
    }

    // trimitem un singur semnal
    if (ready && eventsignal(id) == 0)
        signal_ok = 1;

    // verificam rezultatul fiecarui copil
    for (int i = 0; i < created; i++) {
        int status;

        if (children[i] == -1)
            continue;

        if (waitpid(children[i], &status, 0) == children[i]) {
            if (WIFEXITED(status) && WEXITSTATUS(status) == 0)
                success++;
        }
    }

    if (signal_ok && success == 3) {
        printf("[PASS] All 3 children received event\n");
        passed++;
    } else {
        printf("[FAIL] Only %d/3 children succeeded\n", success);
        failed++;
    }

    eventclose(id);
}

// verificam daca o semnalizare anterioara se pierde
static void test_lost_signal(void)
{
    printf("\n=LOST SIGNAL=\n");

    int id = eventopen(0);

    if (id <= 0) {
        printf("[FAIL] eventopen\n");
        failed++;
        return;
    }

    // semnalizam inainte sa existe vreun proces in asteptare
    if (eventsignal(id) == -1) {
        perror("eventsignal");
        eventclose(id);
        failed++;
        return;
    }

    pid_t pid = fork();

    if (pid < 0) {
        perror("fork");
        eventclose(id);
        failed++;
        return;
    }

    if (pid == 0) {
        // evitam blocarea permanenta
        alarm(5);

        long result = eventwait(id);

        _exit(result == 0 ? 0 : 1);
    }

    int status;

    // acordam copilului timp sa intre in asteptare
    usleep(300000);

    // verificam daca a terminat prematur
    pid_t result = waitpid(pid, &status, WNOHANG);

    if (result == pid) {
        printf("[FAIL] Child returned before second signal\n");
        failed++;
    } else if (result == 0) {
        long sent = eventsignal(id);

        // colectam copilul indiferent de rezultatul semnalizarii
        do {
            result = waitpid(pid, &status, 0);
        } while (result == -1 && errno == EINTR);
        // trimitem o noua semnalizare
        if (sent == 0 &&
        result == pid &&
        WIFEXITED(status) &&
        WEXITSTATUS(status) == 0) {

            printf("[PASS] Previous signal was lost\n");
            passed++;
        } else {
            printf("[FAIL] Second signal failed\n");
            failed++;
        }
    } else {
        perror("waitpid");
        failed++;
    }

    eventclose(id);
}

// handler pentru interceptarea semnalului SIGINT
static void handle_sigint(int sig)
{
    (void)sig;
}

// verificam intreruperea asteptarii prin Ctrl+C
static void test_interrupt(void)
{
    printf("\n=INTERRUPT TEST=\n");

    int id = eventopen(0);

    if (id <= 0) {
        printf("[FAIL] eventopen\n");
        failed++;
        return;
    }

    pid_t pid = fork();

    if (pid < 0) {
        perror("fork");
        eventclose(id);
        failed++;
        return;
    }

    if (pid == 0) {
        // configuram interceptarea semnalului SIGINT
        struct sigaction sa = {0};

        sa.sa_handler = handle_sigint;
        sigemptyset(&sa.sa_mask);
        sa.sa_flags = 0;

        if (sigaction(SIGINT, &sa, NULL) == -1)
            _exit(1);

        // limita de timp pentru test
        alarm(5);

        long result = eventwait(id);

        // verificam daca asteptarea a fost intrerupta
        if (result == -1 && errno == EINTR)
            _exit(0);

        _exit(1);
    }

    // asteptam ca procesul copil sa intre in eventwait
    usleep(300000);

    // simulam Ctrl+C
    int sent = kill(pid, SIGINT);

    int status;
    pid_t result;

    do {
        result = waitpid(pid, &status, 0);
    } while (result == -1 && errno == EINTR);

    if (sent == 0 && result == pid &&
        WIFEXITED(status) && WEXITSTATUS(status) == 0) {
        printf("[PASS] Interrupted with EINTR\n");
        passed++;
    } else {
        printf("[FAIL] Interrupt test failed\n");
        failed++;
    }

    eventclose(id);
}

// verificam inchiderea evenimentului in timpul asteptarii
static void test_event_removed(void)
{
    printf("\n=EVENT REMOVED=\n");

    int id = eventopen(0);

    if (id <= 0) {
        printf("[FAIL] eventopen\n");
        failed++;
        return;
    }

    pid_t pid = fork();

    if (pid < 0) {
        perror("fork");
        eventclose(id);
        failed++;
        return;
    }

    if (pid == 0) {
        // evitam blocarea permanenta
        alarm(5);

        long result = eventwait(id);

        // verificam daca evenimentul a fost eliminat
        if (result == -1 && errno == EIDRM)
            _exit(0);

        _exit(1);
    }

    // acordam timp copilului sa intre in asteptare
    usleep(300000);

    // parintele inchide evenimentul
    long closed = eventclose(id);

    int status;
    pid_t result;

    do {
        result = waitpid(pid, &status, 0);
    } while (result == -1 && errno == EINTR);

    if (closed == 0 && result == pid &&
        WIFEXITED(status) && WEXITSTATUS(status) == 0) {
        printf("[PASS] Event removed with EIDRM\n");
        passed++;
    } else {
        printf("[FAIL] Event removal test failed\n");
        failed++;
    }
}

int main(void)
{
    printf("=TESTE=\n");
    test_invalid_ids();
    test_nonexistent_event();
    test_single_waiter();
    test_multiple_waiters();
    test_lost_signal();
    test_interrupt();
    test_event_removed();

    printf("\n=REZULTATE=\n");
    printf("Passed: %d\n", passed);
    printf("Failed: %d\n", failed);

    return failed == 0 ? 0 : 1;
}