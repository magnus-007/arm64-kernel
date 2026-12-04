/*
 * primes.c — CPU-bound work that never yields.
 *
 * Counting primes by trial division keeps the CPU busy for many time
 * slices; the other processes still run because the timer preempts EL0.
 * The count becomes the exit status, which the kernel reports.
 */
#include <ulib.h>

#define LIMIT   400000

static int is_prime(int n)
{
        if (n < 2)
                return 0;
        for (int d = 2; d * d <= n; d++)
                if (n % d == 0)
                        return 0;
        return 1;
}

int main(void)
{
        int pid = getpid(), count = 0;

        printf("[user %d] primes: counting primes below %d\n", pid, LIMIT);
        for (int n = 0; n < LIMIT; n++)
                count += is_prime(n);
        printf("[user %d] primes: found %d\n", pid, count);
        return count;
}
