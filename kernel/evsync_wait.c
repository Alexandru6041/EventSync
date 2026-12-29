#include <linux/evsync.h>
#include <linux/syscalls.h>
#include <linux/errno.h>
#include <linux/sched.h>

// suspenda procesul pana la semnalizarea sau inchiderea evenimentului
SYSCALL_DEFINE1(eventwait, int, id)
{
    struct evsync *es;
    unsigned int generation;
    int ret;

    if (id <= 0)
        return -EINVAL;

    mutex_lock(&evsync_lock);
    es = evsync_find(id);

    if (!es) {
        mutex_unlock(&evsync_lock);
        return -ENOENT;
    }

    es->es_refs++; // pastram evenimentul in memorie pe durata asteptarii
    generation = es->es_gen; // memoram generatia curenta a eventului
    mutex_unlock(&evsync_lock); // permite alte procese sa semnalizeze eventul

    // adormim pana cand generatia se modifica pana primim un semnal
    ret = wait_event_interruptible(es->es_wq,
        READ_ONCE(es->es_gen) != generation ||
        READ_ONCE(es->es_closing));

    mutex_lock(&evsync_lock);

    // verificare motiv trezire
	if (es->es_gen != generation)
		ret = 0;
	else if (es->es_closing)
		ret = -EIDRM;
	else
		ret = -EINTR;

    evsync_put(es); // eliberam referinta de pe durata asteptarii
    mutex_unlock(&evsync_lock);
    return ret;
}


 // semnalizeaza un eveniment si trezeste toate procesele care asteapta aparitia acestuia
SYSCALL_DEFINE1(eventsignal, int, id)
{
    struct evsync *es; // ptr catre eventu pe care vrem sa il analizam

    if (id <= 0)
        return -EINVAL;

    mutex_lock(&evsync_lock); // blocare mutex

    es = evsync_find(id); // cauta eventu in lista globala dupa ID

    if (!es) {
        mutex_unlock(&evsync_lock); // deblocare mutex inainte de a returna eroarea
        return -ENOENT;
    }

    WRITE_ONCE(es->es_gen, es->es_gen + 1); // procesele care asteapta vor detecta schimbarea si vor sti ca eventu a fost semnalizat
    wake_up_all(&es->es_wq);
    mutex_unlock(&evsync_lock); // deblocare mutex
    return 0;
}