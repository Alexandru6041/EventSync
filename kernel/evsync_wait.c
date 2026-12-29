#include <linux/evsync.h>
#include <linux/syscalls.h>
#include <linux/errno.h>

 // suspenda procesul curent pana la semnalizarea evenimentului
SYSCALL_DEFINE1(eventwait, int, id)
{
    return 0;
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