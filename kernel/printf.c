/*
 * printf.c — a small printf for the kernel.
 *
 * One formatting engine (format()) writes characters through a callback,
 * so the same code serves both the console (kprintf) and buffers (ksnprintf).
 */
#include <kernel/arch.h>
#include <kernel/kprintf.h>

typedef void (*emit_fn)(char c, void *ctx);

struct spec {
        bool left;      /* '-' flag: pad on the right */
        bool zero;      /* '0' flag: pad with zeros */
        int width;      /* minimum field width */
};

struct out {
        emit_fn emit;
        void *ctx;
        int count;      /* characters produced so far */
};

static void put(struct out *o, char c)
{
        o->emit(c, o->ctx);
        o->count++;
}

static void pad(struct out *o, char c, int n)
{
        while (n-- > 0)
                put(o, c);
}

/* Emit a string, padded to the field width. */
static void put_str(struct out *o, const struct spec *s, const char *str)
{
        int len = 0;

        if (!str)
                str = "(null)";
        while (str[len])
                len++;

        if (!s->left)
                pad(o, ' ', s->width - len);
        for (int i = 0; i < len; i++)
                put(o, str[i]);
        if (s->left)
                pad(o, ' ', s->width - len);
}

/* Emit an integer in base 10 or 16, with optional sign and prefix. */
static void put_num(struct out *o, const struct spec *s, u64 val,
                    unsigned base, bool upper, bool negative, const char *prefix)
{
        const char *digits = upper ? "0123456789ABCDEF" : "0123456789abcdef";
        char buf[24];           /* 2^64 has 20 decimal digits */
        int len = 0;

        do {
                buf[len++] = digits[val % base];
                val /= base;
        } while (val);

        int prefix_len = 0;
        while (prefix[prefix_len])
                prefix_len++;

        int body = len + prefix_len + (negative ? 1 : 0);
        int padding = s->width > body ? s->width - body : 0;

        if (!s->left && !s->zero)
                pad(o, ' ', padding);
        if (negative)
                put(o, '-');
        for (int i = 0; i < prefix_len; i++)
                put(o, prefix[i]);
        if (!s->left && s->zero)
                pad(o, '0', padding);   /* zeros go after the sign/prefix */
        while (len)
                put(o, buf[--len]);
        if (s->left)
                pad(o, ' ', padding);
}

static int format(emit_fn emit, void *ctx, const char *fmt, va_list ap)
{
        struct out o = { .emit = emit, .ctx = ctx, .count = 0 };

        for (; *fmt; fmt++) {
                if (*fmt != '%') {
                        put(&o, *fmt);
                        continue;
                }
                fmt++;

                /* Flags */
                struct spec s = { 0 };
                for (;; fmt++) {
                        if (*fmt == '-')
                                s.left = true;
                        else if (*fmt == '0')
                                s.zero = true;
                        else
                                break;
                }

                /* Width */
                while (*fmt >= '0' && *fmt <= '9')
                        s.width = s.width * 10 + (*fmt++ - '0');

                /* Length: count 'l's, treat 'z' as long (size_t is 64-bit) */
                int longs = 0;
                while (*fmt == 'l') {
                        longs++;
                        fmt++;
                }
                if (*fmt == 'z') {
                        longs = 1;
                        fmt++;
                }

                switch (*fmt) {
                case 'd':
                case 'i': {
                        s64 v = longs ? va_arg(ap, s64) : va_arg(ap, int);
                        /* Negate in unsigned arithmetic so INT64_MIN works. */
                        u64 mag = v < 0 ? -(u64)v : (u64)v;
                        put_num(&o, &s, mag, 10, false, v < 0, "");
                        break;
                }
                case 'u': {
                        u64 v = longs ? va_arg(ap, u64) : va_arg(ap, unsigned);
                        put_num(&o, &s, v, 10, false, false, "");
                        break;
                }
                case 'x':
                case 'X': {
                        u64 v = longs ? va_arg(ap, u64) : va_arg(ap, unsigned);
                        put_num(&o, &s, v, 16, *fmt == 'X', false, "");
                        break;
                }
                case 'p':
                        put_num(&o, &s, (u64)(uintptr_t)va_arg(ap, void *),
                                16, false, false, "0x");
                        break;
                case 'c': {
                        char c[2] = { (char)va_arg(ap, int), '\0' };
                        put_str(&o, &s, c);
                        break;
                }
                case 's':
                        put_str(&o, &s, va_arg(ap, const char *));
                        break;
                case '%':
                        put(&o, '%');
                        break;
                case '\0':              /* stray '%' at end of string */
                        return o.count;
                default:                /* unknown: print it verbatim */
                        put(&o, '%');
                        put(&o, *fmt);
                        break;
                }
        }
        return o.count;
}

/* ---- Console output ---- */

static void emit_console(char c, void *ctx)
{
        (void)ctx;
        if (c == '\n')
                arch_console_putc('\r');        /* terminals want CR LF */
        arch_console_putc(c);
}

int kvprintf(const char *fmt, va_list ap)
{
        return format(emit_console, NULL, fmt, ap);
}

int kprintf(const char *fmt, ...)
{
        va_list ap;
        va_start(ap, fmt);
        int n = kvprintf(fmt, ap);
        va_end(ap);
        return n;
}

/* ---- Buffer output ---- */

struct buf_ctx {
        char *buf;
        size_t size;
        size_t pos;
};

static void emit_buf(char c, void *ctx)
{
        struct buf_ctx *b = ctx;
        if (b->pos + 1 < b->size)       /* always keep room for the NUL */
                b->buf[b->pos] = c;
        b->pos++;
}

int kvsnprintf(char *buf, size_t size, const char *fmt, va_list ap)
{
        struct buf_ctx b = { .buf = buf, .size = size, .pos = 0 };
        int n = format(emit_buf, &b, fmt, ap);

        if (size)
                buf[b.pos < size ? b.pos : size - 1] = '\0';
        return n;
}

int ksnprintf(char *buf, size_t size, const char *fmt, ...)
{
        va_list ap;
        va_start(ap, fmt);
        int n = kvsnprintf(buf, size, fmt, ap);
        va_end(ap);
        return n;
}
