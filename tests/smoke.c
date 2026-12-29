#include <stdio.h>
#include "evsync_user.h"

int main(void)
{
	printf("%ld %ld %ld %ld\n", eventopen(0), eventclose(0), eventwait(0), eventsignal(0));
	return 0;
}
