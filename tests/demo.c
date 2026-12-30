#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/wait.h>
#include <sys/utsname.h>
#include <signal.h>
#include <errno.h>
#include "evsync_user.h"

// culori ANSI pentru terminal
#define RED     "\033[1;31m"
#define GREEN   "\033[1;32m"
#define YELLOW  "\033[1;33m"
#define BLUE    "\033[1;34m"
#define RESET   "\033[0m"

#define NUM_CHILDREN 3
#define EVENTWAIT_NR 472

// verificam daca procesul copil este blocat in eventwait
static int wait_until_blocked(pid_t pid, int id)
{
    char path[64];

    snprintf(path, sizeof(path), "/proc/%d/syscall", pid);

    // verificam timp de aproximativ 2 secunde
    for (int i = 0; i < 200; i++) {
        FILE *file = fopen(path, "r");

        if (!file) {
            perror("fopen");
            return 0;
        }

        long syscall_nr;
        unsigned long event_id;

        int result = fscanf(file, "%ld %lx", &syscall_nr, &event_id);

        fclose(file);

        if (result == 2 && syscall_nr == EVENTWAIT_NR &&
            (int)event_id == id) {
            return 1;
        }

        usleep(10000);
    }

    return 0;
}

int main(void)
{
    // dezactivam buffering-ul pentru afisare imediata
    setbuf(stdout, NULL);

    struct utsname info;

    if (uname(&info) == -1) {
        perror("uname");
        return 1;
    }

    printf("EventSync - DEMO\n");
    printf(BLUE "[INFO] " RESET "Kernel: %s\n", info.release);
    printf(BLUE "[INFO] " RESET "Parent PID: %d\n", getpid());

    // cream un eveniment nou
    int id = eventopen(0);

    if (id <= 0) {
        printf(RED "[ERROR] Cannot create event\n" RESET);
        return 1;
    }

    printf(GREEN "[SUCCESS] " RESET "Event created with ID: %d\n", id);

    // vector pentru memorarea PID-urilor copiilor
    pid_t children[NUM_CHILDREN];
    int created = 0;

    printf("\n");

    // cream procesele copil
    for (int i = 0; i < NUM_CHILDREN; i++) {
        pid_t pid = fork();

        if (pid < 0) {
            perror("fork");
            break;
        }

        // cod executat de fiecare copil
        if (pid == 0) {

            // blocam procesul pana la semnalizare
            if (eventwait(id) == -1) {
                perror("eventwait");
                _exit(1);
            }

            printf(GREEN "[AWAKE] " RESET
                   "Process %d received event %d!\n",
                   getpid(), id);

            _exit(0);
        }

        // parintele memoreaza PID-ul copilului
        children[created++] = pid;
    }

    // verificam daca toate procesele au fost create
    int ready = (created == NUM_CHILDREN);

    // verificam daca fiecare copil a intrat in eventwait
    for (int i = 0; i < created; i++) {
        if (wait_until_blocked(children[i], id)) {

            printf(YELLOW "[WAITING] " RESET
                   "Process %d waiting for event %d\n",
                   children[i], id);

        } else {
            printf(RED "[ERROR] " RESET
                   "Process %d did not enter eventwait\n",
                   children[i]);

            ready = 0;
            break;
        }
    }

    // asteptam interventia utilizatorului
    if (ready) {
        printf("\n");
        printf(BLUE "[INFO] " RESET
               "All %d processes are waiting.\n", NUM_CHILDREN);

        printf("\nPress ENTER to signal the event...\n");

        if (getchar() == EOF)
            ready = 0;
    }

    // semnalizam o singura data evenimentul
    if (ready) {
        printf(BLUE "[SIGNAL] " RESET
               "Parent signaling event %d\n\n", id);

        if (eventsignal(id) == -1) {
            perror("eventsignal");
            ready = 0;
        }
    }

    // oprim procesele copil daca a aparut o eroare
    if (!ready) {
        for (int i = 0; i < created; i++)
            kill(children[i], SIGKILL);
    }

    // asteptam terminarea proceselor copil
    int success = 0;

    for (int i = 0; i < created; i++) {
        int status;
        pid_t result;

        do {
            result = waitpid(children[i], &status, 0);
        } while (result == -1 && errno == EINTR);

        if (result == children[i] &&
            WIFEXITED(status) && WEXITSTATUS(status) == 0) {
            success++;
        }
    }

    printf("\n");

    // afisam rezultatul demonstratiei
    if (ready && success == NUM_CHILDREN) {
        printf(GREEN "[SUCCESS] " RESET
               "%d/%d processes awakened.\n",
               success, NUM_CHILDREN);
    } else {
        printf(RED "[FAIL] " RESET
               "%d/%d processes awakened.\n",
               success, NUM_CHILDREN);
    }

    // inchidem evenimentul
    if (eventclose(id) == -1) {
        perror("eventclose");
        return 1;
    }

    printf(GREEN "[SUCCESS] " RESET
           "Event closed successfully.\n");

    printf("DEMO FINISHED\n");

    return ready && success == NUM_CHILDREN ? 0 : 1;
}