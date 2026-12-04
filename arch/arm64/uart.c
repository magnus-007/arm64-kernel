/*
 * uart.c — ARM PL011 UART driver (polled, transmit-only for now).
 *
 * Register map and bits: ARM PrimeCell UART (PL011) TRM, DDI 0183.
 * QEMU's model doesn't need any setup to transmit, but we program it fully
 * anyway, so the driver would also work on real PL011 hardware.
 */
#include <asm/mmio.h>
#include <asm/platform.h>
#include <kernel/arch.h>

/* Register offsets */
#define UART_DR         0x000   /* data register */
#define UART_FR         0x018   /* flag register */
#define UART_IBRD       0x024   /* integer baud rate divisor */
#define UART_FBRD       0x028   /* fractional baud rate divisor */
#define UART_LCRH       0x02c   /* line control */
#define UART_CR         0x030   /* control */
#define UART_IMSC       0x038   /* interrupt mask set/clear */
#define UART_ICR        0x044   /* interrupt clear */

/* Bits */
#define FR_BUSY         (1u << 3)
#define FR_TXFF         (1u << 5)       /* transmit FIFO full */
#define LCRH_FEN        (1u << 4)       /* enable FIFOs */
#define LCRH_WLEN_8     (3u << 5)       /* 8 data bits */
#define CR_UARTEN       (1u << 0)
#define CR_TXE          (1u << 8)
#define CR_RXE          (1u << 9)
#define ICR_ALL         0x7ffu

static inline u32 uart_read(u32 reg)
{
        return mmio_read32(UART0_BASE + reg);
}

static inline void uart_write(u32 reg, u32 val)
{
        mmio_write32(UART0_BASE + reg, val);
}

void arch_console_init(void)
{
        /* Disable the UART and let any in-flight character finish. */
        uart_write(UART_CR, 0);
        while (uart_read(UART_FR) & FR_BUSY)
                ;
        uart_write(UART_LCRH, 0);               /* also flushes the FIFOs */

        /* Polled driver: mask and clear all interrupts. */
        uart_write(UART_IMSC, 0);
        uart_write(UART_ICR, ICR_ALL);

        /*
         * Baud divisor = clk / (16 * baud), as a 16.6 fixed-point number.
         * Computing 4 * clk / baud gives it scaled by 64: the top bits are
         * the integer part, the low 6 bits the fraction.
         * 24 MHz / 115200 -> IBRD = 13, FBRD = 1.
         */
        u32 div64 = (4u * UART0_CLK_HZ) / UART0_BAUD;
        uart_write(UART_IBRD, div64 >> 6);
        uart_write(UART_FBRD, div64 & 0x3f);

        /* 8N1 with FIFOs; LCRH must be written after the divisors. */
        uart_write(UART_LCRH, LCRH_FEN | LCRH_WLEN_8);
        uart_write(UART_CR, CR_UARTEN | CR_TXE | CR_RXE);
}

void arch_console_putc(char c)
{
        while (uart_read(UART_FR) & FR_TXFF)    /* wait for FIFO space */
                ;
        uart_write(UART_DR, (u32)(unsigned char)c);
}
