/*
 * crt0.S — user program entry point.
 *
 * The kernel starts us at _start with sp at the top of a fresh user stack
 * and every other register zero. Run main() and pass its return value to
 * exit().
 */

        .section ".text.start", "ax"    // placed first by user.ld
        .global _start
_start:
        mov     x29, xzr                // frame pointer 0: end of backtraces
        mov     x30, xzr
        bl      main                    // x0 = main()
        bl      exit                    // exit(x0); never returns
1:      b       1b
