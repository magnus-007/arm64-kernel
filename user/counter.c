/*
 * counter.c — counts to three, yielding the CPU after each step.
 *
 * Two copies run at once; their lines interleave because each yield()
 * lets the other processes run.
 */
#include <ulib.h>

int main(void)
{
        int pid = getpid();

        for (int i = 1; i <= 3; i++) {
                printf("[user %d] counter: step %d of 3\n", pid, i);
                yield();
        }
        return 0;
}
